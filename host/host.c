/*
 * host.c - the machine behind the window
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Hatari's engine is used through the libretro interface: it asks for its
 * settings, hands over pictures and sound, and asks for the mouse. The keys
 * go in as the Atari's own scan codes.
 */
#include <pthread.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <libretro.h>
#include "host.h"
#include "atari.h"
#include "macvdi.h"
#include "small.h"
#include "slide.h"
#include "spread.h"
#include "smp.h"
#include "guest.h"
#include "native.h"
#include "net.h"
#include "audio.h"
#include "midi.h"
#include "layer.h"
#include "gpu.h"
#include "gl.h"
#include "robot.h"
#include "wall.h"

#define MAXSET   64
#define MAXEV    512            /* a power of two */
#define SNDLEN   16384          /* stereo samples, a power of two */

enum { EV_KEY, EV_KEYS_UP, EV_BUTTON, EV_AT, EV_MOVE, EV_RESET, EV_DISK, EV_JOYSTICK, EV_STICK, EV_STOP, EV_SMALL, EV_SPACE };
typedef struct { int type, a, b; double x, y; } EVENT;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t thread;
static bool running, stopping, paused;

static char *setting[MAXSET];
static int settings;
static char *drivepath;
static uint32_t linea;
static bool find_linea;
static int verbose;

static uint32_t *picture;
static const uint32_t *latest;  /* the one that is seen: this one, or that which has been taken */
static int pic_w, pic_h, pic_cap;
static int mach_w, mach_h;      /* the machine's own screen, if it is only a part of the picture */
static int pic_s = 1, next_s = 1;       /* how many pixels of the picture one of the machine's is */
static uint32_t pic_serial;
static bool own_picture;        /* it is the 16 or 32-bit screen */
static double rate = 60.0;

static EVENT ev[MAXEV];
static unsigned ev_in, ev_out;

static int16_t snd[SNDLEN][2];
static unsigned snd_in, snd_out;
static int sndrate = 44100;

static double speed_fps, speed_busy;
static int cpu_speed = 1;       /* the machine's thread changes it */

/* the mouse, on the machine's thread */
static bool absolute;           /* it follows the host's pointer */
static double at_x, at_y;
static int est_x, est_y, quiet;
static int rel_x, rel_y;
static bool button[2];
static bool joykeys;            /* the arrow keys are the joystick */
static unsigned joystick;       /* left, right, up, down, fire */
static unsigned stick[2];       /* the same of real ones, for port 1 and for port 0 */
static char disk[2][4096];
static int give_x, give_y;      /* what the engine gets this time */

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

extern bool GemDOS_LongNames;           /* gemdos.c */

static const char *get_setting(const char *name)
{
	size_t n = strlen(name);
	int i;

	for (i = settings - 1; i >= 0; i--)
	{
		if (!strncmp(setting[i], name, n) && setting[i][n] == '=')
			return setting[i] + n + 1;
	}
	return NULL;
}

const char *host_setting(const char *name)
{
	return get_setting(name);
}

/* ---- what the engine calls ------------------------------------------- */

static void RETRO_CALLCONV cb_log(enum retro_log_level level, const char *fmt, ...)
{
	va_list ap;

	if (level < RETRO_LOG_WARN && !verbose)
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
		sndrate = (int)i->timing.sample_rate;
		pthread_mutex_unlock(&lock);
		return true;
	}
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
		return true;
	case RETRO_ENVIRONMENT_SET_MESSAGE:
		fprintf(stderr, "%s\n", ((const struct retro_message *)data)->msg);
		return true;
	}
	return false;
}

/*
 * A large screen takes long to put together (one of the ST's in a window most of all: that
 * is done without the GPU), and this time is taken from the machine's first processor.  When
 * a picture takes as long as it is shown nothing would be left, and all programs would
 * crawl.  So they get at least a quarter of the time, and if that is not left there are fewer pictures.
 */
static double pic_from, pic_done, pic_took;     /* begun, ready, and how long one takes on average */

