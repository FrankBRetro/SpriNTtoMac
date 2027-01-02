/*
 * layer.c - the windows of the machine as layers, one above the other
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Every window of GEM has a picture of its own here. The AES says which windows there
 * are, from the lowest to the highest, whenever that changes; what a program draws
 * goes into its own window, also where another one is above it, and nobody has to draw
 * again when a window is moved or uncovered. Programs know nothing of that: they draw
 * on the screen as always, and layer_at() finds out what they mean.
 *
 * What stays on the screen itself is the desktop and the menu bar.
 */
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "layer.h"
#include "theme.h"
#include "shape.h"
#include "sysfont.h"
#include "live.h"
#include "macvdi.h"
#include "small.h"
#include "gpu.h"
#include "pixel.h"

enum
{
	MV_LAYERS = 32,         /* base, list, count, desk (4 words): all of them; 1 if we can do it */
	MV_AIM,                 /* base, id: the AES draws there for the running program; -1 not any more */
	MV_WALK,                /* base, id: the program has asked for the visible parts of that window; -1 */
	MV_OVER,                /* base, id, rectangle, how opaque: a menu, above all; no rectangle: gone */
	MV_HOLD,                /* base, on, desktop?: the program has the screen (BEG_UPDATE) */
	MV_MOVE = 48,           /* base, id, x << 16 | y, last?: a window is dragged */
	MV_FLY = 53,            /* base, id, 0 it will hide, 1 it will be there again: see fly(); */
	                        /* 2, 3: the same, but over the nearest edge */
	MV_BORN = 58,           /* process, x << 16 | y: the first window of this one grows from there */
	MV_LENS = 108,          /* window, how (SEE_xxx), half its width, its middle x << 16 | y from the window's */
	                        /* corner, how much it magnifies * 256, ms: it is a glass; no width: not any more */
	MV_BEHIND = 107,        /* picture, bytes a line, x << 16 | y; base, x << 16 | y, w << 16 | h, how opaque, */
	                        /* the screen's w << 16 | h: see behind() */
	MV_STILL = 106,         /* window, 1: its program draws all of it again, 0: it is ready */
	MV_GPU = 104,           /* address: how busy the GPU is, 48 bytes: see gpu_use() */
	MV_LETTER = 102,        /* MACOP: a letter of the system font; returns 0: draw it as always */
	MV_SMOOTH = 103,        /* the system font: 0 as bitmaps, 1 finer, 2 and bold */
	MV_THEME = 101,         /* what the user has chosen: the icons follow */
	MV_FRAME = 63,          /* base, window, where the parts of its frame are: theme.h */
	MV_GHOST = 62,          /* icons that are dragged: see ghost() */
	MV_RINGS = 61,          /* window, how many icons, where (x, y, w, h: words), which was clicked on, -1: none, -2: the window is new, -3 - n: a window goes back into n */
	MV_SUCK = 59,           /* window, 1: out of it, x, y, w, h: see suck() */
	MV_LIFT = 60,           /* x, y, w, the text of an SVG, its length: see lift() */
	MV_FINE = 43,           /* text, finer than the pixels: see fine_text() */
	MV_FINEFOR = 44,        /* process, 0 or 1: may this program have it? */
	MV_GLASSES = 39,        /* base, id, list, count: parts of it have their own; see parts() */
	MV_RUNNING = 37              /* from the kernel: where the pointer to the running process is, and */
};                              /* ... where in there its number is */

#define DIALOG 0x4000           /* the numbers of windows are below that */
#define SCREENS 10000           /* more than there is memory for */
#define LAYERS 1100
#define PIDS 1024
#define NONE (-1)
#define EDGE 4                  /* the outline and the shadow of a pop-up menu */
#define MOST_ICONS 256
#define STRAY (-2)              /* as an id: the outlines */

typedef struct
{
	uint32_t base;
	int dx, dy, dw, dh;             /* the desk: without the menu bar */
	int wrap;                       /* bytes from one line to the next, once a shape was drawn there */
	LAYER l[LAYERS];
	int n;
	LAYER over[4];                  /* menus and alerts; the last one is the highest */
	int overs;
	LAYER stray;
	LAYER lines;            /* outlines that the AES drags: inverted, so nobody else may draw or */
	                        /* clear anything there between drawing and drawing again */
	bool stray_used, lines_used;
	bool boxed;                     /* a pop-up menu that hangs over its window, from bx1,by1 to bx2,by2 */
	int bx1, by1, bx2, by2;
	int shell;                      /* who the program with the number -1 is: the desktop */
	struct { short aim, walk; bool hold; } pid[PIDS];
	/*
	 * Shapes on the desktop itself: its pixels are in the machine's memory, with nothing finer.
	 * So those are here, as good as long as the machine's still has their mean
	 */
	LAYER desk;
	struct { short x1, y1, x2, y2; } icon[MOST_ICONS];
	int icons;
} SCREEN;

/* what WF_GLASSES of the AES gives: kept apart, as windows may stop to be layers */
typedef struct
{
	int x, y, w, h;                 /* from the corner of the work area */
	int opaque, flags;
	uint8_t key[3];
} PART;

typedef struct list
{
	struct list *next;
	uint32_t base;
	int id, n;
	PART p[1];
} LIST;

static LIST *lists;

static SCREEN *screen[SCREENS];
static int screens;                     /* so many places have been in use */
static bool coarse[PIDS];               /* programs that the user doesn't want them for */
static uint32_t fine_text(uint32_t op);
static uint32_t running, running_pid;

static uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0 || (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt : addr + len > st))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static int word(const uint8_t *p) { return (int16_t)(p[0] << 8 | p[1]); }

uint32_t layer_running(void) { return running; }

static int who(void)
{
	uint32_t p = running ? STMemory_ReadLong(running) : 0;
	int n = p ? (int16_t)STMemory_ReadWord(p + running_pid) : 0;

	return n < 0 || n >= PIDS ? 0 : n;
}

int layer_who(void) { return who(); }

static SCREEN *find(uint32_t base)
{
	int i;

	for (i = 0; i < screens; i++)
		if (screen[i] && screen[i]->base == base)
			return screen[i];
	return NULL;
}

static void drop(LAYER *l)
{
	gpu_drop(l->p);
	gpu_drop(l->f);
	gpu_drop(l->was);
	gpu_drop(l->fwas);
	memset(l, 0, sizeof(*l));
}

static void clear(LAYER *l, int x1, int y1, int x2, int y2)
{
	uint8_t *p;
	int x, y;

	for (y = y1; y < y2; y++)
	{
		p = l->p + ((int64_t)y * l->bw + x1) * 4;
		for (x = x1; x < x2; x++, p += 4)
		{
			p[0] = L_CLEAR;
			p[1] = p[2] = p[3] = 0;
		}
	}
}

/*
 * Waves on the glass of a window, that come from its icons: MV_RINGS.  Each icon sends some
 * when the window has appeared, one a little after the other, and higher ones when it is
 * clicked on.  Otherwise the glass is still
 */
#define STILL   (-30000)
#define ARRIVES 14                      /* the window comes out of its icon at first */
#define RINGED  32                      /* windows */
#define ICONS   64                      /* in each */
#define QUICK   0.8f                    /* pixels in a 60th of a second */
#define GONE    ((int)((RING_REACH + 3 * RING_LONG) / QUICK))

static struct
{
	uint32_t base;
	int id, pid, n;                 /* n 0: not used */
	short x[ICONS], y[ICONS], w[ICONS], h[ICONS];   /* from the corner of the window */
	short t[ICONS];                 /* since it began, below 0: not yet; or STILL */
	bool click[ICONS], back[ICONS]; /* back: they run towards the icon, as a window goes into it */
} ringed[RINGED];

static uint32_t ringed_set(uint32_t base, int id, int pid, int n, const uint8_t *p, int hit)
{
	int i, k, at = -1;

	for (i = 0; i < RINGED; i++)
		if (ringed[i].n && ringed[i].base == base && ringed[i].id == id)
			at = i;
	if (n <= 0 || !p)
	{
		if (at >= 0)
			ringed[at].n = 0;
		return 1;
	}
	for (i = 0; at < 0 && i < RINGED; i++)
		if (!ringed[i].n)
		{
			at = i;
			memset(&ringed[i], 0, sizeof(ringed[i]));
			for (k = 0; k < ICONS; k++)
				ringed[i].t[k] = STILL;
		}
	if (at < 0)
		return 0;
	for (k = 0; k < ICONS && (ringed[at].pid != pid || hit == -2); k++)
		ringed[at].t[k] = STILL;
	ringed[at].base = base;
	ringed[at].id = id;
	ringed[at].pid = pid;
	ringed[at].n = n < ICONS ? n : ICONS;
	for (k = 0; k < ringed[at].n; k++, p += 8)
	{
		ringed[at].x[k] = (short)(p[0] << 8 | p[1]);
		ringed[at].y[k] = (short)(p[2] << 8 | p[3]);
		ringed[at].w[k] = (short)(p[4] << 8 | p[5]);
		ringed[at].h[k] = (short)(p[6] << 8 | p[7]);
	}
	for (k = 0; hit == -2 && k < ringed[at].n; k++)
	{
		ringed[at].t[k] = (short)(-ARRIVES - k * 5);
		ringed[at].click[k] = ringed[at].back[k] = false;
	}
	k = hit <= -3 ? -3 - hit : hit;
	if (k >= 0 && k < ringed[at].n)
	{
		ringed[at].t[k] = 0;
		ringed[at].click[k] = true;
		ringed[at].back[k] = hit < 0;
	}
	return 1;
}

static void rings_on(void)
{
	int i, k;

	for (i = 0; i < RINGED; i++)
		for (k = 0; k < ringed[i].n; k++)
			if (ringed[i].t[k] != STILL && ++ringed[i].t[k] > GONE)
				ringed[i].t[k] = STILL;
}

/* those of this window that are to be seen now, into s if it is not NULL */
static int rings_of(uint32_t base, const LAYER *l, SEEPART *s)
{
	int i, k, n = 0;

	for (i = 0; i < RINGED; i++)
	{
		if (!ringed[i].n || ringed[i].base != base || ringed[i].id != l->id)
			continue;
		if (ringed[i].pid != l->pid)            /* that one has gone */
		{
			ringed[i].n = 0;
			continue;
		}
		for (k = 0; k < ringed[i].n; k++)
		{
			int t = ringed[i].t[k];

			if (t < 0)
				continue;
			if (ringed[i].back[k])          /* quicker: it is there with the window */
			{
				t = GONE - 24 - t * 4;
				if (t < 0)
				{
					ringed[i].t[k] = STILL;
					continue;
				}
			}
			if (s)
				s[n] = (SEEPART){ l->x + ringed[i].x[k], l->y + ringed[i].y[k], ringed[i].w[k], ringed[i].h[k],
				                  (int)(t * QUICK * 16), ringed[i].click[k] ? 460 : 300, 0 };
			n++;
		}
	}
	return n;
}

static const LIST *parts_of(uint32_t base, int id)
{
	const LIST *l;

	for (l = lists; l && (l->base != base || l->id != id); l = l->next)
		;
	return l;
}

/* 8 words for each: x, y, w, h, how opaque, flags, 0x00RR, 0xGGBB */
static uint32_t parts(uint32_t base, int id, uint32_t from, int n)
{
	const uint8_t *p;
	LIST **q, *l;
	int i;

	for (q = &lists; *q && ((*q)->base != base || (*q)->id != id); q = &(*q)->next)
		;
	if (*q)
	{
		l = *q;
		*q = l->next;
		free(l);
	}
	if (n <= 0)
		return 1;
	p = memory(from, (int64_t)n * 16);
	l = n > 200 || !p ? NULL : malloc(sizeof(LIST) + n * sizeof(PART));
	if (!l)
		return 0;
	l->base = base;
	l->id = id;
	l->n = n;
	for (i = 0; i < n; i++, p += 16)
	{
		l->p[i].x = word(p);
		l->p[i].y = word(p + 2);
		l->p[i].w = word(p + 4);
		l->p[i].h = word(p + 6);
		l->p[i].opaque = word(p + 8) < 0 ? 0 : word(p + 8) > 100 ? 100 : word(p + 8);
		l->p[i].flags = word(p + 10);
		l->p[i].key[0] = p[13];
		l->p[i].key[1] = p[14];
		l->p[i].key[2] = p[15];
	}
	l->next = lists;
	lists = l;
	return 1;
}

/* a place and a size; what is in it stays */
static bool set(LAYER *l, int x, int y, int w, int h)
{
	uint8_t *p, *old = l->p;
	int i, ow = l->w, oh = l->h, bw = l->bw;

	if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
		return false;
	if (!old || w > l->bw || h > l->bh)
	{
		l->bw = w > l->bw ? w : l->bw;
		l->bh = h > l->bh ? h : l->bh;
		p = gpu_room((size_t)l->bw * l->bh * 4);
		if (!p)
		{
			drop(l);
			return false;
		}
		l->p = p;
		clear(l, 0, 0, l->bw, l->bh);
		for (i = 0; old && i < oh; i++)
			memcpy(p + (size_t)i * l->bw * 4, old + (size_t)i * bw * 4, (size_t)ow * 4);
		gpu_drop(old);
		if (l->f)                       /* in the same places of the new one, or without */
		{
			CELL *f = gpu_room((size_t)l->bw * l->bh * sizeof(CELL));

			for (i = 0; f && i < oh; i++)
				memcpy(f + (size_t)i * l->bw, l->f + (size_t)i * bw, (size_t)ow * sizeof(CELL));
			gpu_drop(l->f);
			l->f = f;
			for (i = 0; !f && i < l->bw * l->bh; i++)
				if (p[(size_t)i * 4] == L_FINE)
					p[(size_t)i * 4] = 0;
		}
	}
	else
	{
		/* what is new must not show what was there long ago */
		if (w > ow)
			clear(l, ow, 0, w, h);
		if (h > oh)
			clear(l, 0, oh, w, h);
	}
	l->x = x;
	l->y = y;
	l->w = w;
	l->h = h;
	return true;
}

#define ENTRY 24                /* words for a window */

/*
 * each window: its number, its program, x, y, w, h; how opaque, flags, 0x00RR, 0xGGBB;
 * x, y, w, h of its work area, for these; the width and the height of its title
 * bar, 0x01RR, 0xGGBB: the colour of that; the theme, + 0x100 for the active
 * one, + 0x200 if it may cover the menu bar; the width of a gadget; where the closer, the fuller, the iconifier and the one for the depth are,
 * -1: nowhere; 0. The lowest one first
 */
static void flies_end(uint32_t base);
static void framed_gone(uint32_t base, const SCREEN *s);
static uint32_t frame_told(uint32_t base, int id, uint32_t list);

static void grow(SCREEN *s, const LAYER *l);

static uint32_t all(uint32_t base, uint32_t list, int count, uint32_t desk)
{
	const uint8_t *p = memory(list, (int64_t)count * ENTRY * 2), *d = memory(desk, 8);
	SCREEN *s = find(base);
	LAYER now[LAYERS];
	int i, k, n = 0;

	if (count < 0)                          /* the workspace is gone */
	{
		for (i = 0; s && i < screens; i++)
		{
			if (screen[i] != s)
				continue;
			for (k = 0; k < s->n; k++)
				drop(&s->l[k]);
			for (k = 0; k < s->overs; k++)
				drop(&s->over[k]);
			drop(&s->stray);
			drop(&s->lines);
			drop(&s->desk);
			s->lines_used = false;
			flies_end(base);
			framed_gone(base, NULL);
			free(s);
			screen[i] = NULL;
		}
		return 0;
	}
	if (!running || !p || !d || count > LAYERS)
		return 0;
	if (!s)
	{
		for (i = 0; i < screens && screen[i]; i++)
			;
		if (i == SCREENS || !(s = calloc(1, sizeof(*s))))
			return 0;
		s->base = base;
		for (k = 0; k < PIDS; k++)
			s->pid[k].aim = s->pid[k].walk = NONE;
		screen[i] = s;
		if (i == screens)
			screens++;
	}
	s->dx = word(d);
	s->dy = word(d + 2);
	s->dw = word(d + 4);
	s->dh = word(d + 6);
	for (i = 0; i < count; i++, p += ENTRY * 2)
	{
		LAYER l;
		bool fresh = true;

		memset(&l, 0, sizeof(l));
		for (k = 0; k < s->n; k++)
		{
			if (s->l[k].id == word(p))
			{
				fresh = false;
				l = s->l[k];
				s->l[k].p = NULL;
				s->l[k].f = NULL;
				s->l[k].was = NULL;
				s->l[k].fwas = NULL;
				s->l[k].id = 0;
				break;
			}
		}
		l.id = word(p);
		l.pid = word(p + 2);
		l.opaque = word(p + 12);
		l.flags = word(p + 14);
		l.key[0] = p[17];
		l.key[1] = p[18];
		l.key[2] = p[19];
		l.gx = word(p + 20);
		l.gy = word(p + 22);
		l.gw = word(p + 24);
		l.gh = word(p + 26);
		l.tw = word(p + 28);
		l.th = word(p + 30);
		l.tint = (uint32_t)(p[32] & 1) << 24 | (uint32_t)p[33] << 16 | (uint32_t)p[34] << 8 | p[35];
		l.theme = word(p + 36);
		l.cell = word(p + 38);
		for (k = 0; k < 4; k++)
			l.at[k] = word(p + 40 + k * 2);
		if (l.moved && (l.x != word(p + 4) || l.y != word(p + 6)))
			l.moved = 0;            /* its program has moved it */
		if (set(&l, word(p + 4), word(p + 6), word(p + 8), word(p + 10)))
		{
			now[n++] = l;
			if (fresh)
				grow(s, &l);
		}
		else
			drop(&l);
	}
	for (k = 0; k < s->n; k++)
		drop(&s->l[k]);
	memcpy(s->l, now, n * sizeof(LAYER));
	s->n = n;
	framed_gone(base, s);
	return 1;
}

static void over(SCREEN *s, int id, int x, int y, int w, int h, int opaque)
{
	int i;

	for (i = 0; i < s->overs && s->over[i].id != id; i++)
		;
	if (w <= 0 || h <= 0)
	{
		if (i == s->overs)
			return;
		drop(&s->over[i]);
		s->overs--;
		for ( ; i < s->overs; i++)
			s->over[i] = s->over[i + 1];
		memset(&s->over[s->overs], 0, sizeof(LAYER));
		return;
	}
	if (i == 4)
		return;
	if (i == s->overs)
	{
		s->overs++;
		s->over[i].id = id;
	}
	s->over[i].pid = who();
	if (!set(&s->over[i], x, y, w, h))
		return;
	/* one sees through what is white: letters and what is chosen stay solid */
	s->over[i].opaque = opaque >= 10 && opaque < 100 ? opaque : 100;
	s->over[i].flags = GLASS_BLUR;
	memset(s->over[i].key, 0xff, 3);
	s->over[i].gx = x;
	s->over[i].gy = y;
	s->over[i].gw = w;
	s->over[i].gh = h;
}

/*
 * Programs that are hidden: their windows sink into the desktop, which is water then, and
 * when they are shown again they come up from there and bob a little.  The window itself is
 * gone at once; what sinks is its picture, so the program has nothing to do with it.
 * One goes after the other, and each has a pace of its own.
 */
/* All times are in sixtieths of a second. From the first window to the last wave it is over
 * after LONGEST, however many windows there are */
#define LONGEST 70
enum { WATER, SLIDE, GROW, SUCK, LIFT, HELD, LAND };        /* how */
#define SUCKS   20              /* a window out of an icon, or into it */
#define LIFTS   110             /* the icon of a program that is started: at most so long */
#define HOLDS   3600            /* icons that are dragged: so long without a word from who does it */
#define LANDS   30              /* the bounce of one that was dropped, */
#define TOUCH   7               /* and when it is down for the first time */
#define LETS_GO 9               /* it fades */
#define SLIDES  17
#define GROWS   13              /* the first window of a program: from the icon to its place, */
#define PATIENCE 30             /* once there is something in it, but no later than this */
#define SEED    40              /* how large it is at first */
enum { FLIES = 64, AWAY = 28, BACK = 34, NEXT = 2, SLOW = 90, IDLE = 0, LEAVING, HIDDEN, COMING };
#define DIPS    0.16            /* when it goes under, and when it is up: parts of the time */
#define RISES   0.42

