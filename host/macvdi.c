/*
 * macvdi.c - the 16 and 32-bit screen, and the VDI's drawing on it
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The VDI in our EmuTOS works out what is to be drawn (clipping, fonts,
 * patterns, the shape of the mouse) and asks for the drawing with a native
 * feature: "SPRINTTOMAC", see include/macvid.h there. A MACOP is in the
 * machine's memory, with the most significant byte first, and so are the
 * pixels: RRRRRGGGGG0BBBBB with 16 bits, 0x00RRGGBB with 32. A program that
 * writes to the screen itself so finds what it expects.
 */
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <string.h>
#include "main.h"
#include "configuration.h"
#include "natfeats.h"
#include "stMemory.h"
#include "macvdi.h"
#include "smp.h"
#include "native.h"
#include "crew.h"
#include "net.h"
#include "audio.h"
#include "layer.h"
#include "live.h"
#include "guard.h"
#include "gpu.h"
#include "gl.h"
#include "robot.h"
#include "small.h"
#include "spread.h"
#include "slide.h"

static bool in_window;                  /* a small screen is seen in a window */
#include "usage.h"
#include "clip.h"
#include "files.h"
#include "host.h"
#include "wall.h"

#define VRAM_MB 32              /* at the end of the fast RAM, or below 2 GB: what is beyond that ... */
#define MV_HIGH 49              /* ... is for the kernel: (0) where, (1) how much */

enum
{
	MV_SLIDE = 109,                 /* see slide.c */
	MV_LINES = 121,                 /* a whole polyline */
	MV_INFO = 1, MV_SHOW,
	MV_RECT = 16, MV_LINE, MV_GET, MV_PUT, MV_ENDS, MV_MONO, MV_TEXT,
	MV_COPY, MV_TRNFM, MV_MOUSE, MV_MOUSEOFF, MV_POLY, MV_SHAPE,
	MV_DRAG = 38            /* 1, base, width, height, planes: begin; 0: over; 2: mouse behind it? */
};

enum { REPLACE, TRANS, XOR, ERASE };

typedef struct
{
	uint32_t dst;
	int dwrap, planes, mode, x1, y1, x2, y2;
	uint32_t fg, bg, src;
	int swrap, sx, sy;
	unsigned mask;
	int extra;
	uint32_t aux;
} OP;

static struct
{
	uint32_t base;          /* where it is in the machine */
	int width, height, planes;
} show;

static int want_w, want_h, want_planes;
static bool own_vdi;            /* EmuTOS draws with its own code, to compare */
static bool old_vdi;            /* SPRINT_OLD_VDI=1: polylines line by line, to compare */
static uint32_t *out;
static int out_size;

static struct
{
	bool on;
	bool mac;               /* the Mac shows it */
	int off;                /* pictures since it was switched off */
	int x, y;
	uint32_t fg, bg, screen;
	uint16_t back[16], front[16];
} mouse;

static inline unsigned get16(const uint8_t *p) { return (unsigned)p[0] << 8 | p[1]; }
static inline uint32_t get32(const uint8_t *p) { return (uint32_t)get16(p) << 16 | get16(p + 2); }
static inline int gets16(const uint8_t *p)     { return (int16_t)get16(p); }

/* the memory of the machine from addr to addr + len, or NULL */
static uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0)
		return NULL;
	if (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt
	                       : addr + len > st && (addr < 0x00e00000 || addr + len > 0x00f00000))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

/* lines of a bitmap: the wrap may go backwards */
static uint8_t *lines(uint32_t addr, int wrap, int h, int len)
{
	int64_t span = (int64_t)wrap * (h - 1);
	uint8_t *p;

	if (h <= 0 || len <= 0)
		return NULL;
	if (span >= 0)
		return memory(addr, span + len);
	p = memory((uint32_t)(addr + span), len - span);
	return p ? p - span : NULL;
}

/* the same to draw there: not into the ROM.  A program that sets a resolution for which its
 * memory is too small draws beyond the end, and a real machine takes no notice of that */
static bool no_ram(uint32_t addr)
{
	return addr >= 0x00e00000 && addr < 0x01000000;
}

static uint8_t *memory_to(uint32_t addr, int64_t len)
{
	return no_ram(addr) ? NULL : memory(addr, len);
}

static uint8_t *lines_to(uint32_t addr, int wrap, int h, int len)
{
	return no_ram(addr) || (h > 0 && no_ram((uint32_t)(addr + (int64_t)wrap * (h - 1)))) ? NULL : lines(addr, wrap, h, len);
}

static bool get_op(uint32_t addr, OP *o)
{
	const uint8_t *p = memory(addr, 44);

	if (!p)
		return false;
	o->dst = get32(p);
	o->dwrap = gets16(p + 4);
	o->planes = gets16(p + 6);
	o->mode = gets16(p + 8);
	o->x1 = gets16(p + 10);
	o->y1 = gets16(p + 12);
	o->x2 = gets16(p + 14);
	o->y2 = gets16(p + 16);
	o->fg = get32(p + 18);
	o->bg = get32(p + 22);
	o->src = get32(p + 26);
	o->swrap = gets16(p + 30);
	o->sx = gets16(p + 32);
	o->sy = gets16(p + 34);
	o->mask = get16(p + 36);
	o->extra = gets16(p + 38);
	o->aux = get32(p + 40);
	return o->planes == 16 || o->planes == 32;
}

/*
 * The window that the operation is for, or NULL: it is for the machine's memory. See
 * layer.c. What is outside of the window is cut off.
 */
static LAYER *to;

/* the pixels from x,y, len bytes, h lines */
static uint8_t *pixels(const OP *o, int x, int y, int h, int len)
{
	if (to)
		return h > 0 && len > 0 ? layer_pixel(to, x, y) : NULL;
	return lines_to(o->dst + y * o->dwrap + x * (o->planes / 8), o->dwrap, h, len);
}

static inline int dwrap(const OP *o) { return to ? to->bw * 4 : o->dwrap; }

/* outlines are drawn twice to vanish; where there is nothing yet, they are only noted */
static inline void xor_pixel(uint8_t *p)
{
	if (p[0] >= L_INVERT)
	{
		p[0] ^= L_CLEAR ^ L_INVERT;
		return;
	}
	if (p[0] == L_FINE)
	{
		CELL *f = to->f + (p - to->p) / 4;

		if (f->fg >> 24)                /* a shape: fg is how much of it there is */
		{
			int k;

			for (k = 0; k < 12; k++)
				f->c[k / 6][k % 6] ^= 0xff;
		}
		else
			f->fg ^= 0xffffff;
		f->bg ^= 0xffffff;
	}
	p[1] ^= 0xff;
	p[2] ^= 0xff;
	p[3] ^= 0xff;
}

/* a value as it is in memory */
static inline uint32_t mem32(uint32_t v)
{
	uint8_t b[4] = { v >> 24, v >> 16, v >> 8, v };
	uint32_t r;

	memcpy(&r, b, 4);
	return r;
}

static inline uint16_t mem16(uint32_t v)
{
	uint8_t b[2] = { v >> 8, v };
	uint16_t r;

	memcpy(&r, b, 2);
	return r;
}

/*
 * One line of w pixels: a set bit of the pattern gets fg, the others bg, as
 * the mode says. bit(i) must give pixel i of the pattern.
 */
#define DRAW(TYPE, FLIP) \
	{ \
		TYPE *d = (TYPE *)line; \
		const TYPE f = (TYPE)fg, b = (TYPE)bg; \
		switch (mode) \
		{ \
		case REPLACE: for (i = 0; i < w; i++) d[i] = BIT(i) ? f : b; break; \
		case TRANS:   for (i = 0; i < w; i++) if (BIT(i)) d[i] = f; break; \
		case XOR:     for (i = 0; i < w; i++) if (BIT(i)) d[i] ^= (TYPE)(FLIP); break; \
		case ERASE:   for (i = 0; i < w; i++) if (!BIT(i)) d[i] = f; break; \
		} \
	}

/* the pattern is 16 pixels, 'pat' starts with the first one */
static void pattern_line(uint8_t *line, int w, int planes, int mode, unsigned pat, uint32_t fg, uint32_t bg)
{
	int i;

	pat &= 0xffff;
	if (mode == ERASE)
	{
		pat ^= 0xffff;
		mode = TRANS;
	}
	if (pat == 0xffff && mode != XOR)
	{
		if (planes == 32)
			for (i = 0; i < w; i++) ((uint32_t *)line)[i] = fg;
		else
			for (i = 0; i < w; i++) ((uint16_t *)line)[i] = (uint16_t)fg;
		return;
	}
	if (pat == 0 && mode != REPLACE)
		return;
#define BIT(n) (pat & (0x8000 >> ((n) & 15)))
	if (planes == 32)
		DRAW(uint32_t, mem32(0x00ffffff))
	else
		DRAW(uint16_t, 0xffff)
#undef BIT
}

