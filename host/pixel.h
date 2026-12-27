/*
 * pixel.h - what happens to each pixel when the windows are put together
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * This is C and the language of the Mac's GPU (Metal) at the same time: mac/gpu.m gives it to
 * the GPU, which runs each function for thousands of pixels at once, and host/gpu.c runs it on
 * the processor, for the tests.  It has to give exactly what layer.c does, bit for bit.
 */
#ifndef PIXEL_H
#define PIXEL_H

#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
#define DEV device
#define FIX constant
#define OWN thread
#define FN static inline
#else
#include <sys/types.h>
#include <stdint.h>
#include <math.h>
#define DEV
#define FIX const
#define OWN
#define FN static inline
typedef unsigned char uchar;
#endif
#ifdef __METAL_VERSION__
#define F_SQRT sqrt
#define F_EXP  exp
#define F_SIN  sin
#else
#define F_SQRT sqrtf
#define F_EXP  expf
#define F_SIN  sinf
#endif

/* as in layer.h; a pixel of a layer is loaded as one number, the first byte is the lowest */
#define P_FLAG(p) ((p) & 0xffu)
#define P_RGB(p)  (((p) & 0xff00u) << 8 | ((p) >> 8 & 0xff00u) | (p) >> 24)
#define F_CLEAR  0xffu
#define F_INVERT 0xfeu
#define F_FINE   0x01u
/* 2 to 251: 3D has drawn this much of the pixel, and the colour has it in it already */
#define F_SEE(c) ((c) - 2u < 250u)
#define F_BLUR   1
#define F_ALL    2

/* a letter's pixel, finer: the same as CELL in layer.h */
typedef struct
{
	uchar c[2][6];
	uint fg, bg;
} FINECELL;

/* a part of a window that one sees through */
typedef struct
{
	int x, y, w, h;                 /* on the screen */
	int opaque, flags;              /* 0 to 100 */
	uint key;
} SEEPART;

/*
 * The waves that one window makes when it goes into the water or comes out: they begin at
 * its edge, with round corners, and go outwards, and inwards over the window
 */
typedef struct
{
	float x, y;                     /* its middle */
	float w, h, round;              /* half its size without the corners, and those */
	float reach, front;             /* not further out than this; so far they have come */
	float k;                        /* 2 pi / the length of a wave */
	float high;                     /* so many pixels are moved at most */
} WAVES;

/* one step: for all pixels from x1,y1 to x2,y2 */
typedef struct
{
	int x1, y1, x2, y2;
	int width, height;              /* the picture */
	int lx, ly, lw, bw;             /* the layer: where, how wide; its buffer */
	int base;                       /* how light its title bar is, or 0: as it is */
	uint tint, ink;
	int parts;                      /* how many follow; the window itself is the first */
	int soft, bx, by, bpitch, bh;   /* the blurred picture: from bx,by, a quarter of the size */
	int w;                          /* of a title bar's picture */
	int down;                       /* the picture has been dragged down */
	int dots, colour;
	uint stamp;
} STEP;

/* what is kept for the finer letters, for each pixel: stamp, the pixel, and its four parts */
#define NOTE 6

FN uint px_mix(uint below, uint above, int part)
{
	uint rb = (((below & 0xff00ffu) * (uint)(256 - part) + (above & 0xff00ffu) * (uint)part) >> 8) & 0xff00ffu;
	uint g = (((below & 0x00ff00u) * (uint)(256 - part) + (above & 0x00ff00u) * (uint)part) >> 8) & 0x00ff00u;

	return rb | g;
}

FN uint px_blend(uint bg, uint fg, int r, int g, int b)
{
	int br = (int)(bg >> 16 & 255u), bb = (int)(bg >> 8 & 255u), bc = (int)(bg & 255u);

	br += (((int)(fg >> 16 & 255u) - br) * r + 32) >> 6;
	bb += (((int)(fg >> 8 & 255u) - bb) * g + 32) >> 6;
	bc += (((int)(fg & 255u) - bc) * b + 32) >> 6;
	return (uint)br << 16 | (uint)bb << 8 | (uint)bc;
}

FN int px_light(uint c)
{
	return (int)(((c >> 16 & 255u) * 5u + (c >> 8 & 255u) * 9u + (c & 255u) * 2u) >> 4);
}

