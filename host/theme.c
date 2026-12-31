/*
 * theme.c - the frames of windows in the manner of other systems: see theme.h
 *
 * Each of them is drawn here, as shapes; there is nothing from those systems in it.
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "theme.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

/* ---- a picture in SVG, piece by piece ---- */

static char text[200000];
static size_t used;
static int grads;

static void add(const char *form, ...)
{
	va_list a;
	int n;

	va_start(a, form);
	n = vsnprintf(text + used, sizeof(text) - used, form, a);
	va_end(a);
	if (n > 0 && used + n < sizeof(text) - 20)
		used += n;
}

/* the colours of what comes next: a "fill" */
static char paints[8][24];
static int paint_at;

static const char *flat(uint32_t c)
{
	char *p = paints[paint_at++ & 7];

	snprintf(p, 24, "#%06x", c & 0xffffff);
	return p;
}

/* from a at the top to b at the bottom, or from the left to the right */
static const char *shade3(uint32_t a, uint32_t m, int at, uint32_t b, bool across)
{
	char *p = paints[paint_at++ & 7];

	add("<linearGradient id=\"g%d\" x1=\"0\" y1=\"0\" x2=\"%d\" y2=\"%d\"><stop offset=\"0\" stop-color=\"#%06x\"/>", grads, across, !across, a & 0xffffff);
	if (at > 0)
		add("<stop offset=\"%d%%\" stop-color=\"#%06x\"/>", at, m & 0xffffff);
	add("<stop offset=\"1\" stop-color=\"#%06x\"/></linearGradient>", b & 0xffffff);
	snprintf(p, 24, "url(#g%d)", grads++);
	return p;
}

static const char *shade(uint32_t a, uint32_t b, bool across)
{
	return shade3(a, 0, 0, b, across);
}

static void box(double x, double y, double w, double h, double r, const char *fill)
{
	if (w > 0 && h > 0)
		add("<rect x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\" rx=\"%.2f\" fill=\"%s\"/>", x, y, w, h, r, fill);
}

/* its outline, that lies inside of it */
static void line(double x, double y, double w, double h, double r, uint32_t c, double thick)
{
	r = r > thick / 2 ? r - thick / 2 : 0;
	if (w > thick && h > thick)
		add("<rect x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\" rx=\"%.2f\" fill=\"none\" stroke=\"#%06x\" stroke-width=\"%.2f\"/>",
		    x + thick / 2, y + thick / 2, w - thick, h - thick, r, c & 0xffffff, thick);
}

static void part(double x, double y, double w, double h, double r, uint32_t c, double how)
{
	if (w > 0 && h > 0)
		add("<rect x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\" rx=\"%.2f\" fill=\"#%06x\" fill-opacity=\"%.2f\"/>", x, y, w, h, r, c & 0xffffff, how);
}

static void stroke(uint32_t c, double thick, bool round, const char *form, ...)
{
	char d[400];
	va_list a;

	va_start(a, form);
	vsnprintf(d, sizeof(d), form, a);
	va_end(a);
	add("<path d=\"%s\" fill=\"none\" stroke=\"#%06x\" stroke-width=\"%.2f\"%s/>", d, c & 0xffffff, thick,
	    round ? " stroke-linecap=\"round\" stroke-linejoin=\"round\"" : "");
}

static void fill(uint32_t c, const char *form, ...)
{
	char d[400];
	va_list a;

	va_start(a, form);
	vsnprintf(d, sizeof(d), form, a);
	va_end(a);
	add("<path d=\"%s\" fill=\"#%06x\"/>", d, c & 0xffffff);
}

/* light from the top left: two edges of each */
static void raised(double x, double y, double w, double h, uint32_t light, uint32_t dark, double t)
{
	box(x, y, w, t, 0, flat(light));
	box(x, y, t, h, 0, flat(light));
	box(x, y + h - t, w, t, 0, flat(dark));
	box(x + w - t, y, t, h, 0, flat(dark));
}

static uint32_t mix(uint32_t a, uint32_t b, double how)
{
	uint32_t v = 0;
	int i;

	for (i = 16; i >= 0; i -= 8)
		v = v << 8 | (uint32_t)((a >> i & 255) * (1 - how) + (b >> i & 255) * how + 0.5);
	return v;
}

/* the outline of the window: 'round' at the upper corners, 'below' at the others */
static void outline(const FRAME *f, double round, double below, uint32_t c, double t)
{
	double h = t / 2, w = f->w - h, y = f->h - h, r = round, b = below;

	if (f->bar && f->tab < f->w)
	{
		stroke(c, t, false, "M%.2f %.2fV%.2fa%.2f %.2f 0 0 1 %.2f %.2fH%.2fa%.2f %.2f 0 0 1 %.2f %.2fV%.2fH%.2fV%.2fH%.2fz", h, y, r + h, r, r, r, -r,
		       f->tab - r - h, r, r, r, r, f->bar + h, w, y, h);
		return;
	}
	stroke(c, t, false, "M%.2f %.2fV%.2fa%.2f %.2f 0 0 1 %.2f %.2fH%.2fa%.2f %.2f 0 0 1 %.2f %.2fV%.2fa%.2f %.2f 0 0 1 %.2f %.2fH%.2fa%.2f %.2f 0 0 1 %.2f %.2fz",
	       h, y - b, r + h, r, r, r, -r, w - r, r, r, r, r, y - b, b, b, -b, b, b + h, b, b, -b, -b);
}

/* the ground of the title bar, round at the top */
static void ground(const FRAME *f, double r, const char *how)
{
	add("<path d=\"M0 %dV%.2fa%.2f %.2f 0 0 1 %.2f %.2fH%.2fa%.2f %.2f 0 0 1 %.2f %.2fV%dz\" fill=\"%s\"/>", f->bar + 1, r, r, r, r, -r, f->tab - r, r, r, r, r,
	    f->bar + 1, how);
}

/* ---- signs ---- */

static void cross(double cx, double cy, double r, uint32_t c, double t)
{
	stroke(c, t, true, "M%.2f %.2fL%.2f %.2fM%.2f %.2fL%.2f %.2f", cx - r, cy - r, cx + r, cy + r, cx - r, cy + r, cx + r, cy - r);
}

/* two windows, one behind the other */
static void two(double cx, double cy, double r, uint32_t c, uint32_t back, uint32_t front, double t, double round)
{
	double a = r * 1.3, x = cx - r, y = cy - r;

	box(x, y, a, a, round, flat(back));
	line(x, y, a, a, round, c, t);
	box(cx + r - a, cy + r - a, a, a, round, flat(front));
	line(cx + r - a, cy + r - a, a, a, round, c, t);
}

/* where a gadget's middle is */
static bool middle(const FRAME *f, int i, double *cx, double *cy)
{
	*cx = f->x[i] + f->cell / 2.0;
	*cy = f->bar / 2.0;
	return f->x[i] >= 0;
}

/* the part between the gadgets */
static void between(const FRAME *f, int *from, int *to)
{
	int i;

	*from = 0;
	*to = f->tab;
	for (i = 0; i < G_GADGETS; i++)
	{
		if (f->x[i] < 0)
			continue;
		if (f->x[i] < f->tab / 2 && f->x[i] + f->cell > *from)
			*from = f->x[i] + f->cell;
		if (f->x[i] >= f->tab / 2 && f->x[i] < *to)
			*to = f->x[i];
	}
}

/* ---- the title bars ---- */

static uint32_t tinted(const FRAME *f, uint32_t active, uint32_t other)
{
	return !f->active ? other : f->tint ? f->tint & 0xffffff : active;
}