/* the pattern is a line of a bitmap */
static void bitmap_line(uint8_t *line, int w, int planes, int mode, const uint8_t *src, int first, uint32_t fg, uint32_t bg)
{
	int i;

#define BIT(n) (src[(first + (n)) >> 3] & (0x80 >> ((first + (n)) & 7)))
	if (planes == 32)
		DRAW(uint32_t, mem32(0x00ffffff))
	else
		DRAW(uint16_t, 0xffff)
#undef BIT
}

static void colours(OP *o)
{
	o->fg = o->planes == 32 ? mem32(o->fg) : mem16(o->fg);
	o->bg = o->planes == 32 ? mem32(o->bg) : mem16(o->bg);
}

/* where one can draw, as far as it is known: a program may draw without clipping */
static void limits(const OP *o, int *x1, int *y1, int *x2, int *y2)
{
	if (to)
	{
		*x1 = to->x;
		*y1 = to->y;
		*x2 = to->x + to->w - 1;
		*y2 = to->y + to->h - 1;
		return;
	}
	*x1 = *y1 = 0;
	*x2 = o->dwrap / (o->planes / 8) - 1;
	*y2 = o->dst == show.base && o->planes == show.planes ? show.height - 1 : 32766;
}

static const uint8_t *own_pattern;      /* instead of the one in the machine's memory */

static void rect(OP *o)
{
	int minx, miny, maxx, maxy, bytes, w, h, y, x;
	uint8_t *d;
	const uint8_t *pat;
	unsigned p;
	bool faded = false;

	limits(o, &minx, &miny, &maxx, &maxy);
	if (o->x1 < minx) o->x1 = minx;
	if (o->y1 < miny) o->y1 = miny;
	if (o->x2 > maxx) o->x2 = maxx;
	if (o->y2 > maxy) o->y2 = maxy;
	bytes = o->planes / 8;
	w = o->x2 - o->x1 + 1;
	h = o->y2 - o->y1 + 1;
	d = pixels(o, o->x1, o->y1, h, w * bytes);
	pat = own_pattern ? own_pattern : memory(o->src, (o->mask + 1) * 2);

	if (!d || !pat)
		return;
	/* half of the pixels: that is how something disabled is greyed.  Finer letters fade */
	if (o->mode == TRANS && o->planes == 32 && (p = get16(pat), p == 0x5555 || p == 0xaaaa) && layer_there(o->dst))
		faded = layer_fade(o->dst, to, o->x1, o->y1, o->x2, o->y2);
	colours(o);
	for (y = o->y1; y <= o->y2; y++, d += dwrap(o))
	{
		if (faded)
		{
			p = get16(pat + (y & o->mask) * 2);
			for (x = 0; x < w; x++)
				if (p & (0x8000 >> ((o->x1 + x) & 15)) && !layer_faded(o->dst, to, o->x1 + x, y))
					((uint32_t *)d)[x] = o->fg;
			continue;
		}
		p = get16(pat + (y & o->mask) * 2);
		p = (p << (o->x1 & 15)) | (p >> (16 - (o->x1 & 15)));
		if (to && o->mode == XOR)
		{
			for (x = 0; x < w; x++)
				if (p & (0x8000 >> (x & 15)))
					xor_pixel(d + x * 4);
			continue;
		}
		if (o->mode == XOR && o->planes == 32 && layer_there(o->dst))
			for (x = 0; x < w; x++)
				if (p & (0x8000 >> (x & 15)))
					layer_inverted(o->dst, o->x1 + x, y);
		pattern_line(d, w, o->planes, o->mode, p, o->fg, o->bg);
	}
}

/*
 * A filled polygon, with the rounding of EmuTOS's own clc_flit(): aux has
 * 'extra' points, and the first one again. y from y1 to y2, x is cut off at
 * x1 and x2.  Returns 1 if it was done.
 */
static uint32_t polygon(OP *o)
{
	static int16_t (*pt)[2];
	static int *cross, room;
	int n = o->extra, i, j, k, y, x, xl, xr, count;
	const uint8_t *p = memory(o->aux, (n + 1) * 4);
	OP span;

	if (!p || n < 1)
		return 0;
	if (n >= room)
	{
		free(pt);
		free(cross);
		pt = malloc((n + 1) * sizeof *pt);
		cross = malloc((n + 1) * sizeof *cross);
		room = pt && cross ? n + 1 : 0;
		if (!room)
			return 0;
	}
	for (i = 0; i <= n; i++, p += 4)
	{
		pt[i][0] = gets16(p);
		pt[i][1] = gets16(p + 2);
	}
	for (y = o->y2; y >= o->y1; y--)
	{
		count = 0;
		for (i = 0; i < n; i++)
		{
			int x1 = pt[i][0], y1 = pt[i][1], x2 = pt[i + 1][0], y2 = pt[i + 1][1];
			int dx = (x2 - x1) * 2, dy = y2 - y1;

			if (!dy || ((y - y1) ^ (y - y2)) >= 0)
				continue;
			x = dx < 0 ? (((y - y2) * dx / dy + 1) >> 1) + x2
			           : (((y - y1) * dx / dy + 1) >> 1) + x1;
			for (j = 0; j < count && cross[j] <= x; j++)
				;
			for (k = count++; k > j; k--)
				cross[k] = cross[k - 1];
			cross[j] = x;
		}
		for (i = 0; i + 1 < count; i += 2)
		{
			xl = cross[i] < o->x1 ? o->x1 : cross[i];
			xr = cross[i + 1] > o->x2 ? o->x2 : cross[i + 1];
			if (xl > xr)
				continue;
			span = *o;
			span.x1 = xl;
			span.x2 = xr;
			span.y1 = span.y2 = y;
			rect(&span);
		}
	}
	return 1;
}

static uint32_t line(OP *o)
{
	int bytes = o->planes / 8, dx = o->x2 - o->x1, dy = o->y2 - o->y1, yinc = dwrap(o);
	int xinc = bytes, major, minor, eps, n;
	unsigned mask = o->mask;
	uint32_t top = o->dst + (dy < 0 ? o->y2 : o->y1) * o->dwrap + (dx < 0 ? o->x2 : o->x1) * bytes;
	uint8_t *d = to ? layer_pixel(to, o->x1, o->y1) : memory_to(top, (int64_t)abs(dy) * o->dwrap + (abs(dx) + 1) * bytes);
	bool set, steep;
	int minx, miny, maxx, maxy, x = o->x1, y = o->y1, xs = dx < 0 ? -1 : 1, ys = dy < 0 ? -1 : 1;

	if (!d)
		return mask;
	limits(o, &minx, &miny, &maxx, &maxy);
	colours(o);
	if (!to)
		d += (dy < 0 ? -dy * o->dwrap : 0) + (dx < 0 ? -dx * bytes : 0);
	if (dy < 0) { dy = -dy; yinc = -yinc; }
	if (dx < 0) { dx = -dx; xinc = -xinc; }
	steep = dy > dx;
	major = steep ? dy : dx;
	minor = steep ? dx : dy;
	eps = -major;
	for (n = major; n >= 0; n--)
	{
		mask = ((mask << 1) | (mask >> 15)) & 0xffff;
		set = mask & 1;
		if (o->mode == ERASE)
			set = !set;
		if (x < minx || x > maxx || y < miny || y > maxy)
		{
			;
		}
		else if (o->mode == XOR)
		{
			if (set && to)
				xor_pixel(d);
			else if (set && bytes == 4)
				*(uint32_t *)d ^= mem32(0x00ffffff);
			else if (set)
				*(uint16_t *)d ^= 0xffff;
		}
		else if (set || o->mode == REPLACE)
		{
			if (bytes == 4)
				*(uint32_t *)d = set ? o->fg : o->bg;
			else
				*(uint16_t *)d = (uint16_t)(set ? o->fg : o->bg);
		}
		d += steep ? yinc : xinc;
		if (steep) y += ys; else x += xs;
		eps += 2 * minor;
		if (eps >= 0)
		{
			eps -= 2 * major;
			d += steep ? xinc : yinc;
			if (steep) x += xs; else y += ys;
		}
	}
	return mask;
}

/* EmuTOS's mul_div_round(), with what a 68000 makes of numbers that are too large */
static int16_t part_of(int16_t a, int16_t b, int16_t c)
{
	int32_t v = (int32_t)a * (int16_t)(b * 2), q;

	if (!c)
		return 0;
	q = v / c;
	if (q < -32768 || q > 32767)
		q = (int16_t)v;
	return (int16_t)((int16_t)(q < 0 ? q - 1 : q + 1) >> 1);
}

static int beyond(const OP *o, int x, int y)
{
	return (x < o->x1 ? 1 : x > o->x2 ? 2 : 0) + (y < o->y1 ? 4 : y > o->y2 ? 8 : 0);
}

static void aim(uint32_t what, OP *o);

/*
 * A polyline, all at once: what polyline(), clip_line() and abline() of EmuTOS do for each of its lines, with the same
 * rounding.  aux has 'extra' points; x1 to y2 is what may be drawn to.  Returns the line mask, and 0x10000: done.
 */
