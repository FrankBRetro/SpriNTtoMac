/*
 * wall.c - pictures for the desktop
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * They are in a folder of the Mac. The desktop asks how many there are and what
 * they are called, and gets one in the size and with the pixels of its screen: it
 * needs no program for JPEG and PNG, and nothing has to fit into 8 + 3 letters.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <time.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "wall.h"
#include "live.h"

#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_image.h"
#pragma GCC diagnostic pop

enum
{
	MV_WALLS = 40,          /* how many are there? Looks into the folder again */
	MV_WALLNAME,            /* number from 0, buffer, its length: the name without .jpg */
	MV_WALL                 /* number or -1: any, buffer, width, height, planes, how | workspace << 8: */
};                              /* returns 1 + its number, 0: not possible */

enum { FIT_WIDTH, TILE, ALL_OF_IT, FILL };     /* FILL: no edge is left free, what is too much is cut off */

#define MOST 500

static char folder[1024];
static char *name[MOST];
static int names;

void wall_folder(const char *path)
{
	snprintf(folder, sizeof(folder), "%s", path ? path : "");
}

static int by_name(const void *a, const void *b)
{
	return strcasecmp(*(char *const *)a, *(char *const *)b);
}

static int look(void)
{
	static const char *const kinds[] = { ".jpg", ".jpeg", ".png", ".bmp" };
	DIR *d = *folder ? opendir(folder) : NULL;
	struct dirent *e;
	const char *dot;
	size_t i;

	while (names)
		free(name[--names]);
	if (!d)
		return 0;
	while ((e = readdir(d)) && names < MOST)
	{
		dot = strrchr(e->d_name, '.');
		if (e->d_name[0] == '.' || !dot)
			continue;
		for (i = 0; i < 4; i++)
		{
			if (!strcasecmp(dot, kinds[i]) && (name[names] = strdup(e->d_name)))
			{
				names++;
				break;
			}
		}
	}
	closedir(d);
	qsort(name, names, sizeof(name[0]), by_name);
	return names;
}

/*
 * n dots out of m: each is the mean of those that it covers, or lies between two of
 * them if it covers less than one
 */
static void scale(const float *from, float *to, int m, int n, int step_from, int step_to)
{
	double f = (double)m / n, a, b, part, sum, c[3];
	int i, k, j;

	for (i = 0; i < n; i++)
	{
		a = i * f;
		b = a + f;
		if (f < 1)
		{
			a = (i + 0.5) * f - 0.5;
			b = a + 1;
		}
		c[0] = c[1] = c[2] = sum = 0;
		for (k = (int)(a < 0 ? 0 : a); k < b && k < m; k++)
		{
			part = (k + 1 < b ? k + 1 : b) - (k > a ? k : a);
			if (part <= 0)
				continue;
			for (j = 0; j < 3; j++)
				c[j] += from[(int64_t)k * step_from + j] * part;
			sum += part;
		}
		for (j = 0; j < 3; j++)
			to[(int64_t)i * step_to + j] = sum > 0 ? (float)(c[j] / sum) : 0;
	}
}

static uint8_t *resize(const uint8_t *p, int w, int h, int nw, int nh)
{
	float *line = malloc(sizeof(float) * 3 * w), *mid = malloc(sizeof(float) * 3 * nw * (size_t)h);
	float *col = malloc(sizeof(float) * 3 * nh);
	uint8_t *out = malloc((size_t)nw * nh * 3);
	int x, y, i;

	if (line && mid && col && out)
	{
		for (y = 0; y < h; y++)
		{
			for (x = 0; x < w * 3; x++)
				line[x] = p[(size_t)y * w * 3 + x];
			scale(line, mid + (size_t)y * nw * 3, w, nw, 3, 3);
		}
		for (x = 0; x < nw; x++)
		{
			scale(mid + x * 3, col, h, nh, nw * 3, 3);
			for (y = 0; y < nh; y++)
				for (i = 0; i < 3; i++)
					out[((size_t)y * nw + x) * 3 + i] = (uint8_t)(col[y * 3 + i] + 0.5f);
		}
	}
	else
	{
		free(out);
		out = NULL;
	}
	free(line);
	free(mid);
	free(col);
	return out;
}

/* the mean colour of a line, for what a picture leaves free above it or below */
static void mean(const uint8_t *p, int w, uint8_t *c)
{
	uint32_t sum[3] = { 0, 0, 0 };
	int x, i;

	for (x = 0; x < w * 3; x++)
		sum[x % 3] += p[x];
	for (i = 0; i < 3; i++)
		c[i] = sum[i] / w;
}

static uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len <= 0 || (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt : addr + len > st))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static void put(uint8_t *d, const uint8_t *c, int planes)
{
	uint32_t v;

	if (planes == 32)
	{
		d[0] = 0;
		d[1] = c[0];
		d[2] = c[1];
		d[3] = c[2];
		return;
	}
	v = (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3;
	d[0] = v >> 8;
	d[1] = v;
}

static int picture(int n, uint32_t addr, int w, int h, int planes, int how)
{
	char path[2048];
	uint8_t *p, *q, *d, top[3] = { 0, 0, 0 }, below[3] = { 0, 0, 0 };
	int pw, ph, nw, nh, x, y, dx, dy, bytes = planes / 8;
	static unsigned seed;
	int space = how >> 8 & 0xff;            /* workspace 2...: another picture for each, by itself */

	how &= 0xff;
	if (!names)
		look();
	if (space > 1 && n >= 0 && names > 1)
		n = (n >= names ? space : n + (space - 1) * (names > 25 ? names / 9 : names / 4 + 1)) % names;
	if (n >= names && n < names + live_scenes() && w > 0 && h > 0 && w <= 8192 && h <= 8192 && (planes == 16 || planes == 32))
	{
		/* a still one, in half the size; the marks say where the live one is seen */
		LIVEPIC s = { (w + 1) / 2, (h + 1) / 2, LIVE_BEGINS, -1, 1, 0, 0 };
		uint32_t *half = malloc((size_t)s.w * s.h * 4);

		d = memory(addr, (int64_t)w * h * bytes);
		if (!d || !half)
		{
			free(half);
			return 0;
		}
		live_soft(n - names, &s, half);
		for (y = 0; y < h; y++)
			for (x = 0; x < w; x++, d += bytes)
			{
				uint32_t v = half[(size_t)(y / 2) * s.w + x / 2];
				uint8_t c[3] = { v >> 16, v >> 8, v };

				put(d, c, planes);
				if (planes == 32)
					d[0] = 0xe0 + (n - names);
			}
		free(half);
		return n + 1;
	}
	if (!names || w < 1 || h < 1 || w > 8192 || h > 8192 || (planes != 16 && planes != 32))
		return 0;
	d = memory(addr, (int64_t)w * h * bytes);
	if (!d)
		return 0;
	if (n < 0)
	{
		if (!seed)
			srand(seed = (unsigned)time(NULL) | 1);
		n = rand() / 7 % names;
	}
	if (n >= names)
		return 0;
	snprintf(path, sizeof(path), "%s/%s", folder, name[n]);
	p = stbi_load(path, &pw, &ph, NULL, 3);
	if (!p)
		return 0;
	nw = pw;
	nh = ph;
	if (how == FIT_WIDTH || (how == ALL_OF_IT && (int64_t)ph * w <= (int64_t)pw * h)
	    || (how == FILL && (int64_t)ph * w >= (int64_t)pw * h))
	{
		nw = w;
		nh = (int)(((int64_t)ph * w + pw / 2) / pw);
	}
	else if (how == ALL_OF_IT || how == FILL)
	{
		nh = h;
		nw = (int)(((int64_t)pw * h + ph / 2) / ph);
	}
	if (nw < 1)
		nw = 1;
	if (nh < 1)
		nh = 1;
	if (nw != pw || nh != ph)
	{
		q = resize(p, pw, ph, nw, nh);
		stbi_image_free(p);
		if (!q)
			return 0;
		p = q;
	}
	dx = how == TILE ? 0 : (w - nw) / 2;
	dy = how == TILE ? 0 : (h - nh) / 2;
	if (how == FIT_WIDTH)
	{
		mean(p, nw, top);
		mean(p + (size_t)(nh - 1) * nw * 3, nw, below);
	}
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++, d += bytes)
		{
			int sx = x - dx, sy = y - dy;

			if (how == TILE)
			{
				sx %= nw;
				sy %= nh;
			}
			if (sy < 0 || sx < 0 || sx >= nw)
				put(d, top, planes);
			else if (sy >= nh)
				put(d, below, planes);
			else
				put(d, p + ((size_t)sy * nw + sx) * 3, planes);
		}
	}
	free(p);
	return n + 1;
}

bool wall_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t a[6];
	uint8_t *d;
	char *dot;
	int i;

	if (what < MV_WALLS || what > MV_WALL)
		return false;
	for (i = 0; i < 6; i++)
		a[i] = STMemory_ReadLong(stack + i * 4);
	switch (what)
	{
	case MV_WALLS:
		*ret = look() + live_scenes();          /* the live ones come last */
		break;
	case MV_WALLNAME:
		d = memory(a[1], (int)a[2]);
		if (d && a[0] >= (uint32_t)names && a[0] < (uint32_t)(names + live_scenes()))
		{
			snprintf((char *)d, a[2], "%s", live_name((int)a[0] - names));
			*ret = 1;
		}
		if (!d || a[0] >= (uint32_t)names)
			break;
		snprintf((char *)d, a[2], "%s", name[a[0]]);
		dot = strrchr((char *)d, '.');
		if (dot && strlen(name[a[0]]) < a[2])
			*dot = '\0';
		for ( ; *d; d++)                /* the Atari has other letters above 127 */
			if (*d > 126 || *d < ' ')
				*d = '_';
		*ret = 1;
		break;
	case MV_WALL:
		*ret = picture((int)a[0], a[1], (int)a[2], (int)a[3], (int)a[4], (int)a[5]);
		break;
	}
	return true;
}