static void bar_haiku(const FRAME *f)
{
	uint32_t t = tinted(f, 0xffcb00, 0xe4e4e4), c = mix(t, 0, .34);
	double x, y, s = f->bar - 9.0;
	int i, k;

	ground(f, 0, flat(t));
	box(1, 1, f->tab - 2, 1, 0, flat(mix(t, 0xffffff, .75)));
	box(1, 1, 1, f->bar, 0, flat(mix(t, 0xffffff, .75)));
	box(f->tab - 2, 1, 1, f->bar, 0, flat(mix(t, 0, .2)));
	for (i = 0; i < G_GADGETS; i++)
	{
		if (!middle(f, i, &x, &y))
			continue;
		x -= s / 2;
		y -= s / 2 - .5;
		for (k = i == G_FULL || i == G_DEPTH ? 0 : 1; k < 2; k++)
		{
			/* the one to zoom: a small box behind a larger one; the depth: two of one size */
			double a = i == G_FULL ? k ? s * .68 : s * .5 : i == G_DEPTH ? s * .64 : s, px = k ? x + s - a : x, py = k ? y + s - a : y;
			bool d = f->down[i];

			add("<linearGradient id=\"g%d\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\"><stop offset=\"0\" stop-color=\"#%06x\"/><stop offset=\"1\" stop-color=\"#%06x\"/></linearGradient>"
			    "<rect x=\"%.2f\" y=\"%.2f\" width=\"%.2f\" height=\"%.2f\" fill=\"url(#g%d)\"/>", grads,
			    d ? mix(t, 0, .25) : mix(t, 0xffffff, .9), d ? mix(t, 0xffffff, .5) : mix(t, 0, .06), px, py, a, a, grads);
			grads++;
			line(px, py, a, a, 0, c, .8);
		}
		if (i == G_ICON)
			box(x + 3.5, y + s - 5.5, s - 7, 2, 0, flat(mix(t, 0, .55)));
	}
}

/* what is around the work area, below the title: in the colour of the frame, raised, and a dent for what is in it */
static void around(const FRAME *f, uint32_t g, uint32_t light, uint32_t dark, uint32_t inner)
{
	const PLACE *b = &f->part[P_BODY], *i = &f->part[P_INFO];
	double y = f->bar, h = f->h - f->bar, top = i->w ? i->y : b->y, t = f->theme == T_HAIKU ? 1 : 0;

	box(0, y, f->w, h, 0, flat(g));
	if (t)
		box(1, y + 1, f->w - 2, 1, 0, flat(light));
	box(1, y, 1, h, 0, flat(light));
	box(1, f->h - 2, f->w - 2, 1, 0, flat(dark));
	box(f->w - 2, y, 1, h, 0, flat(dark));
	if (b->x > 2)
	{
		box(b->x - 1, top - t, 1, b->y + b->h - top + t, 0, flat(dark));
		if (t)
			box(b->x - 1, top - 1, b->w + 2, 1, 0, flat(dark));
	}
	if (b->x + b->w < f->w - 2)
		box(b->x + b->w, top - t, 1, b->y + b->h - top + t, 0, flat(light));
	if (b->y + b->h < f->h - 2)
		box(b->x - 1, b->y + b->h, b->w + 2, 1, 0, flat(light));
	line(b->x, b->y, b->w, b->h, 0, inner, 1);
}

/* a stone, polished */
static void marble(double x, double y, double w, double h)
{
	static const double turn[4] = { 1, -1, .4, -.6 };
	uint32_t seed = 77;
	int i, n = (int)(w * h / 90);

	n = n > 260 ? 260 : n;
	for (i = 0; i < n; i++)
	{
		double a, b, d;

		seed = seed * 1103515245u + 12345u;
		a = x + 2 + (seed >> 8 & 4095) / 4095.0 * (w - 8);
		seed = seed * 1103515245u + 12345u;
		b = y + 2 + (seed >> 8 & 4095) / 4095.0 * (h - 4);
		d = turn[seed >> 20 & 3] * 2;
		if (b + d < y + 1 || b + d > y + h - 1)
			d = 0;
		add("<path d=\"M%.1f %.1fl%.1f %.1f\" stroke=\"%s\" stroke-opacity=\"%s\" stroke-width=\"%.1f\" stroke-linecap=\"round\" fill=\"none\"/>", a, b, 2.0 + (seed >> 24 & 3), d,
		    i & 1 ? "#ffffff" : "#606060", i & 1 ? ".34" : ".11", 1 + (seed >> 26 & 1) * .8);
	}
}

static void bar_win95(const FRAME *f)
{
	uint32_t t = tinted(f, 0x000080, 0x808080);
	/* smaller and larger touch each other, and the one to close it stands a little apart */
	double x, y, w = f->cell - 3.0, h = f->bar - 7.0;
	int i;

	ground(f, 0, flat(0xc0c0c0));
	box(1, 1, f->tab - 2, 1, 0, flat(0xffffff));
	box(1, 1, 1, f->bar, 0, flat(0xffffff));
	box(3, 3, f->tab - 6, f->bar - 3, 0, f->active ? shade(t, f->tint ? mix(t, 0xffffff, .5) : 0x1084d0, true) : shade(t, 0xb8b8b8, true));
	for (i = 0; i < G_GADGETS; i++)
	{
		double d = f->down[i] ? .5 : 0;

		if (!middle(f, i, &x, &y))
			continue;
		if (i == G_DEPTH && x < f->tab / 2)     /* a small window, where a program has its icon */
		{
			x += .5;
			y += .5;
			for (d = 0; d < 2; d++)
			{
				box(x - 7 + d * 4, y - 6 + d * 4, 10, 8, 0, flat(0xffffff));
				box(x - 7 + d * 4, y - 6 + d * 4, 10, 2.5, 0, flat(d ? 0x1084d0 : 0x808080));
				line(x - 7 + d * 4, y - 6 + d * 4, 10, 8, 0, 0, .75);
			}
			continue;
		}
		x = i == G_CLOSE ? f->x[i] : i == G_FULL ? f->x[i] : i == G_ICON ? f->x[i] + 3 : f->x[i] + 1;
		y = 5;
		box(x, y, w, h, 0, flat(0xc0c0c0));
		raised(x, y, w, h, f->down[i] ? 0 : 0xffffff, f->down[i] ? 0xffffff : 0, 1);
		if (!f->down[i])
		{
			box(x + 1, y + h - 2, w - 2, 1, 0, flat(0x808080));
			box(x + w - 2, y + 1, 1, h - 2, 0, flat(0x808080));
		}
		x += w / 2 - .5 + d;
		y += h / 2 - .5 + d;
		if (i == G_CLOSE)
			cross(x, y, 2.9, 0, 1.6);
		if (i == G_FULL)
		{
			line(x - 4.5, y - 4, 9, 8, 0, 0, 1);
			box(x - 4.5, y - 4, 9, 2, 0, flat(0));
		}
		if (i == G_ICON)
			box(x - 4, y + 2, 6, 2, 0, flat(0));
		if (i == G_DEPTH)
			two(x, y, 4.2, 0, 0xc0c0c0, 0xffffff, 1, 0);
	}
}

/*
 * The Amiga: all of it is made of whole dots, as it was in 640 x 200, where a line was two dots
 * high.  Its title bars had 19 of them for us; ours are a little higher
 */
int theme_wide(int theme, int cell, int gadget)
{
	if (theme == T_AMIGA1)                  /* at the left the frame is beside it; the depth has two */
		return gadget == G_CLOSE ? cell + 4 : gadget == G_DEPTH ? 2 * cell + 5 : cell;
	if (theme == T_AMIGA3 && gadget == G_CLOSE)
		return cell * 3 / 4;
	return cell;
}

static void dots(double x, double y, double w, double h, uint32_t c)
{
	box(x, y, w, h, 0, flat(c));
}

