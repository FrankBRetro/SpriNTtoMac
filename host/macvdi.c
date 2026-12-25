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
#include <string.h>
#include "main.h"
#include "configuration.h"
#include "natfeats.h"
#include "stMemory.h"
#include "macvdi.h"

#define VRAM_MB 32              /* at the end of the fast RAM */

enum
{
	MV_INFO = 1, MV_SHOW,
	MV_RECT = 16, MV_LINE, MV_GET, MV_PUT, MV_ENDS, MV_MONO, MV_TEXT,
	MV_COPY, MV_TRNFM, MV_MOUSE, MV_MOUSEOFF, MV_POLY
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
static uint32_t *out;
static int out_size;

static struct
{
	bool on;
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

/* the size of the bitmap, as far as it is known: a program may draw without clipping */
static void limits(const OP *o, int *w, int *h)
{
	*w = o->dwrap / (o->planes / 8);
	*h = o->dst == show.base && o->planes == show.planes ? show.height : 32767;
}

static void rect(OP *o)
{
	int maxw, maxh, bytes, w, h, y;
	uint8_t *d;
	const uint8_t *pat;
	unsigned p;

	limits(o, &maxw, &maxh);
	if (o->x1 < 0) o->x1 = 0;
	if (o->y1 < 0) o->y1 = 0;
	if (o->x2 >= maxw) o->x2 = maxw - 1;
	if (o->y2 >= maxh) o->y2 = maxh - 1;
	bytes = o->planes / 8;
	w = o->x2 - o->x1 + 1;
	h = o->y2 - o->y1 + 1;
	d = lines(o->dst + o->y1 * o->dwrap + o->x1 * bytes, o->dwrap, h, w * bytes);
	pat = memory(o->src, (o->mask + 1) * 2);

	if (!d || !pat)
		return;
	colours(o);
	for (y = o->y1; y <= o->y2; y++, d += o->dwrap)
	{
		p = get16(pat + (y & o->mask) * 2);
		p = (p << (o->x1 & 15)) | (p >> (16 - (o->x1 & 15)));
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
	int bytes = o->planes / 8, dx = o->x2 - o->x1, dy = o->y2 - o->y1, yinc = o->dwrap;
	int xinc = bytes, major, minor, eps, n;
	unsigned mask = o->mask;
	uint32_t top = o->dst + (dy < 0 ? o->y2 : o->y1) * o->dwrap + (dx < 0 ? o->x2 : o->x1) * bytes;
	uint8_t *d = memory(top, (int64_t)abs(dy) * o->dwrap + (abs(dx) + 1) * bytes);
	bool set, steep;
	int maxw, maxh, x = o->x1, y = o->y1, xs = dx < 0 ? -1 : 1, ys = dy < 0 ? -1 : 1;

	if (!d)
		return mask;
	limits(o, &maxw, &maxh);
	colours(o);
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
		if (x < 0 || x >= maxw || y < 0 || y >= maxh)
		{
			;
		}
		else if (o->mode == XOR)
		{
			if (set && bytes == 4)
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

static uint32_t get(OP *o)
{
	const uint8_t *p = memory(o->dst + o->y1 * o->dwrap + o->x1 * (o->planes / 8), o->planes / 8);

	return !p ? 0 : o->planes == 32 ? get32(p) : get16(p);
}

static void put(OP *o)
{
	uint8_t *p = memory(o->dst + o->y1 * o->dwrap + o->x1 * (o->planes / 8), o->planes / 8);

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
	const uint8_t *row = memory(o->dst + o->y1 * o->dwrap, (o->x2 + 1) * (o->planes / 8));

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

/* a bitmap with one plane */
static void mono(OP *o)
{
	int bytes = o->planes / 8, w = o->x2, h = o->y2, n;
	uint8_t *d = lines(o->dst, o->dwrap, h, w * bytes);
	const uint8_t *s = lines(o->src, o->swrap, h, (o->sx + w + 7) / 8);
	unsigned skew = o->mask;
	int first = o->sx;

	if (!d || !s)
		return;
	colours(o);
	for (n = h; n > 0; n--, d += o->dwrap, s += o->swrap)
	{
		bitmap_line(d, w, o->planes, o->mode, s, first, o->fg, o->bg);
		/* slanted text: the box goes to the right on the way up */
		if (n <= o->extra)
		{
			skew = ((skew << 1) | (skew >> 15)) & 0xffff;
			if (skew & 0x8000)
			{
				first++;
				d += bytes;
			}
		}
	}
}

/* characters of 8 pixels; aux: the offset of each one in the font */
static void text(OP *o)
{
	int bytes = o->planes / 8, n = o->x2, h = o->y2, i, y;
	uint8_t *d = lines(o->dst + o->y1 * o->dwrap + o->x1 * bytes, o->dwrap, h, n * 8 * bytes);
	const uint8_t *str = memory(o->aux, n * 2), *s;

	if (!d || !str)
		return;
	colours(o);
	for (i = 0; i < n; i++, d += 8 * bytes)
	{
		s = lines(o->src + gets16(str + i * 2), o->swrap, h, 1);
		if (!s)
			continue;
		for (y = 0; y < h; y++)
			bitmap_line(d + y * o->dwrap, 8, o->planes, o->mode, s + y * o->swrap, 0, o->fg, o->bg);
	}
}

static void copy(OP *o)
{
	int bytes = o->planes / 8, w = o->x2 - o->x1 + 1, h = o->y2 - o->y1 + 1, len = w * bytes, y, i;
	uint8_t *d = lines(o->dst + o->y1 * o->dwrap + o->x1 * bytes, o->dwrap, h, len);
	uint8_t *s = lines(o->src + o->sy * o->swrap + o->sx * bytes, o->swrap, h, len);
	static uint8_t *row;
	static int row_len;
	bool up;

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

/* between planes one after the other and pixels; the first plane is the highest bit */
static void trnfm(OP *o)
{
	int64_t plane = (int64_t)o->x2 * o->y2 * 2, i;
	int bytes = o->planes / 8, p, b;
	uint8_t *s = memory(o->src, plane * o->planes), *d = memory(o->dst, plane * o->planes);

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
	mouse.screen = o->dst;
	mouse.on = true;
	mouse.off = 0;
}

static uint32_t info(uint32_t addr)
{
	uint8_t *p = memory(addr, 12);
	uint32_t vram = 0x01000000 + ((uint32_t)ConfigureParams.Memory.TTRamSize_KB - VRAM_MB * 1024) * 1024;

	if (!p || ConfigureParams.Memory.TTRamSize_KB < VRAM_MB * 1024)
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

static bool native(uint32_t stack, uint32_t what, uint32_t *ret)
{
	uint32_t arg = STMemory_ReadLong(stack);
	OP o;

	*ret = 0;
	if (what == MV_INFO)
	{
		*ret = info(arg);
		return true;
	}
	if (what == MV_SHOW)
	{
		show.base = arg;
		show.width = (int)STMemory_ReadLong(stack + 4);
		show.height = (int)STMemory_ReadLong(stack + 8);
		show.planes = (int)STMemory_ReadLong(stack + 12);
		return true;
	}
	if (what == MV_MOUSEOFF)
	{
		mouse.on = false;
		return true;
	}
	if (what < MV_RECT || !get_op(arg, &o))
		return true;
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
	return true;
}

void macvdi_init(int width, int height, int planes)
{
	want_w = width & ~15;
	want_h = height;
	own_vdi = planes == -16;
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

bool macvdi_picture(uint32_t **pixels, int *width, int *height)
{
	int x, y, n = show.width * show.height, wrap = show.width * show.planes / 8;
	const uint8_t *s;
	uint32_t *d;

	if (!show.planes || n <= 0)
		return false;
	s = memory(show.base, (int64_t)wrap * show.height);
	if (!s)
		return false;
	if (n > out_size)
	{
		free(out);
		out = malloc((size_t)n * 4);
		out_size = out ? n : 0;
		if (!out)
			return false;
	}
	d = out;
	if (show.planes == 32)
	{
		for (x = 0; x < n; x++, s += 4)
			d[x] = 0xff000000u | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8 | s[3];
	}
	else
	{
		for (x = 0; x < n; x++, s += 2)
			d[x] = rgb(get16(s), 16);
	}
	/* the VDI hides the mouse for a moment while it draws: nobody has to see that */
	mouse.off = mouse.on ? 0 : mouse.off + 1;
	if (mouse.off < 3 && mouse.screen == show.base)
	{
		for (y = 0; y < 16; y++)
		{
			for (x = 0; x < 16; x++)
			{
				int px = mouse.x + x, py = mouse.y + y, bit = 0x8000 >> x;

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