static struct fly
{
	int state, id, pid, how;
	uint32_t base;
	int x, y, w, h;
	int top;                        /* the first line of the desk */
	int fx, fy;                     /* SLIDE: where to; GROW: the middle of where it comes from */
	int fw, fh;                     /* SUCK: fx, fy is the corner of the place, and this its size */
	int t, len;                     /* pictures since it began, below 0: not its turn yet; and in all */
	int above;                      /* it was so high in the pile */
	LAYER l;                        /* until there is ... */
	uint32_t *pic;                  /* ... the picture, w x h; 0: nothing there */
} flies[FLIES];

static void fly_end(struct fly *f)
{
	drop(&f->l);
	gpu_drop(f->pic);
	memset(f, 0, sizeof(*f));
}

/* Where a window goes under or comes up it makes waves, for its own size and a little around
 * it, as long and as quick as only its own are.  Those of two windows add up where they meet. */
enum { WAVED = 24 };

static struct
{
	uint32_t base;                  /* 0: free */
	int x, y, w, h;
	int t, len;
	float reach, length, quick, high;
} waves[WAVED];

static void flies_end(uint32_t base)
{
	int i;

	for (i = 0; i < FLIES; i++)
		if (flies[i].state && flies[i].base == base)
			fly_end(&flies[i]);
	for (i = 0; i < WAVED; i++)
		if (waves[i].base == base)
			waves[i].base = 0;
}

/* no two windows are the same */
static int own(const struct fly *f)
{
	return f->id * 7;
}

static void begins(struct fly *f, int n, int len)
{
	if (n > 5)
		n = 3 + n % 3;
	f->t = -NEXT * n;
	f->len = len + len * (own(f) % 5) / 10;
}

/* now it goes through the surface */
static void splash(const struct fly *f)
{
	int i, k = own(f);

	for (i = 0; i < WAVED && waves[i].base; i++)
		;
	if (i == WAVED)
		return;
	waves[i].base = f->base;
	waves[i].x = f->x;
	waves[i].y = f->y;
	waves[i].w = f->w;
	waves[i].h = f->h;
	waves[i].t = 0;
	waves[i].len = LONGEST - (f->state == LEAVING ? 18 : 31) - k % 4 * 2;
	waves[i].reach = 90 + (f->w + f->h) / 12 + k % 4 * 15;
	waves[i].length = 21 + k % 5 * 4;
	waves[i].quick = waves[i].reach / (waves[i].len * (0.5f + k % 3 * 0.12f));
	waves[i].high = f->state == LEAVING ? 5.5f : 6.5f;
}

/* the programs' own: the desktop, the launcher */
static uint32_t shown;                  /* the screen of the last picture */

/* a small ring around something that has dropped into the water */
static void plop(uint32_t base, int x, int y, int w, int h)
{
	int i;

	for (i = 0; i < WAVED && waves[i].base; i++)
		;
	if (i == WAVED)
		return;
	waves[i].base = base;
	waves[i].x = x;
	waves[i].y = y;
	waves[i].w = w;
	waves[i].h = h;
	waves[i].t = 0;
	waves[i].len = 44;
	waves[i].reach = 74;
	waves[i].length = 17;
	waves[i].quick = 2.2f;
	waves[i].high = 4.5f;
}

static struct fly *fly_free(void)
{
	int i;

	for (i = 0; i < FLIES; i++)
		if (!flies[i].state)
			return &flies[i];
	return NULL;
}

/* so many windows are on their way in this manner, and one has just begun */
static void slides(struct fly *f, const SCREEN *s, int n)
{
	int left = f->x + f->w, right = s->dx + s->dw - f->x, up = f->y + f->h - s->dy, down = s->dy + s->dh - f->y;

	f->how = SLIDE;
	f->top = s->dy;
	f->len = SLIDES;
	f->t = -(n > 4 ? 4 : n);
	f->fx = f->x;
	f->fy = f->y;
	if (left <= right && left <= up && left <= down)
		f->fx = s->dx - f->w - 8;
	else if (right <= up && right <= down)
		f->fx = s->dx + s->dw + 8;
	else if (down <= up)
		f->fy = s->dy + s->dh + 8;
	else
		f->fy = s->dy - f->h - 8;
}

static bool has_look(const LAYER *l);

static void fly(SCREEN *s, int id, bool back, bool slide)
{
	struct fly *f = NULL;
	LAYER *l = NULL;
	int i, k, before = 0;

	for (i = 0; i < s->n; i++)
		if (s->l[i].id == id)
			l = &s->l[i];
	for (i = 0; i < FLIES; i++)
	{
		if (flies[i].state == (back ? COMING : LEAVING) && flies[i].t <= 0)
			before++;
		if (flies[i].state && flies[i].base == s->base && flies[i].id == id)
			f = &flies[i];
	}
	if (back)
	{
		if (f && (f->pic || f->l.p))
		{
			f->state = COMING;
			f->how = WATER;
			begins(f, before, BACK);
			if (slide)
				slides(f, s, before);
		}
		return;
	}
	if (f && l && has_look(l))
		fly_end(f);
	if (!l || !l->p || has_look(l))         /* a magnifying glass: no picture to fly */
		return;
	if (f)
		fly_end(f);
	for (i = 0; !f && i < FLIES; i++)
		if (!flies[i].state)
			f = &flies[i];
	if (!f)
		return;
	f->l = *l;
	f->l.was = NULL;                /* (those stay the window's) */
	f->l.fwas = NULL;
	f->l.still = 0;
	f->l.f = NULL;
	f->l.moved = 0;
	f->l.p = gpu_room((size_t)l->bw * l->bh * 4);
	if (!f->l.p)
	{
		memset(f, 0, sizeof(*f));
		return;
	}
	memcpy(f->l.p, l->p, (size_t)l->bw * l->bh * 4);
	for (k = 0; k < l->bw * l->bh; k++)             /* the finer letters: here the mean will do */
		if (f->l.p[k * 4] == L_FINE)
			f->l.p[k * 4] = 0;
	f->state = LEAVING;
	f->base = s->base;
	f->id = id;
	f->pid = l->pid;
	f->x = l->x;
	f->y = l->y;
	f->w = l->w;
	f->h = l->h;
	f->above = (int)(l - s->l) + before;
	f->how = WATER;
	begins(f, before, AWAY);
	if (slide)
		slides(f, s, before);
}


/* programs that have been started just now, and where: their first window comes from there */
static struct { short x, y; bool waits; } born[PIDS];

static void grow(SCREEN *s, const LAYER *l)
{
	struct fly *f = NULL;
	int i;

	if (l->pid <= 0 || l->pid >= PIDS || !born[l->pid].waits || l->id >= DIALOG || !l->p)
		return;
	born[l->pid].waits = false;
	if (has_look(l))                /* what it shows is what is below it there: no picture to fly */
		return;
	for (i = 0; !f && i < FLIES; i++)
		if (!flies[i].state)
			f = &flies[i];
	if (!f)
		return;
	memset(f, 0, sizeof(*f));
	f->state = COMING;
	f->how = GROW;
	f->top = s->dy;
	f->base = s->base;
	f->id = l->id;
	f->pid = l->pid;
	f->x = l->x;
	f->y = l->y;
	f->w = l->w;
	f->h = l->h;
	f->fx = born[l->pid].x;
	f->fy = born[l->pid].y;
	f->t = -PATIENCE;
	f->len = GROWS;
	for (i = 0; i < FLIES; i++)
		if (flies[i].state && flies[i].how == LIFT && flies[i].t < flies[i].len - LETS_GO)
			flies[i].t = flies[i].len - LETS_GO;
}

/*
 * Window id of the running program goes into that place on the screen, or comes out of it:
 * into it, call it before wind_close(); out of it, at once after wind_open()
 */
static uint32_t suck(int id, bool back, int x, int y, int w, int h)
{
	SCREEN *s = find(shown);
	struct fly *f = NULL;
	int i, k;

	for (k = 0; s && k < s->n && (s->l[k].id != id || s->l[k].pid != who()); k++)
		;
	if (!s || k == s->n)
		return 0;
	for (i = 0; i < FLIES; i++)
		if (flies[i].state && flies[i].base == s->base && flies[i].id == id)
			fly_end(&flies[i]);
	if (!back)
	{
		fly(s, id, false, false);
		for (i = 0; i < FLIES; i++)
			if (flies[i].state == LEAVING && flies[i].base == s->base && flies[i].id == id)
				f = &flies[i];
		if (!f)
			return 0;
		f->t = 0;
	}
	else
	{
		LAYER *l = &s->l[k];

		f = fly_free();
		if (!f)
			return 0;
		memset(f, 0, sizeof(*f));
		f->state = COMING;
		f->base = s->base;
		f->id = id;
		f->pid = l->pid;
		f->x = l->x;
		f->y = l->y;
		f->w = l->w;
		f->h = l->h;
		f->t = -PATIENCE;
		born[l->pid].waits = false;
	}
	f->how = SUCK;
	f->top = 0;
	f->len = SUCKS;
	f->fx = x;
	f->fy = y;
	f->fw = w < 4 ? 4 : w;
	f->fh = h < 4 ? 4 : h;
	return 1;
}

static void lift_put(void *arg, int x, int y, const float a[4], const uint32_t c[4])
{
	struct fly *f = arg;
	uint32_t *p = &f->pic[(size_t)y * f->w + x], v = 0;
	float all = (a[0] + a[1] + a[2] + a[3]) / 4;
	int k, i;

	if (all < 0.4f && !(*p >> 24))
		return;
	for (k = 16; k >= 0; k -= 8)
	{
		float sum = 0, n = 0;

		for (i = 0; i < 4; i++)
			sum += a[i] * (c[i] >> k & 255), n += a[i];
		sum = n > 0 ? sum / n : 0;
		if (*p >> 24)
			sum = sum * all + (*p >> k & 255) * (1 - all);
		v |= (uint32_t)(sum + 0.5f) << k;
	}
	*p = 0xff000000u | v;
}

static int held_x, held_y;              /* so far they have been dragged */

/* an icon as SVG, or text NULL: what is on the screen there, with all that it has around it */
static struct fly *held(int how, int x, int y, int w, int h, uint32_t text, uint32_t len)
{
	const char *t = text ? (const char *)memory(text, len) : NULL;
	SCREEN *s = find(shown);
	struct fly *f = fly_free();
	SHAPE_OUT o = { .put = lift_put };
	const LAYER *l = NULL;
	int k, px, py, n = text ? 2 : 1;

	if (!s || !f || (text && !t) || w < 4 || h < 4 || w > 400 || h > 200)
		return NULL;
	memset(f, 0, sizeof(*f));
	f->w = w * n;
	f->h = h * n;
	f->pic = gpu_room((size_t)f->w * f->h * 4);
	if (!f->pic)
		return NULL;
	memset(f->pic, 0, (size_t)f->w * f->h * 4);
	o.arg = f;
	o.x2 = f->w - 1;
	o.y2 = f->h - 1;
	shape_tint(0x102050, how == LAND ? 120 / 256.0f : 0);   /* it is still selected */
	if (t && !shape_svg(t, len, 0, 0, f->w, f->h, 0, 1, &o))
	{
		gpu_drop(f->pic);
		memset(f, 0, sizeof(*f));
		return NULL;
	}
	for (k = 0; k < s->n; k++)
		if (s->l[k].id < DIALOG && s->l[k].pid == who() && x >= s->l[k].x && y >= s->l[k].y
		    && x < s->l[k].x + s->l[k].w && y < s->l[k].y + s->l[k].h)
			l = &s->l[k];
	for (py = 0; !t && py < h; py++)
		for (px = 0; px < w; px++)
		{
			const uint8_t *d;

			if (l && (x + px >= l->x + l->w || y + py >= l->y + l->h))
				continue;
			d = l ? layer_pixel(l, x + px, y + py) : !s->wrap ? NULL : memory(s->base + (y + py) * s->wrap + (x + px) * 4, 4);
			if (d && (!l || d[0] < L_INVERT))
				f->pic[(size_t)py * w + px] = 0xff000000u | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
		}
	f->state = LEAVING;
	f->how = how;
	f->base = shown;
	f->id = -9;
	f->x = x;
	f->y = y;
	f->fw = n;
	f->len = how == LAND ? LANDS : HOLDS;
	return f;
}

/* 0: one more (x, y, w, h, SVG, its length); 1: all are so far away now; 2: no more; 3: it lands there */
static uint32_t ghost(int what, uint32_t xy, uint32_t wh, uint32_t text, uint32_t len)
{
	int i, x = (int16_t)(xy >> 16), y = (int16_t)xy;

	if (what == 0 || what == 3)
	{
		if (what == 0)
			held_x = held_y = 0;
		return held(what ? LAND : HELD, x, y, (int16_t)(wh >> 16), (int16_t)wh, text, len) != NULL;
	}
	held_x = x;
	held_y = y;
	for (i = 0; i < FLIES; i++)
		if (flies[i].state && flies[i].how == HELD)
		{
			flies[i].t = 0;
			if (what == 2)
				fly_end(&flies[i]);
		}
	return 1;
}

/* a program is being started: its icon rises from that place until there is a window */
static uint32_t lift(int x, int y, int w, uint32_t text, uint32_t len)
{
	const char *t;
	struct fly *f = fly_free();
	SHAPE_OUT o = { .put = lift_put };
	int i;

	if (!w)
	{
		for (i = 0; i < FLIES; i++)
			if (flies[i].state && flies[i].how == LIFT)
				fly_end(&flies[i]);
		return 1;
	}
	t = (const char *)memory(text, len);
	if (!t || !f || !find(shown) || w < 8 || w > 200)
		return 0;
	memset(f, 0, sizeof(*f));
	f->w = f->h = w * 2;
	f->pic = gpu_room((size_t)f->w * f->h * 4);
	if (!f->pic)
		return 0;
	memset(f->pic, 0, (size_t)f->w * f->h * 4);
	o.arg = f;
	o.x2 = f->w - 1;
	o.y2 = f->h - 1;
	shape_tint(0, 0);
	if (!shape_svg(t, len, 0, 0, f->w, f->h, 0, 1, &o))
	{
		gpu_drop(f->pic);
		memset(f, 0, sizeof(*f));
		return 0;
	}
	f->state = LEAVING;
	f->how = LIFT;
	f->base = shown;
	f->id = -9;
	f->x = x;
	f->y = y;
	f->len = LIFTS;
	return 1;
}

static int lettering;           /* the system font 0: as bitmaps, 1: finer, 2: finer and bold */
static uint32_t system_letter(uint32_t op);

/* three longs: microseconds for windows, 3D and the live picture; the time now, in microseconds;
 * a long that is 0; the name, 28 letters */
static uint32_t still(int id, bool on);
static uint32_t new_look(const uint32_t *a);
static uint32_t gpu_use(uint32_t at)
{
	uint8_t *p = memory(at, 48);
	struct timespec ts;
	uint32_t v[4];
	GPUUSE u;
	int i;

	if (!p)
		return 0;
	memset(&u, 0, sizeof(u));
	strcpy(u.name, "not in use");
	if (gpu && !gpu_stop)
		gpu->use(&u);
	clock_gettime(CLOCK_MONOTONIC, &ts);
	for (i = 0; i < 3; i++)
		v[i] = (uint32_t)(u.ns[i] / 1000);
	v[3] = (uint32_t)((uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000);
	for (i = 0; i < 16; i++)
		p[i] = v[i >> 2] >> (24 - 8 * (i & 3));
	memset(p + 16, 0, 32);
	memcpy(p + 20, u.name, strlen(u.name) > 27 ? 27 : strlen(u.name));
	return 1;
}

/*
 * The desktop's picture is seen through the background of a program.  A place where something
 * live is shown (live.h) cannot be mixed: it is seen as it is.
 */
static uint32_t behind(const uint32_t *a)
{
	int sx = (int16_t)(a[2] >> 16), sy = (int16_t)a[2], x = (int16_t)(a[4] >> 16), y = (int16_t)a[4];
	int w = (int)(a[5] >> 16), h = (int)(a[5] & 0xffff), of = (int)a[6] * 256 / 100, i, k, sw, sh;
	uint8_t *d;
	const uint8_t *s;

	sw = (int)(a[7] >> 16);
	sh = (int)(a[7] & 0xffff);
	if (x < 0 || y < 0 || sx < 0 || sy < 0 || w <= 0 || h <= 0 || x + w > sw || y + h > sh || of < 0 || of > 256)
		return 0;
	d = memory(a[3], (int64_t)sw * sh * 4);
	s = memory(a[0], (int64_t)a[1] * (sy + h));
	if (!d || !s || (int64_t)(sx + w) * 4 > a[1])
		return 0;
	for (; h > 0; h--, y++, sy++)
	{
		uint8_t *to = d + ((size_t)y * sw + x) * 4;
		const uint8_t *from = s + (size_t)sy * a[1] + sx * 4;

		for (i = 0; i < w; i++, to += 4, from += 4)
		{
			if (LIVE_MARK(from[0]))
			{
				memcpy(to, from, 4);
				continue;
			}
			to[0] = 0;
			for (k = 1; k < 4; k++)
				to[k] = (uint8_t)((to[k] * of + from[k] * (256 - of)) >> 8);
		}
	}
	return 1;
}

static unsigned told;                           /* counts what the AES and programs have said about windows */

static bool native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t a[6];
	SCREEN *s;
	int i, n;

	if (what == MV_GPU)
	{
		*ret = gpu_use(STMemory_ReadLong(stack));
		return true;
	}
	if (what == MV_LENS)
	{
		for (i = 0; i < 6; i++)
			a[i] = STMemory_ReadLong(stack + 4 * (unsigned)i);
		*ret = new_look(a);
		return true;
	}
	if (what == MV_BEHIND)
	{
		uint32_t b[8];

		for (i = 0; i < 8; i++)
			b[i] = STMemory_ReadLong(stack + 4 * (unsigned)i);
		*ret = behind(b);
		return true;
	}
	if (what == MV_STILL)
	{
		*ret = still((int)STMemory_ReadLong(stack), STMemory_ReadLong(stack + 4) != 0);
		return true;
	}
	if (what == MV_LETTER)
	{
		*ret = system_letter(STMemory_ReadLong(stack));
		return true;
	}
	if (what == MV_SMOOTH)
	{
		lettering = (int)STMemory_ReadLong(stack);
		*ret = 1;
		return true;
	}
	if (what == MV_THEME)
	{
		theme_icons((int)STMemory_ReadLong(stack));
		*ret = 1;
		return true;
	}
	if (what == MV_FRAME)
	{
		*ret = frame_told(STMemory_ReadLong(stack), (int)STMemory_ReadLong(stack + 4), STMemory_ReadLong(stack + 8));
		return true;
	}
	if (what == MV_GHOST)
	{
		for (i = 0; i < 5; i++)
			a[i] = STMemory_ReadLong(stack + i * 4);
		*ret = ghost((int)a[0], a[1], a[2], a[3], a[4]);
		return true;
	}
	if (what == MV_RINGS)
	{
		for (i = 0; i < 4; i++)
			a[i] = STMemory_ReadLong(stack + i * 4);
		n = (int)a[1] < ICONS ? (int)a[1] : ICONS;
		*ret = find(shown) ? ringed_set(shown, (int)a[0], who(), n, n > 0 ? memory(a[2], n * 8) : NULL, (int)a[3]) : 0;
		return true;
	}
	if (what == MV_SUCK || what == MV_LIFT)
	{
		for (i = 0; i < 6; i++)
			a[i] = STMemory_ReadLong(stack + i * 4);
		*ret = what == MV_SUCK ? suck((int)a[0], a[1] != 0, (int)a[2], (int)a[3], (int)a[4], (int)a[5])
		                       : lift((int)a[0], (int)a[1], (int)a[2], a[3], a[4]);
		return true;
	}

	if (what == MV_FINE)
	{
		*ret = fine_text(STMemory_ReadLong(stack));
		return true;
	}
	if (what == MV_FINEFOR)
	{
		i = (int16_t)STMemory_ReadLong(stack);
		if (i > 0 && i < PIDS)
			coarse[i] = !STMemory_ReadLong(stack + 4);
		return true;
	}
	if (what == MV_BORN)
	{
		i = (int16_t)STMemory_ReadLong(stack);
		if (i > 0 && i < PIDS)
		{
			n = (int)STMemory_ReadLong(stack + 4);
			born[i].x = (short)(n >> 16);
			born[i].y = (short)n;
			born[i].waits = n != -1;
		}
		return true;
	}
	if (what != MV_GLASSES && what != MV_MOVE && what != MV_FLY && (what < MV_LAYERS || what > MV_RUNNING))
		return false;
	for (i = 0; i < 6; i++)
		a[i] = STMemory_ReadLong(stack + i * 4);
	if (what == MV_RUNNING)
	{
		running = a[0];
		running_pid = a[1];
		return true;
	}
	if (what == MV_LAYERS)
	{
		*ret = all(a[0], a[1], (int)a[2], a[3]);
		return true;
	}
	if (what == MV_GLASSES)
	{
		*ret = parts(a[0], (int)a[1], a[2], (int)a[3]);
		return true;
	}
	s = find(a[0]);
	if (!s)
		return true;
	n = who();
	switch (what)
	{
	case MV_AIM:
		*ret = (uint32_t)s->pid[n].aim;
		s->pid[n].aim = (short)a[1];
		break;
	case MV_WALK:
		s->pid[n].walk = (short)a[1];
		break;
	case MV_MOVE:
		for (n = 0; n < s->n; n++)
			if (s->l[n].id == (int)a[1])
			{
				s->l[n].mx = (int16_t)(a[2] >> 16);
				s->l[n].my = (int16_t)a[2];
				s->l[n].moved = a[3] ? 2 : 1;
				if (a[3] && s->l[n].mx == s->l[n].x && s->l[n].my == s->l[n].y)
					s->l[n].moved = 0;
			}
		break;
	case MV_FLY:
		fly(s, (int)a[1], a[2] & 1, a[2] & 2);
		break;
	case MV_OVER:
		over(s, (int)a[1], (int16_t)(a[2] >> 16), (int16_t)a[2], (int16_t)(a[3] >> 16), (int16_t)a[3], (int)a[4]);
		break;
	case MV_HOLD:
		s->pid[n].hold = a[1] != 0;
		if (a[2])
			s->shell = n;
		if (!a[1])
		{
			s->pid[n].walk = NONE;
			if (s->lines_used && s->lines.pid == n)
			{
				clear(&s->lines, 0, 0, s->lines.w, s->lines.h);
				s->lines_used = false;
			}
			if (s->stray_used && s->stray.pid == n)
			{
				clear(&s->stray, 0, 0, s->stray.w, s->stray.h);
				s->stray_used = false;
				s->boxed = false;
			}
		}
		break;
	}
	return true;
}

