/*
 * machine.c - the Atari behind the window of ATARI.PRG: Hatari's engine as a part of the program
 *
 * SpriNTtoMac. Copyright (C) 2026-2027 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The engine is used through the libretro interface: it asks for its settings, hands over
 * pictures and sound, and asks for the mouse.  It runs in a thread of this program, and another
 * thread gives the sound to SpriNT's mixer.  All else, and every file, comes from SpriNT: so this
 * works wherever programs for a computer's own processor do.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <limits.h>
#include <pthread.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <libretro.h>
#include <mint/osbind.h>
#include <sprint64.h>
#include "atari.h"
#include "../MACHINE.H"

#define MAXSET 64
#define MAXEV  512              /* a power of two, as the next one */
#define SNDLEN 16384            /* stereo samples */
#define MIDLEN 8192             /* bytes */
#define PATH   PATH_MAX
#define RATE   44100

enum { EV_KEY, EV_KEYS_UP, EV_RESET, EV_DISK };
typedef struct { int type, a, b; } EVENT;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t thread, speaker;
static atomic_bool running, stopping, paused;

static char *setting[MAXSET];
static int settings;
static uint32_t linea;
static int cpu_speed;

static uint32_t *picture;       /* 0xffRRGGBB */
static int pic_w, pic_h, pic_cap;
static unsigned pic_serial;
static double rate = 50.0;

static EVENT ev[MAXEV];
static unsigned ev_in, ev_out;
static char disk[2][PATH];      /* what EV_DISK is about */

static int16_t snd[SNDLEN][2];
static unsigned snd_in, snd_out;
static int snd_rate = RATE;

static uint8_t mid[MIDLEN];     /* from the Atari's MIDI port */
static atomic_uint mid_in, mid_out;
static uint8_t key_in[256];     /* to it */
static atomic_uint key_from, key_to;

static double speed_fps, speed_busy;

/* the mouse: the program's window says where it is, the engine wants to know how far it went */
static bool absolute;
static double at_x, at_y;
static int est_x, est_y, quiet;
static int rel_x, rel_y;
static int buttons;             /* 1: the left one, 2: the right one */
static atomic_bool joykeys;
static unsigned joystick;       /* left, right, up, down, fire */
static atomic_uint stick;       /* the same of a real one */
static int give_x, give_y;

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

static void rest(double seconds)
{
	struct timespec t;

	t.tv_sec = (time_t)seconds;
	t.tv_nsec = (long)((seconds - (double)t.tv_sec) * 1e9);
	nanosleep(&t, NULL);
}

static const char *get_setting(const char *name)
{
	size_t n = strlen(name);
	int i;

	for (i = settings - 1; i >= 0; i--)
		if (!strncmp(setting[i], name, n) && setting[i][n] == '=')
			return setting[i] + n + 1;
	return NULL;
}

static bool set(const char *name, const char *value)
{
	size_t n = strlen(name) + strlen(value) + 2;

	if (settings >= MAXSET || !(setting[settings] = malloc(n)))
		return false;
	snprintf(setting[settings++], n, "%s=%s", name, value);
	return true;
}

/* ---- what the engine calls ------------------------------------------------- */

static void RETRO_CALLCONV cb_log(enum retro_log_level level, const char *fmt, ...)
{
	va_list ap;

	if (level < RETRO_LOG_WARN && !getenv("ATARI_LOG"))
		return;
	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
}

static bool RETRO_CALLCONV cb_environment(unsigned cmd, void *data)
{
	switch (cmd)
	{
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
	case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
		return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = cb_log;
		return true;
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char **)data = get_setting("system");
		return *(const char **)data != NULL;
	case RETRO_ENVIRONMENT_GET_VARIABLE:
	{
		struct retro_variable *v = data;

		v->value = get_setting(v->key);
		return v->value != NULL;
	}
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)data = false;
		return true;
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
	{
		const struct retro_system_av_info *i = data;

		pthread_mutex_lock(&lock);
		if (i->timing.fps > 10 && i->timing.fps < 200)
			rate = i->timing.fps;
		if (i->timing.sample_rate >= 8000)
			snd_rate = (int)i->timing.sample_rate;
		pthread_mutex_unlock(&lock);
		return true;
	}
	}
	return false;
}

