/*
 * theme.c - title bars of windows in the manner of other systems: see theme.h
 *
 * Each of them is drawn here, line by line; there is nothing from those systems in it.
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "theme.h"
#include <string.h>

/* what is being painted */
static uint32_t *pic;
static int W, H;

static uint32_t blend(uint32_t a, uint32_t b, int part)
{
	uint32_t rb = ((a & 0xff00ff) * (256 - part) + (b & 0xff00ff) * part) >> 8 & 0xff00ff;
	uint32_t g = ((a & 0x00ff00) * (256 - part) + (b & 0x00ff00) * part) >> 8 & 0x00ff00;

	return 0xff000000u | rb | g;
}

static void dot(int x, int y, uint32_t c, int part)
{
	if (x >= 0 && y >= 0 && x < W && y < H && part > 0)
		pic[y * W + x] = part >= 256 ? 0xff000000u | c : blend(pic[y * W + x], c, part);
}

static void box(int x, int y, int w, int h, uint32_t c)
{
	int i, k;

	for (i = y < 0 ? 0 : y; i < y + h && i < H; i++)
		for (k = x < 0 ? 0 : x; k < x + w && k < W; k++)
			pic[i * W + k] = 0xff000000u | c;
}

/* its edges: light at the top and the left, dark at the bottom and the right */
static void edges(int x, int y, int w, int h, uint32_t light, uint32_t dark)
{
	box(x, y, w, 1, light);
	box(x, y, 1, h, light);
	box(x, y + h - 1, w, 1, dark);
	box(x + w - 1, y, 1, h, dark);
}

static void outline(int x, int y, int w, int h, uint32_t c)
{
	edges(x, y, w, h, c, c);
}

/* two diagonals, 'thick' wide */
static void cross(int x, int y, int size, int thick, uint32_t c)
{
	int i;

	for (i = 0; i < size; i++)
	{
		box(x + i, y + i, thick, 1, c);
		box(x + size - 1 - i, y + i, thick, 1, c);
	}
}

/* how much of the pixel x, y of a box of w, h with round corners is inside, 0 to 256 */
static int inside(int x, int y, int w, int h, int r, bool below)
{
	int i, k, n = 0, u, v, a, b;

	if (x < 0 || y < 0 || x >= w || y >= h)
		return 0;
	for (i = 0; i < 4; i++)
		for (k = 0; k < 4; k++)
		{
			u = x * 8 + i * 2 + 1;          /* in eighths of a pixel */
			v = y * 8 + k * 2 + 1;
			a = u < r * 8 ? r * 8 - u : u > (w - r) * 8 ? u - (w - r) * 8 : 0;
			b = v < r * 8 ? r * 8 - v : below && v > (h - r) * 8 ? v - (h - r) * 8 : 0;
			n += a * a + b * b <= r * r * 64;
		}
	return n * 16;
}

/* round corners at the top: there is nothing outside of them */
static void round_top(int r)
{
	int x, y, in;

	for (y = 0; y < r && y < H; y++)
		for (x = 0; x < W; x = x == r - 1 && W > 2 * r ? W - r : x + 1)
		{
			in = inside(x, y, W, H, r, false);
			if (in < 256)
				pic[y * W + x] = (uint32_t)(in * 255 / 256) << 24 | (pic[y * W + x] & 0xffffff);
		}
}

/* from where to where the name goes; false: there is none */
static bool name_at(const BAR *b, int *from, int *to)
{
	int x, y;

	*from = b->w;
	*to = 0;
	for (y = 0; y < b->h; y++)
		for (x = 0; x < b->w; x++)
			if (b->text[y * b->w + x] > 40)
			{
				if (x < *from)
					*from = x;
				if (x >= *to)
					*to = x + 1;
			}
	return *to > *from;
}

/* the part between the gadgets */
static void middle(const BAR *b, int *from, int *to)
{
	int i;

	*from = 0;
	*to = b->w;
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		if (b->x[i] < b->w / 2 && b->x[i] + b->cell > *from)
			*from = b->x[i] + b->cell;
		if (b->x[i] >= b->w / 2 && b->x[i] < *to)
			*to = b->x[i];
	}
}

/* one behind the other: 'back' and 'front' are what they are filled with */
static void two(int x, int y, int size, uint32_t line, uint32_t back, uint32_t front)
{
	int a = size * 3 / 5 + 1;

	box(x, y, a, a, back);
	outline(x, y, a, a, line);
	box(x + size - a, y + size - a, a, a, front);
	outline(x + size - a, y + size - a, a, a, line);
}

