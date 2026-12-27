/*
 * sysfont.c - the system font (8x16, 8x8, 6x6) as finer letters
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Programs ask for the system font as always, and get cells of the same size.  The letters in
 * them are drawn from the outlines of DejaVu Sans Mono (sysfont.inc, COPYING.DejaVu), with six
 * samples across and two down for each pixel, as XGDOS does it: doc/FINE-TEXT.txt.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "sysfont.h"
#include "sysfont.inc"

enum { ACROSS = 6, DOWN = 2, FULL = 64, ADVANCE = 1233 };

/* where the letters stand in a cell of a height, in 1/16 of it: the base line and the size */
#define BASE(h) ((h) > 12 ? 12.5f / 16 : (h) > 6 ? 6.25f / 8 : 4.7f / 6)
#define SIZE(h) ((h) > 12 ? 13.72f / 16 : (h) > 6 ? 7.6f / 8 : 5.9f / 6)

typedef struct
{
	int key;
	LETTERPIXEL *p;
} KNOWN;

static KNOWN known[4096];

static float *area;             /* how much the edges to the left cover, for each sample */
static int aw, ah;

/* an edge: the area to its right, in the way of font-rs */
static void edge(float x0, float y0, float x1, float y1)
{
	float dir = 1, dxdy, x, t;
	int y;

	if (y0 == y1)
		return;
	if (y0 > y1)
	{
		t = y0, y0 = y1, y1 = t;
		t = x0, x0 = x1, x1 = t;
		dir = -1;
	}
	dxdy = (x1 - x0) / (y1 - y0);
	x = x0;
	if (y0 < 0)
		x -= y0 * dxdy;
	for (y = y0 < 0 ? 0 : (int)y0; y < ah && y < y1; y++)
	{
		float *a = area + (size_t)y * (aw + 2);
		float top = y > y0 ? (float)y : y0, end = y + 1 < y1 ? (float)(y + 1) : y1, dy = end - top;
		float next = x + dxdy * dy, d = dy * dir, l = x < next ? x : next, r = x < next ? next : x;
		int i, first, last;

		x = next;
		l = l < 0 ? 0 : l > aw ? aw : l;
		r = r < 0 ? 0 : r > aw ? aw : r;
		first = (int)l;
		last = (int)ceilf(r);
		if (last <= first + 1)
		{
			float mid = (l + r) / 2 - first;

			a[first] += d * (1 - mid);
			a[first + 1] += d * mid;
			continue;
		}
		/* over several samples: the part of it that is left of each border */
		{
			float s = 1 / (r - l), before = 0;

			for (i = first; i < last; i++)
			{
				float a0 = i > l ? i - l : 0, a1 = i + 1 < r ? i + 1 - l : r - l;
				float in = d * s * (a1 - a0), mid = (a0 + a1) / 2 + l - i;

				a[i] += in * (1 - mid) + before;
				before = in * mid;
			}
			a[last] += before;
		}
	}
}

static void outline(const int16_t *p, float sx, float sy, float base, float slant)
{
	float x = 0, y = 0, x0 = 0, y0 = 0;
	bool open = false;

#define X(i) ((p[i] + slant * (p[(i) + 1] - 700)) * sx)
#define Y(i) (base - p[(i) + 1] * sy)
	for (;; )
	{
		int what = *p++;

		if (what < 2 && open)
			edge(x, y, x0, y0);
		if (!what)
			return;
		if (what == 1)
		{
			x = x0 = X(0), y = y0 = Y(0);
			open = true;
			p += 2;
		}
		else if (what == 2)
		{
			edge(x, y, X(0), Y(0));
			x = X(0), y = Y(0);
			p += 2;
		}
		else
		{
			float cx = X(0), cy = Y(0), ex = X(2), ey = Y(2), lx = x, ly = y;
			int i;

			for (i = 1; i <= 6; i++)
			{
				float t = i / 6.0f, u = 1 - t, nx = u * u * x + 2 * u * t * cx + t * t * ex, ny = u * u * y + 2 * u * t * cy + t * t * ey;

				edge(lx, ly, nx, ny);
				lx = nx, ly = ny;
			}
			x = ex, y = ey;
			p += 4;
		}
	}
#undef X
#undef Y
}

const LETTERPIXEL *sysfont_letter(int c, int w, int h, int effects)
{
	const uint16_t *at = effects & LETTER_BOLD ? bold_at : regular_at;
	const int16_t *data = effects & LETTER_BOLD ? bold : regular;
	int key, x, y, i, k;
	KNOWN *n;
	uint8_t *s;

	if (c == ' ')
		;                       /* no outline, and yet it is there */
	else if (c < 0 || c > 255 || !at[c])
		return NULL;
	if (w < 5 || h < 6 || w > 63 || h > 127)
		return NULL;
	key = 1 << 24 | c << 16 | w << 10 | h << 3 | (effects & 7);
	n = &known[(unsigned)(c * 37 + w * 5 + h * 131 + (effects & 7) * 1031) % (sizeof(known) / sizeof(*known))];
	if (n->key == key)
		return n->p;
	aw = w * ACROSS;
	ah = h * DOWN;
	area = calloc((size_t)(aw + 2) * ah, sizeof(float));
	s = malloc((size_t)aw * ah);
	free(n->p);
	n->key = 0;
	n->p = calloc((size_t)w * h, sizeof(LETTERPIXEL));
	if (!area || !s || !n->p)
	{
		free(area);
		free(s);
		return NULL;
	}
	if (at[c])
		outline(data + at[c], (float)aw / ADVANCE, SIZE(h) * ah / 2048, BASE(h) * ah, effects & LETTER_SKEW ? 0.2f : 0);
	for (y = 0; y < ah; y++)
	{
		float sum = 0;

		for (x = 0; x < aw; x++)
		{
			float v;

			sum += area[y * (aw + 2) + x];
			v = fabsf(sum);
			v = (v > 1 ? 1 : v) * (effects & LETTER_LIGHT ? 0.5f : 1);
			s[y * aw + x] = (uint8_t)(v * FULL + 0.5f);
		}
	}
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
		{
			LETTERPIXEL *p = &n->p[y * w + x];
			int sum = 0;

			for (k = 0; k < DOWN; k++)
			{
				const uint8_t *l = s + (size_t)(y * DOWN + k) * aw;

				for (i = -4; i < ACROSS + 4; i++)
				{
					int px = x * ACROSS + i, v = px < 0 || px >= aw ? 0 : l[px];

					p->near |= v != 0;
					if (i < 0 || i >= ACROSS)
						continue;
					p->c[k][i] = v;
					sum += v;
				}
			}
			p->mean = (sum + ACROSS * DOWN / 2) / (ACROSS * DOWN);
		}
	free(area);
	free(s);
	n->key = key;
	return n->p;
}