/* Workbench 1.3: white, blue, nearly black, orange */
#define A1_WHITE 0xffffff
#define A1_BLUE  0x0055aa
#define A1_BLACK 0x000022
#define A1_ORANGE 0xff8800

static void bar_amiga1(const FRAME *f)
{
	uint32_t blue = f->tint && f->active ? f->tint & 0xffffff : A1_BLUE;
	double h = f->bar, up = floor((h - 17) / 2), x, y;
	int i, k, from = 4, to = f->tab - 4;

	ground(f, 0, flat(A1_WHITE));
	for (i = 0; i < G_GADGETS; i++)
	{
		if (f->x[i] < 0)
			continue;
		if (i == G_CLOSE && f->x[i] + theme_wide(f->theme, f->cell, i) + 2 > from)
			from = f->x[i] + theme_wide(f->theme, f->cell, i) + 2;
		if (i != G_CLOSE && f->x[i] - 3 < to)
			to = f->x[i] - 3;
	}
	if (f->to && f->to + 4 > from)
		from = f->to + 4;
	for (i = 0; i < 2; i++)                 /* it can be dragged by these */
	{
		y = up + 3 + i * 7;
		if (f->active && to > from)
			dots(from, y, to - from, 4, blue);
		for (k = from; !f->active && k + 2 < to; k += 4)        /* a ghost: every fourth dot is missing */
		{
			dots(k, y, 3, 2, blue);
			dots(k - (k > from ? 2 : 0), y + 2, k > from ? 3 : 1, 2, blue);
		}
	}
	for (i = 0; i < G_GADGETS; i++)
	{
		if (f->x[i] < 0)
			continue;
		x = f->x[i];
		for (k = 0; k < (i == G_DEPTH ? 2 : 1); k++, x += f->cell)
		{
			/* a gadget that is pressed has all colours the other way round */
			bool d = k ? f->front : f->down[i];
			uint32_t w = d ? A1_BLACK : A1_WHITE, b = d ? A1_ORANGE : blue, s = d ? A1_WHITE : A1_BLACK;
			double q = x + (i == G_CLOSE ? 4 : 0);

			if (d)
				dots(q, 0, f->cell, h, w);
			dots(q, 0, 2, h, blue);
			if (i == G_CLOSE)
				dots(q + f->cell - 2, 0, 2, h, blue);
			if (i != G_DEPTH)
			{
				line(q + 4, up, 18, 17, 0, b, 2);
				if (i == G_CLOSE)
					dots(q + 11, up + 7, 4, 3, s);
				if (i == G_FULL)
					dots(q + 4, up, 10, 9, s);
				if (i == G_ICON)
					dots(q + 8, up + 10, 8, 3, s);
			}
			else if (!k)                    /* to the back: the dark one is in front of it */
			{
				line(q + 4, up, 15, 12, 0, b, 2);
				dots(q + 8, up + 5, 15, 12, s);
			}
			else                            /* to the front */
			{
				dots(q + 4, up, 15, 12, s);
				dots(q + 8, up + 3, 15, 14, w);
				line(q + 8, up + 3, 15, 14, 0, b, 2);
			}
		}
		if (i == G_DEPTH)
			dots(x, 0, 2, h, blue);
	}
}

/* Workbench 3.1: what is raised is light at the left and at the top, and black at the others */
static void bar_amiga3(const FRAME *f)
{
	uint32_t t = tinted(f, 0x6688bb, 0xaaaaaa), white = f->active ? 0xffffff : t;
	double h = f->bar, x, y = floor((h - 12) / 2);
	int i;

	ground(f, 0, flat(t));
	dots(0, 0, f->tab, 1, 0xffffff);
	dots(0, 0, 1, h, 0xffffff);
	dots(f->tab - 1, 0, 1, h, 0);
	if (f->part[P_INFO].w || !f->part[P_BODY].w)     /* else the edge of what is below is black */
		dots(0, h - 1, f->tab, 1, 0);
	else
		dots(0, h, f->tab, 1, 0);
	for (i = 0; i < G_GADGETS; i++)
	{
		double w = theme_wide(f->theme, f->cell, i);

		if (f->x[i] < 0)
			continue;
		x = f->x[i];
		if (f->down[i])
			dots(x, 1, w, h - 2, f->active ? mix(t, 0, .3) : mix(t, 0, .15));
		if (x > 0)
		{
			dots(x - 1, 1, 1, h - 1, 0);
			dots(x, 1, 1, h - 2, f->down[i] ? 0 : 0xffffff);
		}
		if (x + w < f->tab)
		{
			dots(x + w - 1, 1, 1, h - 1, f->down[i] ? 0xffffff : 0);
			dots(x + w, 1, 1, h - 2, 0xffffff);
		}
		if (i == G_CLOSE)
		{
			x += floor((w - 6) / 2);
			dots(x, y + 1, 6, 10, 0);
			dots(x + 1.5, y + 2.5, 3, 7, white);
			continue;
		}
		x += floor((w - 14) / 2);
		if (i == G_FULL)
		{
			line(x, y, 14, 12, 0, 0, 2);
			dots(x, y, 8, 7, 0);
			dots(x + 2, y + 2, 4, 3, white);
		}
		if (i == G_ICON)
		{
			line(x, y, 14, 12, 0, 0, 2);
			dots(x + 3, y + 6, 6, 3, white);
		}
		if (i == G_DEPTH)                       /* the one behind is grey, the one in front white */
		{
			dots(x - 1, y, 12, 8, 0);
			dots(x + .5, y + 1.5, 9, 5, 0xaaaaaa);
			dots(x + 3, y + 4, 12, 8, 0);
			dots(x + 4.5, y + 5.5, 9, 5, white);
		}
	}
}

/* what is around the work area: strips that are raised, and the bars are in them */
static void around_amiga(const FRAME *f, uint32_t t)
{
	const PLACE *b = &f->part[P_BODY], *v = &f->part[P_VBAR], *u = &f->part[P_HBAR];
	double w = f->w, h = f->h, x2 = v->w ? v->x : b->x + b->w - 1, y2 = u->w ? u->y : b->y + b->h - 1;

	dots(0, f->bar, w, h - f->bar, t);
	if (f->theme == T_AMIGA1)               /* white all over; the line is only seen where a program is white, too */
	{
		line(b->x, b->y, x2 + 1 - b->x, y2 + 1 - b->y, 0, A1_BLUE, 1);
		return;
	}
	dots(0, f->bar, 1, h - f->bar, 0xffffff);
	dots(b->x, b->y, 1, y2 - b->y, 0);
	dots(b->x, b->y, b->w, 1, 0);
	dots(x2, b->y + 1, 1, h - b->y - 1, 0xffffff);
	dots(b->x, y2, w - b->x, 1, 0xffffff);
	dots(w - 1, f->bar, 1, h - f->bar, 0);
	dots(0, h - 1, w, 1, 0);
	if (!f->bar)
		dots(0, 0, w, 1, 0xffffff);
}

/* the arrows of 1.3: x, y, w, h of what each one is made of, from the corner of 14 x 11 or 11 x 13 */
static void arrow_amiga1(double x, double y, int way, uint32_t c)
{
	static const signed char up[6][4] = { { 6, 0, 2, 11 }, { 4, 0, 6, 2 }, { 2, 2, 2, 2 }, { 10, 2, 2, 2 }, { 0, 4, 2, 1 }, { 12, 4, 2, 1 } };
	static const signed char left[6][4] = { { 0, 5, 11, 2 }, { 0, 3, 2, 6 }, { 1, 2, 3, 1 }, { 1, 9, 3, 2 }, { 3, 0, 3, 2 }, { 3, 11, 3, 2 } };
	int i;

	for (i = 0; i < 6; i++)
	{
		const signed char *p = way < 2 ? up[i] : left[i];

		dots(way == 3 ? x + 11 - p[0] - p[2] : x + p[0], way == 1 ? y + 11 - p[1] - p[3] : y + p[1], p[2], p[3], c);
	}
}