/* ---- BeOS and Haiku ---- */

static void haiku(const BAR *b, uint32_t *ink)
{
	uint32_t t = b->tint ? b->tint & 0xffffff : b->active ? 0xffcb00 : 0xd8d8d8, line, c;
	int size = H - 8 < b->cell - 6 ? H - 8 : b->cell - 6, x, y, i, gx, gy, in, dark, a = size * 4 / 9;

	line = blend(t, 0, b->active ? 130 : 90) & 0xffffff;
	for (y = 0; y < H; y++)
	{
		c = blend(t, 0xffffff, 110 - y * 110 / H);
		for (x = 0; x < W; x++)
		{
			in = inside(x - 1, y - 1, W - 2, H + 8, 5, false);
			dot(x, y, y == 1 || (x == 1 && y > 4) ? blend(c, 0xffffff, 150) : c, 256);
			dot(x, y, line, 256 - in);
		}
	}
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		gx = b->x[i] + (b->cell - size) / 2;
		gy = (H - size) / 2;
		for (y = 0; y < size; y++)
			for (x = 0; x < size; x++)
			{
				dot(gx + x, gy + y, line, inside(x, y, size, size, 4, true));
				/* light falls on it from the top left */
				dark = (x + y) * 220 / (2 * size);
				if (b->down[i])
					dark = 220 - dark;
				dot(gx + x, gy + y, blend(blend(t, 0xffffff, 220 - dark), 0, dark / 5),
				    inside(x - 1, y - 1, size - 2, size - 2, 3, true));
			}
		if (i == G_FULL)
		{
			outline(gx + 3, gy + 3, size - 6, size - 6, line);
			box(gx + 3, gy + 4, size - 6, 1, line);
		}
		if (i == G_ICON)
			box(gx + 4, gy + size - 6, size - 8, 2, line);
		if (i == G_DEPTH)
		{
			outline(gx + 3, gy + 3, a, a, line);
			box(gx + size - 3 - a, gy + size - 3 - a, a, a, line);
		}
	}
	round_top(6);
	*ink = b->active ? 0 : 0x606060;
}

/* ---- Windows 95 ---- */

static void win95(const BAR *b, uint32_t *ink)
{
	uint32_t face = 0xc0c0c0;
	int i, x, y, w = 16, h = H - 6 < 14 ? H - 6 : 14, d;

	box(0, 0, W, H, face);
	edges(0, 0, W, H + 2, 0xffffff, 0x808080);
	box(2, 2, W - 4, H - 2, b->active ? b->tint ? b->tint & 0xffffff : 0x000080 : 0x808080);
	if (w > b->cell - 1)
		w = b->cell - 1;
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		x = b->x[i] + (b->cell - w) / 2 - (i == G_CLOSE ? 2 : 0);
		y = 2 + (H - 2 - h) / 2;
		box(x, y, w, h, face);
		edges(x, y, w, h, b->down[i] ? 0 : 0xffffff, b->down[i] ? 0xffffff : 0);
		edges(x + 1, y + 1, w - 2, h - 2, b->down[i] ? 0x808080 : face, b->down[i] ? face : 0x808080);
		d = b->down[i];
		if (i == G_CLOSE)
			cross(x + (w - 8) / 2 + d, y + (h - 7) / 2 + d, 7, 2, 0);
		if (i == G_FULL)
		{
			outline(x + (w - 9) / 2 + d, y + (h - 9) / 2 + d, 9, 9, 0);
			box(x + (w - 9) / 2 + d, y + (h - 9) / 2 + d, 9, 2, 0);
		}
		if (i == G_ICON)
			box(x + 4 + d, y + h - 5 + d, 6, 2, 0);
		if (i == G_DEPTH)
			two(x + (w - 9) / 2 + d, y + (h - 9) / 2 + d, 9, 0, face, 0xffffff);
	}
	*ink = b->active ? 0xffffff : face;
}

/* ---- Workbench 1.3 ---- */