FN uint px_tint(uint c, uint tint, int base)
{
	int at = px_light(c), k, v;
	uint all = 0xff000000u;

	for (k = 16; k >= 0; k -= 8)
	{
		v = (int)(tint >> k & 255u);
		v = at <= base ? v * at / base : v + (255 - v) * (at - base) / (256 - base);
		all |= (uint)v << k;
	}
	return all;
}

FN int px_near(uint a, uint b)
{
	int r = (int)(a >> 16 & 255u) - (int)(b >> 16 & 255u);
	int g = (int)(a >> 8 & 255u) - (int)(b >> 8 & 255u);
	int c = (int)(a & 255u) - (int)(b & 255u);

	return r > -3 && r < 3 && g > -3 && g < 3 && c > -3 && c < 3;
}

FN int px_five(OWN const int *s) { return (s[-2] + 2 * s[-1] + 3 * s[0] + 2 * s[1] + s[2] + 4) / 9; }

#define F_SHAPE(c) ((c).fg >> 24 == 1u)

/* one quarter of a shape's pixel.  part: how much of its own colour one sees, of 256 */
FN uint px_quarter(DEV const FINECELL *f, int k, int j, uint bg, uint under, int part)
{
	DEV const uchar *c = &f->c[k][j * 3];
	int a = (int)(f->fg >> (18 - 6 * (k * 2 + j)) & 63u);
	uint v = (uint)c[0] << 16 | (uint)c[1] << 8 | (uint)c[2];

	if (part < 256)
		v = px_mix(under, v, part);
	return a == 63 ? v : a == 0 ? bg & 0xffffffu : px_mix(bg, v, (a * 256 + 31) / 63);
}

/* a pixel of a letter or a shape: gives what the picture gets, and notes down its finer parts */
FN uint px_note(int x, int y, FIX STEP *o, DEV const uint *p, DEV const FINECELL *f, DEV uint *note, uint fg, uint bg,
                uint under, int part)
{
	int at = (y - o->ly) * o->bw + (x - o->lx), sum = 0, i, k, j;
	DEV uint *n = note + (y * o->width + x) * NOTE;
	int s[2][18];
	uint v;

	if (F_SHAPE(f[at]))
	{
		uint rb = 0x20002u, g = 2u;

		for (k = 0; k < 4; k++)
		{
			v = px_quarter(f + at, k >> 1, k & 1, bg, under, part);
			rb += v & 0xff00ffu;
			g += v >> 8 & 0xffu;
			n[2 + k] = 0xff000000u | v;
		}
		v = 0xff000000u | (rb >> 18 & 0xffu) << 16 | (g >> 2) << 8 | (rb >> 2 & 0xffu);
		n[0] = o->stamp;
		n[1] = v;
		if (o->dots < 2)
			n[2] = v;
		return v;
	}

	for (i = 0; i < 6; i++)
		sum += f[at].c[0][i] + f[at].c[1][i];
	sum = (sum + 6) / 12;
	v = 0xff000000u | px_blend(bg, fg, sum, sum, sum);
	for (k = 0; k < 2; k++)
		for (j = 0; j < 6; j++)
		{
			s[k][6 + j] = f[at].c[k][j];
			s[k][j] = o->colour && x > o->lx && P_FLAG(p[at - 1]) == F_FINE && !F_SHAPE(f[at - 1]) ? f[at - 1].c[k][j] : 0;
			s[k][12 + j] = o->colour && x + 1 < o->lx + o->lw && P_FLAG(p[at + 1]) == F_FINE && !F_SHAPE(f[at + 1]) ? f[at + 1].c[k][j] : 0;
		}
	n[0] = o->stamp;
	n[1] = v;
	if (o->dots < 2)
	{
		int h[9];

		for (j = 0; j < 9; j++)
			h[j] = (s[0][2 * j] + s[0][2 * j + 1] + s[1][2 * j] + s[1][2 * j + 1] + 2) / 4;
		n[2] = 0xff000000u | px_blend(bg, fg, px_five(h + 3), px_five(h + 4), px_five(h + 5));
		return v;
	}
	for (k = 0; k < 2; k++)
		for (j = 0; j < 2; j++)
		{
			OWN const int *c = &s[k][6 + j * 3];
			int m = (c[0] + c[1] + c[2] + 1) / 3;

			n[2 + k * 2 + j] = 0xff000000u | (o->colour ? px_blend(bg, fg, px_five(c), px_five(c + 1), px_five(c + 2))
			                                            : px_blend(bg, fg, m, m, m));
		}
	return v;
}