/* a picture that is as the last one was does not count: then nobody has to draw it */
static void RETRO_CALLCONV cb_video(const void *data, unsigned w, unsigned h, size_t pitch)
{
	const uint8_t *src = data;
	bool same;
	unsigned y;

	if (!data || !w || !h || w > 4096 || h > 4096)
		return;
	pthread_mutex_lock(&lock);
	if ((int)(w * h) > pic_cap)
	{
		free(picture);
		picture = malloc((size_t)w * h * 4);
		pic_cap = picture ? (int)(w * h) : 0;
		pic_w = 0;
	}
	if (picture)
	{
		same = pic_w == (int)w && pic_h == (int)h;
		for (y = 0; y < h; y++, src += pitch)
		{
			uint32_t *to = picture + (size_t)y * w;

			if (same && !memcmp(to, src, (size_t)w * 4))
				continue;
			same = false;
			memcpy(to, src, (size_t)w * 4);
		}
		pic_w = (int)w;
		pic_h = (int)h;
		if (!same)
			pic_serial++;
	}
	pthread_mutex_unlock(&lock);
}

static size_t RETRO_CALLCONV cb_sound(const int16_t *data, size_t n)
{
	size_t i;

	pthread_mutex_lock(&lock);
	for (i = 0; i < n && snd_in - snd_out < SNDLEN; i++, snd_in++)
	{
		snd[snd_in % SNDLEN][0] = data[i * 2];
		snd[snd_in % SNDLEN][1] = data[i * 2 + 1];
	}
	pthread_mutex_unlock(&lock);
	return n;
}

static void RETRO_CALLCONV cb_sample(int16_t l, int16_t r)
{
	int16_t s[2] = { l, r };

	cb_sound(s, 1);
}

static void RETRO_CALLCONV cb_poll(void)
{
}

static int clamp(int v, int max)
{
	return v < -max ? -max : v > max ? max : v;
}

/* where the Atari's VDI has its mouse */
static bool where_is_mouse(int *x, int *y, int *w, int *h)
{
	int zx, zy;

	if (!linea || !pic_w || !pic_h)
		return false;
	atari_zoom(&zx, &zy);
	*w = pic_w / zx;
	*h = pic_h / zy;
	return atari_mouse(linea, x, y);
}

/* how far the mouse has to go now, in the Atari's pixels */
static void mouse_step(void)
{
	static int last_w, last_h;
	int x, y, w, h, tx, ty, zx, zy;

	pthread_mutex_lock(&lock);
	give_x = clamp(rel_x, 100);
	give_y = clamp(rel_y, 100);
	rel_x -= give_x;
	rel_y -= give_y;
	if (absolute && where_is_mouse(&x, &y, &w, &h))
	{
		/* with another resolution the AES puts it at the same place of the new screen */
		if (last_w && last_h && (w != last_w || h != last_h))
		{
			est_x = est_x * w / last_w;
			est_y = est_y * h / last_h;
			quiet = 0;
		}
		last_w = w;
		last_h = h;
		tx = (int)(at_x * w);
		ty = (int)(at_y * h);
		tx = tx < 0 ? 0 : tx >= w ? w - 1 : tx;
		ty = ty < 0 ? 0 : ty >= h ? h - 1 : ty;
		/* our own idea of where it is goes ahead of the Atari's, which
		 * is a few pictures late; when it has settled, the Atari's counts */
		if (tx == est_x && ty == est_y)
		{
			if (++quiet >= 6)
			{
				est_x = x;
				est_y = y;
				quiet = 0;
			}
		}
		else
		{
			quiet = 0;
		}
		give_x = clamp(tx - est_x, 100);
		give_y = clamp(ty - est_y, 100);
		est_x += give_x;
		est_y += give_y;
	}
	pthread_mutex_unlock(&lock);
	atari_zoom(&zx, &zy);
	give_x *= zx;
	give_y *= zy;
}