/* a bar, first: as in the parts */
static void scroll_amiga(const FRAME *f, int first, bool across)
{
	const PLACE *b = &f->part[first], *t = &f->part[first + 3];
	uint32_t c = f->theme == T_AMIGA1 ? A1_WHITE : tinted(f, 0x6688bb, 0xaaaaaa);
	double wide = across ? b->h : b->w, x, y, w, h;
	int i;

	if (!b->w)
		return;
	for (i = 0; i < 2; i++)
	{
		const PLACE *a = &f->part[first + 1 + i];
		int way = (across ? 2 : 0) + i;

		if (!a->w)
			continue;
		/* the AES leaves room around each */
		x = across ? a->x - 2 : b->x;
		y = across ? b->y : a->y - 2;
		w = across ? a->w + 4 : b->w;
		h = across ? b->h : a->h + 4;
		if (f->theme == T_AMIGA1)
		{
			if (f->arrow[way])
				dots(x, y, w, h, A1_BLACK);
			if (across)
				arrow_amiga1(x + floor((w - 11) / 2), y + floor((h - 13) / 2), way, f->arrow[way] ? A1_ORANGE : A1_BLUE);
			else
				arrow_amiga1(x + floor((w - 14) / 2), y + floor((h - 11) / 2), way, f->arrow[way] ? A1_ORANGE : A1_BLUE);
			continue;
		}
		dots(x, y, w, h, f->arrow[way] ? mix(c, 0, .3) : c);
		raised(x, y, w, h, f->arrow[way] ? 0 : 0xffffff, f->arrow[way] ? 0xffffff : 0, 1);
		x += w / 2;
		y += h / 2;
		stroke(0, 2.6, false, way == 0 ? "M%.2f %.2fl4.5 -7.5 4.5 7.5" : way == 1 ? "M%.2f %.2fl4.5 7.5 4.5 -7.5" : way == 2 ? "M%.2f %.2fl-7.5 4.5 7.5 4.5" : "M%.2f %.2fl7.5 4.5 -7.5 4.5",
		       way < 2 ? x - 4.5 : way == 2 ? x + 3.5 : x - 3.5, way == 0 ? y + 4.5 : way == 1 ? y - 4 : y - 4.5);
	}
	if (!t->w)
		return;
	x = across ? t->x - 1 : b->x + 2;
	y = across ? b->y + 2 : t->y - 1;
	w = across ? t->w + 2 : wide - 4;
	h = across ? wide - 4 : t->h + 2;
	if (f->theme == T_AMIGA1)
	{
		line(x, y, w, h, 0, A1_BLUE, 2);
		return;
	}
	raised(x + 1, y + 1, w - 2, h - 2, 0xffffff, 0, 1);
}

static void sizer_amiga(const FRAME *f)
{
	const PLACE *s = &f->part[P_SIZER], *v = &f->part[P_VBAR], *u = &f->part[P_HBAR];
	double x = v->w ? v->x : s->x - 2, y = u->w ? u->y : s->y - 2, w = f->w - x, h = f->h - y;

	if (!s->w)
		return;
	if (f->theme == T_AMIGA1)
	{
		line(x + 2, y + 2, 6, 5, 0, A1_BLUE, 2);
		dots(x + 6, y + 5, 9, 10, A1_WHITE);
		line(x + 6, y + 5, 9, 10, 0, A1_BLUE, 2);
		return;
	}
	dots(x, y, w, h, tinted(f, 0x6688bb, 0xaaaaaa));
	raised(x, y, w, h, 0xffffff, 0, 1);
	fill(0, "M%.2f %.2fV%.2fH%.2fz", x + w - 4, y + 3.5, y + h - 4, x + 3.5);
	fill(f->active ? 0xffffff : 0xaaaaaa, "M%.2f %.2fV%.2fH%.2fz", x + w - 5.5, y + 7, y + h - 5.5, x + 7);
}

static void bar_classic(const FRAME *f)
{
	double x, y, r = 5.5;
	int i;

	ground(f, 0, flat(0xffffff));
	box(0, f->bar - 1, f->tab, 1, 0, flat(f->active ? 0 : 0x888888));
	if (!f->active)
		return;
	for (y = f->bar / 2.0 - 5.5; y < f->bar / 2.0 + 6; y += 2)
		box(3, y, f->tab - 6, 1, 0, flat(f->tint ? f->tint & 0xffffff : 0x303030));
	if (f->to)
		box(f->from - 7, 1, f->to - f->from + 14, f->bar - 2, 0, flat(0xffffff));
	for (i = 0; i < G_GADGETS; i++)
	{
		if (!middle(f, i, &x, &y))
			continue;
		box(x - r - 1.5, 1, 2 * r + 3, f->bar - 2, 0, flat(0xffffff));
		line(x - r, y - r, 2 * r, 2 * r, 0, 0, 1);
		if (f->down[i])
		{
			stroke(0, 1, true, "M%.2f %.2fv3M%.2f %.2fv3M%.2f %.2fh3M%.2f %.2fh3", x, y - 4, x, y + 1, x - 4, y, x + 1, y);
			continue;
		}
		if (i == G_FULL)
			line(x - r, y - r, 7, 7, 0, 0, 1);
		if (i == G_ICON)
			line(x - r, y - 1.5, 2 * r, 3, 0, 0, 1);
		if (i == G_DEPTH)
			two(x, y, 3, 0, 0xffffff, 0, .75, 0);
	}
}

static void bar_platinum(const FRAME *f)
{
	uint32_t t = tinted(f, 0xcccccc, 0xdddddd);
	double x, y, r = 6.5;
	int i, from, to;

	ground(f, 0, flat(t));
	box(1, 1, f->tab - 2, 1, 0, flat(0xffffff));
	box(1, 1, 1, f->bar, 0, flat(0xffffff));
	if (!f->active)
		return;
	between(f, &from, &to);
	for (y = f->bar / 2.0 - 6; y < f->bar / 2.0 + 5.5; y += 2)
	{
		box(from + 3, y, to - from - 7, .75, 0, flat(mix(t, 0xffffff, .85)));
		box(from + 3.5, y + .75, to - from - 7, .75, 0, flat(mix(t, 0, .42)));
	}
	if (f->to)
		box(f->from - 7, 2, f->to - f->from + 14, f->bar - 3, 0, flat(t));
	for (i = 0; i < G_GADGETS; i++)
	{
		if (!middle(f, i, &x, &y))
			continue;
		raised(x - r, y - r, 2 * r, 2 * r, 0x808080, 0xffffff, .75);
		box(x - r + .75, y - r + .75, 2 * r - 1.5, 2 * r - 1.5, 0, flat(0x202020));
		add("<linearGradient id=\"g%d\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\"><stop offset=\"0\" stop-color=\"#%06x\"/><stop offset=\"1\" stop-color=\"#%06x\"/></linearGradient>"
		    "<rect x=\"%.2f\" y=\"%.2f\" width=\"9.500\" height=\"9.500\" fill=\"url(#g%d)\"/>", grads, f->down[i] ? 0x606060 : 0x9a9a9a, f->down[i] ? 0xa0a0a0 : 0xffffff, x - 4.75, y - 4.75, grads);
		grads++;
		if (i == G_FULL)
			line(x - r + .75, y - r + .75, 7, 7, 0, 0x202020, .8);
		if (i == G_ICON)
			line(x - r + .75, y - 1.5, 2 * r - 1.5, 3, 0, 0x202020, .8);
		if (i == G_DEPTH)
			two(x, y, 3.2, 0x202020, 0xcccccc, 0xffffff, .8, 0);
	}
}

