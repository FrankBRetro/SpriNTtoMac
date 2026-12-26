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
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "macvdi.h"
#include "layer.h"
#include "small.h"
#include "spread.h"

enum { MV_SPREAD = 47 };        /* 1, list, count, font: begin; 2: what is it? */
                                /* 0 not yet, -1 nothing, or the number of the entry from 1 */
enum { MOST = 200, ENTRY = 32, MOVE = 14, AGAIN = 20, GAP = 14, LABEL = 22 };

typedef struct
{
	int number, id;                 /* workspace; window, or -1: all of the workspace */
	uint32_t base;
	int width, height, planes;      /* its screen */
	char name[48];
	int x, y, w, h;                 /* the window there */
	int tx, ty, tw, th;             /* the tile, in the picture's pixels */
	uint32_t *p;                    /* its picture as it was last, w x h */
	bool good;
} TILE;

static TILE tile[MOST];
static int tiles;
static bool on;
static int result;                      /* for the AES */
static int frame, asked;                /* pictures since it began; since the AES has asked */
static int over = -1;
static double fx, fy;

static void leave(int what)
{
	int i;

	for (i = 0; i < tiles; i++)
		free(tile[i].p);
	memset(tile, 0, sizeof(tile));
	tiles = 0;
	on = false;
	result = what;
}

void spread_reset(void)
{
	leave(-1);
}

bool spread_on(void)
{
	return on;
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
	int i, n;

	if (what != MV_SPREAD)
		return false;
	*ret = 0;
	if (STMemory_ReadLong(stack) == 2)
	{
		asked = 0;
		*ret = on ? 0 : (uint32_t)result;
		return true;
	}
	leave(-1);
	list = STMemory_ReadLong(stack + 4);
	n = (int)STMemory_ReadLong(stack + 8);
	if (STMemory_ReadLong(stack) != 1 || n <= 0 || !small_memory(list, (int64_t)(n > MOST ? MOST : n) * ENTRY))
		return true;
	small_font(STMemory_ReadLong(stack + 12));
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
			t->h = t->height;
		}
		if (t->w < 1 || t->h < 1 || t->w > 8192 || t->h > 8192)
			t->w = t->h = 16;
	}
	tiles = i;
	frame = asked = 0;
	over = -1;
	on = true;
	*ret = 1;
	return true;
}

/* ---- the pictures ---- */

