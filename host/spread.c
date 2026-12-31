/*
 * spread.c - all windows, or all workspaces, side by side: one is chosen with the mouse
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The AES gives a list and asks now and then what has become of it (native feature 47).
 * Meanwhile the mouse and the keyboard are ours: the machine sees nothing of them, and
 * its programs go on working.
 */
#include <time.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "macvdi.h"
#include "layer.h"
#include "small.h"
#include "spread.h"
#include "crew.h"

enum { MV_SPREAD = 47 };        /* 1, list, count, font, 0 or x, y, w, h of an icon: begin; 2: what is it? */
                                /* 0 not yet, -1 nothing, or the number of the entry from 1 */
enum { MOST = 10000, ENTRY = 32, MOVE = 14, GAP = 14, LABEL = 22 };

typedef struct
{
	int number, id;                 /* workspace; window, or -1: all of the workspace */
	uint32_t base;
	int width, height, planes;      /* its screen */
	char name[100];
	int x, y, w, h;                 /* the window there */
	int tx, ty, tw, th;             /* the tile, in the picture's pixels */
	uint32_t *p;                    /* its picture as it was last, w x h */
	bool good;
} TILE;

static TILE tile[MOST];
static int tiles;
static _Atomic bool on;
static int result;                      /* for the AES */
static int frame;                       /* sixtieths of a second since it began */
static int64_t asked;                   /* when the AES has asked last */
#define FORGOTTEN (clock_ns() - asked > 4000000000LL)
static int64_t began, sinks;            /* when that was; since when the panel goes */
static int over = -1;
static double fx, fy;
static _Atomic bool own_arrow;                  /* the Mac shows the pointer itself: then it is never late */

/*
 * The panel: a quarter of the display at most, with all workspaces, which go on.  It jumps out
 * of an icon and goes back into it
 */
enum { POP = 20, SINK = 10 };           /* pictures */
static struct
{
	bool on;
	int ix, iy, iw, ih;             /* the icon, in the pixels of the workspace */
	int x, y, w, h;                 /* where it is, in those of the display */
	int sink;                       /* it goes: so many pictures are left */
	int next;                       /* the tile that gets a new picture next */
	int pop;                        /* pictures until it is there */
	int64_t end, took;              /* when its inside was drawn last, and how long that took, in ns */
	int over;                       /* which one was marked then; -2: draw it again in any case */
	uint32_t *p, *out;
	size_t room, room2;
} panel;

/*
 * Alternate-Tab: a panel in the middle, for as long as Alternate is held.  Tab goes on, with
 * Shift back; then the picture that was chosen becomes that window
 */
static struct
{
	bool on, alt, shift;
	int tabs;                       /* so often until the AES had the list */
	double x, y;                    /* the mouse as it was: only one that moves counts */
	int gone;                       /* the entry that flies to its window, or -1 */
} tasks;

static int64_t clock_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int sixtieths(int64_t since)
{
	return 1 + (int)((clock_ns() - since) * 60 / 1000000000);
}

/* what moves goes by the clock: with much to draw there are fewer pictures, but it does not take longer */
static void step(void)
{
	int n;

	if (!began)
		began = clock_ns();
	n = sixtieths(began);
	frame = n > frame ? n : frame + 1;
}

static void leave(int what)
{
	int i;

	for (i = 0; i < tiles; i++)
		free(tile[i].p);
	memset(tile, 0, sizeof(tile));
	tiles = 0;
	on = false;
	panel.sink = 0;
	panel.on = false;
	tasks.on = false;
	tasks.tabs = 0;
	result = what;
}

void spread_arrow(bool mac)
{
	own_arrow = mac;
}

void spread_reset(void)
{
	leave(-1);
}

bool spread_on(void)
{
	return on;
}

bool spread_panel(void)
{
	return panel.on;
}

/* it is over; a panel is seen for a moment longer */
static void done(int what)
{
	if (!panel.on)
	{
		leave(what);
		return;
	}
	on = false;
	result = what;
	tasks.tabs = 0;
	tasks.gone = what > 0 ? what - 1 : -1;
	panel.sink = SINK;
	sinks = clock_ns();
}

/* the next one that is marked: so many further */
static void further(int by)
{
	if (tiles > 0)
		over = ((over + by) % tiles + tiles) % tiles;
}

static void read_name(char *d, int most, uint32_t addr)
{
	const uint8_t *p = addr ? small_memory(addr, most) : NULL;
	int i;

	for (i = 0; p && i < most - 1 && p[i]; i++)
		d[i] = (char)p[i];
	d[i] = 0;
	while (*d == ' ')
		memmove(d, d + 1, strlen(d));
	for (i = (int)strlen(d); i > 0 && d[i - 1] == ' '; )
		d[--i] = 0;
}