/* a drop of glass */
static void drop(double x, double y, double r, uint32_t c, bool down)
{
	int g = grads;

	grads += 2;
	if (down)
		c = mix(c, 0, .3);
	add("<radialGradient id=\"g%d\" cx=\".5\" cy=\"1\" r=\".95\"><stop offset=\"0\" stop-color=\"#%06x\"/><stop offset=\".55\" stop-color=\"#%06x\"/><stop offset=\"1\" stop-color=\"#%06x\"/></radialGradient>",
	    g, mix(c, 0xffffff, .72), c, mix(c, 0, .28));
	add("<linearGradient id=\"g%d\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\"><stop offset=\"0\" stop-color=\"#fff\" stop-opacity=\".95\"/><stop offset=\"1\" stop-color=\"#fff\" stop-opacity=\".12\"/></linearGradient>", g + 1);
	add("<circle cx=\"%.2f\" cy=\"%.2f\" r=\"%.2f\" fill=\"#fff\" fill-opacity=\".6\"/>", x, y + .8, r);
	add("<circle cx=\"%.2f\" cy=\"%.2f\" r=\"%.2f\" fill=\"url(#g%d)\" stroke=\"#%06x\" stroke-width=\".8\"/>", x, y, r - .4, g, mix(c, 0, .55));
	add("<ellipse cx=\"%.2f\" cy=\"%.2f\" rx=\"%.2f\" ry=\"%.2f\" fill=\"url(#g%d)\"/>", x, y - r * .45, r * .62, r * .38, g + 1);
}

/* the fine lines of the first ones */
static void pins(double x, double y, double w, double h)
{
	double k;

	for (k = 2; k < h - 1; k += 4)
		part(x, y + k, w, 2, 0, 0x000000, .035);
}

static void bar_aqua(const FRAME *f)
{
	static const uint32_t glass[3] = { 0xf0443c, 0x4ac234, 0xf6b024 };      /* close, full, iconify */
	double x, y;
	int i;

	if (f->active && f->tint)
		ground(f, 7, shade(mix(f->tint, 0xffffff, .7), mix(f->tint, 0xffffff, .2), false));
	else
		ground(f, 7, f->active ? shade(0xffffff, 0xdcdcdc, false) : shade(0xffffff, 0xefefef, false));
	pins(1, 2, f->tab - 2, f->bar - 2);
	box(0, f->bar - 1, f->tab, 1, 0, flat(f->active ? 0x9a9a9a : 0xc0c0c0));
	for (i = 0; i < G_GADGETS; i++)
	{
		if (!middle(f, i, &x, &y))
			continue;
		if (i < 3)
		{
			drop(x, y, 6.5, f->active ? glass[i] : 0xd4d4d4, f->down[i]);
			if (f->active && f->down[i])
			{
				if (i == G_CLOSE)
					cross(x, y, 2.2, 0x500000, 1.2);
				else
					stroke(0x403000, 1.2, true, i == G_FULL ? "M%.2f %.2fh5M%.2f %.2fv5" : "M%.2f %.2fh5", x - 2.5, y, x, y - 2.5);
			}
		}
		else                            /* a clear pill */
		{
			x -= 1.5;
			box(x - 8.5, y - 4, 17, 9, 4.5, "#ffffff");
			box(x - 8.5, y - 4.5, 17, 9, 4.5, f->down[i] ? shade(0x9c9c9c, 0xd0d0d0, false) : shade3(0xc4c4c4, 0xe6e6e6, 45, 0xffffff, false));
			line(x - 8.5, y - 4.5, 17, 9, 4.5, f->active ? 0x6c6c6c : 0xa8a8a8, .8);
			part(x - 6, y - 3.2, 12, 2.6, 1.3, 0xffffff, .8);
		}
	}
}

static void bar_next(const FRAME *f)
{
	uint32_t t = tinted(f, 0x000000, 0xaaaaaa);
	double x, y, r = 7.5;
	int i;

	ground(f, 0, flat(t));
	raised(1, 1, f->tab - 2, f->bar - 1, f->active ? 0x888888 : 0xffffff, 0x555555, 1);
	for (i = 0; i < G_GADGETS; i++)
	{
		bool d = f->down[i];

		if (!middle(f, i, &x, &y))
			continue;
		box(x - r, y - r, 2 * r, 2 * r, 0, flat(d ? 0xffffff : 0xaaaaaa));
		raised(x - r, y - r, 2 * r, 2 * r, d ? 0x555555 : 0xffffff, d ? 0xffffff : 0, 1);
		if (!d)
			raised(x - r + 1, y - r + 1, 2 * r - 2, 2 * r - 2, 0xaaaaaa, 0x555555, 1);
		if (i == G_CLOSE)
		{
			cross(x - .25, y - .25, 2.7, 0xffffff, 3);
			cross(x - .25, y - .25, 2.7, 0x101010, 1.7);
		}
		if (i == G_FULL)
			line(x - 4, y - 4, 8, 8, 0, 0x101010, 1.2);
		if (i == G_ICON)
		{
			line(x - 4, y - 3.5, 8, 7, 0, 0x101010, 1);
			box(x - 4, y - 3.5, 8, 2.2, 0, flat(0x101010));
		}
		if (i == G_DEPTH)
			two(x - .25, y - .25, 4, 0x101010, 0xaaaaaa, 0xffffff, 1, 0);
	}
}

static void bar_riscos(const FRAME *f)
{
	uint32_t t = tinted(f, 0xeeeebb, 0xdddddd), c = 0x606060;
	double x, y;
	int i;

	ground(f, 0, flat(t));
	marble(0, 0, f->tab, f->bar);
	raised(0, 0, f->tab, f->bar, 0xffffff, 0x777777, 1);
	for (i = 0; i < G_GADGETS; i++)
	{
		bool d = f->down[i];

		if (!middle(f, i, &x, &y))
			continue;
		box(f->x[i], 0, f->cell, f->bar, 0, flat(d ? 0xeecc88 : 0xd8d8d8));
		raised(f->x[i], 0, f->cell, f->bar, d ? 0x777777 : 0xffffff, d ? 0xffffff : 0x777777, 1);
		if (i == G_CLOSE)
		{
			cross(x + .7, y + .7, 3.6, 0xffffff, 1.4);
			cross(x, y, 3.6, c, 1.4);
		}
		if (i == G_FULL)
		{
			line(x - 4.5, y - 4.5, 9, 9, 0, c, 1);
			line(x - 2, y - 2, 4, 4, 0, c, 1);
		}
		if (i == G_ICON)
		{
			line(x - 5, y - 4.5, 10, 9, 0, c, 1);
			box(x - 3, y + 1, 5, 1.6, 0, flat(c));
		}
		if (i == G_DEPTH)
			two(x, y, 4.8, c, 0xdddddd, 0xf4f4f4, 1, 0);
	}
}

/* ---- what is the same in all of them, with other colours ---- */

enum { FLAT, RAISED, DOUBLE, PILL };    /* how buttons and the slider are made */

typedef struct
{
	void (*bar)(const FRAME *f);
	double round, below;            /* corners */
	uint32_t edge, edge_off;        /* the outline: of the active one, and of others */
	double thick;
	double dark;                    /* of the shadow */
	uint32_t info, info2, info_ink; /* the line for information: from the top to the bottom */
	uint32_t way, way2;             /* where the slider runs, from edge to edge */
	uint32_t button, button2;       /* arrows and the like */
	uint32_t thumb, thumb2;         /* the slider */
	uint32_t light, shadow, sign;   /* of these */
	int made, thumb_round, grip;
	uint32_t ink, ink_off;          /* the name */
} LOOK;