static void amiga1(const BAR *b, uint32_t *ink)
{
	uint32_t blue = b->tint ? b->tint & 0xffffff : 0x0055aa, white = 0xffffff, black = 0x000022;
	int i, x, y, size = H - 6, from, to, nf, nt;

	box(0, 0, W, H, white);
	middle(b, &from, &to);
	if (name_at(b, &nf, &nt))
		from = nt + 3;
	else
		nf = from += 4;
	for (i = 0; i < 2; i++)                 /* it can be dragged by these */
		box(from, H * (i ? 11 : 5) / 18, to - from - 3, H / 9 > 2 ? H / 9 : 2, blue);
	if (!b->active)                         /* a ghost: some dots are missing in the name and in them */
		for (y = 0; y < H; y++)
			for (x = nf < from ? nf : from; x < to; x++)
				if ((x & 3) == (y >> 1 & 1) * 2)
				{
					b->text[y * W + x] = 0;
					dot(x, y, white, 256);
				}
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		box(b->x[i], 0, 2, H, blue);
		box(b->x[i] + b->cell - 2, 0, 2, H, blue);
		x = b->x[i] + (b->cell - size) / 2;
		y = 3;
		if (b->down[i])
			box(b->x[i] + 2, 1, b->cell - 4, H - 2, 0xff8800);
		if (i == G_CLOSE)
		{
			outline(x, y, size, size, blue);
			outline(x + 1, y + 1, size - 2, size - 2, blue);
			box(x + size / 2 - 1, y + size / 2 - 1, 3, 3, black);
		}
		if (i == G_FULL)
		{
			outline(x, y, size, size, blue);
			outline(x + 1, y + 1, size - 2, size - 2, blue);
			box(x, y, size / 2 + 1, size / 2 + 1, black);
		}
		if (i == G_ICON)
		{
			outline(x, y, size, size, blue);
			outline(x + 1, y + 1, size - 2, size - 2, blue);
			box(x + 3, y + size - 6, size / 2 - 1, 3, black);
		}
		if (i == G_DEPTH)
		{
			int a = size * 5 / 8;

			box(x, y, a, a, black);
			box(x + size - a, y + size - a, a, a, white);
			outline(x + size - a, y + size - a, a, a, blue);
			outline(x + size - a + 1, y + size - a + 1, a - 2, a - 2, blue);
		}
	}
	box(0, H - 1, W, 1, blue);
	*ink = blue;
}

/* ---- Workbench 2 and 3 ---- */

static void amiga3(const BAR *b, uint32_t *ink)
{
	uint32_t fill = b->active ? b->tint ? b->tint & 0xffffff : 0x6688bb : 0xaaaaaa;
	int i, x, y, size = H - 8;

	box(0, 0, W, H, fill);
	edges(0, 0, W, H, 0xffffff, 0);
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		x = b->x[i];
		if (b->down[i])
			box(x, 1, b->cell, H - 2, 0x445577);
		edges(x, 0, b->cell, H, b->down[i] ? 0 : 0xffffff, b->down[i] ? 0xffffff : 0);
		x += (b->cell - size) / 2;
		y = 4;
		if (i == G_CLOSE)
		{
			box(x + size / 2 - 2, y + 1, 5, size - 2, 0xffffff);
			outline(x + size / 2 - 2, y + 1, 5, size - 2, 0);
		}
		if (i == G_FULL)
		{
			outline(x, y, size, size, 0);
			box(x + 1, y + 1, size / 2 - 1, size / 2 - 1, 0xffffff);
			outline(x, y, size / 2 + 1, size / 2 + 1, 0);
		}
		if (i == G_ICON)
		{
			outline(x, y, size, size, 0);
			box(x + 2, y + size - 5, size / 2, 3, 0xffffff);
			outline(x + 1, y + size - 6, size / 2 + 2, 5, 0);
		}
		if (i == G_DEPTH)
			two(x, y, size, 0, fill, 0xffffff);
	}
	*ink = 0;
}

/* ---- the Macintosh, System 6 and 7 ---- */

static void classic(const BAR *b, uint32_t *ink)
{
	int i, y, size = 11, from, to, x;

	box(0, 0, W, H, 0xffffff);
	if (b->active)
	{
		for (y = (H - 11) / 2; y < (H - 11) / 2 + 12; y += 2)
			box(2, y, W - 4, 1, b->tint ? b->tint & 0xffffff : 0x505050);
		if (name_at(b, &from, &to))
			box(from - 7, 1, to - from + 14, H - 2, 0xffffff);
		for (i = 0; i < G_GADGETS; i++)
		{
			if (b->x[i] < 0)
				continue;
			x = b->x[i] + (b->cell - size) / 2;
			y = (H - size) / 2;
			box(x - 1, 1, size + 2, H - 2, 0xffffff);
			outline(x, y, size, size, 0);
			if (b->down[i])
			{
				cross(x + 2, y + 2, size - 4, 1, 0);
				continue;
			}
			if (i == G_FULL)
				outline(x, y, 7, 7, 0);
			if (i == G_ICON)
				outline(x, y + 4, size, 3, 0);
			if (i == G_DEPTH)
				two(x + 2, y + 2, 7, 0, 0xffffff, 0);
		}
	}
	outline(0, 0, W, H + 1, 0);
	box(0, H - 1, W, 1, 0);
	*ink = b->active ? 0 : 0x888888;
}