static bool picture_wait(void)
{
	double t = now();

	return pic_took > 0.006 && t >= pic_done && t - pic_done < pic_took / 3;
}

static void picture_begin(void) { pic_from = now(); }

static void picture_end(void)
{
	pic_done = now();
	pic_took = pic_took * 0.75 + (pic_done - pic_from) * 0.25;
	if (pic_took > 0.05)
		pic_took = 0.05;
}

static void video(const void *data, unsigned w, unsigned h, size_t pitch)
{
	static bool panelled;           /* the last one had a panel on it */
	const uint8_t *src = data;
	size_t n = (size_t)w * h;
	unsigned y;

	if (!data || !w || !h)
		return;
	if (!own_picture)
	{
		int zx, zy, bw, bh;
		uint32_t *p = small_picture(data, (int)w, (int)h, (int)pitch, 0, &bw, &bh, &next_s);

		mach_w = mach_h = 0;
		if (p)
		{
			atari_zoom(&zx, &zy);
			mach_w = (int)w / zx;
			mach_h = (int)h / zy;
			src = (const uint8_t *)p;
			w = (unsigned)bw;
			h = (unsigned)bh;
			pitch = (size_t)w * 4;
			n = (size_t)w * h;
			if (small_same && !slide_on() && !spread_panel() && !panelled && pic_serial && pic_w == bw && pic_h == bh)
			{
				next_s = 1;
				return;
			}
		}
		/* Alternate-Tab on a screen of the ST */
		panelled = spread_panel();
		if (panelled)
		{
			static uint32_t *whole;
			static size_t room;

			if (n > room)
			{
				free(whole);
				whole = malloc(n * 4);
				room = whole ? n : 0;
			}
			if (room)
			{
				for (y = 0; y < h; y++)
					memcpy(whole + (size_t)y * w, src + y * pitch, (size_t)w * 4);
				src = (const uint8_t *)spread_over(whole, (int)w, (int)h, next_s > 0 ? next_s : 1);
				pitch = (size_t)w * 4;
			}
		}
	}
	if (slide_on())
	{
		pitch /= 4;
		src = (const uint8_t *)slide_over((const uint32_t *)src, &pitch, &w, &h, &next_s, latest, pic_w, pic_h, pic_s);
		pitch *= 4;
		n = (size_t)w * h;
	}
	pthread_mutex_lock(&lock);
	if ((int)n > pic_cap)
	{
		if (latest == picture)
			latest = NULL;
		gpu_drop(picture);
		picture = gpu_room(n * 4);
		pic_cap = picture ? (int)n : 0;
	}
	if (picture)
	{
		spread_rows(picture, (const uint32_t *)src, pitch / 4, (int)w, (int)h, true);
		latest = picture;
		pic_w = (int)w;
		pic_h = (int)h;
		pic_s = next_s;
		next_s = 1;
		pic_serial++;
	}
	pthread_mutex_unlock(&lock);
}

static void RETRO_CALLCONV cb_video(const void *data, unsigned w, unsigned h, size_t pitch)
{
	if (picture_wait())
		return;
	picture_begin();
	video(data, w, h, pitch);
	picture_end();
}

