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
 * Waves on frosted glass: rings that have left the edge of an icon.  They are more SEEPARTs
 * behind those of the window: x, y, w, h the icon, opaque how far they have come, in 16ths of
 * a pixel, flags how high they are, 256: as usual
 */
#define RING_REACH 120.0f
#define RING_LONG  12.0f                /* from one wave to the next */

typedef struct
{
	int x, y;                       /* one sees what is so far away */
	int light;
} RINGS;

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
	/*
	 * px_fly(): the picture is sucked into a small place, or comes out of it.  Along the way
	 * (across if 'along' is 1, down if 2) it reaches from g[2] to g[3], and it gets narrower
	 * from g[0] to g[1], from its own two sides g[4], g[5] to those of the place g[6], g[7]:
	 * by so much as g[8] says.  Negative: the picture is the other way round
	 */
	int along;
	float g[9];
	int rings;                      /* px_glass(): so many, behind the 'parts' */
} STEP;

/* the top byte of a pixel in the picture that has finer parts.  All others have ff: so one of the same colour that
 * covers it later is not taken for it, or the edges of the letters below would shine through */
#define NOTED 0xfe000000u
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
#define F_NOTHING(c) (((c).bg >> 24 & 15u) == 2u)       /* the window has nothing below the shape */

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
		v = NOTED | (rb >> 18 & 0xffu) << 16 | (g >> 2) << 8 | (rb >> 2 & 0xffu);
		n[0] = o->stamp;
		n[1] = v;
		if (o->dots < 2)
			n[2] = v;
		return v;
	}

	for (i = 0; i < 6; i++)
		sum += f[at].c[0][i] + f[at].c[1][i];
	sum = (sum + 6) / 12;
	v = NOTED | px_blend(bg, fg, sum, sum, sum);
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
		*d = px_note(x, y, o, p, f, note, f[i].fg, F_NOTHING(f[i]) ? *d & 0xffffffu : f[i].bg, 0u, 256);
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

/* all of them at one point, where they add up; it stays within x1..y2 */
FN RINGS px_rings(int x, int y, DEV const SEEPART *s, int n, int x1, int y1, int x2, int y2)
{
	RINGS r;
	float ox = 0.0f, oy = 0.0f, l = 0.0f, dx, dy, ax, ay, d, e, v, far;
	int k;

	for (k = 0; k < n; k++)
	{
		/* from the edge of the icon, with round corners */
		dx = (float)(x - s[k].x) - (float)s[k].w * 0.5f + 0.5f;
		dy = (float)(y - s[k].y) - (float)s[k].h * 0.5f + 0.5f;
		ax = (dx < 0.0f ? -dx : dx) - (float)s[k].w * 0.3f;
		ay = (dy < 0.0f ? -dy : dy) - (float)s[k].h * 0.3f;
		ax = ax < 0.0f ? 0.0f : ax;
		ay = ay < 0.0f ? 0.0f : ay;
		d = F_SQRT(ax * ax + ay * ay);
		if (d < 0.5f)
			continue;
		far = d - (float)s[k].w * 0.2f;
		if (far >= RING_REACH || far < -4.0f)
			continue;
		e = (far - (float)s[k].opaque * 0.0625f) / RING_LONG;
		if (e > 2.4f || e < -2.4f)
			continue;
		v = 1.0f - (far < 0.0f ? 0.0f : far) / RING_REACH;
		v = v * v * F_EXP(-0.9f * e * e) * F_SIN(e * 6.2831853f) * (float)s[k].flags * 0.00390625f;
		ax = (dx < 0.0f ? -ax : ax) / d;
		ay = (dy < 0.0f ? -ay : ay) / d;
		ox += ax * v;
		oy += ay * v;
		l -= (ax * 0.6f + ay * 0.8f) * v;
	}
	k = x + (int)(ox * 14.0f);
	r.x = k < x1 ? x1 : k >= x2 ? x2 - 1 : k;
	k = y + (int)(oy * 14.0f);
	r.y = k < y1 ? y1 : k >= y2 ? y2 - 1 : k;
	l = l > 1.6f ? 1.6f : l < -1.6f ? -1.6f : l;
	r.light = (int)(l * 34.0f);
	return r;
}