/* ---- Mac OS 8 and 9 ---- */

static void platinum(const BAR *b, uint32_t *ink)
{
	uint32_t fill = b->active ? b->tint ? b->tint & 0xffffff : 0xcccccc : 0xdddddd;
	int i, x, y, k, n, size = 13, from, to, nf, nt;

	box(0, 0, W, H, fill);
	edges(1, 1, W - 2, H + 2, 0xffffff, 0x999999);
	if (b->active)
	{
		middle(b, &from, &to);
		for (y = (H - 12) / 2; y < (H - 12) / 2 + 12; y += 2)
		{
			box(from + 3, y, to - from - 7, 1, blend(fill, 0xffffff, 200));
			box(from + 4, y + 1, to - from - 7, 1, blend(fill, 0, 110));
		}
		if (name_at(b, &nf, &nt))
			box(nf - 6, 2, nt - nf + 12, H - 3, fill);
		for (i = 0; i < G_GADGETS; i++)
		{
			if (b->x[i] < 0)
				continue;
			x = b->x[i] + (b->cell - size) / 2;
			y = (H - size) / 2;
			edges(x, y, size, size, 0x808080, 0xffffff);
			outline(x + 1, y + 1, size - 2, size - 2, 0x222222);
			for (k = 0; k < size - 4; k++)
				for (n = 0; n < size - 4; n++)
					dot(x + 2 + n, y + 2 + k, blend(0x909090, 0xffffff,
					    (b->down[i] ? 2 * size - 8 - n - k : n + k) * 200 / (2 * size - 8)), 256);
			if (i == G_FULL)
				outline(x + 1, y + 1, 7, 7, 0x222222);
			if (i == G_ICON)
				outline(x + 1, y + 5, size - 2, 3, 0x222222);
			if (i == G_DEPTH)
				two(x + 3, y + 3, 7, 0x222222, 0xcccccc, 0xffffff);
		}
	}
	box(0, 0, W, 1, b->active ? 0 : 0x777777);
	box(0, 0, 1, H, b->active ? 0 : 0x777777);
	box(W - 1, 0, 1, H, b->active ? 0 : 0x777777);
	*ink = b->active ? 0 : 0x888888;
}

/* ---- Mac OS X, the first ones ---- */

/* a drop of glass */
static void drop(int cx, int cy, int size, uint32_t c, bool down)
{
	int x, y, in, v;

	for (y = 0; y < size; y++)
		for (x = 0; x < size; x++)
		{
			dot(cx + x, cy + y, blend(c, 0, 130), inside(x, y, size, size, size / 2, true));
			in = inside(x - 1, y - 1, size - 2, size - 2, (size - 2) / 2, true);
			/* light collects at the bottom */
			v = y * 170 / size;
			dot(cx + x, cy + y, down ? blend(c, 0, 90) : blend(blend(c, 0, 40), 0xffffff, v), in);
			if (y >= 2 && y < size * 2 / 5)         /* and there is a highlight at the top */
				dot(cx + x, cy + y, 0xffffff,
				    inside(x - 3, y - 2, size - 6, size * 2 / 5 - 1, (size * 2 / 5 - 1) / 2, true) * 3 / 4);
		}
}