bool spread_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t list;
	int i, n, tabs = tasks.tabs;

	if (what != MV_SPREAD)
		return false;
	*ret = 0;
	if (STMemory_ReadLong(stack) == 2)
	{
		asked = clock_ns();
		*ret = on ? 0 : (uint32_t)result;
		return true;
	}
	leave(-1);
	list = STMemory_ReadLong(stack + 4);
	n = (int)STMemory_ReadLong(stack + 8);
	if (STMemory_ReadLong(stack) != 1 || n <= 0 || !small_memory(list, (int64_t)(n > MOST ? MOST : n) * ENTRY))
		return true;
	small_font(STMemory_ReadLong(stack + 12));
	panel.iw = (int)STMemory_ReadLong(stack + 24);
	panel.ih = (int)STMemory_ReadLong(stack + 28);
	panel.ix = (int)STMemory_ReadLong(stack + 16);
	panel.iy = (int)STMemory_ReadLong(stack + 20);
	for (i = 0; i < n && i < MOST; i++, list += ENTRY)
	{
		TILE *t = &tile[i];
		uint32_t v;

		t->number = (int)STMemory_ReadLong(list);
		t->id = (int)STMemory_ReadLong(list + 4);
		t->base = STMemory_ReadLong(list + 8);
		v = STMemory_ReadLong(list + 12);
		t->width = (int)(v >> 16);
		t->height = (int)(v & 0xffff);
		t->planes = (int)STMemory_ReadLong(list + 16);
		read_name(t->name, sizeof(t->name), STMemory_ReadLong(list + 20));
		v = STMemory_ReadLong(list + 24);
		t->x = (int16_t)(v >> 16);
		t->y = (int16_t)v;
		v = STMemory_ReadLong(list + 28);
		t->w = (int)(v >> 16);
		t->h = (int)(v & 0xffff);
		if (t->id < 0)
		{
			t->x = t->y = 0;
			t->w = t->width;
			t->h = t->planes < 16 && t->width > 400 && t->height <= 256 ? 2 * t->height : t->height;
		}
		if (t->w < 1 || t->h < 1 || t->w > 8192 || t->h > 8192)
			t->w = t->h = 16;
	}
	tiles = i;
	frame = 0;
	asked = clock_ns();
	began = 0;
	over = -1;
	on = true;
	panel.w = 0;
	panel.over = -2;
	panel.end = panel.took = 0;
	panel.pop = POP;
	tasks.on = panel.iw < 0;
	panel.on = tasks.on || (panel.iw > 0 && panel.ih > 0);
	if (tasks.on)
	{
		panel.pop = POP / 2;
		tasks.x = fx;
		tasks.y = fy;
		over = 0;
		further(tabs ? tabs : 1);
	}
	*ret = 1;
	return true;
}

/* ---- the pictures ---- */

/*
 * Rows of pixels, shared among the cores: on a display with many millions of them one core
 * would take so long that the mouse stumbles
 */
enum { ROWS = 24 };                     /* so many in one piece of work */
typedef struct { uint32_t *d; const uint32_t *s; int width, height; size_t to, from; bool solid; } ROWJOB;

static void rows_job(void *arg, int n)
{
	const ROWJOB *j = arg;
	int y, x;

	for (y = n * ROWS; y < (n + 1) * ROWS && y < j->height; y++)
	{
		const uint32_t *s = j->s + (size_t)y * j->from;
		uint32_t *d = j->d + (size_t)y * j->to;

		if (!j->solid)
			memcpy(d, s, (size_t)j->width * 4);
		else
			for (x = 0; x < j->width; x++)
				d[x] = 0xff000000u | s[x];
	}
}

/* all of a picture; solid: nothing in it is seen through */
void spread_rows(uint32_t *d, const uint32_t *s, size_t from, int w, int h, bool solid)
{
	ROWJOB j = { d, s, w, h, (size_t)w, from, solid };

	crew_for((h + ROWS - 1) / ROWS, rows_job, &j);
}