static const LOOK looks[THEMES] =
{
	{ 0 },
	{ bar_haiku, 0, 0, 0x5c5c5c, 0x8c8c8c, 1, .34, 0xececec, 0xdcdcdc, 0x202020, 0xb8b8b8, 0xd4d4d4, 0xffffff, 0xcccccc,
	  0xf4f4f4, 0xd0d0d0, 0xffffff, 0x8a8a8a, 0x707070, FLAT, 0, 3, 0x000000, 0x505050 },
	{ bar_win95, 0, 0, 0x202020, 0x606060, 1, .26, 0xc0c0c0, 0xc0c0c0, 0x000000, 0xdfdfdf, 0xdfdfdf, 0xc0c0c0, 0xc0c0c0,
	  0xc0c0c0, 0xc0c0c0, 0xffffff, 0x404040, 0x000000, DOUBLE, 0, 0, 0xffffff, 0xd0d0d0 },
	{ bar_amiga1, 0, 0, 0x0055aa, 0x0055aa, 0, 0, 0x0055aa, 0x0055aa, 0xffffff, 0x0055aa, 0x0055aa, 0xffffff, 0xffffff,
	  0xffffff, 0xffffff, 0x0055aa, 0x0055aa, 0x0055aa, FLAT, 0, 0, 0x0055aa, 0x0055aa },
	{ bar_amiga3, 0, 0, 0x000000, 0x000000, 0, 0, 0xaaaaaa, 0xaaaaaa, 0x000000, 0x8c8c8c, 0x9c9c9c, 0xaaaaaa, 0xaaaaaa,
	  0x6688bb, 0x6688bb, 0xffffff, 0x000000, 0x000000, RAISED, 0, 0, 0x000000, 0x000000 },
	{ bar_classic, 0, 0, 0x000000, 0x707070, 1, .2, 0xffffff, 0xffffff, 0x000000, 0xc8c8c8, 0xc8c8c8, 0xffffff, 0xffffff,
	  0xffffff, 0xffffff, 0x000000, 0x000000, 0x000000, FLAT, 0, 0, 0x000000, 0x888888 },
	{ bar_platinum, 0, 0, 0x000000, 0x707070, 1, .28, 0xdddddd, 0xd4d4d4, 0x000000, 0x9c9c9c, 0xb8b8b8, 0xe6e6e6, 0xcccccc,
	  0xccccff, 0x9c9cf0, 0xffffff, 0x666688, 0x000000, RAISED, 0, 1, 0x000000, 0x888888 },
	{ bar_aqua, 7, 0, 0x6c6c6c, 0x9c9c9c, .8, .42, 0xfafafa, 0xe8e8e8, 0x303030, 0xd2d2d2, 0xfafafa, 0xffffff, 0xd8d8d8,
	  0x8cc0ff, 0x2f78e6, 0xffffff, 0x9a9a9a, 0x505050, PILL, 6, 0, 0x101010, 0x808080 },
	{ bar_next, 0, 0, 0x000000, 0x202020, 1, .24, 0xaaaaaa, 0xaaaaaa, 0x000000, 0x6c6c6c, 0x808080, 0xaaaaaa, 0xaaaaaa,
	  0xaaaaaa, 0xaaaaaa, 0xffffff, 0x303030, 0x101010, DOUBLE, 0, 2, 0xffffff, 0x000000 },
	{ bar_riscos, 0, 0, 0x404040, 0x606060, 1, .28, 0xe6e6e6, 0xd8d8d8, 0x000000, 0xa8a8a8, 0xb8b8b8, 0xeeeeee, 0xcccccc,
	  0xe4e4e4, 0xc4c4c4, 0xffffff, 0x777777, 0x505050, RAISED, 0, 0, 0x000000, 0x303030 }
};

/* a button: a, b: its colours */
static void made(const LOOK *l, double x, double y, double w, double h, double r, uint32_t a, uint32_t b, bool across, uint32_t edge)
{
	if (w <= 0 || h <= 0)
		return;
	box(x, y, w, h, r, a == b ? flat(a) : shade(a, b, across));
	if (l->made == FLAT || l->made == PILL)
	{
		line(x, y, w, h, r, edge, l->made == PILL ? .7 : 1);
		if (l->made == FLAT && l->light == 0xffffff)
			line(x + 1, y + 1, w - 2, h - 2, r > 1 ? r - 1 : 0, mix(a, 0xffffff, .7), .75);
		return;
	}
	line(x, y, w, h, r, edge, 1);
	raised(x + 1, y + 1, w - 2, h - 2, l->light, l->shadow, 1);
}

static void arrow(double cx, double cy, double r, int way, uint32_t c)
{
	static const signed char to[4][6] = { { -1, 1, 1, 1, 0, -1 }, { -1, -1, 1, -1, 0, 1 }, { 1, -1, 1, 1, -1, 0 }, { -1, -1, -1, 1, 1, 0 } };
	const signed char *t = to[way];
	double u = way < 2 ? r : r * .62, v = way < 2 ? r * .62 : r;

	fill(c, "M%.2f %.2fL%.2f %.2fL%.2f %.2fz", cx + t[0] * u, cy + t[1] * v, cx + t[2] * u, cy + t[3] * v, cx + t[4] * u, cy + t[5] * v);
}