/* a window as it is */
FN void px_plain(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *p, DEV const FINECELL *f, DEV uint *note)
{
	int i = (y - o->ly) * o->bw + (x - o->lx);
	uint v = p[i], c = P_FLAG(v);
	DEV uint *d = out + y * o->width + x;

	if (c == F_CLEAR)
		return;
	if (c == F_INVERT)
		*d ^= 0x00ffffffu;
	else if (c == F_FINE && o->base)
		*d = px_note(x, y, o, p, f, note, px_tint(f[i].fg, o->tint, o->base), px_tint(f[i].bg, o->tint, o->base), 0u, 256);
	else if (c == F_FINE)
		*d = px_note(x, y, o, p, f, note, f[i].fg, f[i].bg, 0u, 256);
	else if (o->base)
		*d = px_tint(P_RGB(v), o->tint, o->base);
	else
		*d = 0xff000000u | P_RGB(v);
}

/* ---- what is below, blurred: a quarter of the size, the mean of 7 x 7, twice ---- */

FN void px_small(int x, int y, FIX STEP *o, DEV const uint *out, DEV uint *to)
{
	int px = o->bx + x * 4, py = o->by + y * 4, k;
	uint rb = 0, g = 0, v;

	px = px > o->width - 4 ? o->width - 4 : px;
	py = py > o->height - 4 ? o->height - 4 : py;
	for (k = 0; k < 16; k++)
	{
		v = out[(py + (k >> 2)) * o->width + px + (k & 3)];
		rb += v & 0xff00ffu;
		g += v >> 8 & 0xffu;
	}
	to[y * o->bpitch + x] = (rb >> 20 & 0xffu) << 16 | (g >> 4) << 8 | (rb >> 4 & 0xffu);
}

/* step: from one to the next, 1 or a line; at: which one of n */
FN uint px_seven(DEV const uint *from, int step, int at, int n)
{
	uint rb = 0, g = 0, v;
	int k, i;

	for (k = -3; k <= 3; k++)
	{
		i = at + k < 0 ? 0 : at + k >= n ? n - 1 : at + k;
		v = from[(i - at) * step];
		rb += v & 0xff00ffu;
		g += v >> 8 & 0xffu;
	}
	return (rb >> 16) / 7u << 16 | g / 7u << 8 | (rb & 0xffffu) / 7u;
}

FN void px_across(int x, int y, FIX STEP *o, DEV const uint *from, DEV uint *to)
{
	to[y * o->bpitch + x] = px_seven(from + y * o->bpitch + x, 1, x, o->bpitch);
}

FN void px_downwards(int x, int y, FIX STEP *o, DEV const uint *from, DEV uint *to)
{
	to[y * o->bpitch + x] = px_seven(from + y * o->bpitch + x, o->bpitch, y, o->bh);
}

FN uint px_blurred(int x, int y, FIX STEP *o, DEV const uint *blur)
{
	int fx = (x - o->bx) & 3, fy = (y - o->by) & 3, c;
	DEV const uint *a = blur + ((y - o->by) >> 2) * o->bpitch + ((x - o->bx) >> 2);
	uint v = 0, a0 = a[0], a1 = a[1], b0 = a[o->bpitch], b1 = a[o->bpitch + 1];

	for (c = 16; c >= 0; c -= 8)
		v = v << 8 | (((a0 >> c & 255u) * (uint)(4 - fx) + (a1 >> c & 255u) * (uint)fx) * (uint)(4 - fy)
		            + ((b0 >> c & 255u) * (uint)(4 - fx) + (b1 >> c & 255u) * (uint)fx) * (uint)fy) / 16u;
	return v;
}

/* v is partly there, on top of b */
FN uint px_over(uint v, uint flag, uint b)
{
	uint left = 250u - (flag - 2u), r = 0, c;
	int i;

	for (i = 16; i >= 0; i -= 8)
	{
		c = (v >> i & 255u) + ((b >> i & 255u) * left + 125u) / 250u;
		r = r << 8 | (c > 255u ? 255u : c);
	}
	return r;
}