static uint32_t polyline(const OP *all)
{
	int n = all->extra, i, f, g, tries;
	const uint8_t *p = memory(all->aux, n * 4);
	uint32_t mask = all->mask;
	int16_t x1, y1, x2, y2;
	uint8_t pattern[2];
	bool cut = all->sx, upright;    /* is there clipping at all? */
	OP o;

	if (!p || n < 2 || old_vdi)
		return 0;
	for (i = 1; i < n; i++, p += 4)
	{
		x1 = (int16_t)gets16(p);
		y1 = (int16_t)gets16(p + 2);
		x2 = (int16_t)gets16(p + 4);
		y2 = (int16_t)gets16(p + 6);
		for (tries = 0; cut && tries < 9 && (f = beyond(all, x1, y1), g = beyond(all, x2, y2), f | g); tries++)
		{
			int16_t dx = (int16_t)(x2 - x1), dy = (int16_t)(y2 - y1), x, y;
			int side = f ? f : g;

			if (f & g)
				break;
			if (side & 3)
			{
				x = (int16_t)(side & 1 ? all->x1 : all->x2);
				y = (int16_t)(y1 + part_of(dy, (int16_t)(x - x1), dx));
			}
			else
			{
				y = (int16_t)(side & 4 ? all->y1 : all->y2);
				x = (int16_t)(x1 + part_of(dx, (int16_t)(y - y1), dy));
			}
			if (f)
				x1 = x, y1 = y;
			else
				x2 = x, y2 = y;
		}
		if (cut && (beyond(all, x1, y1) | beyond(all, x2, y2)))
			continue;
		if (x2 < x1)            /* always from left to right */
		{
			int16_t t = x1;

			x1 = x2;
			x2 = t;
			t = y1;
			y1 = y2;
			y2 = t;
		}
		upright = x1 == x2;
		/* with XOR the points where two lines meet would be there twice, and vanish.  EmuTOS does not do it for vertical lines */
		if (all->mode == XOR && i < n - 1 && !upright)
			x2--;
		o = *all;
		o.x1 = x1;
		o.y1 = y1;
		o.x2 = x2;
		o.y2 = y2;
		o.mask = mask;
		if (y1 == y2 && !upright)
		{
			pattern[0] = (uint8_t)(mask >> 8);
			pattern[1] = (uint8_t)mask;
			own_pattern = pattern;
			o.mask = 0;
			aim(MV_RECT, &o);
			rect(&o);
			own_pattern = NULL;
		}
		else
		{
			aim(MV_LINE, &o);
			mask = line(&o);
		}
	}
	return 0x10000 | mask;
}

static uint32_t get(OP *o)
{
	const uint8_t *p;
	int x1, y1, x2, y2;

	limits(o, &x1, &y1, &x2, &y2);
	if (to && (o->x1 < x1 || o->x1 > x2 || o->y1 < y1 || o->y1 > y2))
		return 0;
	p = pixels(o, o->x1, o->y1, 1, o->planes / 8);
	if (to && p)
		return get32(p) & 0x00ffffff;
	return !p ? 0 : o->planes == 32 ? get32(p) : get16(p);
}

static void put(OP *o)
{
	uint8_t *p;
	int x1, y1, x2, y2;

	limits(o, &x1, &y1, &x2, &y2);
	if (to && (o->x1 < x1 || o->x1 > x2 || o->y1 < y1 || o->y1 > y2))
		return;
	p = pixels(o, o->x1, o->y1, 1, o->planes / 8);
	if (p && o->planes == 32)
		*(uint32_t *)p = mem32(o->fg);
	else if (p)
		*(uint16_t *)p = mem16(o->fg);
}

/* how far does the colour at sx go to both sides? */
static uint32_t ends(OP *o, uint32_t addr)
{
	/* the lowest bit of green is the Falcon's overlay */
	uint32_t ignore = o->planes == 32 ? 0xff000000u : 0x0020, colour;
	int l = o->sx, r = o->sx;
	uint8_t *op = memory(addr, 44);
	const uint8_t *row;

	if (to)
	{
		if (o->y1 < to->y || o->y1 >= to->y + to->h || o->sx < to->x || o->sx >= to->x + to->w)
			return (uint32_t)o->sx << 16 | (o->sx & 0xffff);
		if (o->x1 < to->x) o->x1 = to->x;
		if (o->x2 >= to->x + to->w) o->x2 = to->x + to->w - 1;
		row = layer_pixel(to, 0, o->y1);
	}
	else
	{
		row = memory_to(o->dst + o->y1 * o->dwrap, (o->x2 + 1) * (o->planes / 8));
	}

	if (!row || !op || o->x1 < 0 || o->sx < o->x1 || o->sx > o->x2)
		return (uint32_t)o->sx << 16 | (o->sx & 0xffff);
#define AT(X) ((o->planes == 32 ? get32(row + (X) * 4) : get16(row + (X) * 2)) & ~ignore)
	colour = AT(o->sx);
	while (l > o->x1 && AT(l - 1) == colour)
		l--;
	while (r < o->x2 && AT(r + 1) == colour)
		r++;
#undef AT
	op[18] = colour >> 24;
	op[19] = colour >> 16;
	op[20] = colour >> 8;
	op[21] = colour;
	return (uint32_t)l << 16 | (r & 0xffff);
}

static int to_x, to_y;          /* for MV_MONO, which has an address: where that is on the screen */

/* one line of it in a window: only what lies inside */
static void mono_line(const OP *o, int x, int y, int w, const uint8_t *src, int first)
{
	int cut = to->x - x;

	if (y < to->y || y >= to->y + to->h)
		return;
	if (cut > 0)
	{
		x += cut;
		first += cut;
		w -= cut;
	}
	if (x + w > to->x + to->w)
		w = to->x + to->w - x;
	if (o->mode == XOR)
	{
		uint8_t *d = layer_pixel(to, x, y);

		for ( ; w > 0; w--, first++, d += 4)
			if (src[first >> 3] & (0x80 >> (first & 7)))
				xor_pixel(d);
		return;
	}
	if (w > 0)
		bitmap_line(layer_pixel(to, x, y), w, 32, o->mode, src, first, o->fg, o->bg);
}

/* a bitmap with one plane */
static void mono(OP *o)
{
	int bytes = o->planes / 8, w = o->x2, h = o->y2, n;
	uint8_t *d = to ? layer_pixel(to, to_x, to_y) : lines_to(o->dst, o->dwrap, h, w * bytes);
	const uint8_t *s = lines(o->src, o->swrap, h, (o->sx + w + 7) / 8);
	unsigned skew = o->mask;
	int first = o->sx, room = o->extra ? o->x1 : w; /* up to the right edge */

	if (!d || !s)
		return;
	colours(o);
	for (n = h; n > 0; n--, d += dwrap(o), s += o->swrap)
	{
		if (to)
			mono_line(o, to_x + (int)(first - o->sx), to_y + (o->dwrap < 0 ? n - h : h - n), w < room ? w : room, s, first);
		else if (room > 0)
			bitmap_line(d, w < room ? w : room, o->planes, o->mode, s, first, o->fg, o->bg);
		/* slanted text: the box goes to the right on the way up */
		if (n <= o->extra)
		{
			skew = ((skew << 1) | (skew >> 15)) & 0xffff;
			if (skew & 0x8000)
			{
				first++;
				room--;
				d += bytes;
			}
		}
	}
}

/* characters of 8 pixels; aux: the offset of each one in the font */
static void text(OP *o)
{
	int bytes = o->planes / 8, n = o->x2, h = o->y2, i, y;
	uint8_t *d = pixels(o, o->x1, o->y1, h, n * 8 * bytes);
	const uint8_t *str = memory(o->aux, n * 2), *s;

	static uint8_t done[1024];

	if (!d || !str)
		return;
	memset(done, 0, sizeof(done));
	/* the system font is in the ROM */
	if (o->planes == 32 && o->src >= 0x00e00000 && o->src < 0x00f00000 && o->swrap == 256 && (h == 8 || h == 16) && n <= (int)sizeof(done))
	{
		static const int all[4] = { 0, 0, 32767, 32767 };

		layer_letters(o->dst, o->dwrap, str, n, o->x1, 8, o->y1, 8, h, 0, o->mode, o->fg, o->bg, all, done);
	}
	colours(o);
	for (i = 0; i < n; i++, d += 8 * bytes)
	{
		if (i < (int)sizeof(done) && done[i])
			continue;
		s = lines(o->src + gets16(str + i * 2), o->swrap, h, 1);
		if (!s)
			continue;
		for (y = 0; y < h && to; y++)
			mono_line(o, o->x1 + i * 8, o->y1 + y, 8, s + y * o->swrap, 0);
		for (y = 0; y < h && !to; y++)
			bitmap_line(d + y * o->dwrap, 8, o->planes, o->mode, s + y * o->swrap, 0, o->fg, o->bg);
	}
}

