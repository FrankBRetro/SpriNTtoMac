/*
 * slide.c - from one workspace to another.  They lie one on top of the other, so the one that comes to
 * the front rises over the one that is shown, and one that is sent to the back goes down and shows
 * what is behind it.  What was seen last stays until the other one is ready, whatever kinds of screens
 * they are: one of VIDEL takes some pictures.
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
#define WAITS 0.8                       /* so long for the other one */

static struct
{
	int to;
	bool up;
	_Atomic int asked;
	_Atomic int ready;              /* the workspace that is shown */
	bool waits, on;
	double began;
	uint32_t *pic, *mix;            /* the old one, and what is seen on the way */
	size_t room;                    /* pixels */
	int pw, ph, scale;
} s;

static double now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

void slide_to(int to, bool up)
{
	s.to = to;
	s.up = up;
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
	free(s.pic);
	s.pic = NULL;
	s.on = s.waits = false;
}

/* the old one is as large as the new one from now on */
static bool fit(int w, int h)
{
	uint32_t *d;
	int x, y;

	if (w == s.pw && h == s.ph)
		return true;
	d = malloc((size_t)w * h * 4);
	if (!d)
		return false;
	for (y = 0; y < h; y++)
	{
		const uint32_t *p = s.pic + (size_t)((int64_t)y * s.ph / h) * s.pw;

		for (x = 0; x < w; x++)
			d[(size_t)y * w + x] = p[(int64_t)x * s.pw / w];
	}
	free(s.pic);
	s.pic = d;
	s.pw = w;
	s.ph = h;
	return true;
}

const uint32_t *slide_over(const uint32_t *p, size_t *pitch, unsigned *width, unsigned *height, int *scale,
                           const uint32_t *old, int old_w, int old_h, int old_scale)
{
	int w = (int)*width, h = (int)*height, y, at;
	size_t n;
	double t, f;

	if (s.asked)
	{
		s.asked = 0;
		forget();
		if (!old || old_w <= 0 || old_h <= 0 || !(s.pic = malloc((size_t)old_w * old_h * 4)))
			return p;
		memcpy(s.pic, old, (size_t)old_w * old_h * 4);
		s.pw = old_w;
		s.ph = old_h;
		s.scale = old_scale;
		s.waits = true;
		s.began = now();
	}
	if (s.waits)
	{
		if (s.ready != s.to)
		{
			if (now() - s.began > WAITS)
			{
				forget();
				return p;
			}
			*pitch = *width = (unsigned)s.pw;
			*height = (unsigned)s.ph;
			*scale = s.scale;
			return s.pic;
		}
		s.waits = false;
		if (!fit(w, h))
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
	n = (size_t)w * h;
	if (t >= 1 || w != s.pw || h != s.ph)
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
	at = (int)((s.up ? 1 - f : f) * h);     /* where the one begins that moves */
	for (y = 0; y < h; y++)
	{
		const uint32_t *still = s.up ? s.pic + (size_t)y * w : p + (size_t)y * *pitch;
		const uint32_t *moves = y < at ? NULL : s.up ? p + (size_t)(y - at) * *pitch : s.pic + (size_t)(y - at) * w;

		memcpy(s.mix + (size_t)y * w, moves ? moves : still, (size_t)w * 4);
	}
	*pitch = (size_t)w;
	return s.mix;
}