static int16_t RETRO_CALLCONV cb_input(unsigned port, unsigned device, unsigned index, unsigned id)
{
	unsigned j = joystick | atomic_load(&stick);

	(void)index;
	if (port == 0 && device == RETRO_DEVICE_JOYPAD)
	{
		switch (id)
		{
		case RETRO_DEVICE_ID_JOYPAD_LEFT:  return j & 1;
		case RETRO_DEVICE_ID_JOYPAD_RIGHT: return j >> 1 & 1;
		case RETRO_DEVICE_ID_JOYPAD_UP:    return j >> 2 & 1;
		case RETRO_DEVICE_ID_JOYPAD_DOWN:  return j >> 3 & 1;
		case RETRO_DEVICE_ID_JOYPAD_B:     return j >> 4 & 1;
		}
		return 0;
	}
	if (port != 0 || device != RETRO_DEVICE_MOUSE)
		return 0;
	switch (id)
	{
	case RETRO_DEVICE_ID_MOUSE_X:
		mouse_step();           /* it is asked for first, then y */
		return (int16_t)give_x;
	case RETRO_DEVICE_ID_MOUSE_Y:
		return (int16_t)give_y;
	case RETRO_DEVICE_ID_MOUSE_LEFT:
		return buttons & 1;
	case RETRO_DEVICE_ID_MOUSE_RIGHT:
		return buttons >> 1 & 1;
	}
	return 0;
}

/* the engine's MIDI port (midi.c there) */
void midi_out(uint8_t byte);
int midi_in(void);
bool midi_at_once = false;      /* as slow as the real one: games count on it */

void midi_out(uint8_t byte)
{
	unsigned in = atomic_load(&mid_in);

	if (in - atomic_load(&mid_out) < MIDLEN)
	{
		mid[in % MIDLEN] = byte;
		atomic_store(&mid_in, in + 1);
	}
}

int midi_in(void)
{
	unsigned at = atomic_load(&key_to);

	if (at == atomic_load(&key_from))
		return -1;
	atomic_store(&key_to, at + 1);
	return key_in[at % 256];
}

/* ---- events: from the window's thread, for the Atari's --------------------- */

static void put(int type, int a, int b)
{
	pthread_mutex_lock(&lock);
	if (ev_in - ev_out < MAXEV)
		ev[ev_in++ % MAXEV] = (EVENT){ type, a, b };
	pthread_mutex_unlock(&lock);
}

/* is it one of the joystick's keys? */
static bool joystick_key(int code, bool down)
{
	static const unsigned char key[5] = { 0x4b, 0x4d, 0x48, 0x50, 0x38 };
	int i;

	for (i = 0; i < 5; i++)
	{
		if (key[i] != code)
			continue;
		if (joykeys && down)
			joystick |= 1u << i;
		else
			joystick &= ~(1u << i);
		return joykeys && down;
	}
	return false;
}

static void take_events(void)
{
	EVENT e;
	int i;

	for (;;)
	{
		pthread_mutex_lock(&lock);
		if (ev_in == ev_out)
		{
			pthread_mutex_unlock(&lock);
			return;
		}
		e = ev[ev_out++ % MAXEV];
		pthread_mutex_unlock(&lock);
		switch (e.type)
		{
		case EV_KEY:
			if (!joystick_key(e.a, e.b))
				atari_key(e.a, e.b);
			break;
		case EV_KEYS_UP:
			for (i = 1; i < 128; i++)
				atari_key(i, false);
			joystick = 0;
			break;
		case EV_RESET:
			retro_reset();
			break;
		case EV_DISK:
			atari_disk(e.a, disk[e.a]);
			break;
		}
	}
}

/* ---- the threads ----------------------------------------------------------- */

static void *machine(void *none)
{
	double next = now(), t, t0, second = next, work = 0;
	int frames = 0, n = 0;

	(void)none;
#ifdef __APPLE__
	pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
	while (!stopping)
	{
		if (paused)
		{
			rest(0.02);
			atari_resume();
			next = now();
			continue;
		}
		t0 = now();
		if (++n % 25 == 0)              /* another TOS, or not up yet */
			linea = atari_linea();
		take_events();
		retro_run();
		if (n % 60 == 0)                /* a disk is as it is in its file, whatever happens */
			atari_disks_keep();
		t = now();
		work += t - t0;
		frames++;
		next += 1.0 / rate;
		if (next < t - 0.1)
			next = t;               /* too slow, or the computer slept: don't catch up */
		if (next > t)
		{
			rest(next - t);
			atari_resume();
		}
		t = now();
		if (t - second >= 1.0)
		{
			pthread_mutex_lock(&lock);
			speed_fps = frames / (t - second);
			speed_busy = work / (t - second);
			pthread_mutex_unlock(&lock);
			/* too much for this computer? then a slower processor, but real time */
			if (work / (t - second) > 0.85 && cpu_speed > 1)
				atari_speed(cpu_speed /= 2);
			second = t;
			work = 0;
			frames = 0;
		}
	}
	return NULL;
}