static void copy_window(OP *o);
static bool whole(uint32_t base, uint32_t **pixels, int *width, int *height);

static inline uint8_t logic(int mode, uint8_t s, uint8_t d)
{
	/* the four bits of the mode say what becomes of the four cases */
	return (mode & 1 ? s & d : 0) | (mode & 2 ? s & ~d : 0) | (mode & 4 ? ~s & d : 0) | (mode & 8 ? ~s & ~d : 0);
}

static void copy(OP *o)
{
	int bytes = o->planes / 8, w = o->x2 - o->x1 + 1, h = o->y2 - o->y1 + 1, len = w * bytes, y, i;
	uint8_t *d = lines_to(o->dst + o->y1 * o->dwrap + o->x1 * bytes, o->dwrap, h, len);
	uint8_t *s = lines(o->src + o->sy * o->swrap + o->sx * bytes, o->swrap, h, len);
	static uint8_t *row;
	static int row_len;
	bool up;

	if (layer_there(o->dst) || layer_there(o->src))
	{
		copy_window(o);
		return;
	}
	if (!d || !s)
		return;
	if (len > row_len)
	{
		free(row);
		row = malloc(len);
		row_len = row ? len : 0;
		if (!row)
			return;
	}
	up = d > s;             /* it may lie over itself */
	for (i = 0; i < h; i++)
	{
		uint8_t *dl, *sl;

		y = up ? h - 1 - i : i;
		dl = d + y * o->dwrap;
		sl = s + y * o->swrap;
		if (o->mode == 3)
		{
			memmove(dl, sl, len);
			continue;
		}
		memcpy(row, sl, len);
#define ALL(EXPR) { int k; for (k = 0; k < len; k++) { const uint8_t S = row[k], D = dl[k]; (void)S; (void)D; dl[k] = (uint8_t)(EXPR); } }
		switch (o->mode)
		{
		case 0:  ALL(0) break;
		case 1:  ALL(S & D) break;
		case 2:  ALL(S & ~D) break;
		case 4:  ALL(~S & D) break;
		case 5:  break;
		case 6:  ALL(S ^ D) break;
		case 7:  ALL(S | D) break;
		case 8:  ALL(~(S | D)) break;
		case 9:  ALL(~(S ^ D)) break;
		case 10: ALL(~D) break;
		case 11: ALL(S | ~D) break;
		case 12: ALL(~S) break;
		case 13: ALL(~S | D) break;
		case 14: ALL(~(S & D)) break;
		case 15: ALL(0xff) break;
		}
#undef ALL
	}
}

/*
 * The same with a window at one end, or at both: scrolling, or a program that keeps
 * what is on the screen. What it takes from the screen is its own window, if all of
 * it lies there, else what one sees.
 */
static void copy_window(OP *o)
{
	int w = o->x2 - o->x1 + 1, h = o->y2 - o->y1 + 1, x, y, k;
	LAYER *from = NULL;
	static uint8_t *all;
	static CELL *cells;             /* finer letters go along */
	static int size;
	bool fine = false;
	uint8_t *s, *d, *t;

	if (w <= 0 || h <= 0 || o->planes != 32)
		return;
	if (w * h * 4 > size)
	{
		free(all);
		free(cells);
		all = malloc(w * h * 4);
		cells = malloc((size_t)w * h * sizeof(CELL));
		size = all && cells ? w * h * 4 : 0;
		if (!size)
			return;
	}
	to = NULL;
	if (layer_there(o->src))
	{
		from = layer_at(o->src, o->sx, o->sy, o->sx + w - 1, o->sy + h - 1);
		if (from && !from->stray && o->sx >= from->x && o->sy >= from->y
		    && o->sx + w <= from->x + from->w && o->sy + h <= from->y + from->h)
		{
			fine = from->f && o->mode == 3;
			for (y = 0; y < h; y++)
			{
				memcpy(all + (size_t)y * w * 4, layer_pixel(from, o->sx, o->sy + y), (size_t)w * 4);
				if (fine)
					memcpy(cells + (size_t)y * w, layer_cell(from, o->sx, o->sy + y), (size_t)w * sizeof(CELL));
			}
		}
		else
		{
			uint32_t *seen;
			int sw, sh;

			if (!whole(o->src, &seen, &sw, &sh))
				return;
			t = all;
			for (y = o->sy; y < o->sy + h; y++)
			{
				for (x = o->sx; x < o->sx + w; x++, t += 4)
				{
					uint32_t v = x < 0 || y < 0 || x >= sw || y >= sh ? 0 : seen[(size_t)y * sw + x];

					t[0] = 0;
					t[1] = v >> 16;
					t[2] = v >> 8;
					t[3] = v;
				}
			}
		}
	}
	else
	{
		s = lines(o->src + o->sy * o->swrap + o->sx * 4, o->swrap, h, w * 4);
		if (!s)
			return;
		for (y = 0; y < h; y++)
			memcpy(all + (size_t)y * w * 4, s + (int64_t)y * o->swrap, (size_t)w * 4);
	}
	if (layer_there(o->dst))
	{
		layer_box(o->dst, o->x1, o->y1, o->x2, o->y2);
		to = layer_at(o->dst, o->x1, o->y1, o->x2, o->y2);
		if (to && to->stray && !layer_there(o->src))
			layer_rim(o->dst, o->x1, o->y1, o->x2, o->y2, all);
	}
	for (y = 0; y < h; y++)
	{
		int first = 0, last = w;

		if (to)
		{
			if (o->y1 + y < to->y || o->y1 + y >= to->y + to->h)
				continue;
			if (o->x1 < to->x)
				first = to->x - o->x1;
			if (o->x1 + last > to->x + to->w)
				last = to->x + to->w - o->x1;
			if (first >= last)
				continue;
		}
		d = pixels(o, o->x1 + first, o->y1 + y, 1, (last - first) * 4);
		if (!d)
			continue;
		s = all + ((size_t)y * w + first) * 4;
		if (o->mode == 3)
			memcpy(d, s, (size_t)(last - first) * 4);
		else
			for (k = 0; k < (last - first) * 4; k++)
				d[k] = logic(o->mode, s[k], d[k]);
		/* the first byte is ours in a window, whatever a program has there */
		if (to && fine && !to->f)
			to->f = gpu_room((size_t)to->bw * to->bh * sizeof(CELL));
		for (k = 0; k < last - first; k++)
		{
			if (to && fine && to->f && s[k * 4] == L_FINE)
				*layer_cell(to, o->x1 + first + k, o->y1 + y) = cells[(size_t)y * w + first + k];
			else if (to || d[k * 4] == L_FINE)
				d[k * 4] = 0;
		}
	}
	to = NULL;
}

/* between planes one after the other and pixels; the first plane is the highest bit */
static void trnfm(OP *o)
{
	int64_t plane = (int64_t)o->x2 * o->y2 * 2, i;
	int bytes = o->planes / 8, p, b;
	uint8_t *s = memory(o->src, plane * o->planes), *d = memory_to(o->dst, plane * o->planes);

	if (!s || !d)
		return;
	memset(d, 0, plane * o->planes);
	for (p = 0; p < o->planes; p++)
	{
		int byte = p >> 3, bit = 0x80 >> (p & 7);

		for (i = 0; i < plane; i++)
		{
			for (b = 0; b < 8; b++)
			{
				int64_t pixel = (i * 8 + b) * bytes + byte;

				if (o->mode)
				{
					if (s[p * plane + i] & (0x80 >> b))
						d[pixel] |= bit;
				}
				else if (s[pixel] & bit)
				{
					d[p * plane + i] |= 0x80 >> b;
				}
			}
		}
	}
}

static uint32_t rgb(uint32_t v, int planes)
{
	unsigned r, g, b;

	if (planes == 32)
		return v | 0xff000000u;
	r = v >> 11 & 31;
	g = v >> 6 & 31;
	b = v & 31;
	return 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}

static void set_mouse(OP *o)
{
	const uint8_t *m = memory(o->src, 64);
	int i;

	if (!m)
		return;
	for (i = 0; i < 16; i++)
	{
		mouse.back[i] = (uint16_t)get16(m + i * 4);
		mouse.front[i] = (uint16_t)get16(m + i * 4 + 2);
	}
	mouse.x = o->x1;
	mouse.y = o->y1;
	mouse.fg = rgb(o->fg, o->planes);
	mouse.bg = rgb(o->bg, o->planes);
	/* it can come while a program draws on a screen that is not shown; but there is only one pointer */
	mouse.screen = show.planes ? show.base : o->dst;
	mouse.on = true;
	mouse.off = 0;
}

static uint32_t vram_at(void)
{
	uint32_t end = 0x01000000 + (uint32_t)((uint64_t)ConfigureParams.Memory.TTRamSize_KB * 1024);

	if (ConfigureParams.Memory.TTRamSize_KB < VRAM_MB * 1024)
		return 0;
	end -= VRAM_MB << 20;
	return end > 0x7e000000 ? 0x7e000000 : end;
}

