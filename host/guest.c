/*
 * guest.c - an Atari of its own in a window of the machine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Programs that know nothing of GEM and use the hardware themselves get a whole
 * ST, STE, TT or Falcon: the same engine once more, as a process of the Mac that
 * is started like the other processors (see smp.c). A GEM program in the machine
 * (apps/st) has the window, the menu and the dialogs, and asks for the rest with
 * the native feature SPRINTTOMAC. What the two processes share is a struct GUEST.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include "main.h"
#include "configuration.h"
#include "gemdos.h"
#include "stMemory.h"
#include "host.h"
#include "guest.h"
#include "midi.h"

extern char **environ;

#define MOST 4                  /* guests */
#define FD_SHARED 20            /* in the guest's process */
#define PIXELS (1280 * 1024)
#define EVENTS 512              /* a power of two, as the next one */
#define SOUND 16384
#define MIDI 16384              /* bytes, a power of two: whole messages, each with its length */
#define PATH 4096

/*
 * What the program asks for, the number of the guest is always the first argument:
 *  80 OPEN   (settings)            lines "name=value"; > 0: its number, < 0: an error
 *  81 CLOSE  (n)
 *  82 INFO   (n, short info[10])   0: it has gone. How it is, see info() below
 *  83 DRAW   (n, op)               the picture, or a part of it, as the screen has pixels
 *  84 FOCUS  (n, bits)             0: its window is in front, the keys are its own; 1: and
 *                                 the mouse is over the picture, so are the buttons
 *  85 MOUSE  (n, x, y)             the place in 1/65536 of the picture
 *  86 TELL   (n, what, value)      T_...
 */
enum { GST_OPEN = 80, GST_CLOSE, GST_INFO, GST_DRAW, GST_FOCUS, GST_MOUSE, GST_TELL };
enum { T_RESET, T_PAUSE, T_DISK_A, T_DISK_B, T_JOYSTICK };
enum { E_NOT_HERE = -1, E_TOO_MANY = -2, E_FOLDER = -3, E_TOS = -4, E_DISK = -5, E_START = -6 };
enum { EV_KEY, EV_KEYS_UP, EV_BUTTON, EV_AT, EV_MOVE, EV_RESET, EV_DISK, EV_JOYSTICK, EV_MIDI, EV_STICK };

typedef struct
{
	atomic_uint in, out;            /* events: from us to the guest */
	struct { int type, a, b; } ev[EVENTS];
	char disk[2][PATH];             /* what EV_DISK is about */

	atomic_uint shown;              /* serial << 2 | which picture */
	struct { int w, h; uint32_t pixel[PIXELS]; } pic[3];

	atomic_uint snd_in, snd_out;
	int16_t snd[SOUND][2];

	atomic_uint midi_in, midi_out;
	uint8_t midi[MIDI];

	atomic_int up, quit, pause;
	atomic_int fps, busy;           /* the last second: pictures, percent */
} GUEST;

typedef struct
{
	GUEST *g;
	pid_t pid;
	int keys[4];                    /* that are down, a bit for each */
	int button;
	unsigned quiet;                 /* pictures since the program was heard */
	bool paused, held, lets;        /* lets: its sound flows */
} SLOT;

static SLOT slot[MOST];
static int front = -1;                  /* who gets the keys */
static bool over;                       /* the mouse is over its picture */
static bool captured, holding;
static bool is_guest;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* ---- the machine's memory ------------------------------------------------ */

static uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0 || (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt : addr + len > st))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static bool text(char *to, uint32_t from, int size)
{
	const uint8_t *s;
	int i;

	for (i = 0; i < size; i++)
	{
		s = memory(from + i, 1);
		if (!s)
			return false;
		to[i] = (char)*s;
		if (!*s)
			return true;
	}
	return false;
}

static int fetch(const uint8_t *p)
{
	return (int16_t)(p[0] << 8 | p[1]);
}