static void fresh(TILE *t)
{
	uint32_t *p;
	int w = t->w, h = t->h, rows = h;

	if (t->id < -1)
		return;                         /* a program without a window: only its name */
	if (t->id < 0)
	{
		if (t->planes >= 16)
		{
			if (!macvdi_other(t->base, w, h, t->planes, &p))
				return;
		}
		else if (!(p = small_last(t->number, &w, &h)))
			return;
		rows = h;
		if (t->planes < 16 && w > 400 && h <= 256)      /* 640x200: its pixels are twice as high as wide */
			h *= 2;
		if (!t->p || w != t->w || h != t->h)
		{
			free(t->p);
			t->p = malloc((size_t)w * h * 4);
			t->w = w;
			t->h = h;
		}
		if (t->p && rows == h)
			spread_rows(t->p, p, (size_t)w, w, h, true);
		for (rows = rows == h ? h : 0; t->p && rows < h; rows++)
			spread_rows(t->p + (size_t)rows * w, p + (size_t)(rows / 2) * w, (size_t)w, w, 1, true);
	}
	else
	{
		const LAYER *l = layer_window(t->base, t->id);

		if (!l || !l->p)
			return;                 /* it has been closed meanwhile */
		if (!t->p || l->w != t->w || l->h != t->h)
		{
			free(t->p);
			t->w = l->w;
			t->h = l->h;
			t->p = malloc((size_t)l->w * l->h * 4);
		}
		if (t->p)
			layer_seen(t->base, l, t->p);
	}
	t->good = t->p != NULL;
}

/* as many beside each other as makes them largest */
static void arrange(int width, int height, int dots)
{
	double best = 0;
	int c, i, cols = 1, rows, gap = GAP * dots, label = LABEL * dots, top = 24 * dots;

	for (c = 1; c <= tiles; c++)
	{
		double sum = 0;
		int cw = width / c - 2 * gap, ch;

		rows = (tiles + c - 1) / c;
		ch = (height - top) / rows - gap - label;
		if (cw < 8 || ch < 8)
			continue;
		for (i = 0; i < tiles; i++)
		{
			double sx = (double)cw / tile[i].w, sy = (double)ch / tile[i].h, s = sx < sy ? sx : sy;

			sum += s > dots ? dots : s;
		}
		if (sum > best * 1.02)
		{
			best = sum;
			cols = c;
		}
	}
	rows = (tiles + cols - 1) / cols;
	for (i = 0; i < tiles; i++)
	{
		TILE *t = &tile[i];
		int row = i / cols, in_row = row == rows - 1 ? tiles - row * cols : cols;
		int cw = width / cols, ch = (height - top) / rows, mw = cw - 2 * gap, mh = ch - gap - label;
		double s, sy;

		if (mw < 8) mw = 8;
		if (mh < 8) mh = 8;
		s = (double)mw / t->w;
		sy = (double)mh / t->h;
		if (sy < s) s = sy;
		if (s > dots) s = dots;
		t->tw = (int)(t->w * s) > 0 ? (int)(t->w * s) : 1;
		t->th = (int)(t->h * s) > 0 ? (int)(t->h * s) : 1;
		t->tx = (width - in_row * cw) / 2 + (i % cols) * cw + (cw - t->tw) / 2;
		t->ty = top + row * ch + (ch - label - t->th) / 2;
	}
}

/* t into the rectangle; fast: while it moves */
typedef struct { const TILE *t; uint32_t *d; int width, height, x, y, w, h, n; } PUTJOB;

static void put_job(void *arg, int part)
{
	const PUTJOB *j = arg;
	const TILE *t = j->t;
	int i = part * ROWS, end = i + ROWS < j->h ? i + ROWS : j->h, k, a, b, n = j->n, w = j->w, h = j->h;

	if (i < -j->y)
		i = -j->y;
	for (; i < end && j->y + i < j->height; i++)
		for (k = j->x < 0 ? -j->x : 0; k < w && j->x + k < j->width; k++)
		{
			uint32_t r = 0, g = 0, bl = 0, c, f, *to;
			uint32_t seen = 0, solid = 0;

			for (a = 0; a < n; a++)
			{
				const uint32_t *s = t->p + (size_t)(((int64_t)(i * n + a) * t->h) / ((int64_t)h * n)) * t->w;

				for (b = 0; b < n; b++)
				{
					c = s[((int64_t)(k * n + b) * t->w) / ((int64_t)w * n)];
					if (!(c >> 24))
						continue;
					f = c >> 24;            /* (glass is less than 255) */
					seen++;
					solid += f;
					r += (c >> 16 & 255) * f;
					g += (c >> 8 & 255) * f;
					bl += (c & 255) * f;
				}
			}
			if (!seen)
				continue;
			to = &j->d[(size_t)(j->y + i) * j->width + j->x + k];
			c = *to;
			f = 255 * seen;
			a = (int)(f - solid);
			*to = 0xff000000u | (r + (c >> 16 & 255) * a) / f << 16 | (g + (c >> 8 & 255) * a) / f << 8 | (bl + (c & 255) * a) / f;
		}
}