static void fresh(TILE *t)
{
	uint32_t *p;
	int w = t->w, h = t->h, x, y;

	if (t->id < 0)
	{
		if (t->planes >= 16)
		{
			if (!macvdi_other(t->base, w, h, t->planes, &p))
				return;
		}
		else if (!(p = small_last(t->number, &w, &h)))
			return;
		if (!t->p || w != t->w || h != t->h)
		{
			free(t->p);
			t->p = malloc((size_t)w * h * 4);
			t->w = w;
			t->h = h;
		}
		for (x = 0; t->p && x < w * h; x++)
			t->p[x] = 0xff000000u | p[x];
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
		for (y = 0; t->p && y < l->h; y++)
		{
			const uint8_t *s = l->p + (size_t)y * l->bw * 4;
			uint32_t *d = t->p + (size_t)y * l->w;

			for (x = 0; x < l->w; x++, s += 4)
				d[x] = s[0] >= L_INVERT ? 0 : 0xff000000u | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8 | s[3];
		}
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
static void put(const TILE *t, uint32_t *d, int width, int height, int x, int y, int w, int h, bool fast)
{
	int i, k, a, b, n = fast ? 1 : t->w > w * 2 ? 4 : t->w > w ? 3 : 1;

	for (i = y < 0 ? -y : 0; i < h && y + i < height; i++)
		for (k = x < 0 ? -x : 0; k < w && x + k < width; k++)
		{
			uint32_t r = 0, g = 0, bl = 0, c;
			int seen = 0;

			for (a = 0; a < n; a++)
			{
				const uint32_t *s = t->p + (size_t)(((int64_t)(i * n + a) * t->h) / ((int64_t)h * n)) * t->w;

				for (b = 0; b < n; b++)
				{
					c = s[((int64_t)(k * n + b) * t->w) / ((int64_t)w * n)];
					if (!(c >> 24))
						continue;
					seen++;
					r += c >> 16 & 255;
					g += c >> 8 & 255;
					bl += c & 255;
				}
			}
			if (seen)
				d[(size_t)(y + i) * width + x + k] = 0xff000000u | (r / seen) << 16 | (g / seen) << 8 | (bl / seen);
		}
}

static void outline(int x, int y, int w, int h, int thick, uint32_t c)
{
	small_box(x - thick, y - thick, w + 2 * thick, thick, c);
	small_box(x - thick, y + h, w + 2 * thick, thick, c);
	small_box(x - thick, y, thick, h, c);
	small_box(x + w, y, thick, h, c);
}

uint32_t *spread_picture(const uint32_t *desk, int w, int h, int dots)
{
	static uint32_t *keep, *out;
	static size_t size;
	static int was = -2, room = 0;
	int width = w * dots, height = h * dots, i, x, y, now = -1;
	size_t n = (size_t)width * height;
	double part;

	if (!on || ++asked > 180)               /* the AES has forgotten it */
	{
		leave(-1);
		return NULL;
	}
	if (n > size)
	{
		free(keep);
		free(out);
		keep = malloc(n * 4);
		out = malloc(n * 4);
		size = keep && out ? n : 0;
		if (!size)
		{
			leave(-1);
			return NULL;
		}
	}
	if (frame == 0 || room != width)
	{
		for (i = 0; i < tiles; i++)
			fresh(&tile[i]);
		arrange(width, height, dots);
		was = -2;
		room = width;
	}
	else if (frame >= MOVE && tiles)
	{
		fresh(&tile[frame % tiles]);    /* one after the other */
	}
	frame++;
	for (i = 0; i < tiles; i++)
	{
		const TILE *t = &tile[i];

		if (fx * width >= t->tx && fy * height >= t->ty && fx * width < t->tx + t->tw
		    && fy * height < t->ty + t->th + LABEL * dots)
			now = i;
	}
	over = now;
	part = frame >= MOVE ? 1.0 : (double)frame / MOVE;
	part = 1 - (1 - part) * (1 - part) * (1 - part);
	if (frame <= MOVE || now != was || frame % AGAIN == 0)
	{
		int dark = 256 - (int)(150 * part);

		for (y = 0; y < height; y++)
		{
			const uint32_t *s = desk + (size_t)(y / dots) * w;
			uint32_t *d = keep + (size_t)y * width;

			if (y % dots)
			{
				memcpy(d, d - width, (size_t)width * 4);
				continue;
			}
			for (x = 0; x < width; x++)
			{
				uint32_t c = s[x / dots];

				d[x] = 0xff000000u | ((c & 0xff00ff) * dark >> 8 & 0xff00ff) | ((c & 0xff00) * dark >> 8 & 0xff00);
			}
		}
		small_canvas(keep, width, height, 1);
		for (i = 0; i < tiles; i++)
		{
			const TILE *t = &tile[i];
			int tx = t->tx, ty = t->ty, tw = t->tw, th = t->th;

			if (part < 1)           /* from where it is */
			{
				tx = (int)(t->x * dots + (tx - t->x * dots) * part);
				ty = (int)(t->y * dots + (ty - t->y * dots) * part);
				tw = (int)(t->w * dots + (tw - t->w * dots) * part);
				th = (int)(t->h * dots + (th - t->h * dots) * part);
			}
			if (t->good)
				put(t, keep, width, height, tx, ty, tw, th, part < 1);
			else
				small_box(tx, ty, tw, th, 0xff202020);
			if (part < 1)
				continue;
			outline(tx, ty, tw, th, i == now ? 3 * dots : dots, i == now ? 0xff4a90ff : 0xff000000);
			{
				char s[48];
				int most = (tw / dots + 40) / 8;

				snprintf(s, sizeof(s), "%.*s", most < 47 ? most : 47, t->name);
				small_canvas(keep, width, height, dots);
				x = (tx + tw / 2) / dots - (int)strlen(s) * 4;
				y = (ty + th) / dots + 5;
				if (i == now)
					small_box(x - 4, y - 1, (int)strlen(s) * 8 + 8, 18, 0xff4a90ff);
				else
					small_text(x + 1, y + 1, s, 0xff000000);
				small_text(x, y, s, 0xffffffff);
				small_canvas(keep, width, height, 1);
			}
		}
		was = now;
	}
	memcpy(out, keep, n * 4);
	macvdi_arrow(out, width, height, dots, (int)(fx * w), (int)(fy * h));
	return out;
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
		leave(over + 1 ? over + 1 : -1);
}

bool spread_key(int scan, bool down)
{
	static bool held;               /* the key that ended it comes up again */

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
		leave(-1);
	}
	return down;                    /* what was down before may come up */
}
