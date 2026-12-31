/*
 * slide.c - from one workspace to another: the picture glides over the map of them, as on an STE.  What
 * was seen last stays until the other one is ready, whatever kinds of screens they are: one of VIDEL
 * takes some pictures, and those would be black.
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
#define WAITS 0.8                       /* so long for the other one, at most */

static struct
{
	int to, dx, dy;
	uint32_t base[3];
	_Atomic int asked;
	_Atomic int ready;              /* the workspace that is shown */
	bool waits, on;
	double began;
	uint32_t *pic[3], *mix;         /* the old one, the two beside the way, and what is seen */
	size_t room;                    /* pixels */
	int pw, ph, scale;
} s;

static double now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

void slide_to(int to, int dx, int dy, const uint32_t *base)
{
	s.to = to;
	s.dx = dx;
	s.dy = dy;
	memcpy(s.base, base, sizeof(s.base));
	s.ready = 0;
	s.asked = 1;
}

void slide_ready(int ws)
{
	s.ready = ws;
}

bool slide_on(void)
{
	return s.asked || s.waits || s.on;
}

static void forget(void)
{
	int i;

	for (i = 0; i < 3; i++)
	{
		free(s.pic[i]);
		s.pic[i] = NULL;
	}
	s.on = s.waits = false;
}

/* a copy of p, pw x ph, that is w x h */
static uint32_t *copy(const uint32_t *p, int pw, int ph, int w, int h)
{
	uint32_t *d = malloc((size_t)w * h * 4);
	int x, y;

	for (y = 0; d && y < h; y++)
	{
		const uint32_t *from = p + (size_t)((int64_t)y * ph / h) * pw;

		if (w == pw)
			memcpy(d + (size_t)y * w, from, (size_t)w * 4);
		else
			for (x = 0; x < w; x++)
				d[(size_t)y * w + x] = from[(int64_t)x * pw / w];
	}
	return d;
}

/* the new one is there: the old one gets its size, and those beside the way are looked at */
static bool begin(int w, int h)
{
	uint32_t *d;
	int i, pw = (int)(s.base[2] >> 16), ph = (int)(s.base[2] & 0xffff);

	if (!s.dx && !s.dy)
		return false;
	if (w != s.pw || h != s.ph)
	{
		d = copy(s.pic[0], s.pw, s.ph, w, h);
		if (!d)
			return false;
		free(s.pic[0]);
		s.pic[0] = d;
		s.pw = w;
		s.ph = h;
	}
	for (i = 0; i < 2 && s.dx && s.dy; i++)
		if (s.base[i] && macvdi_other(s.base[i], pw, ph, 32, &d))
			s.pic[i + 1] = copy(d, pw, ph, w, h);
	return true;
}

/* a part of the way: p lies at x, y (some of it is outside) */
static void put(const uint32_t *p, size_t pitch, int x, int y)
{
	int row, from = x < 0 ? -x : 0, n = s.pw - abs(x);

	if (n <= 0)
		return;
	for (row = y < 0 ? -y : 0; row < s.ph && y + row < s.ph; row++)
	{
		uint32_t *d = s.mix + (size_t)(y + row) * s.pw + (x > 0 ? x : 0);

		if (p)
			memcpy(d, p + (size_t)row * pitch + from, (size_t)n * 4);
		else                            /* nobody is there */
			memset(d, 0, (size_t)n * 4);
	}
}

const uint32_t *slide_over(const uint32_t *p, size_t *pitch, unsigned *width, unsigned *height, int *scale,
                           const uint32_t *old, int old_w, int old_h, int old_scale)
{
	int w = (int)*width, h = (int)*height, x, y;
	size_t n = (size_t)w * h;
	double t, f;

	if (s.asked)
	{
		s.asked = 0;
		forget();
		if (!old || old_w <= 0 || old_h <= 0 || !(s.pic[0] = copy(old, old_w, old_h, old_w, old_h)))
			return p;
		s.pw = old_w;
		s.ph = old_h;
		s.scale = old_scale;
		s.waits = true;
		s.began = now();
	}
	if (s.waits)
	{
		if (s.ready != s.to && now() - s.began < WAITS)
		{
			*pitch = *width = (unsigned)s.pw;
			*height = (unsigned)s.ph;
			*scale = s.scale;
			return s.pic[0];
		}
		s.waits = false;
		if (s.ready != s.to || !begin(w, h))
		{
			forget();
			return p;
		}
		s.on = true;
		s.began = now();
	}
	if (!s.on)
		return p;
	t = (now() - s.began) / LASTS;
	if (n > s.room)
	{
		free(s.mix);
		s.mix = malloc(n * 4);
		s.room = s.mix ? n : 0;
	}
	if (t >= 1 || w != s.pw || h != s.ph || !s.mix)
	{
		forget();
		return p;
	}
	f = t < 0 ? 0 : t * t * (3 - 2 * t);    /* slowly at both ends */
	x = -(int)(f * w * s.dx);
	y = -(int)(f * h * s.dy);
	put(s.pic[0], (size_t)w, x, y);
	if (s.dx && s.dy)
	{
		put(s.pic[1], (size_t)w, x + s.dx * w, y);
		put(s.pic[2], (size_t)w, x, y + s.dy * h);
	}
	put(p, *pitch, x + s.dx * w, y + s.dy * h);
	*pitch = (size_t)w;
	return s.mix;
}