bool layer_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	if (!native(what, stack, ret))
		return false;
	if (what != MV_GPU && what != MV_RUNNING && what != MV_LAYERS && what != MV_BEHIND)
		told++;
	return true;
}

static bool touches(const LAYER *l, int x1, int y1, int x2, int y2)
{
	return l->p && x1 < l->x + l->w && x2 >= l->x && y1 < l->y + l->h && y2 >= l->y;
}

static LAYER *stray(SCREEN *s, int n)
{
	if (!s->stray.p)
	{
		if (!set(&s->stray, s->dx, s->dy, s->dw, s->dh))
			return NULL;
		s->stray.stray = true;
	}
	s->stray.pid = n;
	s->stray_used = true;
	return &s->stray;
}

static LAYER *lines(SCREEN *s, int n)
{
	if (!s->lines.p)
	{
		if (!set(&s->lines, s->dx, s->dy, s->dw, s->dh))
			return NULL;
		s->lines.stray = true;
	}
	if (s->lines_used && s->lines.pid != n)         /* (there is only one mouse) */
		clear(&s->lines, 0, 0, s->lines.w, s->lines.h);
	s->lines.pid = n;
	s->lines_used = true;
	return &s->lines;
}

/*
 * A program that has the mouse for itself (BEG_MCTRL) fills an area that isn't all in
 * one of its windows: a pop-up menu of its own making. Its parts have to stay together,
 * so whatever is drawn inside of it later belongs there, too, until the mouse is free.
 */
void layer_box(uint32_t base, int x1, int y1, int x2, int y2)
{
	SCREEN *s = find(base);
	int n = who(), i;

	/* (walk 0: it goes through the parts of the desktop, which is its own) */
	if (!s || !s->pid[n].hold || s->pid[n].aim != NONE || !s->pid[n].walk || n == s->shell || x2 - x1 < 15 || y2 - y1 < 7 || y2 < s->dy)
		return;
	for (i = 0; i < s->overs; i++)
		if (s->over[i].pid == n && touches(&s->over[i], x1, y1, x2, y2))
			return;
	for (i = 0; i < s->n; i++)
	{
		const LAYER *l = &s->l[i];

		if (l->pid == n && x1 >= l->x && y1 >= l->y && x2 < l->x + l->w && y2 < l->y + l->h)
			return;
	}
	if (!stray(s, n))
		return;
	if (!s->boxed)
	{
		s->bx1 = x1, s->by1 = y1, s->bx2 = x2, s->by2 = y2;
		s->boxed = true;
		return;
	}
	if (x1 < s->bx1) s->bx1 = x1;
	if (y1 < s->by1) s->by1 = y1;
	if (x2 > s->bx2) s->bx2 = x2;
	if (y2 > s->by2) s->by2 = y2;
}

/*
 * It puts back what was under the menu. That is seen again once the menu has gone, but
 * its outline may have been drawn before it was known to be one, so it is in the window
 * below: the rim of this area goes there, too.
 */
void layer_rim(uint32_t base, int x1, int y1, int x2, int y2, const uint8_t *from)
{
	SCREEN *s = find(base);
	int n = who(), i, x, y;
	const uint8_t *p = from;

	if (!s || !s->boxed || s->stray.pid != n || x1 > s->bx1 || y1 > s->by1 || x2 < s->bx2 || y2 < s->by2)
		return;
	for (y = y1; y <= y2; y++)
		for (x = x1; x <= x2; x++, p += 4)
		{
			if (x >= x1 + EDGE && x <= x2 - EDGE && y >= y1 + EDGE && y <= y2 - EDGE)
				continue;
			for (i = s->n - 1; i >= 0; i--)
				if (s->l[i].pid == n && touches(&s->l[i], x, y, x, y))
				{
					memcpy(layer_pixel(&s->l[i], x, y), p, 4);
					break;
				}
		}
}

LAYER *layer_at(uint32_t base, int x1, int y1, int x2, int y2)
{
	SCREEN *s = find(base);
	int n, i, aim, mx = (x1 + x2) / 2, my = (y1 + y2) / 2;
	LAYER *some = NULL;

	if (!s || (!s->n && !s->overs && !s->stray.p && !s->lines.p && !running))
		return NULL;
	n = who();
	aim = s->pid[n].aim;
	if (aim == STRAY)
		return lines(s, n);
	if (aim == NONE && s->boxed && s->stray.pid == n && s->pid[n].hold
	    && x1 >= s->bx1 - EDGE && y1 >= s->by1 - EDGE && x2 <= s->bx2 + EDGE && y2 <= s->by2 + EDGE)
		return stray(s, n);
	/* an open menu or alert has what is drawn at its place */
	for (i = s->overs - 1; i >= 0; i--)
		if (s->over[i].pid == n && touches(&s->over[i], x1, y1, x2, y2))
			return &s->over[i];
	if (aim == NONE)
		aim = s->pid[n].walk;
	if (aim == 0)                           /* the desktop */
		return NULL;
	for (i = s->n - 1; i >= 0; i--)         /* a menu of the program's own may cover the bar */
		if (s->l[i].pid == n && s->l[i].theme & 0x200 && (aim == NONE || aim == s->l[i].id)
		    && touches(&s->l[i], x1, y1, x2, y2))
			return &s->l[i];
	if (y2 < s->dy)                         /* the menu bar, if no dialog has the whole screen */
	{
		for (i = s->n - 1; i >= 0; i--)
			if (s->l[i].id >= DIALOG && s->l[i].pid == (n == s->shell ? -1 : n) && touches(&s->l[i], x1, y1, x2, y2))
				return &s->l[i];
		return NULL;
	}
	if (aim > 0)
	{
		for (i = 0; i < s->n; i++)
			if (s->l[i].id == aim && touches(&s->l[i], x1, y1, x2, y2))
				return &s->l[i];
	}
	/* its highest window there: rather one with the middle of it inside */
	for (i = s->n - 1; i >= 0; i--)
	{
		if (s->l[i].pid != (n == s->shell ? -1 : n) || !touches(&s->l[i], x1, y1, x2, y2))
			continue;
		if (touches(&s->l[i], mx, my, mx, my))
			return &s->l[i];
		if (!some)
			some = &s->l[i];
	}
	if (some)
		return some;
	return s->pid[n].hold ? stray(s, n) : NULL;
}

bool layer_screen(uint32_t addr, uint32_t *base, int *width, int *height)
{
	int i;

	for (i = 0; i < screens; i++)
	{
		if (!screen[i] || addr < screen[i]->base)
			continue;
		*base = screen[i]->base;
		*width = screen[i]->dx + screen[i]->dw;
		*height = screen[i]->dy + screen[i]->dh;
		if (addr - *base < (uint32_t)(*width * *height * 4))
			return true;
	}
	return false;
}

bool layer_there(uint32_t base)
{
	return find(base) != NULL;
}

/* ---- finer letters ---- */


enum { FINE_X = 6, FULL = 64 };

static uint32_t blend(uint32_t bg, uint32_t fg, int r, int g, int b)
{
	int br = bg >> 16 & 255, bg_ = bg >> 8 & 255, bb = bg & 255;

	br += (((int)(fg >> 16 & 255) - br) * r + FULL / 2) >> 6;
	bg_ += (((int)(fg >> 8 & 255) - bg_) * g + FULL / 2) >> 6;
	bb += (((int)(fg & 255) - bb) * b + FULL / 2) >> 6;
	return (uint32_t)br << 16 | (uint32_t)bg_ << 8 | (uint32_t)bb;
}

/*
 * XGDOS draws text.  It has: the screen; x, y, w, h in halves of a pixel, all of them
 * even; bytes from one line to the next; flags: 1 the background, too; the two colours,
 * 0x00RRGGBB; the address of the coverage, three bytes for each half pixel.
 * Returns 0 if the text is to be drawn as always: it isn't for a window that is a layer.
 */