FN uint px_lit(uint v, int add)
{
	uint r = 0;
	int i, c;

	for (i = 16; i >= 0; i -= 8)
	{
		c = (int)(v >> i & 255u) + add;
		r = r << 8 | (uint)(c < 0 ? 0 : c > 255 ? 255 : c);
	}
	return r;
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
	RINGS ring;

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
	ring.light = 0;
	if (opaque < 100 && o->soft && flags & F_BLUR)
	{
		ring.x = x;
		ring.y = y;
		if (o->rings)
			ring = px_rings(x, y, part + o->parts, o->rings, o->x1, o->y1, o->x2, o->y2);
		under = px_blurred(ring.x, ring.y, o, blur);
	}
	else
		under = *d & 0xffffffu;
	if (c == F_FINE)
	{
		fg = f[i].fg;
		bg = f[i].bg;
		if (opaque < 100 && flags & F_ALL)
			fg = px_mix(under, fg, opaque * 256 / 100);
		if (F_NOTHING(f[i]))
			bg = *d & 0xffffffu;
		else if (opaque < 100 && (flags & F_ALL || px_near(bg, key)))
			bg = px_lit(px_mix(under, bg, opaque * 256 / 100), ring.light);
		*d = px_note(x, y, o, p, f, note, fg, bg, under, opaque < 100 && flags & F_ALL ? opaque * 256 / 100 : 256);
		return;
	}
	v = P_RGB(v);
	if (F_SEE(c) && opaque < 100 && !(flags & F_ALL))
		v = px_over(v, c, px_mix(under, key, opaque * 256 / 100));
	else if (opaque < 100 && (flags & F_ALL || px_near(v, key)))
		v = px_lit(px_mix(under, v, opaque * 256 / 100), ring.light);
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
FN void px_suck(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *pic)
{
	uint r = 0, g = 0, b = 0, seen = 0, v;
	int i, sx, sy, across = o->along == 1 || o->along == -1;
	DEV uint *d = out + y * o->width + x;
	float u, w, q, k, a, e;

	for (i = 0; i < 16; i++)
	{
		u = (float)x + ((float)(i & 3) + 0.5f) * 0.25f;
		w = (float)y + ((float)(i >> 2) + 0.5f) * 0.25f;
		if (!across)
		{
			q = u;
			u = w;
			w = q;
		}
		q = (u - o->g[2]) / (o->g[3] - o->g[2]);
		if (!(q >= 0.0f && q < 1.0f))
			continue;
		k = (u - o->g[0]) / (o->g[1] - o->g[0]);
		k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
		k = k * k * (3.0f - 2.0f * k) * o->g[8];
		a = o->g[4] + (o->g[6] - o->g[4]) * k;
		e = o->g[5] + (o->g[7] - o->g[5]) * k;
		w = (w - a) / (e - a);
		if (!(w >= 0.0f && w < 1.0f))
			continue;
		if (o->along < 0)
			q = 1.0f - q;
		sx = (int)((across ? q : w) * (float)o->lw);
		sy = (int)((across ? w : q) * (float)o->bw);
		sx = sx < 0 ? 0 : sx >= o->lw ? o->lw - 1 : sx;
		sy = sy < 0 ? 0 : sy >= o->bw ? o->bw - 1 : sy;
		v = pic[sy * o->lw + sx];
		if (!(v >> 24))
			continue;
		seen++;
		r += v >> 16 & 255u;
		g += v >> 8 & 255u;
		b += v & 255u;
	}
	if (seen)
		*d = 0xff000000u | px_mix(*d, r / seen << 16 | g / seen << 8 | b / seen, (int)seen * o->parts / 16);
}

FN void px_fly(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *pic)
{
	uint r = 0, g = 0, b = 0, seen = 0, v;
	int i, k, sx, sy;
	DEV uint *d = out + y * o->width + x;

	if (o->along)
	{
		px_suck(x, y, o, out, pic);
		return;
	}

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

/* the live picture: bw x by of its pixels, below what has been drawn there (live.h).  base: no finer parts */
FN uint px_of(DEV const uint *p, FIX STEP *o, int x, int y)
{
	return p[(y < 0 ? 0 : y >= o->by ? o->by - 1 : y) * o->bw + (x < 0 ? 0 : x >= o->bw ? o->bw - 1 : x)];
}

FN void px_live(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *p, DEV uint *note)
{
	DEV uint *d = out + y * o->width + x, *n = note + (y * o->width + x) * NOTE;
	uint rb = 0x20002u, g = 2u, v;
	int k;

	if (*d >> 28 != 0xeu)
		return;
	for (k = 0; k < 4; k++)
	{
		/* where the middle of this quarter is, in 256ths of its pixels */
		int px = (int)(((float)(x * 4 + (k & 1) * 2 + 1) * (float)o->bw / (float)(o->width * 4) - 0.5f) * 256.0f + 256.0f) - 256;
		int py = (int)(((float)(y * 4 + (k >> 1) * 2 + 1) * (float)o->by / (float)(o->height * 4) - 0.5f) * 256.0f + 256.0f) - 256;
		int ax = px >> 8, ay = py >> 8;

		v = px_mix(px_mix(px_of(p, o, ax, ay), px_of(p, o, ax + 1, ay), px & 255),
		           px_mix(px_of(p, o, ax, ay + 1), px_of(p, o, ax + 1, ay + 1), px & 255), py & 255) & 0xffffffu;
		rb += v & 0xff00ffu;
		g += v >> 8 & 0xffu;
		if (!o->base)
			n[2 + k] = 0xff000000u | v;
	}
	v = NOTED | (rb >> 18 & 0xffu) << 16 | (g >> 2) << 8 | (rb >> 2 & 0xffu);
	*d = v;
	if (o->base)
		return;
	n[0] = o->stamp;
	n[1] = v;
	if (o->dots < 2)
		n[2] = v;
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

/*
 * ---- a magnifying glass: a window that shows what is below it in another way ----
 *
 * px_finer() first takes what is there out of the picture, with the finer parts of each pixel:
 * from bx,by, bpitch x bh quarters.  So the glass sees all that the display could show, and
 * what it shows is as fine again: another glass above it finds that, and magnifies it further.
 * base: there are no finer parts
 */
FN void px_finer(int x, int y, FIX STEP *o, DEV const uint *out, DEV const uint *note, DEV uint *to)
{
	int i = (y + o->by) * o->width + x + o->bx, k;
	uint v = out[i];

	for (k = 0; k < 4; k++)
		to[(y * 2 + (k >> 1)) * o->bpitch + x * 2 + (k & 1)] =
			!o->base && o->dots > 1 && note[i * NOTE] == o->stamp && note[i * NOTE + 1] == v ? note[i * NOTE + 2 + k] : v;
}

typedef struct
{
	float r, g, b;
} TONE;

/* g[]: the middle of the glass, half its width, how much it magnifies, the time in seconds */
enum { SEE_AS_IT_IS, SEE_BLOCKS, SEE_SOFT, SEE_SHARP, SEE_RELIEF, SEE_EDGES, SEE_INVERTED, SEE_TUBE, SEE_DOTS, SEE_WATER, SEE_WAYS };

FN float f_least(float a, float b) { return a < b ? a : b; }
FN float f_most(float a, float b)  { return a > b ? a : b; }
FN float f_part(float v)           { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
FN float f_down(float v)           { int i = (int)v; return (float)(v < (float)i ? i - 1 : i); }

FN TONE px_tone(float r, float g, float b)
{
	TONE t;

	t.r = r;
	t.g = g;
	t.b = b;
	return t;
}

FN TONE px_to(TONE a, TONE b, float part)
{
	return px_tone(a.r + (b.r - a.r) * part, a.g + (b.g - a.g) * part, a.b + (b.b - a.b) * part);
}

FN float px_grey(TONE t) { return t.r * 0.3f + t.g * 0.59f + t.b * 0.11f; }

FN uint px_dot(FIX STEP *o, DEV const uint *p, int x, int y)
{
	x = x < 0 ? 0 : x >= o->bpitch ? o->bpitch - 1 : x;
	y = y < 0 ? 0 : y >= o->bh ? o->bh - 1 : y;
	return p[y * o->bpitch + x];
}

/* at a place of the screen, also between its pixels */
FN TONE px_at(FIX STEP *o, DEV const uint *p, float x, float y)
{
	float u = (x - (float)o->bx) * 2.0f - 0.5f, v = (y - (float)o->by) * 2.0f - 0.5f;
	float iu = f_down(u), iv = f_down(v), s[4];
	int a = (int)iu, b = (int)iv, k;
	uint c[4];
	TONE t = px_tone(0.0f, 0.0f, 0.0f);

	u -= iu;
	v -= iv;
	c[0] = px_dot(o, p, a, b);
	c[1] = px_dot(o, p, a + 1, b);
	c[2] = px_dot(o, p, a, b + 1);
	c[3] = px_dot(o, p, a + 1, b + 1);
	s[0] = (1.0f - u) * (1.0f - v);
	s[1] = u * (1.0f - v);
	s[2] = (1.0f - u) * v;
	s[3] = u * v;
	for (k = 0; k < 4; k++)
	{
		t.r += (float)(c[k] >> 16 & 255u) * s[k];
		t.g += (float)(c[k] >> 8 & 255u) * s[k];
		t.b += (float)(c[k] & 255u) * s[k];
	}
	return t;
}

/* what the glass makes of x,y; d is from one pixel that one sees to the next, below the glass */
FN TONE px_seen(FIX STEP *o, DEV const uint *p, float x, float y, float d, float sx, float sy)
{
	TONE t, a, b, c, e;
	float u, v, w, q;
	int i, k;

	switch (o->along)
	{
	case SEE_SOFT:
		t = px_tone(0.0f, 0.0f, 0.0f);
		u = 0.0f;
		for (k = -3; k <= 3; k++)
			for (i = -3; i <= 3; i++)
			{
				w = F_EXP(-0.16f * (float)(i * i + k * k));
				a = px_at(o, p, x + (float)i * 1.6f, y + (float)k * 1.6f);
				t = px_tone(t.r + a.r * w, t.g + a.g * w, t.b + a.b * w);
				u += w;
			}
		return px_tone(t.r / u, t.g / u, t.b / u);
	case SEE_SHARP:
	case SEE_RELIEF:
	case SEE_EDGES:
		d = f_most(d, 0.5f);
		t = px_at(o, p, x, y);
		a = px_at(o, p, x - d, y);
		b = px_at(o, p, x + d, y);
		c = px_at(o, p, x, y - d);
		e = px_at(o, p, x, y + d);
		if (o->along == SEE_SHARP)
		{
			u = 1.1f;
			return px_tone(t.r + (4.0f * t.r - a.r - b.r - c.r - e.r) * u, t.g + (4.0f * t.g - a.g - b.g - c.g - e.g) * u,
			               t.b + (4.0f * t.b - a.b - b.b - c.b - e.b) * u);
		}
		u = px_grey(b) - px_grey(a);
		v = px_grey(e) - px_grey(c);
		if (o->along == SEE_RELIEF)
		{
			w = 138.0f - (u + v) * 0.9f;
			return px_tone(w * 1.02f, w, w * 0.92f);
		}
		w = F_SQRT(u * u + v * v);
		q = w > 0.5f ? 1.0f / w : 0.0f;
		w = f_least(f_most(w - 9.0f, 0.0f) * 2.4f, 255.0f);
		u = u * q * 0.5f + 0.5f;
		v = v * q * 0.5f + 0.5f;
		return px_tone(w * (0.25f + 0.75f * u), w * (0.35f + 0.65f * v), w * (1.0f - 0.6f * u * v));
	case SEE_INVERTED:
		t = px_at(o, p, x, y);
		return px_tone(255.0f - t.r, 255.0f - t.g, 255.0f - t.b);
	case SEE_TUBE:
		/* three colours beside each other, and dark lines in between */
		t = px_at(o, p, x, y);
		u = sx * 0.5f;
		u = (u - f_down(u)) * 3.0f;
		v = sy * 0.3333333f;
		v = v - f_down(v);
		w = 1.55f - 1.5f * (v - 0.5f) * (v - 0.5f) * 4.0f * 0.75f;
		return px_tone(t.r * w * (u < 1.0f ? 1.25f : 0.62f), t.g * w * (u >= 1.0f && u < 2.0f ? 1.25f : 0.62f),
		               t.b * w * (u >= 2.0f ? 1.25f : 0.62f));
	case SEE_DOTS:
		/* as in a comic: the darker, the larger */
		u = (sx + sy) * 0.17677670f;
		v = (sx - sy) * 0.17677670f;
		w = f_down(u) + 0.5f;
		q = f_down(v) + 0.5f;
		u -= w;
		v -= q;
		/* the middle of this dot, below the glass */
		a = px_at(o, p, x + ((w + q) * 2.8284271f - sx) * d, y + ((w - q) * 2.8284271f - sy) * d);
		w = 1.0f - px_grey(a) / 255.0f;
		w = F_SQRT(w) * 0.72f - F_SQRT(u * u + v * v);
		q = f_most(a.r, f_most(a.g, a.b)) + 1.0f;
		t = px_tone(a.r * 200.0f / q, a.g * 200.0f / q, a.b * 200.0f / q);
		return px_to(px_tone(255.0f, 250.0f, 232.0f), t, f_part(w * 6.0f + 0.5f));
	}
	return px_at(o, p, x, y);
}

FN TONE px_lens_one(FIX STEP *o, DEV const uint *p, float x, float y, uint was)
{
	float r = o->g[2], dx = (x - o->g[0]) / r, dy = (y - o->g[1]) / r, far, d, u, v, w, k, tx, ty;
	float soft = r * 2.0f;          /* an edge is one quarter wide */
	TONE t = px_tone((float)(was >> 16 & 255u), (float)(was >> 8 & 255u), (float)(was & 255u)), a;

	far = F_SQRT(dx * dx + dy * dy);
	/* the handle goes to the lower right: u along it, v across */
	u = (dx + dy) * 0.70710678f;
	v = (dy - dx) * 0.70710678f;
	/* the shadow of both */
	tx = u - 0.09f < 1.05f ? 1.05f : u - 0.09f > 2.36f ? 2.36f : u - 0.09f;
	w = F_SQRT((u - 0.09f - tx) * (u - 0.09f - tx) + v * v) - 0.09f;
	d = F_SQRT((dx - 0.05f) * (dx - 0.05f) + (dy - 0.08f) * (dy - 0.08f)) - 1.04f;
	w = f_most(f_least(w, d), 0.0f);
	w = 1.0f - f_part(w * 7.0f);
	t = px_to(t, px_tone(0.0f, 0.0f, 0.0f), w * w * 0.36f);
	/* the handle */
	tx = u < 1.05f ? 1.05f : u > 2.36f ? 2.36f : u;
	k = u < 1.3f ? 0.062f : 0.108f - (u - 2.0f) * (u - 2.0f) * 0.05f;
	d = F_SQRT((u - tx) * (u - tx) + v * v);
	w = f_part((k - d) * soft + 0.5f);
	if (w > 0.0f)
	{
		ty = v / k;
		d = f_part(1.0f - ty * ty);
		d = 0.35f + 0.65f * F_SQRT(d);
		a = u < 1.3f ? px_tone(226.0f, 190.0f, 104.0f)
		             : px_tone(118.0f + 9.0f * F_SIN(u * 46.0f + v * 30.0f), 58.0f + 6.0f * F_SIN(u * 46.0f + v * 30.0f), 30.0f);
		k = f_part(1.0f - (ty + 0.42f) * (ty + 0.42f) * 14.0f) * 95.0f;
		t = px_to(t, px_tone(a.r * d + k, a.g * d + k, a.b * d + k * 0.9f), w);
	}
	/* the glass */
	w = f_part((1.0f - far) * soft + 0.5f);
	if (w > 0.0f)
	{
		k = far * far;
		k = 1.0f / o->g[3] + (1.0f - 1.0f / o->g[3]) * k * k * k * 0.45f;       /* its edge bends more */
		tx = dx * r;
		ty = dy * r;
		if (o->along == SEE_BLOCKS)
		{
			tx = (f_down(tx / 9.0f) + 0.5f) * 9.0f;
			ty = (f_down(ty / 9.0f) + 0.5f) * 9.0f;
		}
		if (o->along == SEE_WATER)
		{
			d = F_SIN(far * 21.0f - o->g[4] * 6.0f) * (1.0f - far * far) * 7.0f / (far + 0.12f);
			tx += dx * d;
			ty += dy * d;
		}
		a = px_seen(o, p, o->g[0] + tx * k, o->g[1] + ty * k, k, dx * r, dy * r);
		if (o->along == SEE_BLOCKS)
		{
			/* each is a small tile */
			u = dx * r - tx;
			v = dy * r - ty;
			d = u < -3.6f || v < -3.6f ? 34.0f : u > 3.6f || v > 3.6f ? -34.0f : 0.0f;
			a = px_tone(a.r + d, a.g + d, a.b + d);
		}
		d = far * far;
		d = 1.0f - 0.42f * d * d * d * d;
		a = px_tone(a.r * d, a.g * d, a.b * d);
		/* the window that is mirrored in it, and a little light from below */
		d = F_SQRT((dx + 0.16f) * (dx + 0.16f) + (dy + 0.2f) * (dy + 0.2f));
		d = f_part((d - 0.60f) * 5.0f) * f_part((0.93f - far) * 12.0f) * f_part((-0.35f - dx - dy) * 2.2f);
		d = d * 0.42f + f_part(far - 0.55f) * f_part(dx + dy) * 0.16f;
		a = px_to(a, px_tone(255.0f, 255.0f, 255.0f), d);
		t = px_to(t, a, w);
	}
	/* the ring of brass around it */
	d = far - 1.03f;
	w = f_part((0.055f - (d < 0.0f ? -d : d)) * soft + 0.5f);
	if (w > 0.0f)
	{
		k = d / 0.055f;
		k = k < -1.0f ? -1.0f : k > 1.0f ? 1.0f : k;
		/* how far it looks towards the light, at the upper left */
		d = 0.62f - (dx + dy * 1.3f) / f_most(far, 0.1f) * k * 0.36f;
		u = f_part(1.0f - (k + 0.3f) * (k + 0.3f) * 6.0f) * f_part(0.3f - (dx + dy) * 0.5f) * 110.0f;
		t = px_to(t, px_tone(236.0f * d + u, 196.0f * d + u, 108.0f * d + u), w);
	}
	return t;
}

FN uint px_byte(float v) { return v <= 0.0f ? 0u : v >= 255.0f ? 255u : (uint)(v + 0.5f); }

FN void px_lens(int x, int y, FIX STEP *o, DEV uint *out, DEV const uint *p, DEV uint *note)
{
	DEV uint *d = out + y * o->width + x, *n = note + (y * o->width + x) * NOTE;
	uint rb = 0x20002u, g = 2u, v, was;
	int k;
	TONE t;

	/* far away from it nothing changes, and there may be finer letters */
	{
		float dx = (float)x + 0.5f - o->g[0], dy = (float)y + 0.5f - o->g[1], r = o->g[2];
		float u = (dx + dy) * 0.70710678f, w = (dy - dx) * 0.70710678f;

		if (dx * dx + dy * dy > r * r * 1.9f && !(u > 0.0f && u < r * 2.72f && w > r * -0.3f && w < r * 0.3f))
			return;
	}
	for (k = 0; k < 4; k++)
	{
		was = px_dot(o, p, (x - o->bx) * 2 + (k & 1), (y - o->by) * 2 + (k >> 1));
		t = px_lens_one(o, p, (float)x + 0.25f + 0.5f * (float)(k & 1), (float)y + 0.25f + 0.5f * (float)(k >> 1), was);
		v = px_byte(t.r) << 16 | px_byte(t.g) << 8 | px_byte(t.b);
		rb += v & 0xff00ffu;
		g += v >> 8 & 0xffu;
		if (!o->base)
			n[2 + k] = 0xff000000u | v;
	}
	v = NOTED | (rb >> 18 & 0xffu) << 16 | (g >> 2) << 8 | (rb >> 2 & 0xffu);
	*d = v;
	if (o->base)
		return;
	n[0] = o->stamp;
	n[1] = v;
	if (o->dots < 2)
		n[2] = v;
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