static void put(const TILE *t, uint32_t *d, int width, int height, int x, int y, int w, int h, bool fast)
{
	PUTJOB j = { t, d, width, height, x, y, w, h, fast ? 1 : t->w > w * 2 ? 4 : t->w > w ? 3 : 1 };

	crew_for((h + ROWS - 1) / ROWS, put_job, &j);
}

/* not a window with a tab, or round corners: a line around it would be beside it */
static bool is_box(const TILE *t)
{
	return !t->good || (t->p[0] >> 24 && t->p[t->w - 1] >> 24);
}

static void outline(int x, int y, int w, int h, int thick, uint32_t c)
{
	small_box(x - thick, y - thick, w + 2 * thick, thick, c);
	small_box(x - thick, y + h, w + 2 * thick, thick, c);
	small_box(x - thick, y, thick, h, c);
	small_box(x + w, y, thick, h, c);
}

/* the desktop below them, darker: a part of the picture, or all of it */
typedef struct { const uint32_t *desk; uint32_t *d; int w, width, dots, dark, x1, y1, x2, y2; } DARKJOB;

static void dark_job(void *arg, int part)
{
	const DARKJOB *j = arg;
	int y = j->y1 + part * ROWS, end = y + ROWS < j->y2 ? y + ROWS : j->y2, x, dots = j->dots, dark = j->dark;

	for (; y < end; y++)
	{
		const uint32_t *s = j->desk + (size_t)(y / dots) * j->w;
		uint32_t *d = j->d + (size_t)y * j->width;

		for (x = j->x1; x < j->x2; x++)
		{
			uint32_t c = s[x / dots];

			d[x] = 0xff000000u | ((c & 0xff00ff) * dark >> 8 & 0xff00ff) | ((c & 0xff00) * dark >> 8 & 0xff00);
		}
	}
}

enum { DARK = 106 };                    /* of 256, when all are in their places */
static struct { uint32_t *desk, *keep, *out; size_t room; int w, width, height, dots; } all;

static void ground(int x, int y, int w, int h, int dark)
{
	DARKJOB j = { all.desk, all.keep, all.w, all.width, all.dots, dark, x < 0 ? 0 : x, y < 0 ? 0 : y,
	              x + w > all.width ? all.width : x + w, y + h > all.height ? all.height : y + h };

	if (j.x1 < j.x2 && j.y1 < j.y2)
		crew_for((j.y2 - j.y1 + ROWS - 1) / ROWS, dark_job, &j);
}

/* one of them in its place, with its name; picture: not only the line around it and the name */
static void one_of_all(const TILE *t, bool chosen, bool picture)
{
	int dots = all.dots, most = (t->tw / dots + 16) / 8, x, y, n;
	char s[100];

	snprintf(s, sizeof(s), "%.*s", most < 99 ? most : 99, t->name);
	n = (int)strlen(s) * 8;
	x = (t->tx + t->tw / 2) / dots - n / 2;
	y = (t->ty + t->th) / dots + 5;
	if (picture)
	{
		ground(t->tx - 4 * dots, t->ty - 4 * dots, t->tw + 8 * dots, t->th + 8 * dots, DARK);
		small_canvas(all.keep, all.width, all.height, 1);
		if (t->good)
			put(t, all.keep, all.width, all.height, t->tx, t->ty, t->tw, t->th, false);
		else
			small_box(t->tx, t->ty, t->tw, t->th, 0xff202020);
	}
	else
	{
		ground(t->tx - 4 * dots, t->ty - 4 * dots, t->tw + 8 * dots, 4 * dots, DARK);
		ground(t->tx - 4 * dots, t->ty + t->th, t->tw + 8 * dots, 4 * dots, DARK);
		ground(t->tx - 4 * dots, t->ty, 4 * dots, t->th, DARK);
		ground(t->tx + t->tw, t->ty, 4 * dots, t->th, DARK);
	}
	ground((x - 4) * dots, (y - 1) * dots, (n + 8) * dots, 18 * dots, DARK);
	small_canvas(all.keep, all.width, all.height, 1);
	if (chosen || is_box(t))
		outline(t->tx, t->ty, t->tw, t->th, chosen ? 3 * dots : dots, chosen ? 0xff4a90ff : 0xff000000);
	small_canvas(all.keep, all.width, all.height, dots);
	if (chosen)
		small_box(x - 4, y - 1, n + 8, 18, 0xff4a90ff);
	else
		small_text(x + 1, y + 1, s, 0xff000000);
	small_text(x, y, s, 0xffffffff);
	small_canvas(all.keep, all.width, all.height, 1);
}