static void scroll(const FRAME *f, const LOOK *normal, int first, bool across, uint32_t edge)
{
	const LOOK *l = normal;
	LOOK in = *l;                   /* an arrow that is pressed */
	const PLACE *b = &f->part[first], *t = &f->part[first + 3], *a;
	bool on = f->active;
	uint32_t sign = f->active ? l->sign : mix(l->sign, l->button2, .6), c1 = l->thumb, c2 = l->thumb2;
	/* side by side with the outline of the window */
	double x = b->x, y = b->y, w = b->w, h = b->h, d, cx, cy;
	int i;

	in.light = l->shadow;
	in.shadow = l->light;
	in.button = mix(l->button, 0, .28);
	in.button2 = mix(l->button2, 0, .16);
	if (!b->w)
		return;
	/* the slider runs across: light and shade go the other way */
	box(x, y, w, h, 0, l->way == l->way2 ? flat(l->way) : shade(l->way, l->way2, !across));
	if (f->theme == T_CLASSIC && f->active)
		for (d = 1; d < (across ? w : h); d += 2)
			part(across ? x + d : x, across ? y : y + d, across ? .75 : w, across ? h : .75, 0, 0x606060, .5);
	for (i = 1; i <= 2; i++)
	{
		a = &f->part[first + i];
		if (!a->w)
			continue;
		l = f->arrow[(across ? 2 : 0) + i - 1] ? &in : normal;
		x = across ? a->x - 1 : b->x;
		y = across ? b->y : a->y - 1;
		w = across ? a->w + 2 : b->w;
		h = across ? b->h : a->h + 2;
		if ((across ? w / h : h / w) > 1.6)     /* a pair of them */
		{
			double half = (across ? w : h) / 2;
			int k;

			for (k = 0; k < 2; k++)
			{
				double px = across ? x + k * half : x, py = across ? y : y + k * half, pw = across ? half + .5 : w, ph = across ? h : half + .5;

				made(l, px, py, pw, ph, 0, l->button, l->button2, false, edge);
				stroke(sign, .9, true, across ? k ? "M%.2f %.2fl5 3-5 3z" : "M%.2f %.2fl-5 3 5 3z" : k ? "M%.2f %.2fl3 5 3-5z" : "M%.2f %.2fl3-5 3 5z",
				       across ? px + pw / 2 + (k ? -2.5 : 2.5) : px + pw / 2 - 3, across ? py + ph / 2 - 3 : py + ph / 2 + (k ? -2.5 : 2.5));
			}
			continue;
		}
		cx = x + w / 2;
		cy = y + h / 2;
		if (l->made == PILL)
		{
			box(x, y, w, h, 0, l == &in ? flat(0xc8d8f0) : shade3(0xffffff, 0xececec, 50, 0xffffff, !across));
			box(across ? i == 1 ? x + w - .7 : x : x, across ? y : i == 1 ? y + h - .7 : y, across ? .7 : w, across ? h : .7, 0, flat(0xb4b4b4));
		}
		else
			made(l, x, y, w, h, 0, l->button, l->button2, false, edge);
		if (f->theme == T_CLASSIC)
			stroke(sign, 1, false, across ? i == 1 ? "M%.2f %.2fl5 -5v3h4v4h-4v3z" : "M%.2f %.2fl-5 -5v3h-4v4h4v3z" : i == 1 ? "M%.2f %.2fl5 5h-3v4h-4v-4h-3z" : "M%.2f %.2fl5 -5h-3v-4h-4v4h-3z",
			       across ? i == 1 ? cx - 4.5 : cx + 4.5 : cx, across ? cy : i == 1 ? cy - 4.5 : cy + 4.5);
		else if (f->theme == T_RISCOS)  /* they stand out */
		{
			arrow(cx + .8, cy + .8, 5.4, (across ? 2 : 0) + i - 1, 0x808080);
			arrow(cx - .6, cy - .6, 5.4, (across ? 2 : 0) + i - 1, 0xffffff);
			arrow(cx, cy, 4.6, (across ? 2 : 0) + i - 1, 0xc4c4c4);
		}
		else
			arrow(cx, cy, (across ? h : w) < 18 ? 3.2 : 3.7, (across ? 2 : 0) + i - 1, sign);
	}
	l = normal;
	if (t->w)
	{
		x = across ? t->x - 1 : b->x;
		y = across ? b->y : t->y - 1;
		w = across ? t->w + 2 : b->w;
		h = across ? b->h : t->h + 2;
		if (!on)
		{
			c1 = mix(l->button, l->way, .3);
			c2 = mix(l->button2, l->way, .3);
		}
		if (l->made == PILL)
		{
			double r = (across ? h : w) / 2 - 2.5;

			x += across ? 1 : 2.5;
			y += across ? 2.5 : 1;
			w -= across ? 2 : 5;
			h -= across ? 5 : 2;
			box(x, y, w, h, r, on ? shade3(0xb8dcff, 0x3c86ec, 58, 0xa8dcff, !across) : shade3(0xffffff, 0xc8c8c8, 58, 0xf0f0f0, !across));
			line(x, y, w, h, r, on ? 0x2450b0 : 0x8c8c8c, .8);
			for (d = 6; on && d < (across ? w : h) - 5; d += 3)
				part(across ? x + d : x + 1, across ? y + 1 : y + d, across ? 1 : w - 2, across ? h - 2 : 1, 0, 0x103890, .13);
			part(x + (across ? 4 : 2), y + (across ? 2 : 4), across ? w - 8 : w * .28, across ? h * .28 : h - 8, 2, 0xffffff, .7);
			return;
		}
		made(l, x, y, w, h, l->thumb_round, c1, c2, !across, edge);
		cx = x + w / 2;
		cy = y + h / 2;
		if (l->grip == 1 && f->active && (across ? w : h) > 24)
			for (i = -1; i <= 1; i++)
			{
				if (across)
				{
					box(cx + i * 3 - .75, cy - 3.5, .75, 7, 0, flat(l->shadow));
					box(cx + i * 3, cy - 3.5, .75, 7, 0, flat(0xffffff));
				}
				else
				{
					box(cx - 3.5, cy + i * 3 - .75, 7, .75, 0, flat(l->shadow));
					box(cx - 3.5, cy + i * 3, 7, .75, 0, flat(0xffffff));
				}
			}
		if (l->grip == 3 && (across ? w : h) > 30)      /* three studs */
			for (i = -1; i <= 1; i++)
			{
				double px = cx - 2 + (across ? i * 6 : 0), py = cy - 2 + (across ? 0 : i * 6);

				box(px, py, 4, 4, 0, flat(0xffffff));
				raised(px, py, 4, 4, 0xffffff, 0x909090, .75);
				line(px, py, 4, 4, 0, 0xb0b0b0, .5);
			}
		if (l->grip == 2 && (across ? w : h) > 16)
			add("<circle cx=\"%.2f\" cy=\"%.2f\" r=\"2.6\" fill=\"#505050\"/><circle cx=\"%.2f\" cy=\"%.2f\" r=\"1.9\" fill=\"#d8d8d8\"/>", cx, cy, cx + .5, cy + .5);
	}
}

static void sizer(const FRAME *f, const LOOK *l, uint32_t edge)
{
	const PLACE *b = &f->part[P_BODY], *s = &f->part[P_SIZER], *v = &f->part[P_VBAR], *u = &f->part[P_HBAR];
	double x = v->w ? v->x : s->x - 1, y = u->w ? u->y : s->y - 1, w = b->x + b->w - x, h = b->y + b->h - y;
	uint32_t c = f->active ? l->sign : mix(l->sign, l->button2, .6);
	int i;

	if (!s->w)
		return;
	if (l->made == PILL)
		box(x, y, w, h, 0, flat(0xf4f4f4));
	else
		made(l, x, y, w, h, 0, mix(l->button, l->button2, .5), l->button2, false, edge);
	if (f->theme == T_CLASSIC)
	{
		line(x + 3, y + 3, w * .35, h * .35, 0, c, 1);
		line(x + 6, y + 6, w - 9, h - 9, 0, c, 1);
		return;
	}
	if (f->theme == T_HAIKU)                /* studs in a triangle */
	{
		int k;

		for (i = 0; i < 4; i++)
			for (k = 0; k <= i; k++)
			{
				box(x + w - 4 - k * 2.8, y + h - 4 - (3 - i) * 2.8, 1.3, 1.3, 0, flat(0x808080));
				box(x + w - 3.2 - k * 2.8, y + h - 3.2 - (3 - i) * 2.8, 1, 1, 0, flat(0xffffff));
			}
		return;
	}
	for (i = 0; i < 3; i++)
	{
		double d = 3 + i * (w < 18 ? 3 : 4);

		stroke(0xffffff, 1.2, true, "M%.2f %.2fL%.2f %.2f", x + w - 3 - d + 1, y + h - 3 + .3, x + w - 3 + .3, y + h - 3 - d + 1);
		stroke(mix(c, l->button, .25), 1, true, "M%.2f %.2fL%.2f %.2f", x + w - 3 - d, y + h - 3, x + w - 3, y + h - 3 - d);
	}
}

/* ---- the shadow ---- */

