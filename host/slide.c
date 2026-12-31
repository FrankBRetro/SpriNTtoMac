/*
 * slide.c - from one screen of a block of workspaces to another: the picture glides over them, as they
 * lie on the map.  The AES says which way before it shows the other one.
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING
 */
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "macvdi.h"
#include "slide.h"

#define LASTS 0.32                      /* seconds */

/* the one that it leaves, the ones beside the way when it goes across, and (not here) the new one */
static struct
{
	uint32_t base[3];
	int dx, dy, w, h;
	_Atomic int asked;
	bool on;
	double began;
	uint32_t *pic[3], *mix;
	size_t room;                    /* pixels, of each */
	int pw, ph, scale;
} s;

static double now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

/* base: of the screen that is shown, of the one beside it and of the one above or below (0: not across) */
void slide_from(const uint32_t *base, int dx, int dy, int w, int h)
{
	int i;

	for (i = 0; i < 3; i++)
		s.base[i] = base[i];
	s.dx = dx;
	s.dy = dy;
	s.w = w;
	s.h = h;
	s.asked = 1;
}

static void forget(void)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		free(s.pic[i]);
		s.pic[i] = NULL;
	}
	s.on = false;
}

/* before a picture is made: how the others look now */
void slide_begin(void)
{
	uint32_t *p;
	size_t n;
	int i, w, h, scale;

	if (!s.asked)
		return;
	s.asked = 0;
	forget();
	for (i = 0; i < 3; i++)
	{
		if (!s.base[i] || !macvdi_behind(s.base[i], s.w, s.h, 32, &p, &w, &h, &scale))
		{
			if (!i)
				return;
			continue;
		}
		n = (size_t)w * h;
		if (i && (w != s.pw || h != s.ph))
			continue;
		s.pic[i] = malloc(n * 4);
		if (!s.pic[i])
		{
			forget();
			return;
		}
		memcpy(s.pic[i], p, n * 4);
		s.pw = w;
		s.ph = h;
		s.scale = scale;
	}
	s.on = true;
	s.began = now();
}

/* a part of the way: p lies at x, y (some of it is outside) */
static void put(const uint32_t *p, int x, int y)
{
	int row, from = x < 0 ? -x : 0, n = s.pw - abs(x);

	if (n <= 0)
		return;
	for (row = y < 0 ? -y : 0; row < s.ph && y + row < s.ph; row++)
	{
		uint32_t *d = s.mix + (size_t)(y + row) * s.pw + (x > 0 ? x : 0);

		if (p)
			memcpy(d, p + (size_t)row * s.pw + from, (size_t)n * 4);
		else                            /* nobody is there */
			memset(d, 0, (size_t)n * 4);
	}
}

/* the picture of the new one is ready: what one sees now */
uint32_t *slide_over(uint32_t *p, int w, int h, int scale)
{
	size_t n = (size_t)w * h;
	double t, f;
	int x, y;

	if (!s.on)
		return p;
	t = (now() - s.began) / LASTS;
	if (t >= 1 || w != s.pw || h != s.ph || scale != s.scale)
	{
		forget();
		return p;
	}
	if (n > s.room)
	{
		free(s.mix);
		s.mix = malloc(n * 4);
		s.room = s.mix ? n : 0;
		if (!s.mix)
		{
			forget();
			return p;
		}
	}
	f = t < 0 ? 0 : t * t * (3 - 2 * t);    /* slowly at both ends */
	x = -(int)(f * w * s.dx);
	y = -(int)(f * h * s.dy);
	put(s.pic[0], x, y);
	if (s.dx && s.dy)
	{
		put(s.pic[1], x + s.dx * w, y);
		put(s.pic[2], x, y + s.dy * h);
	}
	put(p, x + s.dx * w, y + s.dy * h);
	return s.mix;
}