bool spread_desk(void)
{
	return on && !panel.on && frame == 0;
}

/*
 * They fly to their places; then only what is another one is drawn again: the window that has a new picture,
 * and those that the mouse comes to and leaves.  same: there is nothing new in it
 */
uint32_t *spread_picture(const uint32_t *desk, int w, int h, int dots, bool *same)
{
	static int was, drawn;
	int width = w * dots, height = h * dots, i, now = -1, one = -1;
	size_t n = (size_t)width * height;
	int64_t t0 = clock_ns();
	double part;

	*same = false;
	if (!on || FORGOTTEN)                   /* the AES has forgotten it */
	{
		leave(-1);
		return NULL;
	}
	if (desk)
	{
		if (n > all.room)
		{
			free(all.desk);
			free(all.keep);
			free(all.out);
			all.desk = malloc(n * 4);
			all.keep = malloc(n * 4);
			all.out = malloc(n * 4);
			all.room = all.desk && all.keep && all.out ? n : 0;
		}
		if (all.room)
			spread_rows(all.desk, desk, (size_t)w, w, h, false);
		all.w = w;
		all.width = width;
		all.height = height;
		all.dots = dots;
		for (i = 0; i < tiles; i++)
			fresh(&tile[i]);
		arrange(width, height, dots);
		drawn = 0;
	}
	if (!all.room || all.width != width || all.height != height || all.dots != dots)
	{
		leave(-1);
		return NULL;
	}
	step();
	for (i = 0; i < tiles; i++)
	{
		const TILE *t = &tile[i];

		if (fx * width >= t->tx && fy * height >= t->ty && fx * width < t->tx + t->tw
		    && fy * height < t->ty + t->th + LABEL * dots)
			now = i;
	}
	over = now;
	if (frame < MOVE)
	{
		part = (double)frame / MOVE;
		part = 1 - (1 - part) * (1 - part) * (1 - part);
		ground(0, 0, width, height, 256 - (int)((256 - DARK) * part));
		small_canvas(all.keep, width, height, 1);
		for (i = 0; i < tiles; i++)     /* from where it is */
		{
			const TILE *t = &tile[i];
			int tx = (int)(t->x * dots + (t->tx - t->x * dots) * part), ty = (int)(t->y * dots + (t->ty - t->y * dots) * part);
			int tw = (int)(t->w * dots + (t->tw - t->w * dots) * part), th = (int)(t->h * dots + (t->th - t->h * dots) * part);

			if (t->good)
				put(t, all.keep, width, height, tx, ty, tw, th, true);
			else
				small_box(tx, ty, tw, th, 0xff202020);
		}
	}
	else if (!drawn)
	{
		ground(0, 0, width, height, DARK);
		for (i = 0; i < tiles; i++)
			one_of_all(&tile[i], i == now, true);
		drawn = 1;
		was = now;
		panel.end = clock_ns();
		panel.took = 0;
	}
	else
	{
		/* one after the other gets a new picture, in a quarter of the time at most */
		if (tiles && t0 - panel.end > 3 * panel.took)
		{
			one = panel.next++ % tiles;
			fresh(&tile[one]);
		}
		if (was != now && was >= 0 && was < tiles)
			one_of_all(&tile[was], false, false);
		if (was != now && now >= 0)
			one_of_all(&tile[now], true, false);
		if (one >= 0)
		{
			one_of_all(&tile[one], one == now, true);
			panel.end = clock_ns();
			panel.took = panel.end - t0;
		}
		*same = own_arrow && one < 0 && was == now;
		was = now;
	}
	if (own_arrow)
		return all.keep;
	spread_rows(all.out, all.keep, (size_t)width, width, height, false);
	macvdi_arrow(all.out, width, height, dots, (int)(fx * w), (int)(fy * h));
	return all.out;
}

/* ---- the panel ---- */

static void frosted(uint32_t *d, int w, int h, int dots, uint32_t colour)
{
	int r = 16 * dots, x, y;

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
		{
			int cx = x < r ? r - x : x >= w - r ? x - (w - r - 1) : 0;
			int cy = y < r ? r - y : y >= h - r ? y - (h - r - 1) : 0;
			int far = cx && cy ? cx * cx + cy * cy : 0;
			uint32_t v = colour;                    /* how solid it is, and its colour */

			if (far > r * r)
				v = 0;
			else if (far > (r - dots) * (r - dots) || x < dots || y < dots || x >= w - dots || y >= h - dots)
				v = 0xf08494a8;
			d[(size_t)y * w + x] = v;
		}
}