/*
 * The sound: SpriNT's mixer and we have a ring of frames together (AUDIO_SHARE of U:\DEV\AUDIO), so
 * nobody has to be called for it.  That counts: while the window waits for an event, or a menu is
 * open, a call of this thread has to wait, too.
 */
enum { S_RATE, S_FRAMES, S_OUT, S_WRITTEN = 8, S_PLAYED, S_SIZE = 20, RING = 16384, AUDIO_SHARE = 0x4131 };

static void sound_on(int32_t *s, uint8_t *ring)
{
	static bool filling = true;
	uint32_t written = (uint32_t)nv_long(s + S_WRITTEN), played = (uint32_t)nv_long(s + S_PLAYED);
	int ahead = (int)(written - played), n, i;

	pthread_mutex_lock(&lock);
	n = (int)(snd_in - snd_out);
	if (ahead < 64)
		filling = true;
	if (filling && n < 1536)
	{
		pthread_mutex_unlock(&lock);
		return;
	}
	if (filling)
	{
		written = played + 256;
		ahead = 256;
		filling = false;
	}
	if (ahead + n > 6144)                   /* the Atari is a little faster than the loudspeaker */
	{
		i = ahead + n - 2048;
		i = i > n ? n : i;
		snd_out += (unsigned)i;
		n -= i;
	}
	for (i = 0; i < n; i++, snd_out++, written++)
	{
		uint8_t *to = ring + (written % RING) * 4;

		nv_set_word(to, snd[snd_out % SNDLEN][0]);
		nv_set_word(to + 2, snd[snd_out % SNDLEN][1]);
	}
	pthread_mutex_unlock(&lock);
	atomic_thread_fence(memory_order_release);
	nv_set_long(s + S_WRITTEN, (int32_t)written);
}

static void *sounds(void *none)
{
	size_t size = S_SIZE * 4 + RING * 4;
	static int32_t *s;                      /* it stays: somebody may still be reading it */
	uint8_t *ring;
	long h = -1;
	int n, hz = 0;
	unsigned at;

	(void)none;
	if (!s)
		s = Mxalloc((long)size + 4, 0x23);
	s = (int32_t *)(((uintptr_t)s + 3) & ~(uintptr_t)3);
	ring = (uint8_t *)(s + S_SIZE);
	while (!stopping)
	{
		for (n = 0; n < 64 && (at = atomic_load(&mid_out)) != atomic_load(&mid_in); n++)
		{
			Bconout(3, mid[at % MIDLEN]);
			atomic_store(&mid_out, at + 1);
		}
		if (s && hz != snd_rate)
		{
			hz = snd_rate;
			if (h > 0)
				Fclose((short)h);
			h = Fopen("U:\\DEV\\AUDIO", 0x101);
			memset(s, 0, size);
			nv_set_long(s + S_RATE, hz);
			nv_set_long(s + S_FRAMES, RING);
			nv_set_long(s + S_OUT, (int32_t)nv_addr(ring));
			if (h > 0 && Fcntl((short)h, (long)nv_addr(s), AUDIO_SHARE) < 0)
			{
				Fclose((short)h);
				h = -1;
			}
		}
		if (h > 0)
			sound_on(s, ring);
		rest(0.004);
	}
	if (h > 0)
		Fclose((short)h);
	return NULL;
}

/* ---- files ------------------------------------------------------------------ */

/*
 * What the window calls a file, for the C library here: "C:\ST" and "U:\C\ST" are SpriNT's;
 * "/..." and "~/..." are the computer's own, and "../" goes up from the folder that is C:.
 */
static bool real_path(char *to, const char *from)
{
	char c[PATH];
	const char *home = getenv("HOME");
	size_t n;

	if (!strncmp(from, "../", 3))
	{
		if (!nv_path("C:\\", c, sizeof(c)) || snprintf(to, PATH, "%s/%s", c, from) >= PATH)
			return false;
	}
	else if (from[0] == '~' && from[1] == '/')
	{
		if (!home || snprintf(to, PATH, "%s%s", home, from + 1) >= PATH)
			return false;
	}
	else if (from[0] == '/')
	{
		if (snprintf(to, PATH, "%s", from) >= PATH)
			return false;
	}
	else if (!nv_path(from, to, PATH))
	{
		return false;
	}
	n = strlen(to);
	while (n > 1 && to[n - 1] == '/')
		to[--n] = 0;
	return true;
}