static uint32_t high(int what)
{
	uint32_t end = 0x01000000 + (uint32_t)((uint64_t)ConfigureParams.Memory.TTRamSize_KB * 1024);

	if (end <= 0x80000000 || !want_planes)
		return 0;
	return what ? end - 0x80000000 : 0x80000000;
}

static uint32_t info(uint32_t addr)
{
	uint8_t *p = memory(addr, 12);
	uint32_t vram = vram_at();

	if (!p || !vram)
		return 0;
	p[0] = want_w >> 8;
	p[1] = want_w;
	p[2] = want_h >> 8;
	p[3] = want_h;
	p[4] = vram >> 24;
	p[5] = vram >> 16;
	p[6] = vram >> 8;
	p[7] = vram;
	p[8] = (VRAM_MB << 20) >> 24;
	p[9] = 0;
	p[10] = p[11] = 0;
	show.planes = 0;
	mouse.on = false;
	return want_planes == 32 ? 0x0805 : want_planes == 16 ? 0x0804 | (own_vdi ? 0x4000 : 0) : 0;
}

/*
 * ---- screens that are dragged ----
 *
 * As on the Amiga: they lie one on top of the other, and each stays as far down as the user has let
 * it go, until he pulls it up again, also when he has been to another one meanwhile.  The order is
 * that in which they were on top: the one that the user goes to comes to the front, and the gadget
 * sends it behind all others.  Any number of
 * them can be down: above the first one is the second one, above that the third.  The one that is
 * shown (as the AES sees it) has been brought to the top; but a click on what can be seen of
 * another one makes that the active one where it is, and the order stays.  The last one cannot go
 * down, as there is nothing behind it.
 */
typedef struct
{
	uint32_t base;                  /* 0: a screen of VIDEL, which has only its last picture */
	int width, height, planes;
	int ws;                         /* its workspace, 0: not known yet */
	int by;                         /* so far down */
} PLATE;

static PLATE *plate;                    /* the first one is on top */
static int plates, plate_room;
static pthread_mutex_t stack_lock = PTHREAD_MUTEX_INITIALIZER;

static struct
{
	bool moving;                    /* one of them goes with the mouse now: */
	uint32_t mover;
	int grab;                       /* where in the screen the mouse has it, -1: not known yet */
	int keep;                       /* this workspace will be the active one at once, where it is */
	bool behind;                    /* the mouse is on another one, ... */
	int x, y;                       /* ... here in the picture */
	bool down;                      /* the button: when it went down, */
	int hit, hit_y;                 /* the mouse was on this one (its workspace, or 0), so far down in it */
	uint32_t wants;                 /* it was the menu bar of this one, and there is nothing behind it yet */
} drag;

enum { BAR_HIGH = 20 };

static int plate_of(uint32_t base, int ws)
{
	int i;

	for (i = 0; i < plates; i++)
		if (base ? plate[i].base == base : !plate[i].base && plate[i].ws == ws)
			return i;
	return -1;
}

static void plate_gone(int i)
{
	if (i < 0)
		return;
	memmove(plate + i, plate + i + 1, (size_t)(plates - i - 1) * sizeof(*plate));
	if (--plates)
		plate[plates - 1].by = 0;
}

/* the one that is shown is the only one: nothing is pulled down any more, see spread.c for the others */
static int plate_only(const PLATE *p)
{
	if (!plate_room)
	{
		plate = malloc(32 * sizeof(*plate));
		plate_room = plate ? 32 : 0;
	}
	if (!plate_room)
		return -1;
	plate[0] = *p;
	plate[0].by = 0;
	plates = 1;
	return 0;
}

/* so far down is it seen: there is nothing behind the last one */
static int down(int i)
{
	return i < 0 || i == plates - 1 ? 0 : plate[i].by;
}

static int plate_ws(int ws)
{
	int i;

	for (i = 0; i < plates && plate[i].ws != ws; i++)
		;
	return i < plates ? i : -1;
}

/* the one on top is a screen of VIDEL and down, and another one is the active one */
static bool st_top(void)
{
	return plates && !plate[0].base && down(0) > 0 && plate_of(show.base, 0) > 0;
}

/* which one is seen in that line of the picture */
static int plate_at(int y)
{
	int i;

	for (i = 0; i < plates - 1 && y < plate[i].by; i++)
		;
	return i;
}

/* how far down is the one that is shown? */
static int shown_by(void)
{
	int i = plate_of(show.base, 0);

	return down(i);
}

/* and the one on top; until the AES has told us of the one that is shown there is only that */
static int top_by(void)
{
	int max = show.height - BAR_HIGH;

	if (st_top())                   /* then all of the picture is made by make_rear() */
		return show.height;
	return plate_of(show.base, 0) < 0 ? 0 : down(0) < max ? down(0) : max;
}

static uint32_t on_top(void)
{
	return plate_of(show.base, 0) >= 0 && plate[0].base ? plate[0].base : show.base;
}

/* one does not simply see the screen that is shown */
static bool stacked(void)
{
	return top_by() > 0 || on_top() != show.base;
}

/* base, width, height, planes, workspace */
static bool plate_read(uint32_t stack, PLATE *p)
{
	memset(p, 0, sizeof(*p));
	p->base = STMemory_ReadLong(stack);
	p->width = (int)STMemory_ReadLong(stack + 4);
	p->height = (int)STMemory_ReadLong(stack + 8);
	p->planes = (int)STMemory_ReadLong(stack + 12);
	p->ws = (int)STMemory_ReadLong(stack + 16);
	if (p->planes < 16)
	{
		p->base = 0;
		return true;
	}
	return p->width > 0 && p->height > 0 && (p->planes == 16 || p->planes == 32)
	       && memory(p->base, (int64_t)p->width * p->height * p->planes / 8);
}

/*
 * 0: that one goes; 2: a button: returns 0x10000 | the workspace that it is for, or 0; 3: what is shown now
 */
static uint32_t drag_do(uint32_t stack)
{
	uint32_t what = STMemory_ReadLong(stack);
	PLATE p;
	int i;

	switch (what)
	{
	case 0:
		p.base = STMemory_ReadLong(stack + 4);
		p.ws = (int)STMemory_ReadLong(stack + 8);
		spread_gone(p.base);
		if (p.base == drag.mover)
			drag.moving = false;
		plate_gone(plate_of(p.base, 0));
		plate_gone(plate_of(0, p.ws));
		return 0;
	case 3:
		if (!plate_read(stack + 4, &p))
			return 0;
		slide_ready(p.ws);
		plate_only(&p);
		return 0;
	}
	if (what != 2)
		return 0;
	i = small_clicked();
	if (i)
		return 0x10000 | (uint32_t)i;
	return 0;
}

static uint32_t drag_native(uint32_t stack)
{
	uint32_t ret;

	pthread_mutex_lock(&stack_lock);
	ret = drag_do(stack);
	pthread_mutex_unlock(&stack_lock);
	return ret;
}

/* the AES shows another screen now; it says more about it when all is set (3) */
static void drag_shown(uint32_t base, int planes)
{
	pthread_mutex_lock(&stack_lock);
	if (base != show.base || !planes)
	{
		drag.behind = drag.moving = false;
		if (plate_of(base, 0) < 0)
			plates = 0;             /* until the AES says which one it is */
	}
	pthread_mutex_unlock(&stack_lock);
}

static void drag_to(int by, bool button)
{
	int max = show.height - BAR_HIGH;       /* the menu bar can always be seen */
	int i = plate_of(drag.mover, 0);

	if (i < 0 || i == plates - 1)
	{
		drag.moving = false;
		return;
	}
	plate[i].by = by < 0 ? 0 : by > max ? max : by;
	if (!button)
	{
		drag.moving = false;
		if (plate[i].by < 8)
			plate[i].by = 0;
	}
}

static bool pointer(int *x, int *y, int at_y, bool button)
{
	int i;

	drag.x = *x;
	drag.y = *y;
	if (drag.moving && show.planes)
	{
		drag.down = button;
		if (drag.grab < 0)
			drag.grab = at_y;
		drag_to(*y - drag.grab, button);
		drag.behind = false;
		return false;
	}
	i = plates ? plate_at(*y) : -1;
	drag.behind = i >= 0 && plate[i].base != show.base;
	if (button && !drag.down)
	{
		drag.keep = 0;
		drag.hit = drag.behind ? plate[i].ws : 0;
		drag.hit_y = drag.behind ? *y - plate[i].by : 0;
	}
	drag.down = button;
	if (drag.behind)
		return false;
	if (i >= 0)
		*y -= plate[i].by;
	return true;
}

bool macvdi_pointer(int *x, int *y, int at_y, bool button)
{
	bool ret;

	pthread_mutex_lock(&stack_lock);
	ret = pointer(x, y, at_y, button);
	pthread_mutex_unlock(&stack_lock);
	return ret;
}