/* how the panel is divided: the best number of columns for a quarter of the display */
static void lay_out(int w, int h, int dots)
{
	int gap = 12 * dots, label = 20 * dots, best = 0, cols = 1, c, i, tw = 0, th = 0, rows, cx, cy;
	double ratio = (double)h / w;           /* (what most of them look like) */

	for (c = 1; c <= tiles; c++)
	{
		int r = (tiles + c - 1) / c, most = (w * 11 / 20 - gap) / c - gap, high = (h * 11 / 20 - gap) / r - gap - label;

		if (high < most * ratio)
			most = (int)(high / ratio);
		if (most > w * 3 / 10)          /* two or one: no need for all of the room */
			most = w * 3 / 10;
		if (most > best)
		{
			best = most;
			cols = c;
		}
	}
	tw = best < 40 * dots ? 40 * dots : best;
	th = (int)(tw * ratio);
	rows = (tiles + cols - 1) / cols;
	panel.w = cols * (tw + gap) + gap;
	panel.h = rows * (th + label + gap) + gap;
	/* beside the icon, where there is room */
	cx = (panel.ix + panel.iw / 2) * dots;
	cy = (panel.iy + panel.ih / 2) * dots;
	panel.x = cx > w / 2 ? panel.ix * dots - panel.w - 14 * dots : (panel.ix + panel.iw + 14) * dots;
	panel.y = cy - panel.h / 2;
	if (tasks.on)
	{
		panel.x = (w - panel.w) / 2;
		panel.y = (h - panel.h) / 2;
		panel.ix = w / 2 / dots;
		panel.iy = h / 2 / dots;
		panel.iw = panel.ih = 0;
	}
	if (panel.x + panel.w > w - 8 * dots) panel.x = w - 8 * dots - panel.w;
	if (panel.x < 8 * dots) panel.x = 8 * dots;
	if (panel.y + panel.h > h - 8 * dots) panel.y = h - 8 * dots - panel.h;
	if (panel.y < 28 * dots) panel.y = 28 * dots;
	for (i = 0; i < tiles; i++)
	{
		TILE *t = &tile[i];
		double sx = (double)tw / t->w, sy = (double)th / t->h;

		if (sy < sx) sx = sy;
		t->tw = (int)(t->w * sx);
		t->th = (int)(t->h * sx);
		if (t->id < -1)                 /* a letter: any shape will do */
		{
			t->th = th;
			t->tw = th * 4 / 3 < tw ? th * 4 / 3 : tw;
		}
		t->tx = gap + (i % cols) * (tw + gap) + (tw - t->tw) / 2;
		t->ty = gap + (i / cols) * (th + label + gap) + (th - t->th) / 2;
	}
}