/* a part of a window that one sees through */
FN void px_glass(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *p, DEV const FINECELL *f, DEV uint *note,
                 DEV const SEEPART *part, DEV const uint *blur)
{
	int i = (y - o->ly) * o->bw + (x - o->lx), k, t = 0, opaque, flags;
	uint v = p[i], c = P_FLAG(v), key, under, fg, bg;
	DEV uint *d = out + y * o->width + x;

	if (c == F_CLEAR)
		return;
	if (c == F_INVERT)
	{
		*d ^= 0x00ffffffu;
		return;
	}
	for (k = 1; k < o->parts; k++)
		if (x >= part[k].x && y >= part[k].y && x < part[k].x + part[k].w && y < part[k].y + part[k].h)
			t = k;
	opaque = part[t].opaque;
	flags = part[t].flags;
	key = part[t].key;
	under = opaque < 100 && o->soft && flags & F_BLUR ? px_blurred(x, y, o, blur) : *d & 0xffffffu;
	if (c == F_FINE)
	{
		fg = f[i].fg;
		bg = f[i].bg;
		if (opaque < 100 && flags & F_ALL)
			fg = px_mix(under, fg, opaque * 256 / 100);
		if (opaque < 100 && (flags & F_ALL || px_near(bg, key)))
			bg = px_mix(under, bg, opaque * 256 / 100);
		*d = px_note(x, y, o, p, f, note, fg, bg, under, opaque < 100 && flags & F_ALL ? opaque * 256 / 100 : 256);
		return;
	}
	v = P_RGB(v);
	if (F_SEE(c) && opaque < 100 && !(flags & F_ALL))
		v = px_over(v, c, px_mix(under, key, opaque * 256 / 100));
	else if (opaque < 100 && (flags & F_ALL || px_near(v, key)))
		v = px_mix(under, v, opaque * 256 / 100);
	*d = 0xff000000u | v;
}

/* a title bar in a theme: its picture, and where its name is */
FN void px_bar(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *p, DEV const FINECELL *f, DEV uint *note,
               DEV const uint *pic, DEV const uchar *text)
{
	int i = (y - o->ly) * o->w + (x - o->lx), v;
	uint c = pic[i], in = c >> 24;
	DEV uint *d = out + y * o->width + x;

	if (!in)
		return;
	if (in < 255u)
	{
		*d = 0xff000000u | px_mix(*d, c, (int)in);
		return;
	}
	v = text[i];
	if (v)
	{
		if (P_FLAG(p[(y - o->ly) * o->bw + (x - o->lx)]) == F_FINE)
		{
			*d = px_note(x, y, o, p, f, note, o->ink, c & 0xffffffu, 0u, 256);
			return;
		}
		c = 0xff000000u | px_mix(c, o->ink, v + (v >> 7));
	}
	*d = c;
}

/*
 * A window on its way: its picture, lw x bw, at lx,ly in another size.  bx, by: how far
 * it is in the picture from one quarter of a pixel here to the next, 1/65536; parts: how
 * much one sees of it, 0 to 256; soft: how much of the water's colour, tint, is in it
 */
FN void px_fly(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *pic)
{
	uint r = 0, g = 0, b = 0, seen = 0, v;
	int i, k, sx, sy;
	DEV uint *d = out + y * o->width + x;

	for (i = 0; i < 4; i++)
	{
		sy = (((y - o->ly) * 4 + i) * o->by + o->by / 2) >> 16;
		if (sy >= o->bw)
			continue;
		for (k = 0; k < 4; k++)
		{
			sx = (((x - o->lx) * 4 + k) * o->bx + o->bx / 2) >> 16;
			if (sx >= o->lw)
				continue;
			v = pic[sy * o->lw + sx];
			if (!(v >> 24))
				continue;
			seen++;
			r += v >> 16 & 255u;
			g += v >> 8 & 255u;
			b += v & 255u;
		}
	}
	if (seen)
		*d = 0xff000000u | px_mix(*d, px_mix(r / seen << 16 | g / seen << 8 | b / seen, o->tint, o->soft),
		                          (int)seen * o->parts / 16);
}

FN void px_keep(int x, int y, FIX STEP *o, DEV const uint *out, DEV uint *to)
{
	to[y * o->width + x] = out[y * o->width + x];
}

/* The picture as seen through water with the waves of 'parts' windows in it, which add up
 * where they meet; 'from' is what it was */