/* the 16 or 32-bit screen, if the machine shows that */
bool host_own_picture(void)
{
	uint32_t *p;
	int w, h;

	if (own_picture && picture_wait())
		return true;
	picture_begin();
	own_picture = macvdi_picture(&p, &w, &h, &next_s);
	if (!own_picture)
		return false;
	if (!macvdi_small(&mach_w, &mach_h))
		mach_w = mach_h = 0;
	if (macvdi_proof && !macvdi_same)
	{
		pthread_mutex_lock(&lock);
		if (latest && w == pic_w && h == pic_h)
		{
			size_t i, n = (size_t)w * h;

			for (i = 0; i < n && !((latest[i] ^ p[i]) & 0xffffff); i++)
				;
			macvdi_same = i == n;
			macvdi_proved(!macvdi_same);
		}
		pthread_mutex_unlock(&lock);
	}
	if (!macvdi_same || slide_on() || w != pic_w || h != pic_h)
		video(p, (unsigned)w, (unsigned)h, (size_t)w * 4);
	else
		next_s = 1;
	picture_end();
	return true;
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

/*
 * The place comes from the Atari, but not the size of its screen: with
 * workspaces the VDI's variables may be those of one that is not shown.
 */
static bool where_is_mouse(int *x, int *y, int *w, int *h)
{
	int zx, zy;

	if (!linea || !pic_w || !pic_h)
		return false;
	atari_zoom(&zx, &zy);
	*w = mach_w ? mach_w : own_picture ? pic_w / pic_s : pic_w / zx;
	*h = mach_w ? mach_h : own_picture ? pic_h / pic_s : pic_h / zy;
	return atari_mouse(linea, x, y);
}

static bool followed;           /* the machine's goes where the Mac's is */
static int aim_x, aim_y;        /* that is there */

/* how far the mouse has to go now, in the Atari's pixels */
static void mouse_step(void)
{
	int x, y, w, h, tx, ty, zx, zy;
	static int last_w, last_h;
	bool stay;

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
		stay = !small_pointer(at_x, at_y, w, h, &tx, &ty);
		tx = tx < 0 ? 0 : tx >= w ? w - 1 : tx;
		ty = ty < 0 ? 0 : ty >= h ? h - 1 : ty;
		followed = !stay;
		if (stay || (own_picture && !macvdi_pointer(&tx, &ty, y, button[0])))
			tx = est_x, ty = est_y;
		else
			aim_x = tx, aim_y = ty;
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
	else if (own_picture && !macvdi_pointer_by(give_y, button[0]))
	{
		give_x = give_y = 0;
	}
	atari_zoom(&zx, &zy);
	give_x *= zx;
	give_y *= zy;
}

static int16_t RETRO_CALLCONV cb_input(unsigned port, unsigned device, unsigned index, unsigned id)
{
	(void)index;
	if (port < 2 && device == RETRO_DEVICE_JOYPAD)
	{
		unsigned joystick_now = port ? stick[1] : joystick | stick[0];

		switch (id)
		{
		case RETRO_DEVICE_ID_JOYPAD_LEFT:  return joystick_now & 1;
		case RETRO_DEVICE_ID_JOYPAD_RIGHT: return joystick_now >> 1 & 1;
		case RETRO_DEVICE_ID_JOYPAD_UP:    return joystick_now >> 2 & 1;
		case RETRO_DEVICE_ID_JOYPAD_DOWN:  return joystick_now >> 3 & 1;
		case RETRO_DEVICE_ID_JOYPAD_B:     return joystick_now >> 4 & 1;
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
		return button[0];
	case RETRO_DEVICE_ID_MOUSE_RIGHT:
		return button[1];
	}
	return 0;
}

/* ---- events: put in by any thread, taken out by the machine's ---------- */

static void put(int type, int a, int b, double x, double y)
{
	pthread_mutex_lock(&lock);
	if (type == EV_AT && ev_in != ev_out && ev[(ev_in - 1) % MAXEV].type == EV_AT)
		ev_in--;                /* only the last place counts */
	if (ev_in - ev_out < MAXEV)
	{
		EVENT *e = &ev[ev_in++ % MAXEV];

		e->type = type;
		e->a = a;
		e->b = b;
		e->x = x;
		e->y = y;
	}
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

/* Control-Alternate and a key: that is what gets through to the kernel, whatever program is there */
static void workspace_key(int stcode)
{
	atari_key(0x1d, true);
	atari_key(0x38, true);
	atari_key(stcode, true);
	atari_key(stcode, false);
	atari_key(0x38, false);
	atari_key(0x1d, false);
}

static void show_workspace(int n)
{
	workspace_key(n + 1);
}

static void take_events(void)
{
	static int wait, again, target;
	EVENT e;
	int i, x, y, w, h;

	/* a click beside a small window: up, until the other workspace is there, and down for that */
	if (small_through(false) && !again)
	{
		button[0] = false;
		again = 90;
		return;
	}
	if (again)
	{
		/* a key can get lost among what the mouse says */
		if (target && again % 15 == 0 && small_in_front())
			show_workspace(target);
		if (--again && (small_in_front() || !where_is_mouse(&x, &y, &w, &h) || abs(aim_x - x) > 1 || abs(aim_y - y) > 1))
			return;
		small_through(true);
		button[0] = again > 0;
		again = target = 0;
		return;
	}
	/* a button waits until the mouse is where it was pressed */
	for (;;)
	{
		pthread_mutex_lock(&lock);
		if (ev_in == ev_out)
		{
			pthread_mutex_unlock(&lock);
			return;
		}
		e = ev[ev_out % MAXEV];
		if (e.type == EV_BUTTON && absolute && wait < 8)
		{
			if (mach_w ? !small_ready() : where_is_mouse(&x, &y, &w, &h)
			    && (abs((int)(at_x * w) - x) > 1 || abs((int)(at_y * h) - y) > 1))
			{
				wait++;
				pthread_mutex_unlock(&lock);
				return;
			}
		}
		ev_out++;
		pthread_mutex_unlock(&lock);

		switch (e.type)
		{
		case EV_KEY:
			if (!spread_key(e.a, e.b) && !joystick_key(e.a, e.b))
				atari_key(e.a, e.b);
			break;
		case EV_SPACE:
			workspace_key(e.a);
			break;
		case EV_KEYS_UP:
			spread_key(0x38, false);
			spread_key(0x2a, false);
			for (i = 1; i < 128; i++)
				atari_key(i, false);
			button[0] = button[1] = false;
			joystick = 0;
			break;
		case EV_BUTTON:
			wait = 0;
			i = absolute && !(e.a & 1) ? small_button(e.b) : 0;
			if (i == 1)
			{
				i = small_wants();
				if (i)
					show_workspace(target = i);
				return;
			}
			button[e.a & 1] = e.b;
			return;         /* one a picture, or a quick click gets lost */
		case EV_AT:
			if (!absolute)
				quiet = 5;
			absolute = true;
			at_x = e.x;
			at_y = e.y;
			break;
		case EV_MOVE:
			absolute = false;
			rel_x += e.a;
			rel_y += e.b;
			break;
		case EV_RESET:
			smp_stop();
			guest_stop();
			net_stop();
			audio_stop();
			midi_quiet();
			layer_reset();
			gl_reset();
			small_reset();
			spread_reset();
			robot_reset();
			retro_reset();
			break;
		case EV_DISK:
			atari_disk(e.a, disk[e.a]);
			break;
		case EV_SMALL:
			small_toggle();
			break;
		case EV_STOP:
			if (atari_long(0x7c) >= 0x800)
				atari_stop();
			break;
		case EV_JOYSTICK:
			joykeys = e.a;
			joystick = 0;
			break;
		case EV_STICK:
			stick[e.a & 1] = (unsigned)e.b;
			break;
		}
	}
}

/* ---- the front end's side ---------------------------------------------- */

bool host_init(const char *const *list)
{
	struct retro_game_info game;
	struct retro_system_av_info info;
	char *path;
	const char *s;

	for (settings = 0; list[settings] && settings < MAXSET - 1; settings++)
		setting[settings] = strdup(list[settings]);
	verbose = get_setting("verbose") != NULL;
	s = get_setting("linea");
	linea = s ? (uint32_t)strtoul(s, NULL, 0) : 0;
	find_linea = !linea;

	{
		int w = 1024, h = 768, planes = 32;
		static char ram[40];
		int mb;

		/* screen=<width>x<height>x<bits>, or anything else for VIDEL's */
		s = get_setting("gpu");         /* soft: its steps by the processor; check: compare */
		if (s && (!strcmp(s, "soft") || !strcmp(s, "check")))
		{
			gpu = &gpu_soft;
			gpu_check = *s == 'c';
		}
		s = get_setting("screen");
		if (s && sscanf(s, "%dx%dx%d", &w, &h, &planes) != 3)
			planes = 0;
		macvdi_init(w, h, planes);
		if (!s || strcmp(s, "st"))             /* an Atari in a window is as it was */
			atari_desktop();
		atari_own_picture(host_own_picture);
		s = get_setting("speed");
		cpu_speed = s ? atoi(s) : 0;
		atari_speed(cpu_speed);
		s = get_setting("jit");
		atari_jit(s ? atoi(s) : 1);
		/* fast RAM: what the user wants, and the memory for screens */
		s = get_setting("fastram");
		mb = s ? atoi(s) : 3072;
		mb = mb < 0 && mb != -32 ? 0 : mb > 4032 ? 4032 : mb;   /* of 4 GB: the rest are ST RAM, ROM, hardware and the 32 MB for screens */
		snprintf(ram, sizeof(ram), "hatari_ttram_size=%d", mb + 32);
		setting[settings++] = strdup(ram);
	}
	s = get_setting("longnames");
	GemDOS_LongNames = !s || atoi(s);
	s = get_setting("network");
	net_init(!s || atoi(s));
	s = get_setting("cpus");
	smp_init(setting, settings, s ? atoi(s) : 1);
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
	wall_folder(get_setting("wallpaper"));
	s = get_setting("drive");
	if (s)
	{
		/* the engine takes a folder as a "game" with .gem behind its name */
		path = malloc(strlen(s) + 5);
		if (!path)
			return false;
		strcpy(path, s);
		strcat(path, ".gem");
		drivepath = path;
		memset(&game, 0, sizeof(game));
		game.path = path;
		if (!retro_load_game(&game))
			return false;
	}
	else if (!retro_load_game(NULL))
	{
		return false;
	}
	s = get_setting("disk");
	if (s)
		atari_disk(0, s);
	s = get_setting("diskb");
	if (s)
		atari_disk(1, s);
	s = get_setting("joykeys");
	joykeys = s && atoi(s);
	retro_get_system_av_info(&info);
	cb_environment(RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO, &info);
	return true;
}

static void who_points(void);

void host_frame(void)
{
	static int look, kept;

	if (find_linea && ++look % 25 == 0)     /* another TOS, or not up yet */
		linea = atari_linea();
	robot_step(host_rate());
	take_events();
	retro_run();
	who_points();
	guest_picture();
	if (kept == 1200)                       /* for the log: what the machine has made of its settings */
		fprintf(stderr, "ST RAM up to %x, fast RAM up to %x, %d processors\n",
		        (unsigned)atari_long(0x42e), (unsigned)atari_long(0x5a4), smp_cpus());
	if (++kept % 60 == 0)                   /* a disk is as it is in its file, whatever happens */
		atari_disks_keep();
}

void host_exit(void)
{
	int i;

	guest_stop();
	native_end();
	atari_disks_keep();
	retro_unload_game();
	retro_deinit();
	for (i = 0; i < settings; i++)
		free(setting[i]);
	settings = 0;
	free(drivepath);
	drivepath = NULL;
}

static void *machine(void *arg)
{
	double next = now(), t, t0, second = next, work = 0;
	int frames = 0;
	struct timespec ts;

	(void)arg;
	while (!stopping)
	{
		if (paused)
		{
			ts.tv_sec = 0;
			ts.tv_nsec = 20000000;
			nanosleep(&ts, NULL);
			atari_resume();
			next = now();
			continue;
		}
		t0 = now();
		host_frame();
		t = now();
		work += t - t0;
		frames++;
		next += 1.0 / host_rate();
		if (next < t - 0.1)
			next = t;       /* too slow, or the Mac slept: don't catch up */
		if (next > t)
		{
			ts.tv_sec = 0;
			ts.tv_nsec = (long)((next - t) * 1e9);
			nanosleep(&ts, NULL);
			atari_resume();
		}
		t = now();
		if (t - second >= 1.0)
		{
			pthread_mutex_lock(&lock);
			speed_fps = frames / (t - second);
			speed_busy = work / (t - second);
			pthread_mutex_unlock(&lock);
			/* too much for this Mac? then a slower CPU, but real time */
			if (work / (t - second) > 0.85 && cpu_speed > 1)
				atari_speed(cpu_speed /= 2);
			second = t;
			work = 0;
			frames = 0;
		}
	}
	return NULL;
}

bool host_start(void)
{
	pthread_attr_t a;

	stopping = false;
	layer_real_time();
	pthread_attr_init(&a);
	pthread_attr_setstacksize(&a, 8 << 20);
#ifdef __APPLE__
	pthread_attr_set_qos_class_np(&a, QOS_CLASS_USER_INTERACTIVE, 0);
#endif
	running = pthread_create(&thread, &a, machine, NULL) == 0;
	pthread_attr_destroy(&a);
	return running;
}

void host_stop(void)
{
	if (!running)
		return;
	stopping = true;
	pthread_join(thread, NULL);
	running = false;
}

void host_pause(bool p)
{
	paused = p;
	smp_hold(p);
	guest_hold(p);
}

void host_dots(int n, bool colour)
{
	macvdi_dots(n, colour);
}

extern bool Main_WantsQuit;             /* engine/hatari/src/retro/main_retro.c */

bool host_off(void)
{
	return Main_WantsQuit;
}

void host_small_toggle(void)
{
	put(EV_SMALL, 0, 0, 0, 0);
}

void host_stop_program(void)
{
	put(EV_STOP, 0, 0, 0, 0);
}

void host_reset(void)
{
	put(EV_RESET, 0, 0, 0, 0);
}

bool host_picture(uint32_t **buf, int *cap, int *w, int *h, int *scale, uint32_t *serial)
{
	bool is_new = false;

	pthread_mutex_lock(&lock);
	if (picture && pic_serial != *serial)
	{
		/* not a copy: they change places.  A large picture has 60 MB */
		uint32_t *p = *buf;
		int n = *cap;

		*buf = picture;
		*cap = pic_cap;
		picture = p;
		pic_cap = n;
		*w = pic_w;
		*h = pic_h;
		*scale = pic_s;
		*serial = pic_serial;
		is_new = true;
	}
	pthread_mutex_unlock(&lock);
	return is_new;
}

static _Atomic bool front_can;          /* the front end can show the pointer */
static HOSTPOINTER pointer;
static int pointer_how;

/* once a picture: who shows it now? */
static void who_points(void)
{
	static int still, last_x, last_y;
	HOSTPOINTER p;
	int x, y, w, h, tx, ty, how = -1;

	memset(&p, 0, sizeof(p));
	if (front_can && !robot_hand() && absolute && followed && own_picture && where_is_mouse(&x, &y, &w, &h))
	{
		uint32_t hot = atari_long(linea - 856);

		tx = (int)(at_x * w);
		ty = (int)(at_y * h);
		/* a program that keeps it somewhere else: then it is seen where it is */
		if (tx != last_x || ty != last_y || (abs(tx - x) < 3 && abs(ty - y) < 3))
			still = 0;
		else if (still < 100)
			still++;
		last_x = tx;
		last_y = ty;
		p.hx = hot >> 16 & 15;
		p.hy = hot & 15;
		if (still < 30)
			how = macvdi_shape(&p);
	}
	macvdi_mac_shows(how >= 0);
	pthread_mutex_lock(&lock);
	pointer = p;
	pointer_how = how < 0 ? POINTER_IN_PICTURE : how ? POINTER_SHAPE : POINTER_HIDDEN;
	pthread_mutex_unlock(&lock);
}

int host_pointer(bool can, HOSTPOINTER *p)
{
	int how;

	front_can = can;
	can = can && !robot_hand();
	spread_arrow(can);
	pthread_mutex_lock(&lock);
	*p = pointer;
	how = can ? pointer_how : POINTER_IN_PICTURE;
	pthread_mutex_unlock(&lock);
	return can && spread_on() ? POINTER_ARROW : how;
}

double host_rate(void)
{
	double r;

	pthread_mutex_lock(&lock);
	r = rate;
	pthread_mutex_unlock(&lock);
	return r;
}

/*
 * The machine repeats a key until it hears that it went up. That can be late, if
 * the Mac's window has something else to do, or lost on the way. So it asks here
 * before each repeat, and this does not wait for anybody.
 */
static _Atomic bool key_down[128];
static bool (*ask_key)(int stcode);

void host_ask_key(bool (*down)(int stcode))
{
	ask_key = down;
}

bool host_key_let_go(int stcode)
{
	static int times;
	bool told;

	if (stcode <= 0 || stcode > 127)
		return false;
	told = !key_down[stcode];
	if (!told && (!ask_key || ask_key(stcode)))
		return false;
	if (times++ < 200)
		fprintf(stderr, "key %02x: no repeat, it is up (%s)\n", stcode,
		        told ? "the machine did not notice" : "the window did not hear of it yet");
	return true;
}

/* what a guest in front does not take is the machine's */
void host_key(int stcode, bool down)
{
	if (stcode > 0 && stcode < 128)
		key_down[stcode] = down;
	if (!guest_key(stcode, down))
	{
		native_key(stcode, down);
		put(EV_KEY, stcode, down, 0, 0);
	}
}

void host_workspace(int stcode)
{
	host_keys_up();
	put(EV_SPACE, stcode, 0, 0, 0);
}

void host_keys_up(void)
{
	int i;

	for (i = 1; i < 128; i++)
	{
		if (key_down[i])
			native_key(i, false);
		key_down[i] = false;
	}
	guest_keys_up();
	put(EV_KEYS_UP, 0, 0, 0, 0);
}

void host_button(int which, bool down)
{
	if (!guest_button(which, down))
		put(EV_BUTTON, which, down, 0, 0);
}

void host_mouse_at(double x, double y)
{
	robot_saw(x, y);
	guest_at();
	put(EV_AT, 0, 0, x, y);
}

void host_mouse_move(int dx, int dy)
{
	if (!guest_move(dx, dy))
		put(EV_MOVE, dx, dy, 0, 0);
}

void host_joystick_keys(bool on)          { put(EV_JOYSTICK, on, 0, 0, 0); }

void host_stick(int port, unsigned state)
{
	guest_stick(port, state);
	put(EV_STICK, port == 0, (int)state, 0, 0);
}

void host_disk(int drive, const char *path)
{
	drive &= 1;
	snprintf(disk[drive], sizeof(disk[drive]), "%s", path);
	put(EV_DISK, drive, 0, 0, 0);
}

bool host_disk_new(const char *path, int sectors, int sides)
{
	return atari_disk_new(path, sectors, sides);
}

void host_sound(int16_t *out, int n)
{
	static bool filling = true;
	int i;

	pthread_mutex_lock(&lock);
	/* start with a little in hand, and don't fall far behind */
	if (filling && snd_in - snd_out >= 1536)
		filling = false;
	if (snd_in - snd_out > 6144)
		snd_out = snd_in - 1536;
	for (i = 0; i < n; i++)
	{
		if (filling || snd_in == snd_out)
		{
			filling = true;
			out[i * 2] = out[i * 2 + 1] = 0;
			continue;
		}
		out[i * 2] = snd[snd_out % SNDLEN][0];
		out[i * 2 + 1] = snd[snd_out % SNDLEN][1];
		snd_out++;
	}
	pthread_mutex_unlock(&lock);
	guest_sound(out, n);
	audio_mix(out, n, sndrate);
}

int host_sound_rate(void)
{
	return sndrate;
}

void host_speed(double *fps, double *busy)
{
	pthread_mutex_lock(&lock);
	*fps = speed_fps;
	*busy = speed_busy;
	pthread_mutex_unlock(&lock);
}