static inline uint32_t blend(uint32_t a, uint32_t b, int f)
{
	uint32_t rb = ((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8 & 0xff00ff;
	uint32_t g = ((a & 0xff00) * (256 - f) + (b & 0xff00) * f) >> 8 & 0xff00;

	return 0xff000000u | rb | g;
}

static void darker(uint32_t *row, int w, int x, int end, int f)
{
	for (x = x < 0 ? 0 : x; x < end && x < w; x++)
		row[x] = blend(row[x], 0, f);
}

/* the panel on the picture */
typedef struct { uint32_t *out; int w, h, x0, y0, pw, ph; double part; } OVERJOB;

static void over_job(void *arg, int n)
{
	const OVERJOB *j = arg;
	int y = n * ROWS, end = y + ROWS < j->ph ? y + ROWS : j->ph, x;

	if (y < -j->y0)
		y = -j->y0;
	for (; y < end && j->y0 + y < j->h; y++)
	{
		const uint32_t *from = panel.p + (size_t)(y * panel.h / j->ph) * panel.w;
		uint32_t *d = j->out + (size_t)(j->y0 + y) * j->w;

		for (x = j->x0 < 0 ? -j->x0 : 0; x < j->pw && j->x0 + x < j->w; x++)
		{
			uint32_t v = from[j->pw == panel.w ? x : x * panel.w / j->pw];
			int a = (int)((v >> 24) * j->part);

			if (a)
				d[j->x0 + x] = blend(d[j->x0 + x], v, a + (a >> 7));
		}
	}
}

static uint32_t panel_colour(void)
{
	return tasks.on ? 0xb01c2430 : 0xe01c2430;
}

/* one of them in the panel, with its name; picture: not only the line around it and the name */
static void draw_tile(const TILE *t, bool chosen, int dots, bool picture)
{
	char s[100];
	int most = t->tw / dots / 8, x, y;

	small_canvas(panel.p, panel.w, panel.h, 1);
	outline(t->tx, t->ty, t->tw, t->th, 4 * dots, panel_colour());
	small_box(t->tx - 4 * dots, t->ty + t->th, t->tw + 8 * dots, 22 * dots, panel_colour());
	if (picture)
	{
		small_box(t->tx, t->ty, t->tw, t->th, t->good ? panel_colour() : 0xff25506e);
		if (t->good)
			put(t, panel.p, panel.w, panel.h, t->tx, t->ty, t->tw, t->th, false);
		else if (t->id < -1)            /* its first letter */
		{
			char one[2] = { t->name[0], 0 };

			small_canvas(panel.p, panel.w, panel.h, 5 * dots);
			small_text((t->tx + t->tw / 2) / (5 * dots) - 4, (t->ty + t->th / 2) / (5 * dots) - 8, one, 0xffe8f0f8);
			small_canvas(panel.p, panel.w, panel.h, 1);
		}
	}
	if (chosen || is_box(t))
		outline(t->tx, t->ty, t->tw, t->th, chosen ? 3 * dots : dots, chosen ? 0xff4a90ff : 0xff000000);
	snprintf(s, sizeof(s), "%.*s", most < 99 ? most : 99, t->name);
	small_canvas(panel.p, panel.w, panel.h, dots);
	x = (t->tx + t->tw / 2) / dots - (int)strlen(s) * 4;
	y = (t->ty + t->th) / dots + 4;
	small_text(x, y, s, chosen ? 0xff8fbcff : 0xffffffff);
	small_canvas(panel.p, panel.w, panel.h, 1);
}

uint32_t *spread_over(uint32_t *p, int w, int h, int dots)
{
	size_t n = (size_t)w * h;
	double part, size, u;
	int i, y, now = -1, x0, y0, pw, ph, cx, cy, fresh_one = -1;
	int64_t t0;
	bool timely;

	if (!panel.on)
		return p;
	if ((on && FORGOTTEN) || (!on && (panel.sink = SINK - sixtieths(sinks)) <= 0))
	{
		leave(on ? -1 : result);
		return p;
	}
	if (on && (frame == 0 || !panel.w))
	{
		for (i = 0; i < tiles; i++)
			fresh(&tile[i]);
		lay_out(w, h, dots);
	}
	if (n > panel.room || !panel.out)
	{
		free(panel.p);
		free(panel.out);
		panel.p = malloc(n * 4);
		panel.out = malloc(n * 4);
		panel.room = panel.p && panel.out ? n : 0;
	}
	if (!panel.room || panel.w > w || panel.h > h)
	{
		leave(-1);
		return p;
	}
	step();
	/*
	 * What they show now.  This is the thread of the first 68030: on a large display each time takes many
	 * milliseconds, and with that in every picture programs had none left, so music stopped.  Now it
	 * has a sixth of the time at most, and 15 times a second is enough for small pictures
	 */
	t0 = clock_ns();
	timely = on && t0 - panel.end > 5 * panel.took && t0 - panel.end > 66000000;
	if (timely && tiles)
		fresh(&tile[fresh_one = panel.next++ % tiles]);
	for (i = 0; on && i < tiles; i++)
	{
		const TILE *t = &tile[i];

		if (fx * w - panel.x >= t->tx && fy * h - panel.y >= t->ty && fx * w - panel.x < t->tx + t->tw
		    && fy * h - panel.y < t->ty + t->th + 20 * dots)
			now = i;
	}
	if (on && (!tasks.on || (now >= 0 && (fabs(fx - tasks.x) * w > 3 || fabs(fy - tasks.y) * h > 3))))
	{
		over = now;
		tasks.x = tasks.y = -9;
	}
	if (on && tasks.on && !tasks.alt && frame > 1)
		done(over + 1);                 /* Alternate is up: that one */

	if (panel.over == -2)
	{
		frosted(panel.p, panel.w, panel.h, dots, panel_colour());
		for (i = 0; i < tiles; i++)
			draw_tile(&tile[i], i == over, dots, true);
	}
	else
	{
		/* only what is another one: all of them each time was the most of the work */
		if (panel.over != over && panel.over >= 0 && panel.over < tiles)
			draw_tile(&tile[panel.over], false, dots, false);
		if (panel.over != over && over >= 0 && over < tiles)
			draw_tile(&tile[over], true, dots, false);
		if (fresh_one >= 0)
			draw_tile(&tile[fresh_one], fresh_one == over, dots, true);
	}
	panel.over = over;
	if (timely)
	{
		panel.end = clock_ns();
		panel.took = panel.end - t0;
	}

	/* it jumps a little too far, and back */
	u = on ? (frame >= panel.pop ? 1 : (double)frame / panel.pop) - 1 : 0;
	size = on ? 1 + 2.7 * u * u * u + 1.7 * u * u : (double)panel.sink / SINK;
	if (!on)
		size *= size;
	part = on ? (frame >= panel.pop / 2 ? 1 : (double)frame * 2 / panel.pop) : size;
	if (tasks.on)
		size = on ? 0.7 + 0.3 * size : 1;       /* it fades: what was chosen leaves it */
	if (size < 0.03)
		size = 0.03;
	pw = (int)(panel.w * size);
	ph = (int)(panel.h * size);
	cx = (panel.ix + panel.iw / 2) * dots;
	cy = (panel.iy + panel.ih / 2) * dots;
	/* its middle goes from the icon to its place */
	x0 = (int)(cx + (panel.x + panel.w / 2 - cx) * (size > 1 ? 1 : size)) - pw / 2;
	y0 = (int)(cy + (panel.y + panel.h / 2 - cy) * (size > 1 ? 1 : size)) - ph / 2;
	spread_rows(panel.out, p, (size_t)w, w, h, false);
	/* a soft shadow: rings, one around the other */
	for (i = 10 * dots; i > 0; i -= dots)
	{
		int f = (int)((12 * dots - i) * 8 / dots * part), top = y0 + i / 2 - i, end = y0 + ph + i / 2 + i;

		for (y = top < 0 ? 0 : top; y < end && y < h; y++)
		{
			uint32_t *d = panel.out + (size_t)y * w;

			if (y < top + dots || y >= end - dots)
				darker(d, w, x0 - i, x0 + pw + i, f);
			else
			{
				darker(d, w, x0 - i, x0 - i + dots, f);
				darker(d, w, x0 + pw + i - dots, x0 + pw + i, f);
			}
		}
	}
	{
		OVERJOB j = { panel.out, w, h, x0, y0, pw, ph, part };

		crew_for((ph + ROWS - 1) / ROWS, over_job, &j);
	}
	if (!on && tasks.on && tasks.gone >= 0 && tasks.gone < tiles && tile[tasks.gone].id >= 0 && tile[tasks.gone].good)
	{
		const TILE *t = &tile[tasks.gone];
		double to = 1 - (double)(panel.sink - 1) / (SINK - 1), k = 1 - (1 - to) * (1 - to);

		put(t, panel.out, w, h, (int)(x0 + t->tx + (t->x * dots - x0 - t->tx) * k), (int)(y0 + t->ty + (t->y * dots - y0 - t->ty) * k),
		    (int)(t->tw + (t->w * dots - t->tw) * k), (int)(t->th + (t->h * dots - t->th) * k), true);
	}
	if (on && !own_arrow)
		macvdi_arrow(panel.out, w, h, dots, (int)(fx * w / dots), (int)(fy * h / dots));
	return panel.out;
}

/* ---- mouse and keyboard ---- */

void spread_pointer(double x, double y)
{
	fx = x;
	fy = y;
}

void spread_click(void)
{
	if (on && frame > 2)
		done(over + 1 ? over + 1 : -1);
}

bool spread_key(int scan, bool down)
{
	static bool held;               /* the key that ended it comes up again */

	if (scan == 0x38)
	{
		tasks.alt = down;
		if (down)
			tasks.tabs = 0;
	}
	if (scan == 0x2a || scan == 0x36)
		tasks.shift = down;
	if (scan == 0x0f && down && tasks.alt)
	{
		if (!on)
			tasks.tabs += tasks.shift ? -1 : 1;
		else if (tasks.on)
			further(tasks.shift ? -1 : 1);
	}
	if (on && tasks.on && down && (scan == 0x4b || scan == 0x4d))
		further(scan == 0x4b ? -1 : 1);

	if (!on)
	{
		if (held && scan == 0x01 && !down)
		{
			held = false;
			return true;
		}
		return false;
	}
	if (scan == 0x01 && down)
	{
		held = true;
		done(-1);
	}
	return down;                    /* what was down before may come up */
}