static int kind(const char *path)       /* 0 nothing, 1 a file, 2 a folder */
{
	struct stat st;

	return stat(path, &st) ? 0 : S_ISDIR(st.st_mode) ? 2 : 1;
}

/*
 * The second disk that belongs to a first one, for drive B: "Game (Disk 1 of 2).st" and
 * "Game (Disk 2 of 2).st", GAME_A.MSA and GAME_B.MSA, GAME1.ST and GAME2.ST. It is
 * looked for from the end of the name, and it has to be there.
 */
static bool second_disk(char *to, const char *first)
{
	const char *base = strrchr(first, '/'), *dot = strrchr(first, '.');
	int from, to_, i;
	char c, before, after;

	from = base ? (int)(base - first) + 1 : 0;
	to_ = dot && dot > first + from ? (int)(dot - first) : (int)strlen(first);
	strcpy(to, first);
	for (i = to_ - 1; i >= from; i--)
	{
		c = first[i];
		before = i > from ? first[i - 1] : ' ';
		after = i + 1 < to_ ? first[i + 1] : ' ';
		if (c == '1')
		{
			if (isdigit((unsigned char)after) || (isdigit((unsigned char)before) && before != '0'))
				continue;
		}
		else if (c == 'A' || c == 'a')
		{
			/* a letter on its own, or the last one */
			if (isalnum((unsigned char)after) || (isalpha((unsigned char)before) && i != to_ - 1))
				continue;
		}
		else
		{
			continue;
		}
		to[i] = c + 1;
		if (kind(to) == 1)
			return true;
		to[i] = c;
	}
	return false;
}

/* ---- the window's side ------------------------------------------------------- */

int machine_here(void)
{
	return 1;
}

int machine_open(const char *lines)
{
	static char file[3][PATH], other[PATH], game_name[PATH + 8];
	struct retro_game_info game = { 0 };
	struct retro_system_av_info info;
	char own[PATH], *all, *l, *next, *value;
	const char *s;
	int i;

	if (running)
		return MACHINE_START;
	while (settings > 0)
		free(setting[--settings]);
	if (!getenv("ATARI_LOG"))               /* the engine has much to say: that is for a log, not for the screen */
	{
		FILE *none = fopen("/dev/null", "w");

		if (none)
			stderr = none;
	}
	set("screen", "st");
	file[0][0] = 0;
	all = strdup(lines);
	for (l = all; l && *l; l = next)
	{
		next = strpbrk(l, "\r\n");
		if (next)
			*next++ = 0;
		value = strchr(l, '=');
		if (!value || *l == '#')
			continue;
		*value++ = 0;
		if (!strcmp(l, "system") && real_path(own, value))
			value = own;            /* TOS.IMG there is our EmuTOS */
		i = !strcmp(l, "drive") ? 0 : !strcmp(l, "tos") ? 1 : !strcmp(l, "disk") ? 2 : -1;
		if (i >= 0)
		{
			if (!*value)
				continue;
			if (!real_path(file[i], value) || kind(file[i]) != (i ? 1 : 2))
			{
				free(all);
				return i == 0 ? MACHINE_FOLDER : i == 1 ? MACHINE_TOS : MACHINE_DISK;
			}
			if (i == 2 && second_disk(other, file[2]))
				set("diskb", other);
			value = file[i];
			if (i == 1)
				l = "hatari_tos_image";
		}
		set(l, value);
	}
	free(all);

	atari_own_picture(NULL);
	s = get_setting("speed");
	cpu_speed = s ? atoi(s) : 1;
	atari_speed(cpu_speed);
	s = get_setting("jit");
	atari_jit(s ? atoi(s) : 1);
	retro_set_environment(cb_environment);
	retro_set_video_refresh(cb_video);
	retro_set_audio_sample(cb_sample);
	retro_set_audio_sample_batch(cb_sound);
	retro_set_input_poll(cb_poll);
	retro_set_input_state(cb_input);
	retro_init();
	s = get_setting("program");
	if (s && *s)
		atari_autostart(s);
	if (file[0][0])                         /* a folder, for the engine, is a "game" with .gem behind its name */
	{
		snprintf(game_name, sizeof(game_name), "%s.gem", file[0]);
		game.path = game_name;
	}
	if (!retro_load_game(file[0][0] ? &game : NULL))
		return MACHINE_START;
	if ((s = get_setting("disk")) != NULL)
		atari_disk(0, s);
	if ((s = get_setting("diskb")) != NULL)
		atari_disk(1, s);
	s = get_setting("joykeys");
	joykeys = s && atoi(s);
	retro_get_system_av_info(&info);
	cb_environment(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &info);
	stopping = paused = false;
	linea = 0;
	absolute = false;
	if (pthread_create(&thread, NULL, machine, NULL))
		return MACHINE_START;
	running = true;
	if (pthread_create(&speaker, NULL, sounds, NULL))
		speaker = thread;
	return 1;
}