bool macvdi_pointer_by(int dy, bool button)
{
	bool ret = true;

	pthread_mutex_lock(&stack_lock);
	drag.behind = false;
	if (drag.moving)
	{
		drag.grab = -2;
		drag_to(plate_of(drag.mover, 0) < 0 ? 0 : plate[plate_of(drag.mover, 0)].by + dy, button);
		ret = false;
	}
	pthread_mutex_unlock(&stack_lock);
	return ret;
}

/* which window is it for? */
static void aim(uint32_t what, OP *o)
{
	uint32_t base;
	int64_t at;
	int width, height;

	to = NULL;
	if (o->planes != 32)
		return;
	switch (what)
	{
	case MV_RECT:
		if (layer_there(o->dst))
			layer_box(o->dst, o->x1, o->y1, o->x2, o->y2);
		/* fall through */
	case MV_POLY:
		if (layer_there(o->dst))
			to = layer_at(o->dst, o->x1, o->y1, o->x2, o->y2);
		break;
	case MV_LINE:
		if (layer_there(o->dst))
			to = layer_at(o->dst, o->x1 < o->x2 ? o->x1 : o->x2, o->y1 < o->y2 ? o->y1 : o->y2,
			              o->x1 > o->x2 ? o->x1 : o->x2, o->y1 > o->y2 ? o->y1 : o->y2);
		break;
	case MV_GET:
	case MV_PUT:
		if (layer_there(o->dst))
			to = layer_at(o->dst, o->x1, o->y1, o->x1, o->y1);
		break;
	case MV_ENDS:
		if (layer_there(o->dst))
			to = layer_at(o->dst, o->sx, o->y1, o->sx, o->y1);
		break;
	case MV_TEXT:
		if (layer_there(o->dst))
			to = layer_at(o->dst, o->x1, o->y1, o->x1 + o->x2 * 8 - 1, o->y1 + o->y2 - 1);
		break;
	case MV_MONO:
		if (!layer_screen(o->dst, &base, &width, &height) || abs(o->dwrap) != width * 4)
			break;
		at = o->dst - base;
		to_x = (int)(at % (width * 4)) / 4;
		to_y = (int)(at / (width * 4));
		/* text is drawn from the bottom up */
		to = layer_at(base, to_x, o->dwrap < 0 ? to_y - o->y2 + 1 : to_y,
		              to_x + o->x2 - 1, o->dwrap < 0 ? to_y : to_y + o->y2 - 1);
		break;
	}
}

static bool native(uint32_t stack, uint32_t what, uint32_t *ret)
{
	uint32_t arg = STMemory_ReadLong(stack);
	OP o;

	*ret = 0;
	if (smp_native(what, arg, STMemory_ReadLong(stack + 4), ret) || guard_native(what, arg, ret))
		return true;
	if (what == NATIVE_OP)          /* programs for this computer's own processor: native.c */
	{
		*ret = native_call(arg);
		return true;
	}
	if (what == 98)                 /* (processor) how long it has drawn for programs, in ticks: crew.h */
	{
		*ret = crew_worked((int)arg);
		return true;
	}
	if (what == 99)                 /* (bits) the processors that are on */
	{
		crew_mask(arg);
		return true;
	}
	if (net_native(what, arg, ret) || audio_native(what, arg, ret))
		return true;
	if (what == MV_INFO)
	{
		*ret = info(arg);
		return true;
	}
	if (usage_native(what, stack, ret))
		return true;
	if (files_native(what, stack, ret) || clip_native(what, arg, ret) || robot_native(what, stack, ret))
		return true;
	if (what == MV_HIGH)
	{
		*ret = high((int)arg);
		return true;
	}
	if (what == MV_DRAG)
	{
		*ret = drag_native(stack);
		return true;
	}
	if (what == MV_SLIDE)           /* to that workspace */
	{
		{
			uint32_t base[3] = { STMemory_ReadLong(stack + 12), STMemory_ReadLong(stack + 16), STMemory_ReadLong(stack + 20) };

			slide_to((int)arg, (int32_t)STMemory_ReadLong(stack + 4), (int32_t)STMemory_ReadLong(stack + 8), base);
		}
		return true;
	}
	if (what == MV_SHOW)
	{
		drag_shown(arg, (int)STMemory_ReadLong(stack + 12));
		show.base = arg;
		show.width = (int)STMemory_ReadLong(stack + 4);
		show.height = (int)STMemory_ReadLong(stack + 8);
		show.planes = (int)STMemory_ReadLong(stack + 12);
		return true;
	}
	if (what == 45)         /* MV_KEYUP */
	{
		*ret = host_key_let_go((int)arg);
		return true;
	}
	if (what == MV_MOUSEOFF)
	{
		mouse.on = false;
		return true;
	}
	if (gl_native(what, stack, ret) || small_native(what, stack, ret) || spread_native(what, stack, ret))
		return true;
	if (layer_native(what, stack, ret) || wall_native(what, stack, ret))
		return true;
	if (what == MV_SHAPE)
	{
		*ret = layer_shape(arg);
		return true;
	}
	if (what == MV_LINES)
	{
		*ret = get_op(arg, &o) ? polyline(&o) : 0;
		to = NULL;
		return true;
	}
	if (what < MV_RECT || !get_op(arg, &o))
		return true;
	aim(what, &o);
	switch (what)
	{
	case MV_RECT:  rect(&o); break;
	case MV_POLY:  *ret = polygon(&o); break;
	case MV_LINE:  *ret = line(&o); break;
	case MV_GET:   *ret = get(&o); break;
	case MV_PUT:   put(&o); break;
	case MV_ENDS:  *ret = ends(&o, arg); break;
	case MV_MONO:  mono(&o); break;
	case MV_TEXT:  text(&o); break;
	case MV_COPY:  copy(&o); break;
	case MV_TRNFM: trnfm(&o); break;
	case MV_MOUSE: set_mouse(&o); break;
	}
	to = NULL;
	return true;
}

void macvdi_init(int width, int height, int planes)
{
	want_w = width & ~15;
	want_h = height;
	own_vdi = planes == -16;
	old_vdi = getenv("SPRINT_OLD_VDI") != NULL;
	want_planes = own_vdi ? 16 : planes;
	/* a screen of the machine and the one above it, for a program that has two */
	if (want_w < 320 || want_h < 200 || want_w > 4096 || want_h > 4096
	    || (int64_t)want_w * want_h * 4 > (VRAM_MB << 20) - 65536)
	{
		want_w = 1024;
		want_h = 768;
	}
	SprintHost_NatFeat = native;
}

static bool picture(uint32_t **pixels, int *width, int *height, bool with_mouse);

/* a screen as it is in memory, done by several cores; marks: a live picture's are kept */
typedef struct { const uint8_t *p; uint32_t *d; int w, h, planes; bool marks; } OTHERJOB;

static void other_job(void *arg, int part)
{
	const OTHERJOB *j = arg;
	size_t i = (size_t)part * 32 * j->w, end = (size_t)(part * 32 + 32 < j->h ? part * 32 + 32 : j->h) * j->w;
	const uint8_t *p = j->p + i * (j->planes / 8);

	if (j->planes != 32)
		for (; i < end; i++, p += 2)
			j->d[i] = rgb(get16(p), 16);
	else if (j->marks)
		for (; i < end; i++, p += 4)
			j->d[i] = (LIVE_MARK(p[0]) ? (uint32_t)p[0] << 24 : 0xff000000u) | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
	else
		for (; i < end; i++, p += 4)
			j->d[i] = 0xff000000u | get32(p);
}


static int dots = 2;            /* the Mac's pixels for one of ours */
static bool colour = true;      /* its red, green and blue are used on their own */

void macvdi_dots(int n, bool apart)
{
	dots = n;
	colour = apart;
	layer_dots(n, apart);
}

static uint32_t *finer(uint32_t *p, int *width, int *height, int *scale, int down)
{
	uint32_t *big = layer_fine(p, *width, *height, down, dots, colour);

	*scale = 1;
	if (!big)
		return p;
	*width *= 2;
	*height *= 2;
	*scale = 2;
	return big;
}

static bool in_window;          /* see small.c */

/* what is seen behind a screen that has been dragged, also at twice the size, and the pointer */
static struct { uint32_t *pic, *big; size_t room; bool two, arrow; int mx, my; int by; } rear;  /* by: so far down is the one on top */

int macvdi_retina(void)
{
	return dots;
}

bool macvdi_small(int *width, int *height)
{
	*width = show.width;
	*height = show.height;
	return in_window;
}

/* for the tests: where the screen is that is shown */
uint32_t macvdi_shown(void)
{
	return show.base;
}

/* is it the screen that is shown, with 32 bits? */
bool macvdi_size(uint32_t base, int *width, int *height)
{
	*width = show.width;
	*height = show.height;
	return show.planes == 32 && base == show.base;
}