static void store(uint8_t *p, int v)
{
	p[0] = v >> 8;
	p[1] = v;
}

/*
 * What the program calls a file, for the Mac: "C:\ST" and "U:\C\ST" are in the
 * machine's drives; "/..." and "~/..." are the Mac's own, and "../" goes up from
 * the folder that is C:.
 */
static bool mac_path(char *to, const char *from)
{
	const char *drive, *home;
	int d;

	if ((from[0] == 'U' || from[0] == 'u') && from[1] == ':' && from[2] == '\\' && from[3]
	    && (from[4] == '\\' || !from[4]))
	{
		d = toupper((unsigned char)from[3]) - 'A';
		from += 4;
	}
	else if (from[0] && from[1] == ':')
	{
		d = toupper((unsigned char)from[0]) - 'A';
		from += 2;
	}
	else
	{
		home = getenv("HOME");
		if (from[0] == '/')
			snprintf(to, PATH, "%s", from);
		else if (from[0] == '~' && from[1] == '/' && home)
			snprintf(to, PATH, "%s%s", home, from + 1);
		else if (!strncmp(from, "../", 3) && emudrives && emudrives[0])
			snprintf(to, PATH, "%.3000s/%.1000s", emudrives[0]->hd_emulation_dir, from);
		else
			return false;
		return true;
	}
	if (d < 0 || d > 25 || !(GemDOS_IsDriveEmulated(d)))
		return false;
	drive = emudrives[d - 2]->hd_emulation_dir;
	if (!*from || !strcmp(from, "\\"))
		snprintf(to, PATH, "%s", drive);
	else
		GemDOS_CreateHardDriveFileName(d, from, to, PATH);
	d = (int)strlen(to);
	while (d > 1 && to[d - 1] == '/')
		to[--d] = 0;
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

/* ---- our side ------------------------------------------------------------- */

static void event(SLOT *s, int type, int a, int b)
{
	unsigned in = atomic_load(&s->g->in);

	if (in - atomic_load(&s->g->out) >= EVENTS)
		return;
	s->g->ev[in % EVENTS].type = type;
	s->g->ev[in % EVENTS].a = a;
	s->g->ev[in % EVENTS].b = b;
	atomic_store(&s->g->in, in + 1);
}

static bool alive(SLOT *s)
{
	if (!s->g)
		return false;
	if (waitpid(s->pid, NULL, WNOHANG) == 0)
		return true;
	pthread_mutex_lock(&lock);
	munmap(s->g, sizeof(GUEST));
	s->g = NULL;
	if (front == s - slot)
		front = -1;
	pthread_mutex_unlock(&lock);
	return false;
}

static void end(SLOT *s)
{
	int i;

	if (!s->g)
		return;
	atomic_store(&s->g->quit, 1);
	for (i = 0; i < 100 && alive(s); i++)
		usleep(5000);
	if (s->g)
	{
		kill(s->pid, SIGKILL);
		for (i = 0; i < 100 && alive(s); i++)
			usleep(5000);
	}
}

static int my_path(char *path, uint32_t size)
{
#ifdef __APPLE__
	return _NSGetExecutablePath(path, &size);
#else
	ssize_t l = readlink("/proc/self/exe", path, size - 1);

	if (l <= 0)
		return -1;
	path[l] = 0;
	return 0;
#endif
}

static int start(uint32_t settings)
{
	static char lines[8192], file[3][PATH], second[PATH];
	posix_spawn_file_actions_t files;
	char me[4096], name[32], system[PATH + 8], *l, *next, *value, *made[64];
	const char *arg[80];
	int a = 0, m = 0, n, fd, i, r;
	SLOT *s = NULL;
	GUEST *g;
	pid_t pid;

	for (n = 0; n < MOST && slot[n].g; n++)
		alive(&slot[n]);
	for (n = 0; n < MOST && !s; n++)
		if (!slot[n].g)
			s = &slot[n];
	if (!s)
		return E_TOO_MANY;
	if (!text(lines, settings, sizeof(lines)) || my_path(me, sizeof(me)))
		return E_START;

	arg[a++] = "SpriNTtoMac Atari";
	arg[a++] = "-guest";
	snprintf(system, sizeof(system), "system=%s", host_setting("system") ? host_setting("system") : "");
	arg[a++] = system;
	arg[a++] = "screen=st";
	arg[a++] = "cpus=1";
	arg[a++] = "fastram=-32";
	arg[a++] = "hatari_joystick_port0=real";
	for (l = lines; l && *l && a < 78; l = next)
	{
		next = strpbrk(l, "\r\n");
		if (next)
			*next++ = 0;
		value = strchr(l, '=');
		if (!value || *l == '#')
			continue;
		*value++ = 0;
		i = !strcmp(l, "drive") ? 0 : !strcmp(l, "tos") ? 1 : !strcmp(l, "disk") ? 2 : -1;
		if (i >= 0)
		{
			if (!*value)
				continue;
			if (!mac_path(file[i], value) || kind(file[i]) != (i ? 1 : 2))
			{
				r = i == 0 ? E_FOLDER : i == 1 ? E_TOS : E_DISK;
				goto done;
			}
			if (i == 2 && second_disk(second, file[2]))
			{
				made[m] = malloc(strlen(second) + 8);
				sprintf(made[m], "diskb=%s", second);
				arg[a++] = made[m++];
			}
			value = file[i];
			if (i == 1)
				l = "hatari_tos_image";
		}
		made[m] = malloc(strlen(l) + strlen(value) + 2);
		sprintf(made[m], "%s=%s", l, value);
		arg[a++] = made[m++];
	}
	arg[a] = NULL;

	r = E_START;
	snprintf(name, sizeof(name), "/sprintg%d", (int)getpid());
	fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
	if (fd < 0)
		goto done;
	shm_unlink(name);
	g = MAP_FAILED;
	if (!ftruncate(fd, sizeof(GUEST)))
		g = mmap(NULL, sizeof(GUEST), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	if (g != MAP_FAILED)
	{
		posix_spawn_file_actions_init(&files);
		/* the same number would keep its mark "not in the new program" */
		if (fd == FD_SHARED)
			fd = fcntl(fd, F_DUPFD, FD_SHARED + 1);
		posix_spawn_file_actions_adddup2(&files, fd, FD_SHARED);
		r = posix_spawn(&pid, me, &files, NULL, (char **)arg, environ);
		posix_spawn_file_actions_destroy(&files);
		if (r)
		{
			fprintf(stderr, "guest: %s\n", strerror(r));
			munmap(g, sizeof(GUEST));
			r = E_START;
		}
		else
		{
			memset(s, 0, sizeof(*s));
			s->pid = pid;
			pthread_mutex_lock(&lock);
			s->g = g;
			pthread_mutex_unlock(&lock);
			r = (int)(s - slot) + 1;
		}
	}
	close(fd);
done:
	while (m > 0)
		free(made[--m]);
	return r;
}

static void set_pause(SLOT *s)
{
	atomic_store(&s->g->pause, s->paused || s->held || holding);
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

/*
 * 0 it is up, 1 a number that changes with each picture, 2 and 3 its size in the
 * window, 4 and 5 what the Atari has, 6 pictures a second, 7 how busy it is in percent
 */
static void info(SLOT *s, uint8_t *p)
{
	unsigned shown = atomic_load(&s->g->shown);
	int w = 0, h = 0, sw = 0, sh = 0;

	if (shown)
	{
		w = s->g->pic[shown & 3].w;
		h = s->g->pic[shown & 3].h;
		shape(w, h, &sw, &sh);
	}
	store(p, shown != 0);
	store(p + 2, (int)(shown >> 2));
	store(p + 4, sw);
	store(p + 6, sh);
	store(p + 8, w);
	store(p + 10, h);
	store(p + 12, atomic_load(&s->g->fps));
	store(p + 14, atomic_load(&s->g->busy));
	store(p + 16, 0);
	store(p + 18, 0);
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

/*
 * op:  0 where to (long)   4 bytes a line   6 bits a pixel, 16 or 32
 *      8 x, y, w, h: the part that is wanted, of a picture that is
 *     16 so wide and 18 so high in all      20 flags: 1 smooth
 */
static bool draw(SLOT *s, const uint8_t *op)
{
	uint32_t to = (uint32_t)op[0] << 24 | op[1] << 16 | op[2] << 8 | op[3];
	int wrap = fetch(op + 4), planes = fetch(op + 6), x0 = fetch(op + 8), y0 = fetch(op + 10);
	int w = fetch(op + 12), h = fetch(op + 14), all_w = fetch(op + 16), all_h = fetch(op + 18);
	bool smooth = fetch(op + 20) & 1;
	unsigned shown = atomic_load(&s->g->shown);
	const uint32_t *src;
	int pw, ph, x, y, bytes = planes / 8;
	uint8_t *d, *last = NULL;
	int last_y = -1;

	if (!shown || (planes != 16 && planes != 32) || w <= 0 || h <= 0 || all_w <= 0 || all_h <= 0
	    || x0 < 0 || y0 < 0 || x0 + w > all_w || y0 + h > all_h || wrap < w * bytes)
		return false;
	d = memory(to, (int64_t)wrap * h);
	src = s->g->pic[shown & 3].pixel;
	pw = s->g->pic[shown & 3].w;
	ph = s->g->pic[shown & 3].h;
	if (!d || pw <= 0 || ph <= 0 || (int64_t)pw * ph > PIXELS)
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

static void keys_up(SLOT *s)
{
	memset(s->keys, 0, sizeof(s->keys));
	s->button = 0;
	event(s, EV_KEYS_UP, 0, 0);
}

static bool disk(SLOT *s, int drive, uint32_t name)
{
	char path[PATH], mac[PATH];

	mac[0] = 0;
	if (name && !text(path, name, sizeof(path)))
		return false;
	if (name && path[0] && (!mac_path(mac, path) || kind(mac) != 1))
		return false;
	strcpy(s->g->disk[drive], mac);
	event(s, EV_DISK, drive, 0);
	return true;
}

bool guest_native(uint32_t what, uint32_t args, uint32_t *ret)
{
	uint32_t a[4];
	uint8_t *p;
	SLOT *s;
	int i;

	if (what < GST_OPEN || what > GST_TELL)
		return false;
	*ret = 0;
	if (is_guest)
	{
		*ret = what == GST_OPEN ? (uint32_t)E_NOT_HERE : 0;
		return true;
	}
	for (i = 0; i < 4; i++)
		a[i] = STMemory_ReadLong(args + i * 4);
	if (what == GST_OPEN)
	{
		*ret = (uint32_t)start(a[0]);
		return true;
	}
	if (a[0] < 1 || a[0] > MOST || !alive(&slot[a[0] - 1]))
		return true;
	s = &slot[a[0] - 1];
	s->quiet = 0;
	if (s->held)
	{
		s->held = false;
		set_pause(s);
	}
	*ret = 1;
	switch (what)
	{
	case GST_CLOSE:
		end(s);
		break;
	case GST_INFO:
		p = memory(a[1], 20);
		if (p)
			info(s, p);
		break;
	case GST_DRAW:
		p = memory(a[1], 22);
		*ret = p && draw(s, p);
		break;
	case GST_FOCUS:
		pthread_mutex_lock(&lock);
		if (a[1] & 1)
		{
			if (front >= 0 && &slot[front] != s && slot[front].g)
				keys_up(&slot[front]);
			front = (int)(s - slot);
			over = a[1] >> 1 & 1;
		}
		else if (front == s - slot)
		{
			keys_up(s);
			front = -1;
		}
		pthread_mutex_unlock(&lock);
		break;
	case GST_MOUSE:
		if (captured)
			break;
		event(s, EV_AT, (int)a[1], (int)a[2]);
		break;
	case GST_TELL:
		switch (a[1])
		{
		case T_RESET:  event(s, EV_RESET, 0, 0); break;
		case T_PAUSE:  s->paused = a[2] != 0; set_pause(s); break;
		case T_DISK_A:
		case T_DISK_B: *ret = disk(s, a[1] == T_DISK_B, a[2]); break;
		case T_JOYSTICK: event(s, EV_JOYSTICK, (int)a[2], 0); break;
		default: *ret = 0; break;
		}
		break;
	}
	return true;
}

/*
 * A program that has ended without a word leaves its guest behind; and one that
 * has to wait, for a menu say, cannot show it. So after 3 seconds without a call
 * the guest is held, and after ten minutes it goes.
 */
void guest_picture(void)
{
	int i;

	if (is_guest)
		return;
	for (i = 0; i < MOST; i++)
	{
		SLOT *s = &slot[i];

		if (!s->g || ++s->quiet < 180)
			continue;
		if (!s->held)
		{
			s->held = true;
			set_pause(s);
			if (front == i)
				front = -1;
		}
		if (s->quiet > 36000)
			end(s);
	}
}

void guest_hold(bool h)
{
	int i;

	holding = h;
	for (i = 0; i < MOST; i++)
		if (slot[i].g)
			set_pause(&slot[i]);
}

void guest_stop(void)
{
	int i;

	for (i = 0; i < MOST; i++)
		end(&slot[i]);
}

/* ---- input: it comes from the window's thread ------------------------------ */

#define CONTROL 0x1d
#define ALTERNATE 0x38
#define SHIFT_L 0x2a
#define SHIFT_R 0x36

/*
 * The guest in front has the keyboard for itself. Only the keys that change
 * something else go to the machine, too; and with Control and Alternate held
 * a key is for the machine alone (workspaces, the next program...).
 */
bool guest_key(int k, bool down)
{
	static bool control, alternate;
	bool shift = k == CONTROL || k == ALTERNATE || k == SHIFT_L || k == SHIFT_R, taken = false;
	SLOT *s;
	int bit;

	if (is_guest || k <= 0 || k > 127)
		return false;
	if (k == CONTROL)
		control = down;
	if (k == ALTERNATE)
		alternate = down;
	bit = 1 << (k & 31);
	pthread_mutex_lock(&lock);
	s = front >= 0 && slot[front].g ? &slot[front] : NULL;
	if (s && !(control && alternate && !shift && down))
	{
		/* what went down before the window was in front goes up elsewhere */
		if (down || (s->keys[k >> 5] & bit))
		{
			s->keys[k >> 5] = down ? s->keys[k >> 5] | bit : s->keys[k >> 5] & ~bit;
			event(s, EV_KEY, k, down);
			taken = !shift;
		}
	}
	pthread_mutex_unlock(&lock);
	return taken;
}

bool guest_keys_up(void)
{
	pthread_mutex_lock(&lock);
	if (!is_guest && front >= 0 && slot[front].g)
		keys_up(&slot[front]);
	pthread_mutex_unlock(&lock);
	return false;
}

void guest_stick(int port, unsigned state)
{
	int i;

	if (is_guest)
		return;
	pthread_mutex_lock(&lock);
	for (i = 0; i < MOST; i++)
		if (slot[i].g)
			event(&slot[i], EV_STICK, port, (int)state);
	pthread_mutex_unlock(&lock);
}

/*
 * GEM only tells its programs of a click when it knows whether it was a double one.
 * So the buttons come from here; without capturing the mouse the machine has them, too.
 */
bool guest_button(int which, bool down)
{
	bool taken = false;
	SLOT *s;
	int i;

	if (is_guest)
		return false;
	pthread_mutex_lock(&lock);
	for (i = 0; i < MOST; i++)
	{
		s = &slot[i];
		if (!s->g || (down ? i != front || !(over || captured) : !(s->button & 1 << which)))
			continue;
		s->button = down ? s->button | 1 << which : s->button & ~(1 << which);
		event(s, EV_BUTTON, which, down);
		taken = captured;
	}
	pthread_mutex_unlock(&lock);
	return taken;
}

bool guest_move(int dx, int dy)
{
	bool there;

	captured = true;
	pthread_mutex_lock(&lock);
	there = !is_guest && front >= 0 && slot[front].g;
	if (there)
		event(&slot[front], EV_MOVE, dx, dy);
	pthread_mutex_unlock(&lock);
	return there;
}

void guest_at(void) { captured = false; }

void guest_sound(int16_t *out, int n)
{
	unsigned in, at;
	int i, k, c, v;

	if (is_guest)
		return;
	pthread_mutex_lock(&lock);
	for (k = 0; k < MOST; k++)
	{
		SLOT *s = &slot[k];

		if (!s->g)
			continue;
		in = atomic_load(&s->g->snd_in);
		at = atomic_load(&s->g->snd_out);
		if (!s->lets && in - at >= 1536)
			s->lets = true;
		if (in - at > 6144)
			at = in - 1536;
		for (i = 0; i < n && s->lets; i++)
		{
			if (at == in)
			{
				s->lets = false;
				break;
			}
			for (c = 0; c < 2; c++)
			{
				v = out[i * 2 + c] + s->g->snd[at % SOUND][c];
				out[i * 2 + c] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
			}
			at++;
		}
		atomic_store(&s->g->snd_out, at);
	}
	pthread_mutex_unlock(&lock);
}

/* ---- the guest's own process ----------------------------------------------- */

static void take(GUEST *g)
{
	unsigned at = atomic_load(&g->out), in = atomic_load(&g->in);

	for (; at != in; at++)
	{
		int a = g->ev[at % EVENTS].a, b = g->ev[at % EVENTS].b;

		switch (g->ev[at % EVENTS].type)
		{
		case EV_KEY:      host_key(a, b); break;
		case EV_KEYS_UP:  host_keys_up(); break;
		case EV_BUTTON:   host_button(a, b); break;
		case EV_AT:       host_mouse_at(a / 65536.0, b / 65536.0); break;
		case EV_MOVE:     host_mouse_move(a, b); break;
		case EV_RESET:    host_reset(); break;
		case EV_DISK:     host_disk(a, g->disk[a & 1]); break;
		case EV_JOYSTICK: host_joystick_keys(a); break;
		case EV_STICK:    host_stick(a, (unsigned)b); break;
		case EV_MIDI:
		{
			uint8_t m = (uint8_t)a;

			host_midi_in(&m, 1);
			break;
		}
		}
	}
	atomic_store(&g->out, at);
}

static void give_picture(GUEST *g)
{
	static uint32_t *pixels, serial;
	static int cap, w, h, scale;
	static unsigned count;
	unsigned n;

	if (!host_picture(&pixels, &cap, &w, &h, &scale, &serial) || (int64_t)w * h > PIXELS)
		return;
	n = ++count % 3;
	memcpy(g->pic[n].pixel, pixels, (size_t)w * h * 4);
	g->pic[n].w = w;
	g->pic[n].h = h;
	atomic_store(&g->shown, count << 2 | n);
}

/* ---- MIDI: from the guest's process to ours, and the other way ---- */

static GUEST *mine;

static void midi_put(const uint8_t *m, int n)
{
	unsigned in = atomic_load(&mine->midi_in);
	int i;

	if (MIDI - (in - atomic_load(&mine->midi_out)) < (unsigned)n + 2)
		return;
	mine->midi[in++ % MIDI] = (uint8_t)(n >> 8);
	mine->midi[in++ % MIDI] = (uint8_t)n;
	for (i = 0; i < n; i++)
		mine->midi[in++ % MIDI] = m[i];
	atomic_store(&mine->midi_in, in);
}

/* often, from the front end; false: there is no guest */
bool guest_midi(void (*to)(const uint8_t *message, int n))
{
	static uint8_t m[MIDI];
	bool any = false;
	int k, i, n;

	if (is_guest)
		return false;
	pthread_mutex_lock(&lock);
	for (k = 0; k < MOST; k++)
	{
		GUEST *g = slot[k].g;
		unsigned at;

		if (!g)
			continue;
		any = true;
		for (at = atomic_load(&g->midi_out); at != atomic_load(&g->midi_in); )
		{
			n = g->midi[at % MIDI] << 8 | g->midi[(at + 1) % MIDI];
			at += 2;
			for (i = 0; i < n && i < MIDI; i++)
				m[i] = g->midi[at++ % MIDI];
			atomic_store(&g->midi_out, at);
			midi_instrument(m, i);
			to(m, i);
		}
	}
	pthread_mutex_unlock(&lock);
	return any;
}

/* what an instrument sends goes to the Atari whose window is in front. false: none is */
bool guest_midi_in(const uint8_t *m, int n)
{
	bool there;
	int i;

	pthread_mutex_lock(&lock);
	there = !is_guest && front >= 0 && slot[front].g;
	for (i = 0; there && i < n; i++)
		event(&slot[front], EV_MIDI, m[i], 0);
	pthread_mutex_unlock(&lock);
	return there;
}

void guest_main(int argc, const char *const *argv)
{
	pid_t parent = getppid();
	int16_t s[512 * 2];
	unsigned in;
	bool paused = false;
	double fps, busy, owed = 0, t, last;
	struct timespec ts;
	GUEST *g;
	int i, n;

	if (argc < 2 || strcmp(argv[1], "-guest"))
		return;
	is_guest = true;
	fcntl(FD_SHARED, F_SETFD, FD_CLOEXEC);
	g = mmap(NULL, sizeof(GUEST), PROT_READ | PROT_WRITE, MAP_SHARED, FD_SHARED, 0);
	if (g == MAP_FAILED || !host_init(argv + 2) || !host_start())
		_exit(1);
	mine = g;
	midi_at_once = false;
	host_midi(midi_put);
	atomic_store(&g->up, 1);
	clock_gettime(CLOCK_MONOTONIC, &ts);
	last = ts.tv_sec + ts.tv_nsec / 1e9;
	while (!atomic_load(&g->quit) && !host_off() && getppid() == parent)
	{
		take(g);
		give_picture(g);
		if (paused != (atomic_load(&g->pause) != 0))
			host_pause(paused = !paused);
		clock_gettime(CLOCK_MONOTONIC, &ts);
		t = ts.tv_sec + ts.tv_nsec / 1e9;
		owed += (t - last) * host_sound_rate();
		last = t;
		if (paused || owed > 8192)
			owed = 0;
		while (owed >= 1)
		{
			n = owed > 512 ? 512 : (int)owed;
			owed -= n;
			host_sound(s, n);
			in = atomic_load(&g->snd_in);
			for (i = 0; i < n; i++, in++)
			{
				g->snd[in % SOUND][0] = s[i * 2];
				g->snd[in % SOUND][1] = s[i * 2 + 1];
			}
			atomic_store(&g->snd_in, in);
		}
		host_speed(&fps, &busy);
		atomic_store(&g->fps, (int)(fps + 0.5));
		atomic_store(&g->busy, (int)(busy * 100));
		usleep(paused ? 20000 : 4000);
	}
	_exit(0);
}