void machine_close(void)
{
	if (!running)
		return;
	stopping = true;
	if (!pthread_equal(speaker, thread))
		pthread_join(speaker, NULL);
	pthread_join(thread, NULL);
	running = false;
	atari_disks_keep();
	retro_unload_game();
	retro_deinit();
	pic_w = pic_h = 0;
	ev_in = ev_out = snd_in = snd_out = 0;
	buttons = 0;
	joystick = 0;
}

/* the size that the picture has on a screen with square dots, and not too small */
static void shape(int w, int h, int *sw, int *sh)
{
	*sw = w < 480 && h >= 400 ? w * 2 : w;
	*sh = w >= 600 && h <= 280 ? h * 2 : h;
	if (*sw < 480)
	{
		*sw *= 2;
		*sh *= 2;
	}
}

extern bool Main_WantsQuit;             /* engine/hatari/src/retro/main_retro.c */

int machine_info(short *p)
{
	int w, h;

	if (!running || Main_WantsQuit)
		return 0;
	memset(p, 0, 8 * sizeof(*p));
	pthread_mutex_lock(&lock);
	if (pic_w)
	{
		shape(pic_w, pic_h, &w, &h);
		p[I_UP] = 1;
		p[I_SERIAL] = (short)(pic_serial & 0x7fff);
		p[I_WIDE] = (short)w;
		p[I_HIGH] = (short)h;
		p[I_REAL_W] = (short)pic_w;
		p[I_REAL_H] = (short)pic_h;
	}
	p[I_FPS] = (short)(speed_fps + 0.5);
	p[I_BUSY] = (short)(speed_busy * 100);
	pthread_mutex_unlock(&lock);
	return 1;
}

static void store(uint8_t *p, int v)
{
	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)v;
}

static void pixel(uint8_t *d, uint32_t v, int planes)
{
	if (planes == 32)
	{
		d[0] = 0;
		d[1] = v >> 16;
		d[2] = v >> 8;
		d[3] = v;
	}
	else
	{
		store(d, (v >> 8 & 0xf800) | (v >> 5 & 0x07c0) | (v >> 3 & 0x1f));
	}
}

static uint32_t mix(uint32_t a, uint32_t b, unsigned n)         /* n of 256 parts b */
{
	uint32_t rb = ((a & 0xff00ff) * (256 - n) + (b & 0xff00ff) * n) >> 8 & 0xff00ff;
	uint32_t g = ((a & 0x00ff00) * (256 - n) + (b & 0x00ff00) * n) >> 8 & 0x00ff00;

	return rb | g;
}