static void shadow(const FRAME *f, const LOOK *l, int ox, int oy, SHAPE_OUT *o)
{
	double dark = f->active ? l->dark : l->dark * .5, blur = f->active ? 14 : 9, down = f->active ? 5 : 3, r = 6;
	int x, y, k, x1 = ox - THEME_LEFT, y1 = oy - THEME_ABOVE, x2 = ox + f->w + THEME_LEFT, y2 = oy + f->h + THEME_BELOW;
	int top = f->bar && f->tab < f->w ? f->bar : 0;

	if (o->measure)
		return;
	x1 = x1 > o->x1 ? x1 : o->x1;
	y1 = y1 > o->y1 ? y1 : o->y1;
	for (y = y1; y < y2 && y <= o->y2; y++)
		for (x = x1; x < x2 && x <= o->x2; x++)
		{
			static const uint32_t black[4];
			float a[4], sum = 0;

			if (x > ox + 8 && x < ox + f->w - 8 && y > oy + top + 8 && y < oy + f->h - 8)
				continue;
			for (k = 0; k < 4; k++)
			{
				double px = x - ox + (k & 1) * .5 + .25, py = y - oy + (k >> 1) * .5 + .25 - down;
				double dx = fabs(px - f->w * .5) - f->w * .5 + r, dy = fabs(py - (f->h + top) * .5) - (f->h - top) * .5 + r;
				double d = hypot(dx > 0 ? dx : 0, dy > 0 ? dy : 0) + (dx > dy ? dx < 0 ? dx : 0 : dy < 0 ? dy : 0) - r;
				double t = .5 - d / (2 * blur);

				t = t < 0 ? 0 : t > 1 ? 1 : t;
				a[k] = (float)(t * t * (3 - 2 * t) * dark);
				sum += a[k];
			}
			if (sum > .01f)
				o->put(o->arg, x, y, a, black);
		}
}

/* ---- all of it ---- */

void theme_frame(const FRAME *f, int x, int y, SHAPE_OUT *o)
{
	LOOK look = looks[f->theme > 0 && f->theme < THEMES ? f->theme : T_HAIKU];
	const LOOK *l = &look;
	const PLACE *i = &f->part[P_INFO], *b = &f->part[P_BODY];
	uint32_t edge = f->active ? l->edge : l->edge_off, inner = mix(edge, l->button2, f->theme == T_AQUA ? .5 : .25);
	bool amiga = f->theme == T_AMIGA1 || f->theme == T_AMIGA3;

	if (f->theme == T_AMIGA3)               /* all of its frame is blue while it is the active one */
		look.info = look.info2 = tinted(f, 0x6688bb, 0xaaaaaa);
	if (l->dark > 0)
		shadow(f, l, x, y, o);
	used = 0;
	grads = 0;
	add("<svg viewBox=\"0 0 %d %d\">", f->w, f->h);
	if (f->bar)
		l->bar(f);
	if (b->w)
	{
		if (f->theme == T_HAIKU)
			around(f, f->active ? 0xd8d8d8 : 0xe4e4e4, 0xffffff, 0x9c9c9c, mix(edge, 0xd8d8d8, .2));
		if (f->theme == T_WIN95)
			around(f, 0xc0c0c0, 0xffffff, 0x808080, 0x303030);
		if (amiga)
			around_amiga(f, f->theme == T_AMIGA1 ? A1_WHITE : tinted(f, 0x6688bb, 0xaaaaaa));
		if (f->theme == T_PLATINUM)
			around(f, f->active ? 0xcccccc : 0xdddddd, 0xffffff, f->active ? 0x999999 : 0xbbbbbb, edge);
	}
	if (i->w)
	{
		box(i->x, i->y, i->w, i->h + 1, 0, l->info == l->info2 ? flat(l->info) : shade(l->info, l->info2, false));
		if (f->theme == T_AQUA)
			pins(1, i->y, f->w - 2, i->h);
	}
	if (amiga)
	{
		scroll_amiga(f, P_VBAR, false);
		scroll_amiga(f, P_HBAR, true);
		sizer_amiga(f);
		if (i->w && b->w)               /* around the line for information */
		{
			if (f->theme == T_AMIGA1)       /* blue as the inside, and its frame goes on */
				dots(f->w - 4, i->y, 4, i->h + 1, A1_WHITE);
			else
				dots(f->w - 1, i->y, 1, i->h + 1, 0);
			dots(b->x, b->y, f->theme == T_AMIGA1 ? (f->part[P_VBAR].w ? f->part[P_VBAR].x : f->w - 4) - b->x : b->w, 1, f->theme == T_AMIGA1 ? A1_BLUE : 0);
		}
		goto done;
	}
	/* a line between that and the work area */
	if (b->w)
		box(b->x, b->y, b->w, 1, 0, flat(inner));
	scroll(f, l, P_VBAR, false, inner);
	scroll(f, l, P_HBAR, true, inner);
	/* and beside the bars */
	if (f->part[P_VBAR].w)
		box(f->part[P_VBAR].x, f->part[P_VBAR].y, 1, b->y + b->h - f->part[P_VBAR].y, 0, flat(inner));
	if (f->part[P_HBAR].w)
		box(b->x, f->part[P_HBAR].y, b->w, 1, 0, flat(inner));
	sizer(f, l, inner);
	outline(f, l->round, l->below, edge, l->thick);
done:
	add("</svg>");
	shape_tint(0, 0);
	shape_svg(text, used, x, y, f->w, f->h, 0, 1, o);
}

void theme_ink(const FRAME *f, uint32_t *name, uint32_t *info)
{
	const LOOK *l = &looks[f->theme > 0 && f->theme < THEMES ? f->theme : T_HAIKU];

	*name = f->active ? l->ink : l->ink_off;
	*info = f->active || f->theme == T_AMIGA1 || f->theme == T_AMIGA3 ? l->info_ink : mix(l->info_ink, l->info, .4);
}

bool theme_ghost(const FRAME *f, int x, int y)
{
	return f->theme == T_AMIGA1 && !f->active && (x & 3) == (y >> 1 & 1) * 2;
}

/* ---- the icons ---- */

static int icons_as;

static bool icon_colour(const char *name, size_t len, uint32_t *rgb)
{
	enum { LIGHT, FOLDER, BACK, DEEP, EDGE, SHINE, ACCENT, NAMES };
	static const char *const known[NAMES] = { "folder-light", "folder", "folder-back", "folder-deep", "folder-edge", "folder-shine", "accent" };
	static const uint32_t c[THEMES][NAMES] = {
		{ 0 },
		{ 0xfff0b4, 0xffc040, 0xf0a020, 0xc87808, 0x5a3800, 0xfffbe0, 0xe8a800 },        /* BeOS */
		{ 0xfff8a0, 0xf4d23c, 0xe0b820, 0xa88408, 0x584400, 0xfffff0, 0x000080 },        /* Windows 95 */
		{ 0xffffff, 0xe4ecff, 0xff8800, 0xe06800, 0x000022, 0xffffff, 0xff8800 },        /* Amiga 1.3 */
		{ 0xd4d4d4, 0xa4a4a4, 0x6688bb, 0x4c6c9c, 0x101010, 0xffffff, 0x6688bb },        /* Amiga 3 */
		{ 0xffffff, 0xececec, 0xffffff, 0xd0d0d0, 0x000000, 0xffffff, 0x404040 },        /* Classic */
		{ 0xd4d4ff, 0x9494f4, 0x8080e0, 0x5c5cbc, 0x28285c, 0xf4f4ff, 0x6c6cd4 },        /* Platinum */
		{ 0xd2ecff, 0x62aef0, 0x58a0e4, 0x2f74c0, 0x1c4c88, 0xffffff, 0x2f78e6 },        /* macOS */
		{ 0xd8d8d8, 0x9a9a9a, 0x8a8a8a, 0x606060, 0x000000, 0xffffff, 0x202020 },        /* NeXTSTEP */
		{ 0x9cd8f8, 0x3c9cd8, 0x2c88c4, 0x1a6498, 0x0a3450, 0xe0f6ff, 0x8c8830 } };      /* RISC OS */
	int i;

	for (i = 0; icons_as > 0 && icons_as < THEMES && i < NAMES; i++)
		if (strlen(known[i]) == len && !memcmp(known[i], name, len))
		{
			*rgb = c[icons_as][i];
			return true;
		}
	return false;
}

void theme_icons(int n)
{
	icons_as = n;
	shape_colour = icon_colour;
}