static uint32_t fine_text(uint32_t op)
{
	const uint8_t *p = memory(op, 28), *a[2];
	uint32_t base, fg, bg, cov;
	int x, y, w, h, wrap, flags, px, py, i, k, sum;
	LAYER *l;

	if (!p || coarse[who()])
		return 0;
	base = (uint32_t)word(p) << 16 | (uint16_t)word(p + 2);
	x = word(p + 4) >> 1;
	y = word(p + 6) >> 1;
	w = word(p + 8) >> 1;
	h = word(p + 10) >> 1;
	wrap = word(p + 12);
	flags = word(p + 14);
	fg = ((uint32_t)word(p + 16) << 16 | (uint16_t)word(p + 18)) & 0xffffff;
	bg = ((uint32_t)word(p + 20) << 16 | (uint16_t)word(p + 22)) & 0xffffff;
	cov = (uint32_t)word(p + 24) << 16 | (uint16_t)word(p + 26);
	if (w <= 0 || h <= 0 || wrap < w * FINE_X || !find(base))
		return 0;
	a[0] = memory(cov, (int64_t)wrap * h * 2);
	l = a[0] ? layer_at(base, x, y, x + w - 1, y + h - 1) : NULL;
	if (!l || l->stray)
		return 0;
	if (!l->f && !(l->f = gpu_room((size_t)l->bw * l->bh * sizeof(CELL))))
		return 0;
	for (py = y; py < y + h; py++, a[0] += wrap * 2)
	{
		if (py < l->y || py >= l->y + l->h)
			continue;
		a[1] = a[0] + wrap;
		for (px = 0; px < w; px++)
		{
			const uint8_t *c[2] = { a[0] + px * FINE_X, a[1] + px * FINE_X };
			uint8_t *d;
			CELL *f, was;
			uint32_t v;
			bool more;

			if (x + px < l->x || x + px >= l->x + l->w)
				continue;
			/* also beside it: the colours of the display are not at the same place */
			for (i = px ? -4 : 0, sum = 0; i < FINE_X + (px < w - 1 ? 4 : 0) && !sum; i++)
				sum = c[0][i] | c[1][i];
			if (!sum && !(flags & 1))
				continue;
			d = layer_pixel(l, x + px, py);
			f = layer_cell(l, x + px, py);
			/* letters that touch each other */
			more = !(flags & 1) && d[0] == L_FINE && f->fg == fg;
			was = *f;
			f->fg = fg;
			f->bg = flags & 1 ? bg : more ? was.bg : (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
			for (k = 0, sum = 0; k < 2; k++)
				for (i = 0; i < FINE_X; i++)
				{
					int n = c[k][i] + (more ? was.c[k][i] : 0);

					f->c[k][i] = n > FULL ? FULL : n;
					sum += f->c[k][i];
				}
			sum = (sum + FINE_X) / (2 * FINE_X);
			v = blend(f->bg, fg, sum, sum, sum);
			d[0] = L_FINE;
			d[1] = v >> 16;
			d[2] = v >> 8;
			d[3] = v;
		}
	}
	return 1;
}

static SCREEN *on_desk(SCREEN *s, const SHAPE_OUT *o);

/*
 * The system font, finer: n characters from x, y on, in cells of w * h.  Mode: 0 replace, 1
 * transparent, 3 the background transparent and inverted.  Returns how many of them are done:
 * the caller draws the others as bitmaps.  "at" is what the caller knows of them: 256 bits.
 */

void layer_letters(uint32_t dst, int wrap, const uint8_t *str, int n, int first, int step, int y, int w, int h, int effects, int mode,
	uint32_t fg, uint32_t bg, const int clip[4], uint8_t *done)
{
	SCREEN *s;
	LAYER *l;
	int i, px, py, x1, y1, x2, y2;
	const LETTERPIXEL *p;

	memset(done, 0, n);
	if (!lettering || mode == 2 || mode > 3 || macvdi_retina() < 2 || !(s = find(dst)) || coarse[who()])
		return;
	fg &= 0xffffff;
	bg &= 0xffffff;
	x1 = first > clip[0] ? first : clip[0];
	y1 = y > clip[1] ? y : clip[1];
	x2 = first + (n - 1) * step + w - 1;
	x2 = x2 < clip[2] ? x2 : clip[2];
	y2 = y + h - 1 < clip[3] ? y + h - 1 : clip[3];
	if (x1 > x2 || y1 > y2)
		return;
	l = layer_at(dst, x1, y1, x2, y2);
	if (l)
	{
		if (l->stray || (!l->f && !(l->f = gpu_room((size_t)l->bw * l->bh * sizeof(CELL)))))
			return;
		x1 = x1 < l->x ? l->x : x1;
		y1 = y1 < l->y ? l->y : y1;
		x2 = x2 >= l->x + l->w ? l->x + l->w - 1 : x2;
		y2 = y2 >= l->y + l->h ? l->y + l->h - 1 : y2;
	}
	else
	{
		SHAPE_OUT o = { .x1 = x1, .y1 = y1, .x2 = x2, .y2 = y2 };

		s->wrap = wrap;
		if (!on_desk(s, &o))
			return;
	}
	for (i = 0; i < n; i++, str += 2)
	{
		int x = first + i * step, from = x > x1 ? x : x1, to = x + w - 1 < x2 ? x + w - 1 : x2;

		if (!(p = sysfont_letter(str[1], w, h, lettering == 2 ? effects | LETTER_BOLD : effects)))
			continue;
		done[i] = 1;
		for (py = y1; py <= y2; py++)
			for (px = from; px <= to; px++)
			{
				const LETTERPIXEL *c = &p[(py - y) * w + px - x];
				uint8_t *d, *base = NULL;
				uint32_t was, v;
				CELL *f, turned;
				int mean = c->mean;

				if (!c->near && mode == 1)
					continue;
				d = l ? layer_pixel(l, px, py) : layer_pixel(&s->desk, px, py);
				f = l ? layer_cell(l, px, py) : layer_cell(&s->desk, px, py);
				if (!l)
				{
					base = memory(dst + py * wrap + px * 4, 4);
					if (!base)
						continue;
					if (d[0] != L_FINE || memcmp(d + 1, base + 1, 3))
					{
						d[0] = 0;
						memcpy(d + 1, base + 1, 3);
					}
				}
				/* the same letter once more: what is below it is still known */
				was = mode == 0 ? bg : d[0] == L_FINE && f->fg == fg && !memcmp(f->c, c->c, sizeof(f->c))
					? f->bg : (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
				if (base && mode && LIVE_MARK(base[0]))
					was = CELL_NOTHING | (uint32_t)(base[0] & 15) << 28 | (uint32_t)base[1] << 16 | (uint32_t)base[2] << 8 | base[3];
				memcpy(turned.c, c->c, sizeof(turned.c));
				if (mode == 3)
				{
					int k;

					for (k = 0; k < 12; k++)
						turned.c[k / 6][k % 6] = FULL - turned.c[k / 6][k % 6];
					mean = FULL - mean;
				}
				v = c->near || mode == 3 ? blend(was, fg, mean, mean, mean) : bg;
				d[0] = 0;
				if (c->near)
				{
					turned.fg = fg;
					turned.bg = was;
					*f = turned;
					d[0] = L_FINE;
				}
				d[1] = v >> 16;
				d[2] = v >> 8;
				d[3] = v;
				if (base)
				{
					base[0] = 0;
					memcpy(base + 1, d + 1, 3);
				}
			}
	}
}

/* the VDI has one letter of it: MACOP with the cell in x1, y1, x2 (width), y2 (height), the
 * character in sx, the effects in mask, and the clipping, four words, at aux */
static uint32_t system_letter(uint32_t op)
{
	const uint8_t *p = memory(op, 44), *c = p ? memory((uint32_t)word(p + 40) << 16 | (uint16_t)word(p + 42), 8) : NULL;
	uint8_t done;
	int clip[4], i;

	if (!c || word(p + 6) != 32)
		return 0;
	for (i = 0; i < 4; i++)
		clip[i] = word(c + i * 2);
	layer_letters((uint32_t)word(p) << 16 | (uint16_t)word(p + 2), word(p + 4), p + 32, 1, word(p + 10), 0, word(p + 12),
		word(p + 14), word(p + 16), word(p + 36), word(p + 8), (uint32_t)word(p + 18) << 16 | (uint16_t)word(p + 20),
		(uint32_t)word(p + 22) << 16 | (uint16_t)word(p + 24), clip, &done);
	return done;
}

bool layer_faded(uint32_t dst, const LAYER *l, int x, int y)
{
	const SCREEN *s;
	const uint8_t *d, *base;

	if (!l)
	{
		s = find(dst);
		if (!s || !s->desk.f || !s->wrap || x < 0 || y < 0 || x >= s->desk.w || y >= s->desk.h)
			return false;
		l = &s->desk;
		d = layer_pixel(l, x, y);
		base = memory(dst + y * s->wrap + x * 4, 4);
		if (!base || memcmp(d + 1, base + 1, 3))
			return false;
	}
	else if (!l->f || x < l->x || y < l->y || x >= l->x + l->w || y >= l->y + l->h)
		return false;
	return layer_pixel(l, x, y)[0] == L_FINE && !(layer_cell(l, x, y)->fg >> 24);
}

bool layer_fade(uint32_t dst, LAYER *l, int x1, int y1, int x2, int y2)
{
	int x, y, k, sum;
	bool some = false;
	SCREEN *s = find(dst);
	uint32_t v;

	for (y = y1; y <= y2; y++)
		for (x = x1; x <= x2; x++)
		{
			LAYER *t = l ? l : &s->desk;
			uint8_t *d;
			CELL *f;

			if (!layer_faded(dst, l, x, y))
				continue;
			some = true;
			d = layer_pixel(t, x, y);
			f = layer_cell(t, x, y);
			for (k = sum = 0; k < 12; k++)
				sum += f->c[k / 6][k % 6] = (f->c[k / 6][k % 6] + 1) >> 1;
			sum = (sum + 6) / 12;
			v = blend(f->bg, f->fg, sum, sum, sum);
			d[1] = v >> 16;
			d[2] = v >> 8;
			d[3] = v;
			if (!l)
				memcpy(memory(dst + y * s->wrap + x * 4, 4) + 1, d + 1, 3);
		}
	return some;
}

/* a rectangle of the desktop or the menu bar is inverted: its finer letters, too */
void layer_inverted(uint32_t dst, int x, int y)
{
	SCREEN *s = find(dst);
	const uint8_t *base;
	uint8_t *d;
	int k;

	if (!s || !s->desk.f || x < 0 || y < 0 || x >= s->desk.w || y >= s->desk.h || !s->wrap)
		return;
	d = layer_pixel(&s->desk, x, y);
	base = memory(dst + y * s->wrap + x * 4, 4);
	if (!base || d[0] != L_FINE || memcmp(d + 1, base + 1, 3))
		return;
	{
		CELL *f = layer_cell(&s->desk, x, y);

		if (f->fg >> 24)
			for (k = 0; k < 12; k++)
				f->c[k / 6][k % 6] ^= 0xff;
		else
			f->fg ^= 0xffffff;
		f->bg ^= 0xffffff;
		for (k = 1; k < 4; k++)
			d[k] ^= 0xff;
	}
}

/* ---- shapes: shape.c has the arithmetic ---- */

typedef struct
{
	LAYER *l;                               /* NULL: into the screen itself, */
	SCREEN *s;                              /* and its finer pixels are in s->desk */
	uint32_t dst;
	int wrap;
	uint32_t pens, map;
	bool fine;
	int x1, y1, x2, y2;
	const SHAPE_OUT *out;
} SHAPES;

static uint32_t shape_pen(void *arg, int pen)
{
	const SHAPES *s = arg;
	const uint8_t *p = memory(s->map + (pen & 255) * 2, 2);

	p = p ? memory(s->pens + (uint32_t)(word(p) & 255) * 4, 4) : NULL;
	return p ? (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3] : 0;
}

static const char *shape_text(void *arg, uint32_t addr, uint32_t len)
{
	(void)arg;
	return (const char *)memory(addr, len);
}

static void shape_put(void *arg, int x, int y, const float a[4], const uint32_t c[4])
{
	const SHAPES *s = arg;
	uint8_t *d = s->l ? layer_pixel(s->l, x, y) : memory(s->dst + y * s->wrap + x * 4, 4), *base = NULL;
	uint32_t was, all = 0, sum[3] = { 2, 2, 2 };
	bool shape, same = true;
	CELL *f, n;
	int i, k;

	if (!d)
		return;
	if (s->s)
	{
		base = d;
		d = layer_pixel(&s->s->desk, x, y);
		if (d[0] != L_FINE || memcmp(d + 1, base + 1, 3))
		{
			d[0] = 0;
			memcpy(d + 1, base + 1, 3);
		}
	}
	f = s->s ? layer_cell(&s->s->desk, x, y) : s->fine ? layer_cell(s->l, x, y) : NULL;
	was = d[0] == L_CLEAR ? f ? CELL_NOTHING : c[0] : (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
	if (base && f && LIVE_MARK(base[0]))
		was = CELL_NOTHING | (uint32_t)(base[0] & 15) << 28 | (uint32_t)base[1] << 16 | (uint32_t)base[2] << 8 | base[3];
	shape = f && d[0] == L_FINE && f->fg >> 24 == 1;
	n.bg = shape ? f->bg : was;
	for (i = 0; i < 4; i++)
	{
		uint8_t *to = &n.c[i >> 1][(i & 1) * 3];
		float before = shape ? (f->fg >> (18 - 6 * i) & 63) / 63.0f : 0, cover = a[i] + before * (1 - a[i]);
		int part = (int)(cover * 63 + 0.5f);
		uint32_t v;

		for (k = 0; k < 3; k++)
		{
			float old = shape ? f->c[i >> 1][(i & 1) * 3 + k] : 0, new = c[i] >> (16 - 8 * k) & 255;

			to[k] = cover > 0 ? (uint8_t)((new * a[i] + old * before * (1 - a[i])) / cover + 0.5f) : 0;
		}
		all |= (uint32_t)part << (18 - 6 * i);
		n.fg = CELL_SHAPE | all;
		v = px_quarter((const FINECELL *)&n, i >> 1, i & 1, NOTHING(n.bg) ? (n.bg == CELL_NOTHING ? c[0] : n.bg & 0xffffff) : n.bg, 0, 256);
		for (k = 0; k < 3; k++)
			sum[k] += v >> (16 - 8 * k) & 255;
		same = same && !memcmp(to, n.c[0], 3);
	}
	if (!all)
		return;
	/*
	 * one colour for all of it: a pixel like others.  But not in a picture on glass: what has
	 * the colour of the glass there is no part of it
	 */
	d[0] = f && (!(all == 0xffffff && same) || (s->l && s->out->picture)) ? L_FINE : 0;
	for (k = 0; k < 3; k++)
		d[k + 1] = sum[k] >> 2;
	if (f)
		*f = n;
	if (base)
	{
		base[0] = 0;
		memcpy(base + 1, d + 1, 3);
	}
}

/* an icon is drawn again, perhaps selected now: first what shapes have drawn there goes */
static void shape_fresh(void *arg, int x, int y, int w, int h)
{
	const SHAPES *s = arg;
	const LAYER *l = s->s ? &s->s->desk : s->l;
	int px, py;

	if (!l || !l->f)
		return;
	for (py = y < l->y ? l->y : y; py < y + h && py < l->y + l->h; py++)
		for (px = x < l->x ? l->x : x; px < x + w && px < l->x + l->w; px++)
		{
			uint8_t *d = layer_pixel(l, px, py), *base = s->s ? memory(s->dst + py * s->wrap + px * 4, 4) : NULL;
			const CELL *f = layer_cell(l, px, py);

			if (px < s->x1 || py < s->y1 || px > s->x2 || py > s->y2 || d[0] != L_FINE || f->fg >> 24 != 1)
				continue;
			if (s->s && (!base || memcmp(base + 1, d + 1, 3)))
				continue;
			d[0] = f->bg == CELL_NOTHING ? L_CLEAR : 0;
			d[1] = f->bg >> 16;
			d[2] = f->bg >> 8;
			d[3] = f->bg;
			if (base)
			{
				memcpy(base + 1, d + 1, 3);
				base[0] = NOTHING(f->bg) ? 0xe0 | f->bg >> 28 : 0;
			}
		}
}

/* the desktop's finer pixels: room for them, and where this one is */
static SCREEN *on_desk(SCREEN *s, const SHAPE_OUT *o)
{
	int i, w = s->dx + s->dw, h = s->dy + s->dh;

	if (!s->desk.p && !set(&s->desk, 0, 0, w, h))
		return NULL;
	if (!s->desk.f && !(s->desk.f = gpu_room((size_t)s->desk.bw * s->desk.bh * sizeof(CELL))))
		return NULL;
	if (o->x1 < 0 || o->y1 < 0 || o->x2 >= w || o->y2 >= h)
		return NULL;
	for (i = 0; i < s->icons; i++)
		if (s->icon[i].x1 <= o->x1 && s->icon[i].y1 <= o->y1 && s->icon[i].x2 >= o->x2 && s->icon[i].y2 >= o->y2)
			return s;
	/* a line of text comes letter by letter */
	for (i = s->icons - 1; i >= 0 && i >= s->icons - 4; i--)
		if (s->icon[i].y1 == o->y1 && s->icon[i].y2 == o->y2 && o->x1 >= s->icon[i].x1 && o->x1 <= s->icon[i].x2 + 9)
		{
			s->icon[i].x2 = s->icon[i].x2 > o->x2 ? s->icon[i].x2 : o->x2;
			return s;
		}
	if (s->icons == MOST_ICONS)
	{
		/* one for all of them */
		s->icon[0].x1 = s->icon[0].y1 = 0;
		s->icon[0].x2 = w - 1;
		s->icon[0].y2 = h - 1;
		s->icons = 1;
		return s;
	}
	s->icon[s->icons].x1 = o->x1;
	s->icon[s->icons].y1 = o->y1;
	s->icon[s->icons].x2 = o->x2;
	s->icon[s->icons++].y2 = o->y2;
	return s;
}

/* before a picture is made: what the machine has drawn over them goes.  Returns where they are */
static LAYER *desk_icons(SCREEN *s, uint32_t *out, int width, int height)
{
	static LAYER l;
	int i, x, y, x1 = width, y1 = height, x2 = -1, y2 = -1, n;

	for (i = 0; i < s->icons; i++)
	{
		for (n = 0, y = s->icon[i].y1; y <= s->icon[i].y2 && y < height; y++)
			for (x = s->icon[i].x1; x <= s->icon[i].x2 && x < width; x++)
			{
				uint8_t *d = layer_pixel(&s->desk, x, y);

				if (d[0] == L_CLEAR)
					continue;
				if (d[0] != L_FINE || (out[(size_t)y * width + x] & 0xffffff) != ((uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3]))
				{
					d[0] = L_CLEAR;
					continue;
				}
				n++;
				if (NOTHING(layer_cell(&s->desk, x, y)->bg))
					out[(size_t)y * width + x] = 0xe0000000u | (layer_cell(&s->desk, x, y)->bg >> 28) << 24;
			}
		if (!n)
		{
			s->icon[i--] = s->icon[--s->icons];
			continue;
		}
		x1 = s->icon[i].x1 < x1 ? s->icon[i].x1 : x1;
		y1 = s->icon[i].y1 < y1 ? s->icon[i].y1 : y1;
		x2 = s->icon[i].x2 > x2 ? s->icon[i].x2 : x2;
		y2 = s->icon[i].y2 > y2 ? s->icon[i].y2 : y2;
	}
	if (x1 > x2)
		return NULL;
	l = s->desk;
	l.id = 0;
	l.opaque = 100;
	l.w = width < l.w ? width : l.w;
	l.h = height < l.h ? height : l.h;
	return &l;
}

/*
 * The VDI's call, with 32 bits: MACOP (see macvid.h of EmuTOS), x1..y2 the clipping, sx, sy the
 * origin, src and extra the list and its length in words, fg the colours of the pens, bg
 * which of them a pen is
 */
uint32_t layer_shape(uint32_t op)
{
	const uint8_t *p = memory(op, 44), *list;
	SHAPE_OUT o = { .put = shape_put, .fresh = shape_fresh };
	SHAPES s = { .l = NULL };
	int n, x, y;

	if (!p || word(p + 6) != 32)
		return 0;
	s.dst = (uint32_t)word(p) << 16 | (uint16_t)word(p + 2);
	s.wrap = word(p + 4);
	s.pens = (uint32_t)word(p + 18) << 16 | (uint16_t)word(p + 20);
	s.map = (uint32_t)word(p + 22) << 16 | (uint16_t)word(p + 24);
	x = word(p + 32);
	y = word(p + 34);
	n = word(p + 38);
	list = n > 0 ? memory((uint32_t)word(p + 26) << 16 | (uint16_t)word(p + 28), n * 2) : NULL;
	if (!list)
		return 0;
	o.arg = &s;
	s.out = &o;
	shape_measure(&o);
	if (!shape_list(list, n, x, y, &o, shape_pen, shape_text, &s))
		return 0;
	if (shape_nothing(&o))
		return 1;
	o.x1 = o.mx1 > word(p + 10) ? o.mx1 : word(p + 10);
	o.y1 = o.my1 > word(p + 12) ? o.my1 : word(p + 12);
	o.x2 = o.mx2 < word(p + 14) ? o.mx2 : word(p + 14);
	o.y2 = o.my2 < word(p + 16) ? o.my2 : word(p + 16);
	if (o.x1 > o.x2 || o.y1 > o.y2)
		return 1;
	if (find(s.dst))
	{
		layer_box(s.dst, o.x1, o.y1, o.x2, o.y2);
		s.l = layer_at(s.dst, o.x1, o.y1, o.x2, o.y2);
	}
	if (s.l)
	{
		LAYER *l = s.l;

		o.x1 = o.x1 < l->x ? l->x : o.x1;
		o.y1 = o.y1 < l->y ? l->y : o.y1;
		o.x2 = o.x2 >= l->x + l->w ? l->x + l->w - 1 : o.x2;
		o.y2 = o.y2 >= l->y + l->h ? l->y + l->h - 1 : o.y2;
		if (o.x1 > o.x2 || o.y1 > o.y2)
			return 1;
		if (!l->stray && !l->f)
			l->f = gpu_room((size_t)l->bw * l->bh * sizeof(CELL));
		s.fine = !l->stray && l->f;
	}
	else if (find(s.dst))
	{
		find(s.dst)->wrap = s.wrap;
		s.s = on_desk(find(s.dst), &o);
	}
	s.x1 = o.x1, s.y1 = o.y1, s.x2 = o.x2, s.y2 = o.y2;
	o.measure = false;
	shape_list(list, n, x, y, &o, shape_pen, shape_text, &s);
	return 1;
}

/* the ones that can be seen, as compose finds them; those below others are found out later */
typedef struct
{
	uint32_t at, seen;                      /* where, and what the picture has there */
	uint32_t fg, bg;
	const LAYER *l;
	int x, y;
	uint32_t under;                         /* a shape one sees through: px_quarter() */
	int part;
} LETTER;

static LETTER *letter;
static int letters, letter_room;

static uint32_t note(const LAYER *l, int x, int y, int at, uint32_t fg, uint32_t bg, uint32_t under, int part)
{
	const CELL *f = layer_cell(l, x, y);
	int i, sum = 0;
	uint32_t v;

	if (f->fg >> 24 == 1)
	{
		uint32_t rb = 0x20002, g = 2;

		for (i = 0; i < 4; i++)
		{
			v = px_quarter((const FINECELL *)f, i >> 1, i & 1, bg, under, part);
			rb += v & 0xff00ff;
			g += v >> 8 & 255;
		}
		v = NOTED | (rb >> 18 & 255) << 16 | (g >> 2) << 8 | (rb >> 2 & 255);
	}
	else
	{
		for (i = 0; i < FINE_X; i++)
			sum += f->c[0][i] + f->c[1][i];
		sum = (sum + FINE_X) / (2 * FINE_X);
		v = NOTED | blend(bg, fg, sum, sum, sum);
	}
	if (letters == letter_room)
	{
		int n = letter_room ? letter_room * 2 : 65536;
		LETTER *more = realloc(letter, n * sizeof(LETTER));

		if (!more)
			return v;
		letter = more;
		letter_room = n;
	}
	letter[letters++] = (LETTER){ (uint32_t)at, v, fg, bg, l, x, y, under, part };
	return v;
}

/* how much of each colour: five steps, the middle one most, so that nothing looks coloured */
static inline int five(const int *s) { return (s[-2] + 2 * s[-1] + 3 * s[0] + 2 * s[1] + s[2] + 4) / 9; }

static uint32_t *finer_letters(uint32_t *out, int width, int height, int down, int dots, bool colour)
{
	static uint32_t *big;
	static size_t size;
	size_t n = (size_t)width * height * 4;
	int i, k, j, x, y;

	if (!letters || (dots < 2 && !colour))
		return NULL;
	if (dots > 1)
	{
		if (n > size)
		{
			free(big);
			big = malloc(n * 4);
			size = big ? n : 0;
			if (!big)
				return NULL;
		}
		for (y = 0; y < height; y++)
		{
			const uint32_t *s = out + (size_t)y * width;
			uint32_t *d = big + (size_t)y * width * 4;

			for (x = 0; x < width; x++)
				d[x * 2] = d[x * 2 + 1] = s[x];
			memcpy(d + width * 2, d, (size_t)width * 8);
		}
	}
	for (i = 0; i < letters; i++)
	{
		const LETTER *t = &letter[i];
		const LAYER *l = t->l;
		const CELL *f = layer_cell(l, t->x, t->y);
		size_t at = t->at + (size_t)down * width;
		int s[2][3 * FINE_X];

		if (at >= (size_t)width * height || out[at] != t->seen)
			continue;
		x = at % width;
		y = (int)(at / width);
		if (f->fg >> 24 == 1)
		{
			for (k = 0; k < 4 && dots > 1; k++)
				big[(size_t)(y * 2 + (k >> 1)) * width * 2 + x * 2 + (k & 1)] =
				    0xff000000u | px_quarter((const FINECELL *)f, k >> 1, k & 1, t->bg, t->under, t->part);
			continue;
		}
		/* with the ones to the left and to the right */
		memset(s, 0, sizeof(s));
		for (k = 0; k < 2; k++)
			for (j = 0; j < FINE_X; j++)
				s[k][FINE_X + j] = f->c[k][j];
		if (colour && t->x > l->x && layer_pixel(l, t->x - 1, t->y)[0] == L_FINE && f[-1].fg >> 24 != 1)
			for (j = 0; j < FINE_X; j++)
				s[0][j] = f[-1].c[0][j], s[1][j] = f[-1].c[1][j];
		if (colour && t->x + 1 < l->x + l->w && layer_pixel(l, t->x + 1, t->y)[0] == L_FINE && f[1].fg >> 24 != 1)
			for (j = 0; j < FINE_X; j++)
				s[0][2 * FINE_X + j] = f[1].c[0][j], s[1][2 * FINE_X + j] = f[1].c[1][j];
		if (dots < 2)
		{
			int h[3 * FINE_X / 2];

			for (j = 0; j < 3 * FINE_X / 2; j++)
				h[j] = (s[0][2 * j] + s[0][2 * j + 1] + s[1][2 * j] + s[1][2 * j + 1] + 2) / 4;
			out[at] = 0xff000000u | blend(t->bg, t->fg, five(h + 3), five(h + 4), five(h + 5));
			continue;
		}
		for (k = 0; k < 2; k++)
			for (j = 0; j < 2; j++)
			{
				const int *c = s[k] + FINE_X + j * 3;
				uint32_t *d = big + (size_t)(y * 2 + k) * width * 2 + x * 2 + j;

				if (colour)
				{
					*d = 0xff000000u | blend(t->bg, t->fg, five(c), five(c + 1), five(c + 2));
				}
				else
				{
					int m = (c[0] + c[1] + c[2] + 1) / 3;

					*d = 0xff000000u | blend(t->bg, t->fg, m, m, m);
				}
			}
	}
	return dots > 1 ? big : NULL;
}

/*
 * What is below a window, blurred: a quarter of the size, each dot the mean of 7x7,
 * twice. glass() gives the dots between them.
 */
static struct
{
	uint8_t *p, *q;
	size_t size;
	int x, y, w, h;
} blur;

static void smooth(const uint8_t *from, uint8_t *to, int n, int step, int lines, int next)
{
	int i, k, c, sum;

	for (i = 0; i < lines; i++, from += next, to += next)
	{
		for (c = 0; c < 3; c++)
		{
			sum = 0;
			for (k = -3; k <= 3; k++)
				sum += from[(k < 0 ? 0 : k >= n ? n - 1 : k) * step + c];
			for (k = 0; k < n; k++)
			{
				to[k * step + c] = sum / 7;
				sum += from[(k + 4 >= n ? n - 1 : k + 4) * step + c];
				sum -= from[(k - 3 < 0 ? 0 : k - 3) * step + c];
			}
		}
	}
}

static bool blurred(const uint32_t *out, int width, int height, int x1, int y1, int x2, int y2)
{
	int x, y, w = (x2 - x1 + 3) / 4 + 1, h = (y2 - y1 + 3) / 4 + 1, i;
	size_t n = (size_t)w * h * 3;
	uint8_t *d;

	if (n > blur.size)
	{
		free(blur.p);
		free(blur.q);
		blur.p = malloc(n);
		blur.q = malloc(n);
		blur.size = blur.p && blur.q ? n : 0;
		if (!blur.size)
			return false;
	}
	blur.x = x1;
	blur.y = y1;
	blur.w = w;
	blur.h = h;
	d = blur.p;
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++, d += 3)
		{
			int px = x1 + x * 4, py = y1 + y * 4, k;
			uint32_t rb = 0, g = 0, v;

			/* all 16 dots: with some of them only, a pattern would be one colour */
			if (px > width - 4)
				px = width - 4;
			if (py > height - 4)
				py = height - 4;
			for (k = 0; k < 16; k++)
			{
				v = out[(size_t)(py + (k >> 2)) * width + px + (k & 3)];
				rb += v & 0xff00ff;
				g += v >> 8 & 0xff;
			}
			d[0] = rb >> 20;
			d[1] = g >> 4;
			d[2] = rb >> 4 & 0xff;
		}
	}
	for (i = 0; i < 2; i++)
	{
		smooth(blur.p, blur.q, w, 3, h, w * 3);
		smooth(blur.q, blur.p, h, w * 3, w, 3);
	}
	return true;
}

static uint32_t blur_at(int x, int y)
{
	int fx = (x - blur.x) & 3, fy = (y - blur.y) & 3, c;
	const uint8_t *a = blur.p + ((size_t)((y - blur.y) >> 2) * blur.w + ((x - blur.x) >> 2)) * 3;
	const uint8_t *b = a + blur.w * 3;
	uint32_t v = 0;

	for (c = 0; c < 3; c++)
		v = v << 8 | ((a[c] * (4 - fx) + a[c + 3] * fx) * (4 - fy) + (b[c] * (4 - fx) + b[c + 3] * fx) * fy) / 16;
	return v;
}

static inline uint32_t mix(uint32_t below, uint32_t above, int part)
{
	uint32_t rb = ((below & 0xff00ff) * (256 - part) + (above & 0xff00ff) * part) >> 8 & 0xff00ff;
	uint32_t g = ((below & 0x00ff00) * (256 - part) + (above & 0x00ff00) * part) >> 8 & 0x00ff00;

	return rb | g;
}

/* the colour there is most of, as far as 24 x 24 dots tell */
static void most(const LAYER *l, uint8_t *key)
{
	struct { uint32_t v; int n; } c[32];
	int x, y, i, n = 0, best = 0;

	for (i = 0; i < 24 * 24; i++)
	{
		const uint8_t *p;
		uint32_t v;
		int k;

		x = l->x + (int)((i % 24 + 0.5) * l->w / 24);
		y = l->y + (int)((i / 24 + 0.5) * l->h / 24);
		p = layer_pixel(l, x, y);
		if (p[0] >= L_INVERT)
			continue;
		v = (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
		for (k = 0; k < n && c[k].v != v; k++)
			;
		if (k == n)
		{
			if (n == 32)
				continue;
			c[n].v = v;
			c[n++].n = 0;
		}
		if (++c[k].n > c[best].n)
			best = k;
	}
	if (!n)
		return;
	key[0] = c[best].v >> 16;
	key[1] = c[best].v >> 8;
	key[2] = c[best].v;
}

/* the part of a window that one sees through */
static void glass(uint32_t base, const LAYER *l, const LIST *list, uint32_t *out, int width, int height, int x1, int y1, int x2, int y2)
{
	static SEEPART ring[2 * ICONS];
	int rings = 0;
	static uint8_t which[8192];     /* for each dot of the line: 0 the window's, else the part */
	PART own;
	int x, y, i, flags = l->flags;
	bool soft;
	const uint8_t *p;
	uint32_t *d, v;

	own.opaque = l->opaque;
	own.flags = l->flags;
	memcpy(own.key, l->key, 3);
	if (l->flags & GLASS_MOST)
		most(l, own.key);
	for (i = 0; list && i < list->n; i++)
		flags |= list->p[i].opaque < 100 ? list->p[i].flags : 0;
	soft = flags & GLASS_BLUR && x2 - x1 >= 8 && y2 - y1 >= 8 && blurred(out, width, height, x1, y1, x2, y2);
	if (soft)
		rings = rings_of(base, l, ring);
	memset(which, 0, sizeof(which));
	for (y = y1; y < y2; y++)
	{
		if (list)
		{
			memset(which + x1, 0, x2 - x1);
			for (i = 0; i < list->n; i++)
			{
				const PART *t = &list->p[i];
				int a = l->gx + t->x, b = a + t->w;

				if (y < l->gy + t->y || y >= l->gy + t->y + t->h)
					continue;
				a = a < x1 ? x1 : a;
				b = b > x2 ? x2 : b;
				if (a < b)
					memset(which + a, i + 1, b - a);
			}
		}
		p = layer_pixel(l, x1, y);
		d = out + (size_t)y * width + x1;
		for (x = x1; x < x2; x++, p += 4, d++)
		{
			const PART *t = which[x] ? &list->p[which[x] - 1] : &own;
			RINGS r = { x, y, 0 };

			if (p[0] == L_CLEAR)
				continue;
			if (p[0] == L_INVERT)
			{
				*d ^= 0x00ffffff;
				continue;
			}
			if (p[0] == L_FINE)
			{
				const CELL *f = layer_cell(l, x, y);
				uint32_t fg = f->fg, bg = f->bg, under = 0;

				if (rings && t->opaque < 100 && t->flags & GLASS_BLUR)
					r = px_rings(x, y, ring, rings, x1, y1, x2, y2);

				if (t->opaque < 100)
				{
					under = soft && t->flags & GLASS_BLUR ? blur_at(r.x, r.y) : *d & 0xffffff;
					int part = t->opaque * 256 / 100;

					if (t->flags & GLASS_ALL)
						fg = mix(under, fg, part);
					if (NOTHING(bg))
						;
					else if (t->flags & GLASS_ALL || (abs((int)(bg >> 16) - t->key[0]) < 3
					    && abs((int)(bg >> 8 & 255) - t->key[1]) < 3 && abs((int)(bg & 255) - t->key[2]) < 3))
						bg = px_lit(mix(under, bg, part), r.light);
				}
				if (NOTHING(bg))
					bg = *d & 0xffffff;
				*d = note(l, x, y, (int)(d - out), fg, bg, under,
				    t->opaque < 100 && t->flags & GLASS_ALL ? t->opaque * 256 / 100 : 256);
				continue;
			}
			v = (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
			if (t->opaque < 100 && !(t->flags & GLASS_ALL) && L_SEE(p[0]))
			{
				uint32_t key = (uint32_t)t->key[0] << 16 | (uint32_t)t->key[1] << 8 | t->key[2];

				*d = 0xff000000u | px_over(v, p[0], mix(soft && t->flags & GLASS_BLUR ? blur_at(r.x, r.y) : *d, key, t->opaque * 256 / 100) & 0xffffff);
				continue;
			}
			if (rings && t->opaque < 100 && t->flags & GLASS_BLUR)
				r = px_rings(x, y, ring, rings, x1, y1, x2, y2);
			/* (a program may have the colour from vq_color(), which rounds) */
			if (t->opaque < 100 && (t->flags & GLASS_ALL
			    || (abs(p[1] - t->key[0]) < 3 && abs(p[2] - t->key[1]) < 3 && abs(p[3] - t->key[2]) < 3)))
				v = px_lit(mix(soft && t->flags & GLASS_BLUR ? blur_at(r.x, r.y) : *d, v, t->opaque * 256 / 100), r.light);
			*d = 0xff000000u | v;
		}
	}
}

static int light(uint32_t c)
{
	return ((c >> 16 & 255) * 5 + (c >> 8 & 255) * 9 + (c & 255) * 2) >> 4;
}

/* how light the title bar of l is, for the most part: this gets the colour itself */
static int base_light(const LAYER *l)
{
	int many[256] = { 0 }, x, y, best = 128;
	const uint8_t *p;

	for (y = 1; y < l->th && y < l->h; y++)
	{
		p = layer_pixel(l, l->x, l->y + y);
		for (x = 0; x < l->tw && x < l->w; x++, p += 4)
			many[light((uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3])]++;
	}
	for (x = 40, y = 0; x < 256; x++)
		if (many[x] > y)
		{
			y = many[x];
			best = x;
		}
	return best;
}

/* a grey of the title bar in the window's own colour: what is lighter stays lighter */
static uint32_t tinted(uint32_t c, uint32_t tint, int base)
{
	int at = light(c), k, v, part[3];

	for (k = 0; k < 3; k++)
	{
		v = tint >> (16 - k * 8) & 255;
		part[k] = at <= base ? v * at / base : v + (255 - v) * (at - base) / (256 - base);
	}
	return 0xff000000u | (uint32_t)part[0] << 16 | (uint32_t)part[1] << 8 | (uint32_t)part[2];
}

/*
 * The frame of a window in a theme (WF_TAB, AIS_THEME of the AES).  What the AES has drawn is only
 * looked at: for the names, and for a gadget that is pressed.  The rest is painted in theme.c, with
 * all pixels of the display, into four strips around the work area, which look like windows of
 * their own here.  They are kept as long as nothing changes.
 */
enum { TOP, WEST, EAST, SOUTH, STRIPS };

typedef struct
{
	uint32_t base;                  /* 0: not used */
	int id;
	PLACE part[P_PARTS];            /* from the AES */
	bool told;
	uint64_t key;                   /* what the strips were made of */
	LAYER strip[STRIPS];            /* their x and y: from the corner of the window */
	LAYER at[STRIPS];               /* the same on the screen (the finer letters need it later) */
	int x1, y1, x2, y2;             /* between them: this is the program's */
} FRAMED;

static FRAMED framed[4 * LAYERS];

static FRAMED *framed_of(uint32_t base, int id, bool new)
{
	int i;

	for (i = 0; i < 4 * LAYERS; i++)
		if (framed[i].base == base && framed[i].id == id)
			return &framed[i];
	for (i = 0; new && i < 4 * LAYERS; i++)
		if (!framed[i].base)
		{
			framed[i].base = base;
			framed[i].id = id;
			return &framed[i];
		}
	return NULL;
}

/* a window that goes, and there is no picture of it yet */
static bool fly_waits(uint32_t base, int id)
{
	int i;

	for (i = 0; i < FLIES; i++)
		if (flies[i].state && !flies[i].pic && flies[i].l.p && flies[i].base == base && flies[i].id == id)
			return true;
	return false;
}

/* windows that are not there any more; s NULL: all of that screen */
static void framed_gone(uint32_t base, const SCREEN *s)
{
	int i, k;

	for (i = 0; i < 4 * LAYERS; i++)
	{
		if (!framed[i].base || framed[i].base != base)
			continue;
		for (k = 0; s && k < s->n && s->l[k].id != framed[i].id; k++)
			;
		if (s && k < s->n)
			continue;
		if (s && fly_waits(base, framed[i].id))         /* its last picture is to have the frame, too */
			continue;
		for (k = 0; k < STRIPS; k++)
			drop(&framed[i].strip[k]);
		memset(&framed[i], 0, sizeof(framed[i]));
	}
}

static uint32_t frame_told(uint32_t base, int id, uint32_t list)
{
	const uint8_t *p = memory(list, P_PARTS * 8);
	FRAMED *f = p && find(base) ? framed_of(base, id, true) : NULL;
	int i;

	if (!f)
		return 0;
	for (i = 0; i < P_PARTS; i++, p += 8)
		f->part[i] = (PLACE){ word(p), word(p + 2), word(p + 4), word(p + 6) };
	f->told = true;
	return 1;
}

static uint64_t stir(uint64_t key, const void *from, size_t n)
{
	const uint8_t *p = from;
	uint64_t v;

	for (; n >= 8; n -= 8, p += 8)
	{
		memcpy(&v, p, 8);
		key = (key ^ v) * 0x9e3779b97f4a7c15u;
		key ^= key >> 29;
	}
	for (; n; n--)
		key = (key ^ *p++) * 0x100000001b3u;
	return key;
}

/* the most frequent lightness between two lines of a window */
static int ground_light(const LAYER *l, int y1, int y2, int x2)
{
	int many[256] = { 0 }, x, y, best = 128;

	for (y = y1; y < y2 && y < l->h; y++)
	{
		const uint8_t *p = layer_pixel(l, l->x, l->y + y);

		for (x = 0; x < x2 && x < l->w; x += 2, p += 8)
			if (p[0] < L_INVERT && p[0] != L_FINE)
				many[light((uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3])]++;
	}
	for (x = 0; x < 256; x++)
		if (many[x] > many[best])
			best = x;
	return best;
}

/* how much of this pixel a letter covers, 0 to 255: what is darker than its ground, or lighter by far */
static int letter_of(const uint8_t *p, int base)
{
	int v;

	if (p[0] == L_FINE)
		return 255;
	if (p[0] >= L_INVERT)
		return 0;
	v = light((uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
	v = v < base ? (base - v) * 255 / (base ? base : 1) : base < 200 ? (v - base) * 255 / (255 - base) : 0;
	return v > 32 ? v : 0;
}

/* what theme.c paints, into a strip */
static void strip_put(void *arg, int x, int y, const float a[4], const uint32_t c[4])
{
	const LAYER *l = arg;
	CELL *f = &l->f[(size_t)y * l->bw + x];
	int i, k;

	for (i = 0; i < 4; i++)
	{
		uint8_t *to = &f->c[i >> 1][(i & 1) * 3];
		float before = (f->fg >> (18 - 6 * i) & 63) / 63.0f, cover = a[i] + before * (1 - a[i]);

		if (a[i] <= 0)
			continue;
		for (k = 0; k < 3; k++)
			to[k] = (uint8_t)(((c[i] >> (16 - 8 * k) & 255) * a[i] + to[k] * before * (1 - a[i])) / cover + 0.5f);
		f->fg = (f->fg & ~(63u << (18 - 6 * i))) | (uint32_t)(cover * 63 + 0.5f) << (18 - 6 * i);
	}
}

/* the names go on top of it; ghost: some dots are missing */
static void strip_name(LAYER *t, const LAYER *l, const FRAME *fr, int x1, int y1, int x2, int y2, int base, uint32_t ink, bool name)
{
	int x, y, i, k, v, full = 33;

	/* the AES writes the name of an inactive window in grey: that is all of it, too */
	for (y = y1; y < y2; y++)
		for (x = x1; x < x2; x++)
		{
			v = letter_of(layer_pixel(l, l->x + x, l->y + y), base);
			full = v > full ? v : full;
		}
	for (y = y1; y < y2; y++)
		for (x = x1; x < x2; x++)
		{
			const uint8_t *p = layer_pixel(l, l->x + x, l->y + y);
			size_t at = (size_t)(y - t->y) * t->bw + (x - t->x);
			uint8_t *d = t->p + at * 4;
			CELL *f = &t->f[at];
			uint32_t under;

			if (!(v = letter_of(p, base)) || (name && theme_ghost(fr, x, y)))
				continue;
			under = d[0] == L_FINE ? 0 : (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
			if (d[0] == L_FINE)
				for (k = 0; k < 3; k++)
				{
					int sum = 2;

					for (i = 0; i < 4; i++)
						sum += f->c[i >> 1][(i & 1) * 3 + k];
					under = under << 8 | (uint32_t)sum >> 2;
				}
			if (p[0] == L_FINE && layer_cell(l, l->x + x, l->y + y)->fg >> 24 != 1)
			{
				*f = *layer_cell(l, l->x + x, l->y + y);
				f->fg = ink;
				f->bg = under;
				d[0] = L_FINE;
				continue;
			}
			v = layer_pixel(l, l->x + x, l->y + y)[0] == L_FINE ? v : v * 255 / full;
			under = mix(under, ink, v + (v >> 7));
			d[0] = 0;
			d[1] = under >> 16;
			d[2] = under >> 8;
			d[3] = under;
		}
}

static bool strip_room(LAYER *t, int x, int y, int w, int h)
{
	size_t n, i;

	if (w <= 0 || h <= 0)
	{
		drop(t);
		memset(t, 0, sizeof(*t));
		return true;
	}
	if (!t->p || !t->f || t->bw * t->bh < w * h || t->bw * t->bh > 4 * w * h + 4096)
	{
		drop(t);
		t->bw = (w + 31) & ~31;
		t->bh = h + 2;
		t->p = gpu_room((size_t)t->bw * t->bh * 4);
		t->f = gpu_room((size_t)t->bw * t->bh * sizeof(CELL));
		if (!t->p || !t->f)
		{
			drop(t);
			return false;
		}
	}
	else
	{
		n = (size_t)t->bw * t->bh;
		t->bw = (w + 31) & ~31;
		if ((size_t)t->bw * h > n)
			t->bw = w;
		t->bh = (int)(n / t->bw);
	}
	t->x = x;
	t->y = y;
	t->w = w;
	t->h = h;
	t->opaque = 100;
	n = (size_t)t->bw * h;
	for (i = 0; i < n; i++)
	{
		memset(t->f[i].c, 0, sizeof(t->f[i].c));
		t->f[i].fg = CELL_SHAPE;
		t->f[i].bg = CELL_NOTHING;
	}
	return true;
}

/* cells of which all is one colour, or nothing, are pixels like others: that is quicker */
static void strip_done(LAYER *t)
{
	size_t i, n = (size_t)t->bw * t->h;

	for (i = 0; i < n; i++)
	{
		const CELL *f = &t->f[i];
		uint8_t *d = t->p + i * 4;
		uint32_t all = f->fg & 0xffffff;

		d[0] = !all ? L_CLEAR : L_FINE;
		if (all == 0xffffff && !memcmp(f->c[0], f->c[1], 6) && !memcmp(f->c[0], f->c[0] + 3, 3))
		{
			d[0] = 0;
			memcpy(d + 1, f->c[0], 3);
		}
	}
}

/* NULL: it is not possible, the AES's own frame is to be seen */
static FRAMED *frame_of(const SCREEN *s, const LAYER *l)
{
	FRAMED *f = framed_of(s->base, l->id, false);
	int i, k, x, y, wide, skip, pressed = l->theme >> 11 & 15, base, info, w = l->w - 2, h = l->h - 2;   /* without the AES's shadow */
	bool left;
	const PLACE *v, *u, *line, *body;
	FRAME b;
	uint64_t key = 14695981039346656037u;
	uint32_t ink, ink2;
	const uint8_t *p;

	if (!f || !f->told || w < 16 || h < 16 || w > 8192)
		return NULL;
	memset(&b, 0, sizeof(b));
	b.theme = l->theme & 0xff;
	b.active = (l->theme & 0x100) != 0;
	b.w = w;
	b.h = h;
	b.bar = l->th < h ? l->th : 0;
	b.tab = l->tw > 0 && l->tw < w ? l->tw : w;
	b.tint = l->tint;
	b.cell = l->cell;
	b.front = pressed == 5;
	for (i = 0; i < 4; i++)
		b.arrow[i] = pressed == 6 + i;
	memcpy(b.part, f->part, sizeof(b.part));
	v = &b.part[P_VBAR];
	u = &b.part[P_HBAR];
	line = &b.part[P_INFO];
	body = &b.part[P_BODY];
	/* the list is older than the size? */
	if (!body->w || body->x + body->w > w + 2 || body->y + body->h > h + 2 || body->x + body->w < w - 12 || (v->w && v->x + v->w > w + 2) || (u->w && u->y + u->h > h + 2) || (v->w && v->x < 8) || (u->w && u->y < 8))
		return NULL;
	base = ground_light(l, 2, b.bar - 2, b.tab);
	skip = b.theme == T_AMIGA3 ? 10 : b.theme == T_WIN95 || b.theme == T_AMIGA1 ? 6 : 3;   /* behind the edge of the AES's own bar */
	b.from = skip;
	x = b.tab - 3;
	for (i = 0; i < G_GADGETS; i++)
	{
		b.x[i] = b.bar && l->at[i] >= 0 && l->at[i] + theme_wide(b.theme, l->cell, i) <= b.tab ? l->at[i] : -1;
		if (b.x[i] < 0)
			continue;
		wide = theme_wide(b.theme, l->cell, i);
		left = b.theme == T_AMIGA1 || b.theme == T_AMIGA3 ? i == G_CLOSE : b.x[i] < b.tab / 2;
		if (left && b.x[i] + wide + skip > b.from)
			b.from = b.x[i] + wide + skip;
		if (!left && b.x[i] - 3 < x)
			x = b.x[i] - 3;
		b.down[i] = pressed == i + 1;
	}
	b.to = x;
	/* only where there is a name */
	for (k = b.to, x = b.from, b.from = k, b.to = 0; x < k; x++)
		for (y = 3; y < b.bar - 3; y++)
			if (letter_of(layer_pixel(l, l->x + x, l->y + y), base))
			{
				b.from = x < b.from ? x : b.from;
				b.to = x + 1;
				break;
			}
	info = line->w && line->y >= 0 && line->y + line->h < h ? line->y + line->h : b.bar;
	key = stir(key, &b, sizeof(b));
	for (y = 3; y < info - 1; y++)
	{
		p = layer_pixel(l, l->x, l->y + y);
		key = stir(key, p, (size_t)w * 4);
	}
	if (key == f->key)
		return f;

	f->x1 = body->x + 1;
	f->y1 = body->y + 1;
	f->x2 = v->w ? v->x : body->x + body->w - 1;
	f->y2 = u->w ? u->y : body->y + body->h - 1;
	if (f->y2 < f->y1)
		f->y2 = f->y1;
	if (!strip_room(&f->strip[TOP], -THEME_LEFT, -THEME_ABOVE, w + 2 * THEME_LEFT, THEME_ABOVE + f->y1)
	    || !strip_room(&f->strip[WEST], -THEME_LEFT, f->y1, THEME_LEFT + f->x1, f->y2 - f->y1)
	    || !strip_room(&f->strip[EAST], f->x2, f->y1, w + THEME_LEFT - f->x2, f->y2 - f->y1)
	    || !strip_room(&f->strip[SOUTH], -THEME_LEFT, f->y2, w + 2 * THEME_LEFT, h + THEME_BELOW - f->y2))
	{
		f->key = 0;
		return NULL;
	}
	for (i = 0; i < STRIPS; i++)
	{
		LAYER *t = &f->strip[i];
		SHAPE_OUT o = { .put = strip_put, .arg = t, .x2 = t->w - 1, .y2 = t->h - 1 };

		if (!t->p)
			continue;
		theme_frame(&b, -t->x, -t->y, &o);
		strip_done(t);
	}
	theme_ink(&b, &ink, &ink2);
	if (b.to)
		strip_name(&f->strip[TOP], l, &b, b.from, 3, b.to, b.bar - 3, base, ink, true);
	if (info > b.bar)
		strip_name(&f->strip[TOP], l, &b, line->x + 3, line->y + 1, line->x + line->w - 3, info - 1, ground_light(l, line->y + 2, info - 2, w), ink2, false);
	f->key = key;
	return f;
}

/* ---- windows that are magnifying glasses: px_lens() ---- */

#define GLASSES 32
static struct { int id, pid, how, r, x, y; float zoom, t; } looks[GLASSES];

static uint32_t new_look(const uint32_t *a)
{
	int i, me = who(), at = -1;

	for (i = 0; i < GLASSES; i++)
	{
		if (looks[i].r && looks[i].id == (int)a[0] && looks[i].pid == me)
		{
			at = i;
			break;
		}
		if (!looks[i].r)
			at = i;
	}
	if ((int)a[2] <= 0 || (int)a[2] > 1000 || (int)a[1] < 0 || (int)a[1] >= SEE_WAYS)
	{
		if (i < GLASSES)
			looks[i].r = 0;
		return (int)a[2] <= 0;
	}
	if (at < 0)
		return 0;
	looks[at].id = (int)a[0];
	looks[at].pid = me;
	looks[at].how = (int)a[1];
	looks[at].x = (int16_t)(a[3] >> 16);
	looks[at].y = (int16_t)a[3];
	looks[at].zoom = a[4] < 256 ? 1.0f : a[4] > 16 * 256 ? 16.0f : (float)a[4] / 256.0f;
	looks[at].t = (float)(a[5] % 3600000) / 1000.0f;
	looks[at].r = (int)a[2];
	return 1;
}

/* false: this window is none.  room: for the picture of what is below, so many bytes */
static bool has_look(const LAYER *l)
{
	int i;

	for (i = 0; i < GLASSES; i++)
		if (looks[i].r && looks[i].id == l->id && looks[i].pid == l->pid)
			return true;
	return false;
}

static bool look_of(const LAYER *l, int width, int height, int top, STEP *o)
{
	int i;

	for (i = 0; i < GLASSES; i++)
		if (looks[i].r && looks[i].id == l->id && looks[i].pid == l->pid)
			break;
	if (i == GLASSES)
		return false;
	memset(o, 0, sizeof(*o));
	o->width = width;
	o->height = height;
	o->x1 = l->x < 0 ? 0 : l->x;
	o->y1 = l->y < top ? top : l->y;
	o->x2 = l->x + l->w > width ? width : l->x + l->w;
	o->y2 = l->y + l->h > height ? height : l->y + l->h;
	o->bx = o->x1;
	o->by = o->y1;
	o->bpitch = (o->x2 - o->x1) * 2;
	o->bh = (o->y2 - o->y1) * 2;
	o->along = looks[i].how;
	o->g[0] = (float)(l->x + looks[i].x);
	o->g[1] = (float)(l->y + looks[i].y);
	o->g[2] = (float)looks[i].r;
	o->g[3] = looks[i].zoom;
	o->g[4] = looks[i].t;
	return o->bpitch > 0 && o->bh > 0;
}

static void look(const LAYER *l, uint32_t *out, int width, int height, int top)
{
	STEP o;
	uint32_t *p;
	int x, y;

	if (!look_of(l, width, height, top, &o))
		return;
	p = malloc((size_t)o.bpitch * o.bh * 4);
	if (!p)
		return;
	o.base = 1;                     /* (what is finer is only for the GPU) */
	for (y = 0; y < o.bh / 2; y++)
		for (x = 0; x < o.bpitch / 2; x++)
			px_finer(x, y, &o, out, NULL, p);
	for (y = o.y1; y < o.y2; y++)
		for (x = o.x1; x < o.x2; x++)
			px_lens(x, y, &o, out, p, NULL);
	free(p);
}

static void one(const SCREEN *s, const LAYER *l, uint32_t *out, int width, int height, bool all_of_it, bool above)
{
	int x1 = l->x, y1 = l->y, x2 = l->x + l->w, y2 = l->y + l->h, x, y;
	int gx1, gy1, gx2, gy2;
	const uint8_t *p;
	uint32_t *d;
	const LIST *list = l->id > 0 && l->id < DIALOG && !above ? parts_of(s->base, l->id) : NULL;

	int bar = l->id > 0 && l->id < DIALOG && !above ? l->th : 0;   /* the lines with the title bar */
	int beside = l->tw < l->w ? l->x + l->tw : x2, base = 0;
	FRAMED *f;

	if (!l->p)
		return;
	if (l->id > 0 && l->id < DIALOG && !above)
		look(l, out, width, height, all_of_it ? 0 : s->dy);
	if (bar && l->tint)
		base = base_light(l);
	if (bar && l->theme & 0xff && (f = frame_of(s, l)))
	{
		for (y = 0; y < STRIPS; y++)
		{
			LAYER *t = &f->at[y];

			*t = f->strip[y];
			t->x += l->x;
			t->y += l->y;
			one(s, t, out, width, height, all_of_it, true);
		}
		x1 = l->x + f->x1;              /* and the rest of it as always */
		y1 = l->y + f->y1;
		x2 = l->x + f->x2;
		y2 = l->y + f->y2;
		bar = base = 0;
	}
	if (!all_of_it && y1 < s->dy)
		y1 = s->dy;                     /* windows stay below the menu bar */
	if (x1 < 0) x1 = 0;
	if (y1 < 0) y1 = 0;
	if (x2 > width) x2 = width;
	if (y2 > height) y2 = height;
	gx1 = gx2 = x2;
	gy1 = gy2 = y2;
	if ((l->opaque < 100 || list) && l->gw > 0 && l->gh > 0 && l->id > 0)
	{
		gx1 = l->gx > x1 ? l->gx : x1;
		gy1 = l->gy > y1 ? l->gy : y1;
		gx2 = l->gx + l->gw < x2 ? l->gx + l->gw : x2;
		gy2 = l->gy + l->gh < y2 ? l->gy + l->gh : y2;
		if (gx1 < gx2 && gy1 < gy2)
			glass(s->base, l, list, out, width, height, gx1, gy1, gx2, gy2);
		else
			gy1 = gy2 = y2;
	}
	for (y = y1; y < y2; y++)
	{
		bool title = bar && y < l->y + bar;
		int end = title && beside < x2 ? beside : x2;

		p = layer_pixel(l, x1, y);
		d = out + (size_t)y * width + x1;
		for (x = x1; x < end; x++, p += 4, d++)
		{
			if (title && base && p[0] < L_INVERT)
			{
				if (p[0] == L_FINE)
					*d = note(l, x, y, (int)(d - out), tinted(layer_cell(l, x, y)->fg, l->tint, base),
					    tinted(layer_cell(l, x, y)->bg, l->tint, base), 0, 256);
				else
					*d = tinted((uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3], l->tint, base);
				continue;
			}
			if (y >= gy1 && y < gy2 && x == gx1)
			{
				p += (gx2 - x) * 4;
				d += gx2 - x;
				x = gx2;
				if (x >= x2)
					break;
			}
			if (p[0] == L_FINE)
				*d = note(l, x, y, (int)(d - out), layer_cell(l, x, y)->fg,
				    NOTHING(layer_cell(l, x, y)->bg) ? *d & 0xffffff : layer_cell(l, x, y)->bg, 0, 256);
			else if (p[0] < L_INVERT)
				*d = 0xff000000u | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
			else if (p[0] == L_INVERT)
				*d ^= 0x00ffffff;
		}
	}
}

/* ---- hidden and shown again: see fly() ---- */

/* the picture of a window that begins to go, as it is on the empty desktop */
static void fly_picture(SCREEN *s, struct fly *f, const uint32_t *desk, int width, int height)
{
	size_t n = (size_t)width * height, k;
	uint32_t *all = malloc(n * 4);
	int x, y;

	f->pic = gpu_room((size_t)f->w * f->h * 4);
	if (!all || !f->pic)
	{
		free(all);
		fly_end(f);
		return;
	}
	memset(f->pic, 0, (size_t)f->w * f->h * 4);
	for (k = 0; k < n; k++)
		all[k] = desk[k] & 0xffffff;
	one(s, &f->l, all, width, height, false, false);
	for (y = 0; y < f->h; y++)
		for (x = 0; x < f->w; x++)
			if (f->x + x >= 0 && f->x + x < width && f->y + y >= 0 && f->y + y < height)
				f->pic[(size_t)y * f->w + x] = all[(size_t)(f->y + y) * width + f->x + x];
	free(all);
	drop(&f->l);
}

static bool drawn(const LAYER *l);

/* A window that has just opened: when there is something in it, a picture of it is made */
static void grow_picture(SCREEN *s, struct fly *f, const uint32_t *desk, int width, int height)
{
	LAYER *l = NULL;
	int i, k;

	for (i = 0; i < s->n; i++)
		if (s->l[i].id == f->id && s->l[i].pid == f->pid)
			l = &s->l[i];
	if (!l || !l->p)
	{
		fly_end(f);
		return;
	}
	if (++f->t < 0 && !drawn(l))
		return;
	f->x = l->x;
	f->y = l->y;
	f->w = l->w;
	f->h = l->h;
	f->l = *l;
	f->l.was = NULL;                /* (those stay the window's) */
	f->l.fwas = NULL;
	f->l.still = 0;
	f->l.f = NULL;
	f->l.moved = 0;
	f->l.p = gpu_room((size_t)l->bw * l->bh * 4);
	if (!f->l.p)
	{
		memset(f, 0, sizeof(*f));
		return;
	}
	memcpy(f->l.p, l->p, (size_t)l->bw * l->bh * 4);
	for (k = 0; k < l->bw * l->bh; k++)
		if (f->l.p[k * 4] == L_FINE)
			f->l.p[k * 4] = 0;
	f->t = 0;
	fly_picture(s, f, desk, width, height);
}

/* has its program been there again? */
static bool drawn(const LAYER *l)
{
	return l->p && layer_pixel(l, l->gx + l->gw / 2, l->gy + l->gh / 2)[0] != L_CLEAR
	       && layer_pixel(l, l->gx + l->gw / 4, l->gy + l->gh / 4)[0] != L_CLEAR;
}

static struct fly *fly_of(const SCREEN *s, int id)
{
	int i;

	for (i = 0; i < FLIES; i++)
		if (flies[i].state == COMING && flies[i].base == s->base && flies[i].id == id)
			return &flies[i];
	return NULL;
}

/* the picture in which it comes up */
static int surface(const struct fly *f)
{
	return (int)(f->len * RISES) + 1;
}

/* is it below the water?  Then the others are above it, and the waves */
static bool fly_under(const struct fly *f)
{
	return f->how == WATER && (f->state == LEAVING || f->t < surface(f));
}

/* before a picture is made: what is on its way is a little further */
static void fly_further(SCREEN *s, const uint32_t *desk, int width, int height)
{
	struct fly *g;
	int i, k, n;

	for (i = 0; i < WAVED; i++)
		if (waves[i].base == s->base && ++waves[i].t >= waves[i].len)
			waves[i].base = 0;
	for (i = 0; i < FLIES; i++)
	{
		struct fly *f = &flies[i];

		if (!f->state || f->base != s->base)
			continue;
		if ((f->how == GROW || (f->how == SUCK && f->state == COMING)) && !f->pic)
		{
			grow_picture(s, f, desk, width, height);
			continue;
		}
		if (!f->pic)
			fly_picture(s, f, desk, width, height);
		if (f->state == LEAVING)
		{
			if (++f->t == (int)(f->len * DIPS) && f->how == WATER)
				splash(f);
			if (f->t == TOUCH && f->how == LAND)
				plop(f->base, f->x, f->y, f->w / f->fw, f->h / f->fw);
			if (f->t >= f->len && f->how >= SUCK)
			{
				fly_end(f);
				continue;
			}
			if (f->t >= f->len)
				f->state = HIDDEN;
		}
		if (f->state != COMING)
			continue;
		for (k = 0; k < s->n && s->l[k].id != f->id; k++)
			;
		if (f->how == WATER && f->t + 1 == surface(f))             /* those that are above it come out first */
		{
			for (n = k + 1; n < s->n; n++)
				if ((g = fly_of(s, s->l[n].id)) && fly_under(g) && g->x < f->x + f->w && f->x < g->x + g->w
				    && g->y < f->y + f->h && f->y < g->y + g->h)
					break;
			if (n < s->n)
				continue;
			splash(f);
		}
		/* it has arrived, or it is another one now */
		f->t++;
		if (k == s->n || (f->t >= f->len && (f->t > f->len + SLOW || drawn(&s->l[k]))) || s->l[k].pid != f->pid || s->l[k].w != f->w || s->l[k].h != f->h)
			fly_end(f);
	}
}

static bool by_clock;

void layer_real_time(void)
{
	by_clock = true;
}

/* A machine that is busy makes fewer pictures: then more happens from one to the next */
static void fly_on(SCREEN *s, const uint32_t *desk, int width, int height)
{
	static double last;
	struct timespec ts;
	double t;
	int n = 1;

	if (by_clock)
	{
		clock_gettime(CLOCK_MONOTONIC, &ts);
		t = (ts.tv_sec + ts.tv_nsec / 1e9) * 60;
		n = last > 0 && t - last < 12 ? (int)(t - last) : t - last < 60 ? 12 : 1;
		last = n < 12 && last > 0 ? last + n : t;
	}
	while (n-- > 0)
	{
		fly_further(s, desk, width, height);
		rings_on();
	}
}

/* where it is now: false: it is not to be seen */
static bool fly_step(const struct fly *f, STEP *o, int width, int height)
{
	double t = f->t < 0 ? 0 : f->t > f->len ? 1 : (double)f->t / f->len, size, deep, w, h;

	if (f->how == SUCK)
	{
		double in = f->state == LEAVING ? t : 1 - t, b, go;
		bool across;
		float from, to, a;

		if (!f->pic)
			return false;
		b = in < 0.45 ? in / 0.45 : 1;
		b = b * b * (3 - 2 * b);
		go = in < 0.22 ? 0 : (in - 0.22) / 0.78;
		go *= go;
		memset(o, 0, sizeof(*o));
		o->width = width;
		o->height = height;
		o->lw = f->w;
		o->bw = f->h;
		o->parts = in > 0.85 ? (int)(256 * (1 - in) / 0.15) : 256;
		/* to the side, or up and down? */
		{
			int cx = f->fx + f->fw / 2, cy = f->fy + f->fh / 2;
			int dx = cx < f->x ? f->x - cx : cx - f->x - f->w, dy = cy < f->y ? f->y - cy : cy - f->y - f->h;

			across = dx > dy;
		}
		if (across)
		{
			bool left = f->fx + f->fw / 2 < f->x;

			o->along = left ? -1 : 1;
			from = left ? f->x + f->w : f->x;
			to = f->fx + f->fw * 0.5f;
			a = left ? f->x : f->x + f->w;
			o->g[4] = f->y, o->g[5] = f->y + f->h, o->g[6] = f->fy, o->g[7] = f->fy + f->fh;
		}
		else
		{
			bool up = f->fy + f->fh / 2 < f->y + f->h / 2;

			o->along = up ? -2 : 2;
			from = up ? f->y + f->h : f->y;
			to = f->fy + f->fh * 0.5f;
			a = up ? f->y : f->y + f->h;
			o->g[4] = f->x, o->g[5] = f->x + f->w, o->g[6] = f->fx, o->g[7] = f->fx + f->fw;
		}
		o->g[0] = from;
		o->g[1] = to;
		o->g[2] = from + (to - from) * (float)go;       /* the end that is far from the place */
		o->g[3] = a + (to - a) * (float)b;              /* and the one that is near it */
		if (fabsf(o->g[3] - o->g[2]) < 1)
			return false;
		o->g[8] = (float)b;
		o->x1 = f->x < f->fx ? f->x : f->fx;
		o->y1 = f->y < f->fy ? f->y : f->fy;
		o->x2 = f->x + f->w > f->fx + f->fw ? f->x + f->w : f->fx + f->fw;
		o->y2 = f->y + f->h > f->fy + f->fh ? f->y + f->h : f->fy + f->fh;
		o->x1 = o->x1 < 0 ? 0 : o->x1;
		o->y1 = o->y1 < 0 ? 0 : o->y1;
		o->x2 = o->x2 > width ? width : o->x2;
		o->y2 = o->y2 > height ? height : o->y2;
		return o->x1 < o->x2 && o->y1 < o->y2;
	}
	if (f->how == HELD || f->how == LAND)
	{
		double up = 0, n = f->fw;
		int k = f->t;

		if (f->how == LAND)
			up = k < TOUCH ? 0.34 * (1 - (double)k * k / (TOUCH * TOUCH)) : k < 19 ? 0.13 * sin(M_PI * (k - TOUCH) / (19 - TOUCH))
			   : 0.045 * sin(M_PI * (k - 19) / (f->len - 19));
		size = (1 + up) / n;
		w = f->w * size;
		h = f->h * size;
		memset(o, 0, sizeof(*o));
		o->width = width;
		o->height = height;
		o->lx = (int)floor(f->x + f->w / n / 2 - w * 0.5 + 0.5) + (f->how == HELD ? held_x : 0);
		o->ly = (int)floor(f->y + f->h / n / 2 - h * 0.5 - up * 26 + 0.5) + (f->how == HELD ? held_y : 0);
		o->lw = f->w;
		o->bw = f->h;
		o->bx = o->by = (int)(65536.0 / 4 / size);
		o->parts = f->how == HELD ? 164 : 256;
		o->x1 = o->lx < 0 ? 0 : o->lx;
		o->y1 = o->ly < 0 ? 0 : o->ly;
		o->x2 = o->lx + (int)w + 1 > width ? width : o->lx + (int)w + 1;
		o->y2 = o->ly + (int)h + 1 > height ? height : o->ly + (int)h + 1;
		return o->x1 < o->x2 && o->y1 < o->y2;
	}
	if (f->how == LIFT)
	{
		double up = f->t < 12 ? f->t / 12.0 : 1, end = f->t > f->len - LETS_GO ? (f->len - f->t) / (double)LETS_GO : 1;

		up = 1 - (1 - up) * (1 - up);
		size = 0.5 * (1 + 0.45 * up + 0.07 * up * sin(f->t * 0.21)) * (1 + 0.5 * (1 - end));
		w = f->w * size;
		h = f->h * size;
		memset(o, 0, sizeof(*o));
		o->width = width;
		o->height = height;
		o->lx = (int)floor(f->x + f->w * 0.25 - w * 0.5 + 0.5);
		o->ly = (int)floor(f->y + f->h * 0.25 - h * 0.5 - 10 * up + 0.5);
		o->lw = f->w;
		o->bw = f->h;
		o->bx = o->by = (int)(65536.0 / 4 / size);
		o->parts = (int)(236 * end);
		o->x1 = o->lx < 0 ? 0 : o->lx;
		o->y1 = o->ly < 0 ? 0 : o->ly;
		o->x2 = o->lx + (int)w + 1 > width ? width : o->lx + (int)w + 1;
		o->y2 = o->ly + (int)h + 1 > height ? height : o->ly + (int)h + 1;
		return o->x1 < o->x2 && o->y1 < o->y2 && end > 0;
	}
	if (f->how != WATER)
	{
		double at = f->state == LEAVING ? 1 - t * t * t : 1 - (1 - t) * (1 - t) * (1 - t), x = f->x, y = f->y;

		if (!f->pic)
			return false;
		w = f->w;
		h = f->h;
		if (f->how == SLIDE)
		{
			x = f->fx + (f->x - f->fx) * at;
			y = f->fy + (f->y - f->fy) * at;
		}
		else
		{
			w = f->w < SEED ? f->w : SEED + (f->w - SEED) * at;
			h = f->h < SEED ? f->h : SEED + (f->h - SEED) * at;
			x = f->fx + (f->x + f->w * 0.5 - f->fx) * at - w * 0.5;
			y = f->fy + (f->y + f->h * 0.5 - f->fy) * at - h * 0.5;
		}
		memset(o, 0, sizeof(*o));
		o->width = width;
		o->height = height;
		o->lx = (int)floor(x + 0.5);
		o->ly = (int)floor(y + 0.5);
		o->lw = f->w;
		o->bw = f->h;
		o->bx = (int)(65536.0 / 4 * f->w / w);
		o->by = (int)(65536.0 / 4 * f->h / h);
		o->parts = f->how == GROW && at < 0.5 ? (int)(80 + 352 * at) : 256;
		o->x1 = o->lx < 0 ? 0 : o->lx;
		o->y1 = o->ly < f->top ? f->top : o->ly;        /* below the menu bar */
		o->x2 = o->lx + (int)w + 1 > width ? width : o->lx + (int)w + 1;
		o->y2 = o->ly + (int)h + 1 > height ? height : o->ly + (int)h + 1;
		return o->x1 < o->x2 && o->y1 < o->y2;
	}
	if (f->state == LEAVING)
	{
		deep = t < DIPS ? 0 : (t - DIPS) / (1 - DIPS);
		deep = deep * deep * (3 - 2 * deep);
		size = t < DIPS ? 1 + 0.02 * sin(3.14159 * t / DIPS) : 1 - 0.34 * deep;
	}
	else
	{
		deep = t < RISES ? 1 - t / RISES : 0;
		deep *= sqrt(deep);
		t = (t - RISES) / (1 - RISES);
		size = t < 0 ? 1 - 0.34 * deep : 1 + 0.035 * exp(-4 * t) * sin(15 * t) * (t > 1 ? 0 : 1 - t);
	}
	w = f->w * size;
	h = f->h * size;
	if (w < 2 || h < 2 || !f->pic || deep >= 0.995)
		return false;
	memset(o, 0, sizeof(*o));
	o->width = width;
	o->height = height;
	o->lx = (int)floor(f->x + (f->w - w) * 0.5 + 0.5);
	o->ly = (int)floor(f->y + (f->h - h) * 0.5 + 0.5);
	o->lw = f->w;
	o->bw = f->h;
	o->bx = (int)(65536.0 / 4 / size);
	o->by = o->bx;
	o->parts = (int)((1 - deep * sqrt(deep)) * 256);
	o->tint = 0x0b3a4eu;                            /* so is the water */
	o->soft = deep > 0 ? (int)(256 * (0.12 + 0.68 * deep)) : 0;
	o->x1 = o->lx < 0 ? 0 : o->lx;
	o->y1 = o->ly < 0 ? 0 : o->ly;
	o->x2 = o->lx + (int)w + 1 > width ? width : o->lx + (int)w + 1;
	o->y2 = o->ly + (int)h + 1 > height ? height : o->ly + (int)h + 1;
	return o->x1 < o->x2 && o->y1 < o->y2;
}

static void go(int what, const STEP *o, void *a, void *b, void *c, void *d, void *e, void *f);

static void fly_draw(const struct fly *f, uint32_t *out, int width, int height, bool by_gpu)
{
	STEP o;
	int x, y;

	if (!fly_step(f, &o, width, height))
		return;
	if (by_gpu)
	{
		go(GPU_FLY, &o, out, f->pic, NULL, NULL, NULL, NULL);
		return;
	}
	for (y = o.y1; y < o.y2; y++)
		for (x = o.x1; x < o.x2; x++)
			px_fly(x, y, &o, out, f->pic);
}

static void *some(size_t n);

static void water(const SCREEN *s, uint32_t *out, int width, int height, bool by_gpu)
{
	static uint32_t *was;
	static size_t room;
	static WAVES wave[WAVED];
	WAVES *r = wave;
	uint32_t *from;
	STEP o;
	int i, n = 0, x, y, x1 = width, y1 = height, x2 = 0, y2 = 0;

	for (i = 0; i < WAVED; i++)
	{
		float t = (float)waves[i].t / waves[i].len;
		int all;
		WAVES *w = &wave[n];

		if (waves[i].base != s->base || t < 0)
			continue;
		w->x = waves[i].x + waves[i].w * 0.5f;
		w->y = waves[i].y + waves[i].h * 0.5f;
		w->round = (waves[i].w < waves[i].h ? waves[i].w : waves[i].h) * 0.25f + 1;
		w->w = waves[i].w * 0.5f - w->round;
		w->h = waves[i].h * 0.5f - w->round;
		w->w = w->w < 0 ? 0 : w->w;
		w->h = w->h < 0 ? 0 : w->h;
		w->reach = waves[i].reach;
		w->front = 4 + waves[i].t * waves[i].quick;
		w->k = 6.2831853f / waves[i].length;
		w->high = waves[i].high * (1 - t) * (1 - t);
		all = (int)waves[i].reach + 2;
		x1 = waves[i].x - all < x1 ? waves[i].x - all : x1;
		y1 = waves[i].y - all < y1 ? waves[i].y - all : y1;
		x2 = waves[i].x + waves[i].w + all > x2 ? waves[i].x + waves[i].w + all : x2;
		y2 = waves[i].y + waves[i].h + all > y2 ? waves[i].y + waves[i].h + all : y2;
		n++;
	}
	if (!n || width < 64)
		return;
	memset(&o, 0, sizeof(o));
	o.width = width;
	o.height = height;
	o.ly = s->dy;                           /* the menu bar stays dry */
	o.x2 = width;
	o.y2 = height;
	o.parts = n;
	if (by_gpu)
	{
		from = some((size_t)width * height * 4);
		r = some(sizeof(wave));
		if (!from || !r)
			return;                 /* next time there is room */
		memcpy(r, wave, sizeof(wave));
		go(GPU_KEEP, &o, out, from, NULL, NULL, NULL, NULL);
		o.x1 = x1 < 0 ? 0 : x1;
		o.y1 = y1 < s->dy ? s->dy : y1;
		o.x2 = x2 > width ? width : x2;
		o.y2 = y2 > height ? height : y2;
		if (o.x1 >= o.x2 || o.y1 >= o.y2)
			return;
		go(GPU_WATER, &o, out, from, r, NULL, NULL, NULL);
		return;
	}
	if ((size_t)width * height > room)
	{
		free(was);
		was = malloc((size_t)width * height * 4);
		room = was ? (size_t)width * height : 0;
		if (!was)
			return;
	}
	memcpy(was, out, (size_t)width * height * 4);
	for (y = y1 < s->dy ? s->dy : y1; y < y2 && y < height; y++)
		for (x = x1 < 0 ? 0 : x1; x < x2 && x < width; x++)
			px_water(x, y, &o, out, was, r);
}

static uint32_t *notes, stamp;
static int now_dots;

/* the live picture, where it is seen: before all the rest */
static const uint32_t *live_pic;
static int live_w, live_h;
static LAYER desk_l;                            /* the icons of this picture */
static bool desk_now;

static void live_below(uint32_t *out, int width, int height, bool by_gpu)
{
	STEP o;
	int x, y;

	if (!live_pic)
		return;
	memset(&o, 0, sizeof(o));
	o.width = o.x2 = width;
	o.height = o.y2 = height;
	o.bw = live_w;
	o.by = live_h;
	o.stamp = stamp;
	o.dots = now_dots;
	o.base = !by_gpu || gpu_check;
	if (by_gpu)
		go(GPU_LIVE, &o, out, (void *)live_pic, notes, NULL, NULL, NULL);
	else
		for (y = 0; y < height; y++)
			for (x = 0; x < width; x++)
				px_live(x, y, &o, out, live_pic, NULL);
}

/* only the windows that are for all workspaces, with their programs' dialogs and menus */
static bool only_every;
#define EVERY 0x400             /* in LAYER.theme */

static bool for_all(const SCREEN *s, const LAYER *l)
{
	int i;

	if (l->id < DIALOG)
		return l->theme & EVERY;
	for (i = 0; i < s->n; i++)
		if (s->l[i].theme & EVERY && s->l[i].pid == l->pid)
			return true;
	return false;
}

static bool flies_for_all(const SCREEN *s, const struct fly *f)
{
	int i;

	for (i = 0; i < s->n; i++)
		if (s->l[i].id == f->id)
			return s->l[i].theme & EVERY;
	return f->id < 0;               /* an icon */
}

/*
 * A program that draws all of its window again says so before and after: MV_STILL (window, 1 or 0).
 * Meanwhile one sees a copy of what was there
 */
static uint32_t still(int id, bool on)
{
	int i, k, me = who();

	for (i = 0; i < screens; i++)
		for (k = 0; screen[i] && k < screen[i]->n; k++)
		{
			LAYER *l = &screen[i]->l[k];
			size_t n = (size_t)l->bw * l->bh;

			if (l->id != id || l->pid != me || !l->p)
				continue;
			l->still = 0;
			if (!on)
				return 1;
			if (!l->was || l->wbw != l->bw || l->wbh != l->bh || !l->fwas != !l->f)
			{
				gpu_drop(l->was);
				gpu_drop(l->fwas);
				l->was = gpu_room(n * 4);
				l->fwas = l->f ? gpu_room(n * sizeof(CELL)) : NULL;
				l->wbw = l->bw;
				l->wbh = l->bh;
			}
			if (!l->was || (l->f && !l->fwas))
				return 0;
			memcpy(l->was, l->p, n * 4);
			if (l->f)
				memcpy(l->fwas, l->f, n * sizeof(CELL));
			l->still = 30;          /* and if it forgets that, half a second */
			return 1;
		}
	return 0;
}

bool layer_bare;

static void put_together(SCREEN *s, uint32_t *out, int width, int height, void (*one)(const SCREEN *, const LAYER *, uint32_t *, int, int, bool, bool), bool by_gpu)
{
	struct fly *f;
	int i, above;

	if (only_every)
		;
	else if (s->icons)
	{
		LAYER *l = desk_now ? &desk_l : NULL;

		live_below(out, width, height, by_gpu);
		if (l)
			one(s, l, out, width, height, true, true);
	}
	else
		live_below(out, width, height, by_gpu);
	/* what is below the water, and the waves on it */
	for (above = 0; above < 2 * FLIES && !only_every; above++)
		for (i = 0; i < FLIES; i++)
			if (flies[i].state == LEAVING && flies[i].how == WATER && flies[i].base == s->base && flies[i].above == above)
				fly_draw(&flies[i], out, width, height, by_gpu);
	for (i = 0; i < s->n && !only_every; i++)
		if (s->l[i].id < DIALOG && (f = fly_of(s, s->l[i].id)) && fly_under(f))
			fly_draw(f, out, width, height, by_gpu);
	if (!only_every)
		water(s, out, width, height, by_gpu);

	for (i = 0; i < s->n; i++)
	{
		static LAYER there, old[LAYERS];        /* (the finer letters need them later) */
		LAYER *l = &s->l[i];

		if (layer_bare || (only_every && !for_all(s, l)))
			continue;
		if (l->id < DIALOG && (f = fly_of(s, l->id)))
		{
			if (!fly_under(f))
				fly_draw(f, out, width, height, by_gpu);
			continue;
		}
		if (l->moved)
		{
			there = *l;
			there.x = l->mx;
			there.y = l->my;
			there.gx += l->mx - l->x;
			there.gy += l->my - l->y;
			l = &there;
		}
		if (l->still > 0)
		{
			s->l[i].still--;
			if (l->wbw == l->bw && l->wbh == l->bh)
			{
				old[i] = *l;
				old[i].p = l->was;
				old[i].f = l->fwas;
				l = &old[i];
			}
		}
		one(s, l, out, width, height, l->id >= DIALOG || l->theme & 0x200, false);
	}
	/* those that go over the edge are above the others */
	for (above = 0; above < 2 * FLIES; above++)
		for (i = 0; i < FLIES; i++)
			if (flies[i].state == LEAVING && flies[i].how != WATER && flies[i].base == s->base && flies[i].above == above
			    && (!only_every || flies_for_all(s, &flies[i])))
				fly_draw(&flies[i], out, width, height, by_gpu);
	for (i = 0; i < s->overs; i++)
		one(s, &s->over[i], out, width, height, true, true);
	if (only_every)
		return;
	if (s->stray_used)
		one(s, &s->stray, out, width, height, true, true);
	if (s->lines_used)
		one(s, &s->lines, out, width, height, true, true);
}

/* ---- the same with the GPU: gpu.h ---- */

static uint32_t *notes, stamp;
static size_t notes_room;
static uint32_t *gpu_big;
static size_t gpu_big_room;
static int now_dots = 2;
static bool now_colour = true, by_gpu, step_ok;
static const uint32_t *gpu_out;                 /* the picture that the notes belong to */

/* room for what this picture alone needs: titles, parts of windows, blurred pictures */
static struct
{
	uint8_t *p;
	size_t size, used, wanted;
} heap;

static void *some(size_t n)
{
	void *p = heap.p + heap.used;

	n = (n + 255) & ~(size_t)255;
	heap.wanted += n;
	if (!heap.p || heap.used + n > heap.size)
	{
		step_ok = false;
		return NULL;
	}
	heap.used += n;
	return p;
}

static void go(int what, const STEP *o, void *a, void *b, void *c, void *d, void *e, void *f)
{
	void *const r[GPU_ROOMS - 1] = { a, b, c, d, e, f };

	if (step_ok && o->x1 < o->x2 && o->y1 < o->y2)
		step_ok = gpu->step(what, o, r, GPU_ROOMS - 1);
}

/* what the title bar has nothing of, or a colour of its own, ends below it */
static void plain(const LAYER *l, STEP o, uint32_t *out, int x1, int y1, int x2, int y2, int bar, int end, int base)
{
	int line = l->y + bar;

	o.x1 = x1;
	if (y1 < line)
	{
		o.x2 = x2 < end ? x2 : end;
		o.y1 = y1;
		o.y2 = y2 < line ? y2 : line;
		o.base = base;
		go(GPU_PLAIN, &o, out, l->p, l->f, notes, NULL, NULL);
		y1 = o.y2;
	}
	o.x2 = x2;
	o.y1 = y1;
	o.y2 = y2;
	o.base = 0;
	go(GPU_PLAIN, &o, out, l->p, l->f, notes, NULL, NULL);
}

static uint32_t rgb_of(const uint8_t *k) { return (uint32_t)k[0] << 16 | (uint32_t)k[1] << 8 | k[2]; }

static void gpu_glass(uint32_t base, const LAYER *l, const LIST *list, STEP o, uint32_t *out)
{
	int i, n = list ? list->n : 0, flags = l->flags;
	SEEPART *t = some((n + 1 + rings_of(base, l, NULL)) * sizeof(SEEPART));
	uint32_t *a = NULL, *b;
	uint8_t key[3];
	STEP s = o;

	if (!t)
		return;
	memcpy(key, l->key, 3);
	if (l->flags & GLASS_MOST)
		most(l, key);
	t[0] = (SEEPART){ 0, 0, 0, 0, l->opaque, l->flags, rgb_of(key) };
	for (i = 0; i < n; i++)
	{
		const PART *q = &list->p[i];

		t[i + 1] = (SEEPART){ l->gx + q->x, l->gy + q->y, q->w, q->h, q->opaque, q->flags, rgb_of(q->key) };
		flags |= q->opaque < 100 ? q->flags : 0;
	}
	o.parts = n + 1;
	o.rings = rings_of(base, l, t + n + 1);
	if (flags & GLASS_BLUR && o.x2 - o.x1 >= 8 && o.y2 - o.y1 >= 8)
	{
		o.soft = 1;
		o.bx = o.x1;
		o.by = o.y1;
		o.bpitch = (o.x2 - o.x1 + 3) / 4 + 1;
		o.bh = (o.y2 - o.y1 + 3) / 4 + 1;
		a = some((size_t)o.bpitch * o.bh * 4);
		b = some((size_t)o.bpitch * o.bh * 4);
		s = o;
		s.x1 = s.y1 = 0;
		s.x2 = s.bpitch;
		s.y2 = s.bh;
		go(GPU_SMALL, &s, out, a, NULL, NULL, NULL, NULL);
		for (i = 0; i < 2; i++)
		{
			go(GPU_ACROSS, &s, a, b, NULL, NULL, NULL, NULL);
			go(GPU_DOWN, &s, b, a, NULL, NULL, NULL, NULL);
		}
	}
	go(GPU_GLASS, &o, out, l->p, l->f, notes, t, a);
}

static void gpu_look(const LAYER *l, uint32_t *out, int width, int height, int top)
{
	STEP o, f;
	uint32_t *p;

	if (!look_of(l, width, height, top, &o))
		return;
	o.dots = now_dots;
	o.colour = now_colour;
	o.stamp = stamp;
	p = some((size_t)o.bpitch * o.bh * 4);
	f = o;
	f.x1 = f.y1 = 0;
	f.x2 = o.bpitch / 2;
	f.y2 = o.bh / 2;
	go(GPU_FINER, &f, out, notes, p, NULL, NULL, NULL);
	go(GPU_LENS, &o, out, p, notes, NULL, NULL, NULL);
}

static void gpu_one(const SCREEN *s, const LAYER *l, uint32_t *out, int width, int height, bool all_of_it, bool above)
{
	int x1 = l->x, y1 = l->y, x2 = l->x + l->w, y2 = l->y + l->h, top = all_of_it ? 0 : s->dy;
	int gx1, gy1, gx2, gy2, end, base = 0;
	const LIST *list = l->id > 0 && l->id < DIALOG && !above ? parts_of(s->base, l->id) : NULL;
	int bar = l->id > 0 && l->id < DIALOG && !above ? l->th : 0, i;
	FRAMED *f;
	STEP o;

	if (!l->p)
		return;
	memset(&o, 0, sizeof(o));
	o.width = width;
	o.height = height;
	o.lx = l->x;
	o.ly = l->y;
	o.lw = l->w;
	o.bw = l->bw;
	o.tint = l->tint;
	o.dots = now_dots;
	o.colour = now_colour;
	o.stamp = stamp;
	if (l->id > 0 && l->id < DIALOG && !above)
		gpu_look(l, out, width, height, top);
	end = l->tw < l->w ? l->x + l->tw : x2;
	if (bar && l->tint)
		base = base_light(l);
	if (bar && l->theme & 0xff && (f = frame_of(s, l)))
	{
		for (i = 0; i < STRIPS; i++)
		{
			LAYER *t = &f->at[i];

			*t = f->strip[i];
			t->x += l->x;
			t->y += l->y;
			gpu_one(s, t, out, width, height, all_of_it, true);
		}
		x1 = l->x + f->x1;
		y1 = l->y + f->y1;
		x2 = l->x + f->x2;
		y2 = l->y + f->y2;
		bar = base = 0;
		end = x2;
	}
	if (y1 < top) y1 = top;
	if (x1 < 0) x1 = 0;
	if (y1 < 0) y1 = 0;
	if (x2 > width) x2 = width;
	if (y2 > height) y2 = height;
	if ((l->opaque < 100 || list) && l->gw > 0 && l->gh > 0 && l->id > 0)
	{
		gx1 = l->gx > x1 ? l->gx : x1;
		gy1 = l->gy > y1 ? l->gy : y1;
		gx2 = l->gx + l->gw < x2 ? l->gx + l->gw : x2;
		gy2 = l->gy + l->gh < y2 ? l->gy + l->gh : y2;
		if (gx1 < gx2 && gy1 < gy2)
		{
			o.x1 = gx1;
			o.y1 = gy1;
			o.x2 = gx2;
			o.y2 = gy2;
			gpu_glass(s->base, l, list, o, out);
			plain(l, o, out, x1, y1, x2, gy1, bar, end, base);
			plain(l, o, out, x1, gy1, gx1, gy2, bar, end, base);
			plain(l, o, out, gx2, gy1, x2, gy2, bar, end, base);
			plain(l, o, out, x1, gy2, x2, y2, bar, end, base);
			return;
		}
	}
	plain(l, o, out, x1, y1, x2, y2, bar, end, base);
}

/* false: it could not, and nothing has happened */
static bool gpu_compose(SCREEN *s, uint32_t *out, int width, int height)
{
	size_t n = (size_t)width * height;

	if (width < 4 || height < 4)
		return false;
	if (n > notes_room)
	{
		gpu_drop(notes);
		notes = gpu_room(n * NOTE * 4);
		notes_room = notes ? n : 0;
		if (!notes)
			return false;
		memset(notes, 0, n * NOTE * 4);
	}
	if (heap.wanted > heap.size || !heap.p)
	{
		gpu_drop(heap.p);
		heap.size = heap.wanted + heap.wanted / 2 + (8 << 20);
		heap.p = gpu_room(heap.size);
		if (!heap.p)
			heap.size = 0;
	}
	heap.used = heap.wanted = 0;
	if (++stamp == 0)
	{
		memset(notes, 0, notes_room * NOTE * 4);
		stamp = 1;
	}
	step_ok = heap.p != NULL;
	gpu->begin();
	put_together(s, out, width, height, gpu_one, true);
	if (!step_ok)
	{
		gpu->begin();                   /* (forgets the steps) */
		return false;
	}
	return gpu->finish();
}

static uint32_t *gpu_letters(uint32_t *out, int width, int height, int down, int dots, bool colour)
{
	size_t n = (size_t)width * height;
	STEP o;

	if (dots < 2 && !colour)
		return NULL;
	memset(&o, 0, sizeof(o));
	o.x2 = o.width = width;
	o.y2 = o.height = height;
	o.down = down;
	o.stamp = stamp;
	step_ok = true;
	gpu->begin();
	if (dots < 2)
	{
		go(GPU_ONCE, &o, out, notes, NULL, NULL, NULL, NULL);
		if (step_ok)
			gpu->finish();
		return NULL;
	}
	if (n > gpu_big_room)
	{
		gpu_drop(gpu_big);
		gpu_big = gpu_room(n * 16);
		gpu_big_room = gpu_big ? n : 0;
		if (!gpu_big)
			return NULL;
	}
	go(GPU_TWICE, &o, out, notes, gpu_big, NULL, NULL, NULL);
	return step_ok && gpu->finish() ? gpu_big : NULL;
}

void layer_dots(int dots, bool colour)
{
	now_dots = dots;
	now_colour = colour;
}

static void compare(const char *what, const uint32_t *a, const uint32_t *b, int width, int height)
{
	static int bad, good;
	size_t i, n = (size_t)width * height, wrong = 0, first = 0;

	for (i = 0; i < n; i++)
		if (a[i] != b[i] && !wrong++)
			first = i;
	if (wrong && bad++ < 50)
		fprintf(stderr, "gpu: %s: %zu pixels of %d x %d differ, the first at %zu,%zu: %08x, not %08x\n",
		        what, wrong, width, height, first % width, first / width, a[first], b[first]);
	else if (!wrong && ++good % 100 == 0)
		fprintf(stderr, "gpu: %d pictures the same, %d not\n", good, bad);
}

uint64_t sum_of(const void *p, size_t n, uint64_t seed)
{
	static const uint64_t k = 0x9e3779b97f4a7c15u;
	uint64_t a[4] = { seed, seed ^ 0x243f6a8885a308d3u, seed + k, ~seed }, v[4], last = 0;
	const uint8_t *b = p;
	int i;

	for (; n >= 32; n -= 32, b += 32)
	{
		memcpy(v, b, 32);
		for (i = 0; i < 4; i++)
			a[i] = ((a[i] ^ v[i]) * k) ^ (a[i] >> 29);
	}
	for (; n >= 8; n -= 8, b += 8)
	{
		memcpy(v, b, 8);
		a[0] = ((a[0] ^ v[0]) * k) ^ (a[0] >> 29);
	}
	memcpy(&last, b, n);
	a[1] = (a[1] ^ last ^ n) * k;
	for (i = 1; i < 4; i++)
		a[0] = ((a[0] ^ a[i]) * k) ^ (a[0] >> 31);
	return a[0];
}

static bool marked;                             /* the last picture had places for a live one */

static uint64_t layer_one(const LAYER *l, uint64_t n)
{
	return l->p && l->bw > 0 && l->h > 0 ? sum_of(l->p, (size_t)l->bw * (l->h < l->bh ? l->h : l->bh) * 4, n) : n;
}

bool layer_sum(uint32_t base, uint64_t *sum)
{
	const SCREEN *s = find(base);
	uint64_t n = *sum;
	int i, k;

	if (marked)
		return false;
	for (i = 0; i < RINGED; i++)
		for (k = 0; ringed[i].base == base && k < ringed[i].n; k++)
			if (ringed[i].t[k] != STILL)
				return false;
	n = sum_of(&told, sizeof(told), n);
	for (i = 0; i < FLIES; i++)
		if (flies[i].state && flies[i].base == base)
			return false;
	for (i = 0; i < WAVED; i++)
		if (waves[i].base == base)
			return false;
	if (!s)
		return true;
	for (i = 0; i < s->n; i++)
		if (s->l[i].moved || s->l[i].still > 0)
			return false;
	n = sum_of(s, sizeof(*s), n);
	for (i = 0; i < s->n; i++)
		n = layer_one(&s->l[i], n);
	for (i = 0; i < s->overs; i++)
		n = layer_one(&s->over[i], n);
	if (s->stray_used)
		n = layer_one(&s->stray, n);
	if (s->lines_used)
		n = layer_one(&s->lines, n);
	*sum = n;
	return true;
}

void layer_compose(uint32_t base, uint32_t *out, int width, int height)
{
	SCREEN *s = find(base);
	int i;

	shown = base;
	letters = 0;
	by_gpu = marked = false;
	small_under(out, width, height, base);
	if (!s)
		return;
	{
		/* one live picture for a screen; without one the marks are only colours */
		size_t i, n = (size_t)width * height;
		int live = -1;
		LAYER *l;

		l = s->icons ? desk_icons(s, out, width, height) : NULL;
		desk_now = l != NULL;
		if (l)
			desk_l = *l;
		for (i = 0; i < n; i += 7)
			if (out[i] >> 28 == 0xe)
			{
				live = out[i] >> 24 & 15;
				break;
			}
		marked = live >= 0;
		live_pic = live >= 0 ? live_background(live, width, height, &live_w, &live_h) : NULL;
		if (!live_pic)
			for (i = 0; i < n; i++)
				out[i] |= 0xff000000u;
	}
	fly_on(s, out, width, height);
	/* if the program does not want a window there: back after a moment */
	for (i = 0; i < s->n; i++)
		if (s->l[i].moved > 1 && ++s->l[i].moved > 45)
			s->l[i].moved = 0;
	if (gpu && gpu_check && !gpu_stop)
	{
		static uint32_t *twin;
		size_t n = (size_t)width * height * 4;

		twin = realloc(twin, n);
		memcpy(twin, out, n);
		by_gpu = gpu_compose(s, twin, width, height);
		put_together(s, out, width, height, one, false);
		if (by_gpu)
			compare("windows", twin, out, width, height);
		else
			fprintf(stderr, "gpu: it could not (%zu)\n", heap.wanted);
	}
	else if (gpu && !gpu_stop && gpu_compose(s, out, width, height))
	{
		by_gpu = true;
	}
	else
	{
		put_together(s, out, width, height, one, false);
	}
	gpu_out = out;
}

uint32_t *layer_fine(uint32_t *out, int width, int height, int down, int dots, bool colour)
{
	uint32_t *big, *twin;
	size_t n = (size_t)width * height * 4;

	if (!by_gpu || out != gpu_out || dots != now_dots || colour != now_colour)
		return finer_letters(out, width, height, down, dots, colour);
	if (!gpu_check)
		return gpu_letters(out, width, height, down, dots, colour);
	twin = malloc(n);
	memcpy(twin, out, n);
	big = finer_letters(twin, width, height, down, dots, colour);
	if (letters)
	{
		uint32_t *b = gpu_letters(out, width, height, down, dots, colour);

		if (b && big)
			compare("letters", b, big, width * 2, height * 2);
		else
			compare("letters", out, twin, width, height);
	}
	memcpy(out, twin, n);
	free(twin);
	return big;
}

bool layer_every(uint32_t base)
{
	const SCREEN *s = find(base);
	int i;

	for (i = 0; s && i < s->n; i++)
		if (s->l[i].theme & EVERY)
			return true;
	return false;
}

bool layer_every_at(uint32_t base, int x, int y)
{
	const SCREEN *s = find(base);
	int i;

	for (i = 0; s && i < s->n + s->overs; i++)
	{
		const LAYER *l = i < s->n ? &s->l[i] : &s->over[i - s->n];

		if (l->p && x >= l->x && y >= l->y && x < l->x + l->w && y < l->y + l->h && (i >= s->n || for_all(s, l)))
			return true;
	}
	return false;
}

void layer_compose_every(uint32_t base, uint32_t *out, int width, int height)
{
	SCREEN *s = find(base);
	uint32_t was = shown;

	if (!s)
		return;
	only_every = true;
	letters = 0;
	by_gpu = false;
	desk_now = false;
	live_pic = NULL;
	fly_on(s, out, width, height);
	if (gpu && !gpu_stop && gpu_compose(s, out, width, height))
		by_gpu = true;
	else
		put_together(s, out, width, height, one, false);
	gpu_out = out;
	only_every = false;
	shown = was;
}

const LAYER *layer_nth(uint32_t base, int i)
{
	const SCREEN *s = find(base);

	return s && i >= 0 && i < s->n ? &s->l[i] : NULL;
}

const LAYER *layer_window(uint32_t base, int id)
{
	const SCREEN *s = find(base);
	int i;

	for (i = 0; s && i < s->n; i++)
		if (s->l[i].id == id)
			return &s->l[i];
	return NULL;
}

/* a pixel of a strip, without what is finer; 0: more than half of it is not covered */
static uint32_t strip_pixel(const LAYER *t, int x, int y)
{
	size_t at = (size_t)y * t->bw + x;
	const uint8_t *p = t->p + at * 4;
	const CELL *f = &t->f[at];
	int i, k, sum = 0, many = 0, c[3] = { 0, 0, 0 };

	if (p[0] == 0)
		return 0xff000000u | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
	if (p[0] != L_FINE)
		return 0;
	if (f->fg >> 24 != 1)                   /* a letter */
	{
		for (i = 0; i < 12; i++)
			sum += f->c[i / 6][i % 6];
		return 0xff000000u | mix(f->bg & 0xffffff, f->fg & 0xffffff, sum / 3);
	}
	for (i = 0; i < 4; i++)
	{
		many = f->fg >> (18 - 6 * i) & 63;
		sum += many;
		for (k = 0; k < 3; k++)
			c[k] += f->c[i >> 1][(i & 1) * 3 + k] * many;
	}
	if (sum < 126)
		return 0;
	return 0xff000000u | (uint32_t)(c[0] / sum) << 16 | (uint32_t)(c[1] / sum) << 8 | (uint32_t)(c[2] / sum);
}

static bool near(uint32_t v, const uint8_t *key)
{
	return abs((int)(v >> 16 & 255) - key[0]) < 3 && abs((int)(v >> 8 & 255) - key[1]) < 3 && abs((int)(v & 255) - key[2]) < 3;
}

/* a pixel of a window that is glass, for a small picture of it: the highest byte is how solid it is there */
static uint32_t glass_pixel(const LAYER *l, const uint8_t *p, size_t at, const PART *t)
{
	uint32_t v = (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3], r = 0;
	int part = t->opaque * 255 / 100, a, i;

	if (t->flags & GLASS_ALL && !L_SEE(p[0]))
		return (uint32_t)(part ? part : 1) << 24 | v;
	if (p[0] == L_FINE)             /* a letter, or none: so much of it is ink */
	{
		const CELL *f = &l->f[at];
		int ink = 0;

		if (f->fg >> 24 == 1 || NOTHING(f->bg) || !near(f->bg, t->key))
			return 0xff000000u | v;
		for (i = 0; i < 12; i++)
			ink += f->c[i / 6][i % 6];
		ink = ink / 3 > 255 ? 255 : ink / 3;
		a = part + (255 - part) * ink / 255;
		return (uint32_t)(a ? a : 1) << 24 | mix(f->bg & 0xffffff, f->fg & 0xffffff, a ? ink * 255 / a > 256 ? 256 : ink * 255 / a : 0);
	}
	if (L_SEE(p[0]))                /* 3D: its colour is there as much as it covers */
	{
		int left = 250 - (p[0] - 2);

		a = part * left / 250 + 255 * (250 - left) / 250;
		a = a ? a : 1;
		for (i = 0; i < 3; i++)
		{
			int c = (p[1 + i] * 255 + t->key[i] * left * part / 250) / a;

			r = r << 8 | (uint32_t)(c > 255 ? 255 : c);
		}
		return (uint32_t)a << 24 | r;
	}
	return (uint32_t)(near(v, t->key) ? part ? part : 1 : 255) << 24 | v;
}

/* a window alone, as one sees it: the highest byte is how solid it is, 0 where it is not */
void layer_seen(uint32_t base, const LAYER *l, uint32_t *d)
{
	const LIST *list = l->id > 0 && l->id < DIALOG ? parts_of(base, l->id) : NULL;
	bool see = l->opaque < 100;
	PART own;
	const SCREEN *s = find(base);
	FRAMED *f = s && l->th && (l->theme & 0xff) ? frame_of(s, l) : NULL;
	int i, x, y;

	own.opaque = l->opaque;
	own.flags = l->flags;
	memcpy(own.key, l->key, 3);
	if (l->flags & GLASS_MOST)
		most(l, own.key);
	for (i = 0; list && i < list->n; i++)
		see = see || list->p[i].opaque < 100;
	for (y = 0; y < l->h; y++)
	{
		const uint8_t *p = l->p + (size_t)y * l->bw * 4;

		for (x = 0; x < l->w; x++, p += 4)
		{
			const PART *t = &own;

			if (p[0] >= L_INVERT || (y < l->th && l->tw > 0 && x >= l->tw))
			{
				d[(size_t)y * l->w + x] = 0;
				continue;
			}
			/* only inside: the frame is solid */
			if (see && x >= l->gx - l->x && x < l->gx - l->x + l->gw && y >= l->gy - l->y && y < l->gy - l->y + l->gh)
			{
				for (i = list ? list->n - 1 : -1; i >= 0; i--)
				{
					const PART *q = &list->p[i];
					int qx = l->gx - l->x + q->x, qy = l->gy - l->y + q->y;

					if (x >= qx && x < qx + q->w && y >= qy && y < qy + q->h)
						break;
				}
				if (i >= 0)
					t = &list->p[i];
				if (t->opaque < 100)
				{
					d[(size_t)y * l->w + x] = glass_pixel(l, p, (size_t)y * l->bw + x, t);
					continue;
				}
			}
			d[(size_t)y * l->w + x] = 0xff000000u | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
		}
	}
	for (i = 0; f && i < STRIPS; i++)
	{
		const LAYER *t = &f->strip[i];

		for (y = 0; t->p && y < t->h; y++)
			for (x = 0; x < t->w; x++)
				if (x + t->x >= 0 && y + t->y >= 0 && x + t->x < l->w && y + t->y < l->h)
					d[(size_t)(y + t->y) * l->w + x + t->x] = strip_pixel(t, x, y);
	}
}

/* is there a window or a menu? */
bool layer_covers(uint32_t base, int x, int y)
{
	const SCREEN *s = find(base);
	int i;

	for (i = 0; s && i < s->n + s->overs; i++)
	{
		const LAYER *l = i < s->n ? &s->l[i] : &s->over[i - s->n];

		if (l->p && x >= l->x && y >= l->y && x < l->x + l->w && y < l->y + l->h)
			return true;
	}
	return s && y < s->dy;          /* the menu bar */
}

/* the one that the programs are on that get the mouse */
void layer_active(uint32_t base)
{
	shown = base;
}

void layer_reset(void)
{
	int i;

	for (i = 0; i < screens; i++)
		if (screen[i])
			all(screen[i]->base, 0, -1, 0);
	memset(looks, 0, sizeof(looks));
	running = 0;
}