/* the screen of SpriNT has its highest byte first */
static bool draw(const PICTURE_OP *op)
{
	int wrap = op->wrap, planes = op->planes, x0 = op->x, y0 = op->y;
	int w = op->w, h = op->h, all_w = op->all_w, all_h = op->all_h;
	bool smooth = op->flags & 1;
	const uint32_t *src = picture;
	int pw = pic_w, ph = pic_h, x, y, bytes = planes / 8;
	uint8_t *d = op->to, *last = NULL;
	int last_y = -1;

	if (!pw || !src || !d || (planes != 16 && planes != 32) || w <= 0 || h <= 0 || all_w <= 0 || all_h <= 0
	    || x0 < 0 || y0 < 0 || x0 + w > all_w || y0 + h > all_h || wrap < w * bytes)
		return false;
	smooth = smooth && (all_w % pw || all_h % ph);
	for (y = 0; y < h; y++, d += wrap)
	{
		if (smooth)
		{
			int64_t sy = ((int64_t)(2 * (y + y0) + 1) * ph * 128) / all_h - 128;
			int y1 = sy < 0 ? 0 : (int)(sy >> 8), y2 = y1 + 1 < ph ? y1 + 1 : y1;
			unsigned fy = sy < 0 ? 0 : sy & 255;

			for (x = 0; x < w; x++)
			{
				int64_t sx = ((int64_t)(2 * (x + x0) + 1) * pw * 128) / all_w - 128;
				int x1 = sx < 0 ? 0 : (int)(sx >> 8), x2 = x1 + 1 < pw ? x1 + 1 : x1;
				unsigned fx = sx < 0 ? 0 : sx & 255;

				pixel(d + x * bytes, mix(mix(src[y1 * pw + x1], src[y1 * pw + x2], fx),
				                         mix(src[y2 * pw + x1], src[y2 * pw + x2], fx), fy), planes);
			}
		}
		else
		{
			const uint32_t *l;
			int sy = (int)((int64_t)(y + y0) * ph / all_h);
			int64_t sx = (int64_t)x0 * pw;
			int at = (int)(sx / all_w), rest = (int)(sx % all_w);

			if (sy == last_y)
			{
				memcpy(d, last, w * bytes);
				continue;
			}
			l = src + (size_t)sy * pw;
			for (x = 0; x < w; x++)
			{
				pixel(d + x * bytes, l[at], planes);
				for (rest += pw; rest >= all_w; rest -= all_w)
					at++;
			}
			last = d;
			last_y = sy;
		}
	}

	return true;
}

int machine_draw(const PICTURE_OP *op)
{
	bool r;

	pthread_mutex_lock(&lock);
	r = draw(op);
	pthread_mutex_unlock(&lock);
	return r;
}

/*
 * The window in front has the keyboard for itself: nv_key() tells of each key, also when it is
 * let go.  With Control and Alternate held a key is for SpriNT (workspaces, the next program).
 */
void machine_input(int front, int over, long x, long y, int b)
{
	static bool down[128];
	static int was_front;
	int k, dx, dy, s;
	unsigned u;

	if (!running)
		return;
	while ((k = nv_key()) >= 0)
	{
		s = k & 127;
		if (!front || !s)
			continue;
		if (!(k & 128) && down[0x1d] && down[0x38] && s != 0x2a && s != 0x36)
			continue;
		if (!(k & 128) || down[s])
			put(EV_KEY, s, !(k & 128));
		down[s] = !(k & 128);
	}
	if (!front && was_front)
	{
		memset(down, 0, sizeof(down));
		put(EV_KEYS_UP, 0, 0);
	}
	was_front = front;
	k = nv_mouse(front, &dx, &dy);
	pthread_mutex_lock(&lock);
	if (k)                                  /* the user has given the mouse to us alone */
	{
		absolute = false;
		rel_x += dx;
		rel_y += dy;
	}
	else if (over)
	{
		if (!absolute)
			quiet = 5;
		absolute = true;
		at_x = x / 65536.0;
		at_y = y / 65536.0;
	}
	buttons = front && (over || k) ? b & 3 : 0;
	pthread_mutex_unlock(&lock);

	s = front ? nv_stick() : 0;
	u = (unsigned)((s >> 2 & 3) | (s & 3) << 2 | (s >> 7 & 1) << 4);
	atomic_store(&stick, u);
	for (k = 0; front && k < 64 && Bconstat(3); k++)
	{
		u = atomic_load(&key_from);
		if (u - atomic_load(&key_to) >= sizeof(key_in))
			break;
		key_in[u % sizeof(key_in)] = (uint8_t)Bconin(3);
		atomic_store(&key_from, u + 1);
	}
}

int machine_disk(int drive, const char *name)
{
	char path[PATH] = "";

	if (!running || (name && *name && (!real_path(path, name) || kind(path) != 1)))
		return 0;
	pthread_mutex_lock(&lock);
	memcpy(disk[drive & 1], path, sizeof(path));
	pthread_mutex_unlock(&lock);
	put(EV_DISK, drive & 1, 0);
	return 1;
}

void machine_reset(void)
{
	put(EV_RESET, 0, 0);
}

void machine_pause(int on)
{
	paused = on != 0;
}

void machine_joystick(int on)
{
	joykeys = on != 0;
	put(EV_KEYS_UP, 0, 0);
}