/* the screen without its windows, as it is in memory */
static uint32_t *bottom(void)
{
	static uint32_t *b;
	static size_t size;
	size_t i, n = (size_t)show.width * show.height;
	const uint8_t *s = show.planes >= 16 ? memory(show.base, (int64_t)n * show.planes / 8) : NULL, *from;

	if (!s || !n)
		return NULL;
	if (n > size)
	{
		free(b);
		b = malloc(n * 4);
		size = b ? n : 0;
		if (!b)
			return NULL;
	}
	from = s;
	for (i = 0; i < n; i++, s += show.planes / 8)
		b[i] = show.planes == 32 ? 0xff000000u | get32(s) : rgb(get16(s), 16);
	/* a live picture as it was just now, not the still one, which is of another time */
	for (i = 0; show.planes == 32 && i < n; i += 7)
		if (LIVE_MARK(from[i * 4]))
		{
			spread_live(b, from, show.width, show.height, from[i * 4] & 15);
			break;
		}
	return b;
}

static bool all_of_it(uint32_t **pixels, int *width, int *height, int *scale);

bool macvdi_same;                       /* the last picture is as the one before it was */

/*
 * Most of the time nobody draws, and then the picture need not be made again: it is what
 * costs most when the machine has nothing to do.  Nobody tells us that something has been drawn
 * (programs may write into the screen themselves), so we look: a number for all that is shown.  Four times a
 * second it is made all the same, and if it is another one, this way is not to be trusted for a while.
 */
enum { PROOF = 15 };

bool macvdi_proof;
static int alike, distrust, distrusted = 60, proof = PROOF;     /* SPRINT_PROOF=1: each time, for tests */

void macvdi_proved(bool other)
{
	if (other)
	{
		if (proof == 1)
		{
			static int n;

			fprintf(stderr, "the picture had changed all the same (%d)\n", ++n);
			return;
		}
		distrust = distrusted;
		if (distrusted < 3600)
			distrusted *= 2;
	}
}

static bool nothing_new(void)
{
	static uint64_t last;
	uint64_t n = 1;
	const uint8_t *p;
	bool same;

	if (distrust > 0)
		distrust--;
	p = show.planes ? memory(show.base, (int64_t)show.width * show.planes / 8 * show.height) : NULL;
	if (!p || distrust || in_window || gpu_check || spread_on() || spread_panel() || slide_on() || stacked()
	    || drag.moving || drag.behind || (!mouse.on && mouse.off < 200) || small_there(show.base))
	{
		last = 0;
		return false;
	}
	n = sum_of(&show, sizeof(show), n);
	n = sum_of(&dots, sizeof(dots), n ^ colour);
	n = sum_of(&mouse, sizeof(mouse), n);
	n = sum_of(p, (size_t)show.width * show.planes / 8 * show.height, n);
	if (show.planes == 32 && !layer_sum(show.base, &n))
	{
		last = 0;
		return false;
	}
	n |= 1;
	same = n == last;
	last = n;
	return same;
}

bool macvdi_picture(uint32_t **pixels, int *width, int *height, int *scale)
{
	/*
	 * Where the windows are put together without graphics hardware, this is the thread of a
	 * processor.  One picture that takes long is shown for as long again, so that at least
	 * half of the time is left for the programs.
	 */
	bool own = !gpu || gpu_stop;
	static struct { uint32_t *pixels, base; int w, h, scale, planes, sw, sh; int64_t took, end; } last;
	struct timespec ts;
	int64_t t;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	t = ts.tv_sec * 1000000000LL + ts.tv_nsec;
	if (own && last.pixels && last.took > 10000000 && !slide_on() && last.sw == show.width && last.sh == show.height && t - last.end < last.took && last.base == show.base && last.planes == show.planes)
	{
		*pixels = last.pixels;
		*width = last.w;
		*height = last.h;
		*scale = last.scale;
		macvdi_same = true;
		return true;
	}
	macvdi_proof = false;
	if (!nothing_new())
		alike = 0;
	else if (last.pixels && last.base == show.base)
	{
		static bool begun;

		if (!begun && getenv("SPRINT_PROOF"))
			proof = 1;
		begun = true;
		if (++alike % proof)
		{
			*pixels = last.pixels;
			*width = last.w;
			*height = last.h;
			*scale = last.scale;
			macvdi_same = true;
			return true;
		}
		macvdi_proof = true;
	}
	last.pixels = NULL;
	macvdi_same = false;
	if (!all_of_it(pixels, width, height, scale))
		return false;
	usage_add(USE_PICTURES, 1);
	*pixels = spread_over(*pixels, *width, *height, *scale);
	clock_gettime(CLOCK_MONOTONIC, &ts);
	last.end = ts.tv_sec * 1000000000LL + ts.tv_nsec;
	last.took = last.end - t;
	last.pixels = *pixels;
	last.base = show.base;
	last.planes = show.planes;
	last.sw = show.width;
	last.sh = show.height;
	last.w = *width;
	last.h = *height;
	last.scale = *scale;
	return true;
}

static bool all_of_it(uint32_t **pixels, int *width, int *height, int *scale)
{
	uint32_t *p;

	*scale = 1;
	if (spread_on() && !spread_panel())
	{
		p = spread_desk() ? bottom() : NULL;
		p = p || !spread_desk() ? spread_picture(p, show.width, show.height, dots, &macvdi_same) : NULL;
		if (p)
		{
			*pixels = p;
			*width = show.width * dots;
			*height = show.height * dots;
			*scale = dots;
			in_window = false;
			return true;
		}
	}
	small_fresh();                  /* (this uses what picture() makes) */
	if (!picture(pixels, width, height, !spread_on()))      /* (a panel has the pointer) */
		return false;
	p = small_picture(*pixels, *width, *height, *width * 4, show.base, width, height, scale);
	in_window = p != NULL;
	if (p)
	{
		*pixels = p;
		return true;
	}
	if (show.planes == 32)
	{
		*pixels = finer(*pixels, width, height, scale, rear.by);
		if (rear.by > 0 && *scale == 2 && rear.two)
		{
			memcpy(*pixels, rear.big, (size_t)*width * rear.by * 2 * 4);
			if (rear.arrow)
				macvdi_arrow(*pixels, *width, *height, 2, rear.mx, rear.my);
		}
	}
	return true;
}

/* a workspace that is not in front */
static bool other(uint32_t base, int w, int h, int planes, uint32_t **pixels)
{
	static uint32_t *behind;
	static size_t size;
	const uint8_t *p;
	size_t n = (size_t)w * h;

	p = memory(base, (int64_t)n * planes / 8);
	if (!p)
		return false;
	if (n > size)
	{
		gpu_drop(behind);
		behind = gpu_room(n * 4);
		size = behind ? n : 0;
		if (!behind)
			return false;
	}
	{
		OTHERJOB j = { p, behind, w, h, planes, false };

		crew_for((h + 31) / 32, other_job, &j);
	}
	if (planes == 32)
		layer_compose(base, behind, w, h);
	else
		small_under(behind, w, h, base);
	*pixels = behind;
	return true;
}

bool macvdi_other(uint32_t base, int w, int h, int planes, uint32_t **pixels)
{
	return other(base, w, h, planes, pixels);
}

uint32_t *macvdi_finer(uint32_t *p, int *width, int *height, int *scale)
{
	return finer(p, width, height, scale, 0);
}

bool macvdi_behind(uint32_t base, int w, int h, int planes, uint32_t **pixels, int *width, int *height, int *scale)
{
	if (!other(base, w, h, planes, pixels))
		return false;
	*width = w;
	*height = h;
	*scale = 1;
	if (planes == 32)
		*pixels = finer(*pixels, width, height, scale, 0);
	return true;
}

/* the pointer of the machine's 16 or 32-bit screens, as it was there last */
void macvdi_arrow(uint32_t *d, int width, int height, int scale, int mx, int my)
{
	int x, y;

	for (y = 0; y < 16 * scale; y++)
		for (x = 0; x < 16 * scale; x++)
		{
			int px = mx * scale + x, py = my * scale + y, bit = 0x8000 >> (x / scale);

			if (px < 0 || py < 0 || px >= width || py >= height)
				continue;
			if (mouse.front[y / scale] & bit)
				d[(size_t)py * width + px] = mouse.fg;
			else if (mouse.back[y / scale] & bit)
				d[(size_t)py * width + px] = mouse.bg;
		}
}

/*
 * The pointer for the Mac to show, so that it goes with the mouse however long a picture takes: 1, or
 * 0 if it is hidden (longer than for a moment: programs do that while they draw), or -1: not now
 */
int macvdi_shape(HOSTPOINTER *p)
{
	if (show.planes != 32 || in_window || stacked() || drag.moving || drag.behind || spread_on() || spread_panel()
	    || mouse.screen != show.base)
		return -1;
	memcpy(p->back, mouse.back, sizeof(p->back));
	memcpy(p->front, mouse.front, sizeof(p->front));
	p->bg = mouse.bg | 0xff000000u;
	p->fg = mouse.fg | 0xff000000u;
	return mouse.off < 180;         /* some hide it for a second */
}

void macvdi_mac_shows(bool it)
{
	mouse.mac = it;
}