FN void px_water(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *from, DEV const WAVES *wave)
{
	float ox = 0.0f, oy = 0.0f, light = 0.0f, dx, dy, ax, ay, r, d, e, m, v, c1, p1;
	int k, sx, sy, fx, fy, x2, y2, c, add;
	uint a, b, p;

	for (k = 0; k < o->parts; k++)
	{
		dx = (float)x - wave[k].x;
		dy = (float)y - wave[k].y;
		ax = (dx < 0.0f ? -dx : dx) - wave[k].w;
		ay = (dy < 0.0f ? -dy : dy) - wave[k].h;
		ax = ax < 0.0f ? 0.0f : ax;
		ay = ay < 0.0f ? 0.0f : ay;
		if (ax > wave[k].round + wave[k].reach || ay > wave[k].round + wave[k].reach)
			continue;
		r = F_SQRT(ax * ax + ay * ay);
		if (r < 1.0f)
			continue;
		d = r - wave[k].round;
		m = d < 0.0f ? wave[k].round : wave[k].reach;
		e = d < 0.0f ? -d : d;                  /* so far from the edge */
		if (e >= m || e >= wave[k].front)
			continue;
		p1 = (e - wave[k].front) * wave[k].k;
		e = 1.0f - e / m;
		e = e * e * (3.0f - 2.0f * e) * (p1 > -3.0f ? -p1 / 3.0f : 1.0f) * wave[k].high;
		v = e * F_SIN(p1);
		c1 = e * F_SIN(p1 + 1.5707963f);
		if (d < 0.0f)
		{
			v = -v;
			c1 = -c1;
		}
		dx = dx < 0.0f ? -ax / r : ax / r;
		dy = dy < 0.0f ? -ay / r : ay / r;
		ox += v * dx;
		oy += v * dy;
		light += c1 * (dx * 0.5f + dy * 0.85f);         /* it comes from above, on the left */
	}
	if (ox == 0.0f && oy == 0.0f)
		return;
	sx = x * 256 + (int)(ox * 256.0f);
	sy = y * 256 + (int)(oy * 256.0f);
	sx = sx < o->lx * 256 ? o->lx * 256 : sx > (o->width - 1) * 256 ? (o->width - 1) * 256 : sx;
	sy = sy < o->ly * 256 ? o->ly * 256 : sy > (o->height - 1) * 256 ? (o->height - 1) * 256 : sy;
	fx = sx & 255;
	fy = sy & 255;
	sx >>= 8;
	sy >>= 8;
	x2 = sx + 1 < o->width ? sx + 1 : sx;
	y2 = sy + 1 < o->height ? sy + 1 : sy;
	a = px_mix(from[sy * o->width + sx], from[sy * o->width + x2], fx);
	b = px_mix(from[y2 * o->width + sx], from[y2 * o->width + x2], fx);
	p = px_mix(a, b, fy);
	add = (int)(light * 5.0f);
	add = add > 28 ? add * 3 - 56 : add;            /* it glitters */
	a = 0xffu;
	for (k = 16; k >= 0; k -= 8)
	{
		c = (int)(p >> k & 255u) + add;
		a = a << 8 | (uint)(c < 0 ? 0 : c > 255 ? 255 : c);
	}
	out[y * o->width + x] = a;
}

/* ---- the finished picture with the finer letters ---- */

/* twice as wide and high */
FN void px_twice(int x, int y, FIX STEP *o, DEV const uint *out, DEV const uint *note, DEV uint *big)
{
	uint v = out[y * o->width + x];
	DEV const uint *n = note + ((y - o->down) * o->width + x) * NOTE;
	DEV uint *d = big + y * 4 * o->width + x * 2;
	int fine = y >= o->down && n[0] == o->stamp && n[1] == v;

	d[0] = fine ? n[2] : v;
	d[1] = fine ? n[3] : v;
	d[o->width * 2] = fine ? n[4] : v;
	d[o->width * 2 + 1] = fine ? n[5] : v;
}

FN void px_once(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *note)
{
	DEV const uint *n = note + ((y - o->down) * o->width + x) * NOTE;
	DEV uint *d = out + y * o->width + x;

	if (y >= o->down && n[0] == o->stamp && n[1] == *d)
		*d = n[2];
}

#endif