static void aqua(const BAR *b, uint32_t *ink)
{
	static const uint32_t glass[3] = { 0xf04038, 0x48c030, 0xf8b020 };      /* close, full, iconify */
	int i, x, y, size = H - 6 < 13 ? H - 6 : 13;
	uint32_t c;

	for (y = 0; y < H; y++)
	{
		c = b->tint && b->active ? blend(b->tint & 0xffffff, 0xffffff, 150 - y * 80 / H) : 0xf4f4f4;
		c = blend(c, 0, (y >> 1 & 1) * 9 + y * 14 / H);
		box(0, y, W, 1, c & 0xffffff);
	}
	box(0, 0, W, 1, 0xaaaaaa);
	box(1, 1, W - 2, 1, 0xffffff);
	box(0, H - 1, W, 1, 0xa0a0a0);
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		x = b->x[i] + (b->cell - size) / 2;
		y = (H - size) / 2;
		if (i < 3)
			drop(x, y, size, b->active ? glass[i] : 0xd8d8d8, b->down[i]);
		else
		{
			drop(x, y + 2, size - 4, 0xc8c8c8, b->down[i]);
			drop(x + 4, y, size - 4, 0xe0e0e0, b->down[i]);
		}
	}
	round_top(8);
	*ink = b->active ? 0 : 0x808080;
}

/* ---- NeXTSTEP ---- */

static void next(const BAR *b, uint32_t *ink)
{
	int i, x, y, d, size = 15 < H - 4 ? 15 : H - 4;

	box(0, 0, W, H, b->active ? b->tint ? b->tint & 0xffffff : 0 : 0xaaaaaa);
	edges(0, 0, W, H, b->active ? 0x999999 : 0xffffff, 0x555555);
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		x = b->x[i] + (b->cell - size) / 2;
		y = (H - size) / 2;
		d = b->down[i];
		box(x, y, size, size, d ? 0xffffff : 0xaaaaaa);
		edges(x, y, size, size, d ? 0x555555 : 0xffffff, d ? 0xffffff : 0x000000);
		edges(x + 1, y + 1, size - 2, size - 2, d ? 0xffffff : 0xaaaaaa, d ? 0xffffff : 0x555555);
		if (i == G_CLOSE)
			cross(x + (size - 8) / 2, y + (size - 7) / 2, 7, 2, 0);
		if (i == G_FULL)
			outline(x + 3, y + 3, size - 6, size - 6, 0);
		if (i == G_ICON)
		{
			outline(x + 3, y + 4, size - 7, size - 8, 0);
			box(x + 3, y + 4, size - 7, 2, 0);
		}
		if (i == G_DEPTH)
			two(x + 3, y + 3, size - 6, 0, 0xaaaaaa, 0xffffff);
	}
	*ink = b->active ? 0xffffff : 0;
}

/* ---- RISC OS ---- */

static void riscos(const BAR *b, uint32_t *ink)
{
	uint32_t fill = b->active ? b->tint ? b->tint & 0xffffff : 0xeeeebb : 0xdddddd, line = 0x707070;
	int i, x, d, m = H / 2;

	box(0, 0, W, H, fill);
	for (i = 0; i < W * H; i += 7)          /* a stone, a little rough */
		dot(i % W, i / W, (i * 31 >> 4 & 1) ? 0xffffff : 0, 14);
	edges(0, 0, W, H, 0xffffff, 0x777777);
	for (i = 0; i < G_GADGETS; i++)
	{
		if (b->x[i] < 0)
			continue;
		x = b->x[i];
		d = b->down[i];
		box(x, 0, b->cell, H, d ? 0xeecc88 : 0xdddddd);
		edges(x, 0, b->cell, H, d ? 0x777777 : 0xffffff, d ? 0xffffff : 0x777777);
		box(x + b->cell - 1, 0, 1, H, 0x333333);
		x += b->cell / 2;
		if (i == G_CLOSE)
		{
			cross(x - 4, m - 4, 9, 1, 0xffffff);
			cross(x - 5, m - 5, 9, 1, line);
		}
		if (i == G_FULL)
		{
			outline(x - 4, m - 4, 8, 8, line);
			outline(x - 2, m - 2, 4, 4, line);
		}
		if (i == G_ICON)
		{
			outline(x - 5, m - 4, 10, 9, line);
			box(x - 3, m + 1, 5, 2, line);
		}
		if (i == G_DEPTH)
			two(x - 5, m - 5, 10, line, 0xdddddd, 0xeeeeee);
	}
	box(0, H - 1, W, 1, 0x333333);
	*ink = 0;
}

void theme_bar(const BAR *b, uint32_t *out, uint32_t *ink)
{
	static void (*const paint[THEMES])(const BAR *, uint32_t *) = {
		haiku, haiku, win95, amiga1, amiga3, classic, platinum, aqua, next, riscos };

	pic = out;
	W = b->w;
	H = b->h;
	memset(out, 0xff, (size_t)W * H * 4);
	paint[b->theme > 0 && b->theme < THEMES ? b->theme : 0](b, ink);
}