/* what one sees of that screen, for a program */
static bool whole(uint32_t base, uint32_t **pixels, int *width, int *height)
{
	if (base == show.base)
		return picture(pixels, width, height, false);
	return layer_screen(base, &base, width, height) && other(base, *width, *height, 32, pixels);
}

static inline uint32_t between(uint32_t a, uint32_t b, int f)
{
	uint32_t rb = ((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8 & 0xff00ff;

	return rb | (((a & 0x00ff00) * (256 - f) + (b & 0x00ff00) * f) >> 8 & 0x00ff00);
}

/* the lines from y1 to y2 show the first ones of that screen, as wide as the picture; true: also at twice the size */
static bool rear_part(const PLATE *t, int y1, int y2, int width, int height)
{
	int x, y, sy, step, down, w = t->width, h = t->height, bw, bh, scale = 1;
	uint32_t *b, *p, *q, *d = rear.pic + (size_t)y1 * width;
	bool fine = false;

	if (!t->base)
	{
		small_draw(t->ws, rear.pic, width, height, 1, y1, y2, t->by > 0);
		small_draw(t->ws, rear.big, width, height, 2, y1, y2, t->by > 0);
		return true;
	}
	b = other(t->base, w, h, t->planes, &b) ? b : NULL;
	if (!b)
	{
		memset(d, 0, (size_t)(y2 - y1) * width * 4);
		return false;
	}
	if (t->planes == 32 && w == width && h == height)
	{
		bw = w;
		bh = h;
		p = finer(b, &bw, &bh, &scale, 0);      /* (the letters are in b, too) */
		if (scale == 2)
		{
			fine = true;
			memcpy(rear.big + (size_t)y1 * 2 * bw, p, (size_t)(y2 - y1) * 2 * bw * 4);
		}
	}
	step = (w << 8) / width;
	down = step;
	for (y = 0; y < y2 - y1; y++, d += width)
	{
		int fy = y * down & 255;

		sy = y * down >> 8;
		if (sy >= h)
		{
			memset(d, 0, (size_t)width * 4);
			continue;
		}
		p = b + (size_t)sy * w;
		q = sy + 1 < h ? p + w : p;
		if (step == 256 && down == 256)
		{
			memcpy(d, p, (size_t)width * 4);
			continue;
		}
		for (x = 0; x < width; x++)
		{
			int sx = x * step >> 8, fx = x * step & 255, r = sx + 1 < w;

			d[x] = 0xff000000u | between(between(p[sx], p[sx + r], fx), between(q[sx], q[sx + r], fx), fy);
		}
	}
	return fine;
}

/* what can be seen behind the one on top: before that is made */
static void make_rear(int width, int height, int first, int upto)
{
	static struct { PLATE t; int y1, y2; bool fine; } part[64];     /* (each has 20 lines or more, or is hidden) */
	size_t n = (size_t)width * height;
	int i, k = 0, x, y, end;

	pthread_mutex_lock(&stack_lock);
	rear.by = end = upto;
	for (i = first; i < plates && end > 0 && k < 64; i++)
	{
		int by = i == plates - 1 || k == 63 ? 0 : plate[i].by;

		if (by >= end)
			continue;
		part[k].t = plate[i];
		part[k].y1 = by;
		part[k].y2 = end;
		part[k++].fine = false;
		end = by;
	}
	pthread_mutex_unlock(&stack_lock);
	rear.two = false;
	if (!rear.by)
		return;
	if (n > rear.room)
	{
		free(rear.pic);
		free(rear.big);
		rear.pic = malloc(n * 4);
		rear.big = malloc(n * 16);
		rear.room = rear.pic && rear.big ? n : 0;
		if (!rear.room)
		{
			free(rear.pic);
			free(rear.big);
			rear.pic = rear.big = NULL;
		}
	}
	if (!rear.room)
		return;
	for (i = 0; i < k; i++)
		if ((part[i].fine = rear_part(&part[i].t, part[i].y1, part[i].y2, width, height)))
			rear.two = true;
	for (i = 0; rear.two && i < k; i++)     /* one is fine: then the others are twice as large, too */
		for (y = part[i].y1; !part[i].fine && y < part[i].y2; y++)
		{
			const uint32_t *p = rear.pic + (size_t)y * width;
			uint32_t *d = rear.big + (size_t)y * 4 * width;

			for (x = 0; x < width; x++)
				d[x * 2] = d[x * 2 + 1] = p[x];
			memcpy(d + width * 2, d, (size_t)width * 8);
		}
}

/*
 * For small.c, which has the picture while a screen of VIDEL is the active one: all of the screens, if
 * more than that one is seen
 */
bool macvdi_screens(int width, int height, uint32_t **pixels, int *w, int *h, int *scale)
{
	bool more;
	int i;

	pthread_mutex_lock(&stack_lock);
	for (i = 0; i < plates && !down(i); i++)
		;
	more = i < plates;
	pthread_mutex_unlock(&stack_lock);
	if (!more)
		return false;
	make_rear(width, height, 0, height);
	if (!rear.room)
		return false;
	*scale = rear.two ? 2 : 1;
	*pixels = rear.two ? rear.big : rear.pic;
	*w = width * *scale;
	*h = height * *scale;
	return true;
}

/* how far down is that workspace's screen? */
int macvdi_by(int ws)
{
	int i, by;

	pthread_mutex_lock(&stack_lock);
	i = plate_ws(ws);
	by = down(i);
	pthread_mutex_unlock(&stack_lock);
	return by;
}

/* it goes there; false: there is nothing behind it */
bool macvdi_set_by(int ws, int by)
{
	bool ret;
	int i;

	pthread_mutex_lock(&stack_lock);
	i = plate_ws(ws);
	ret = i >= 0 && i < plates - 1;
	if (ret)
		plate[i].by = by < 0 ? 0 : by;
	pthread_mutex_unlock(&stack_lock);
	return ret;
}

/* the workspace that is seen in that line of the picture; click: it will be the active one, where it is */
int macvdi_ws_at(int y, bool click)
{
	int ws;

	pthread_mutex_lock(&stack_lock);
	ws = plates ? plate[plate_at(y)].ws : 0;
	if (click)
		drag.keep = ws;
	pthread_mutex_unlock(&stack_lock);
	return ws;
}

/* and the picture goes down */
static void dragged(uint32_t *d)
{
	memmove(d + (size_t)rear.by * show.width, d, (size_t)(show.height - rear.by) * show.width * 4);
	if (rear.pic)
		memcpy(d, rear.pic, (size_t)rear.by * show.width * 4);
}

static bool picture(uint32_t **pixels, int *width, int *height, bool with_mouse)
{
	int x, y, mx, my, n = show.width * show.height, wrap = show.width * show.planes / 8;
	const uint8_t *s;
	uint32_t *d, base = with_mouse ? on_top() : show.base;
	bool above = with_mouse && stacked();

	if (!show.planes || n <= 0)
		return false;
	s = memory(base, (int64_t)wrap * show.height);
	if (!s)
		return false;
	if (with_mouse)
	{
		int first, upto;

		pthread_mutex_lock(&stack_lock);
		first = st_top() ? 0 : 1;
		upto = top_by();
		pthread_mutex_unlock(&stack_lock);
		make_rear(show.width, show.height, first, upto);
	}
	if (n > out_size)
	{
		gpu_drop(out);
		out = gpu_room((size_t)n * 4);
		out_size = out ? n : 0;
		if (!out)
			return false;
	}
	d = out;
	{
		OTHERJOB j = { s, d, show.width, show.height, show.planes, true };

		crew_for((show.height + 31) / 32, other_job, &j);
	}
	if (show.planes == 32)
		layer_compose(base, out, show.width, show.height);
	else
		small_under(out, show.width, show.height, base);
	if (above)
		layer_active(show.base);
	*pixels = out;
	*width = show.width;
	*height = show.height;
	if (!with_mouse)
		return true;
	if (rear.by > 0)
		dragged(d);
	mx = mouse.x;
	my = mouse.y + shown_by();
	if (drag.behind || (drag.moving && drag.grab >= 0))
	{
		mx = drag.x;            /* the machine's stays where it was */
		my = drag.y;
	}
	/* the VDI hides the mouse for a moment while it draws: nobody has to see that */
	mouse.off = mouse.on ? 0 : mouse.off + 1;
	rear.arrow = mouse.off < 3 && mouse.screen == show.base && my < rear.by;
	rear.mx = mx;
	rear.my = my;
	if (mouse.off < 3 && mouse.screen == show.base && !mouse.mac)
	{
		for (y = 0; y < 16; y++)
		{
			for (x = 0; x < 16; x++)
			{
				int px = mx + x, py = my + y, bit = 0x8000 >> x;

				if (px < 0 || py < 0 || px >= show.width || py >= show.height)
					continue;
				if (mouse.front[y] & bit)
					d[py * show.width + px] = mouse.fg;
				else if (mouse.back[y] & bit)
					d[py * show.width + px] = mouse.bg;
			}
		}
	}
	*pixels = out;
	*width = show.width;
	*height = show.height;
	return true;
}
