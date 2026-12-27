/*
 * shape.c - shapes with the Mac's pixels: boxes, circles, paths, gradients, shadows, SVG
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Everything becomes straight lines.  For each line its share of the area of the quarters
 * of pixels to its right is added up, so that the running sum along a row says how much of
 * each quarter is covered, exactly, without samples.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "shape.h"

typedef struct { float x, y; } POINT;
typedef struct { float a, b, c, d, e, f; } MATRIX;      /* x' = a x + c y + e, y' = b x + d y + f */
typedef struct { float at, alpha; uint32_t rgb; } STOP;

#define STOPS 16

typedef struct
{
	int kind;                       /* 0 nothing, 1 one colour, 2 along a line, 3 from a middle */
	uint32_t rgb;
	float alpha;
	float x1, y1, x2, y2, r;        /* 3: middle x1,y1 */
	MATRIX back;                    /* from the screen to where those numbers are */
	STOP stop[STOPS];
	int stops;
} PAINT;

/* ---- lines ---- */

static struct { POINT *p; int n, room; int *start, starts, start_room; bool *closed; } path;

static void path_new(void) { path.n = path.starts = 0; }

static void path_add(float x, float y)
{
	if (path.n == path.room)
	{
		int more = path.room ? path.room * 2 : 1024;
		POINT *p = realloc(path.p, more * sizeof(POINT));

		if (!p)
			return;
		path.p = p;
		path.room = more;
	}
	path.p[path.n++] = (POINT){ x, y };
}

static void path_move(float x, float y)
{
	if (path.starts == path.start_room)
	{
		int more = path.start_room ? path.start_room * 2 : 64;
		int *s = realloc(path.start, more * sizeof(int));
		bool *c = s ? realloc(path.closed, more * sizeof(bool)) : NULL;

		if (s)
			path.start = s;
		if (!c)
			return;
		path.closed = c;
		path.start_room = more;
	}
	path.closed[path.starts] = false;
	path.start[path.starts++] = path.n;
	path_add(x, y);
}

static void path_close(void) { if (path.starts) path.closed[path.starts - 1] = true; }

static void path_cubic(POINT a, POINT b, POINT c, POINT d)
{
	float len = hypotf(b.x - a.x, b.y - a.y) + hypotf(c.x - b.x, c.y - b.y) + hypotf(d.x - c.x, d.y - c.y);
	int i, n = 2 + (int)(sqrtf(len) * 2.0f);

	if (!(len < 1e6f))
		return;
	n = n > 200 ? 200 : n;
	for (i = 1; i <= n; i++)
	{
		float t = (float)i / n, u = 1 - t;
		float k0 = u * u * u, k1 = 3 * u * u * t, k2 = 3 * u * t * t, k3 = t * t * t;

		path_add(k0 * a.x + k1 * b.x + k2 * c.x + k3 * d.x, k0 * a.y + k1 * b.y + k2 * c.y + k3 * d.y);
	}
}

static int path_end(int i) { return i + 1 < path.starts ? path.start[i + 1] : path.n; }

/* ---- how much of each quarter ---- */

static float *acc;                      /* one more to the right */
static size_t acc_room;
static int ax, ay, aw, ah;              /* in quarters */

static void edge(float x0, float y0, float x1, float y1)
{
	float dir = 1, slope, x;
	int y, last;

	if (y0 == y1)
		return;
	if (y0 > y1)
	{
		float t = x0; x0 = x1; x1 = t;
		t = y0; y0 = y1; y1 = t;
		dir = -1;
	}
	slope = (x1 - x0) / (y1 - y0);
	x = x0;
	if (y0 < 0)
	{
		x -= y0 * slope;
		y0 = 0;
	}
	last = y1 < ah ? (int)ceilf(y1) : ah;
	for (y = (int)y0; y < last; y++)
	{
		float *row = acc + (size_t)y * (aw + 2);
		float dy = (y + 1 < y1 ? y + 1 : y1) - (y > y0 ? y : y0);
		float next = x + slope * dy, d = dy * dir;
		float a = x < next ? x : next, b = x < next ? next : x;
		int i, ia, ib;

		x = next;
		/* what is outside at the left counts as if it were at the edge */
		a = a < 0 ? 0 : a > aw ? aw : a;
		b = b < 0 ? 0 : b > aw ? aw : b;
		ia = (int)a;
		ib = (int)ceilf(b);
		if (ib <= ia + 1)
		{
			float m = (a + b) * 0.5f - ia;

			row[ia] += d * (1 - m);
			row[ia + 1] += d * m;
		}
		else
		{
			float s = 1 / (b - a), af = a - ia, a0 = 0.5f * s * (1 - af) * (1 - af);
			float bf = b - ib + 1, am = 0.5f * s * bf * bf;

			row[ia] += d * a0;
			if (ib == ia + 2)
				row[ia + 1] += d * (1 - a0 - am);
			else
			{
				float a1 = s * (1.5f - af);

				row[ia + 1] += d * (a1 - a0);
				for (i = ia + 2; i < ib - 1; i++)
					row[i] += d * s;
				row[ib - 1] += d * (1 - (a1 + (ib - ia - 3) * s) - am);
			}
			row[ib] += d * am;
		}
	}
}

/* the part of the area that is to be seen; false: nothing.  Coordinates are pixels */
static bool area(SHAPE_OUT *o, float x1, float y1, float x2, float y2)
{
	int px1, py1, px2, py2;
	size_t n;

	if (!(x1 > -30000 && y1 > -30000 && x2 < 30000 && y2 < 30000 && x1 <= x2 && y1 <= y2))
		return false;
	px1 = (int)floorf(x1);
	py1 = (int)floorf(y1);
	px2 = (int)ceilf(x2) - 1;
	py2 = (int)ceilf(y2) - 1;
	if (o->measure)
	{
		o->mx1 = px1 < o->mx1 ? px1 : o->mx1;
		o->my1 = py1 < o->my1 ? py1 : o->my1;
		o->mx2 = px2 > o->mx2 ? px2 : o->mx2;
		o->my2 = py2 > o->my2 ? py2 : o->my2;
		return false;
	}
	px1 = px1 < o->x1 ? o->x1 : px1;
	py1 = py1 < o->y1 ? o->y1 : py1;
	px2 = px2 > o->x2 ? o->x2 : px2;
	py2 = py2 > o->y2 ? o->y2 : py2;
	if (px1 > px2 || py1 > py2)
		return false;
	ax = px1 * 2;
	ay = py1 * 2;
	aw = (px2 - px1 + 1) * 2;
	ah = (py2 - py1 + 1) * 2;
	n = (size_t)(aw + 2) * ah;
	if (n > acc_room)
	{
		free(acc);
		acc = malloc(n * sizeof(float));
		acc_room = acc ? n : 0;
		if (!acc)
			return false;
	}
	memset(acc, 0, n * sizeof(float));
	return true;
}

static MATRIX same(void) { return (MATRIX){ 1, 0, 0, 1, 0, 0 }; }
static POINT at(const MATRIX *m, float x, float y) { return (POINT){ m->a * x + m->c * y + m->e, m->b * x + m->d * y + m->f }; }

/* first n, then m */
static MATRIX times(const MATRIX *m, const MATRIX *n)
{
	return (MATRIX){ m->a * n->a + m->c * n->b, m->b * n->a + m->d * n->b, m->a * n->c + m->c * n->d,
	                 m->b * n->c + m->d * n->d, m->a * n->e + m->c * n->f + m->e, m->b * n->e + m->d * n->f + m->f };
}

static MATRIX inverse(const MATRIX *m)
{
	float det = m->a * m->d - m->b * m->c;
	MATRIX r;

	if (fabsf(det) < 1e-12f)
		return same();
	r.a = m->d / det;
	r.b = -m->b / det;
	r.c = -m->c / det;
	r.d = m->a / det;
	r.e = -(r.a * m->e + r.c * m->f);
	r.f = -(r.b * m->e + r.d * m->f);
	return r;
}

static uint32_t mixed(uint32_t a, uint32_t b, float t)
{
	uint32_t r = 0;
	int i;

	for (i = 16; i >= 0; i -= 8)
	{
		float p = a >> i & 255, q = b >> i & 255;

		r |= (uint32_t)(p + (q - p) * t + 0.5f) << i;
	}
	return r;
}

static uint32_t colour(const PAINT *p, float x, float y, float *alpha)
{
	POINT q;
	float t, d;
	int i;

	*alpha = p->alpha;
	if (p->kind < 2 || !p->stops)
		return p->rgb;
	q = at(&p->back, x, y);
	if (p->kind == 2)
	{
		d = (p->x2 - p->x1) * (p->x2 - p->x1) + (p->y2 - p->y1) * (p->y2 - p->y1);
		t = d > 0 ? ((q.x - p->x1) * (p->x2 - p->x1) + (q.y - p->y1) * (p->y2 - p->y1)) / d : 1;
	}
	else
		t = p->r > 0 ? hypotf(q.x - p->x1, q.y - p->y1) / p->r : 1;
	for (i = 0; i < p->stops && p->stop[i].at <= t; i++)
		;
	if (i == 0 || i == p->stops)
	{
		i = i ? i - 1 : 0;
		*alpha *= p->stop[i].alpha;
		return p->stop[i].rgb;
	}
	d = p->stop[i].at - p->stop[i - 1].at;
	t = d > 0 ? (t - p->stop[i - 1].at) / d : 1;
	*alpha *= p->stop[i - 1].alpha + (p->stop[i].alpha - p->stop[i - 1].alpha) * t;
	return mixed(p->stop[i - 1].rgb, p->stop[i].rgb, t);
}

static struct { uint32_t rgb; float part; } tint;        /* all colours are mixed with it */

enum { NONZERO, EVENODD, AS_IT_IS };

static void paint(SHAPE_OUT *o, const PAINT *p, int rule)
{
	int x, y, k, i;

	for (y = 0; y < ah; y++)
	{
		float *row = acc + (size_t)y * (aw + 2), sum = 0;

		for (x = 0; x < aw && rule != AS_IT_IS; x++)
		{
			float v;

			sum += row[x];
			v = fabsf(sum);
			if (rule == EVENODD)
			{
				v = fmodf(v, 2);
				v = v > 1 ? 2 - v : v;
			}
			row[x] = v > 1 ? 1 : v < 0.002f ? 0 : v > 0.998f ? 1 : v;
		}
	}
	for (y = 0; y < ah; y += 2)
	{
		const float *r[2] = { acc + (size_t)y * (aw + 2), acc + (size_t)(y + 1) * (aw + 2) };

		for (x = 0; x < aw; x += 2)
		{
			float a[4], part;
			uint32_t c[4];

			if (r[0][x] + r[0][x + 1] + r[1][x] + r[1][x + 1] <= 0)
				continue;
			for (k = 0; k < 2; k++)
				for (i = 0; i < 2; i++)
				{
					c[k * 2 + i] = colour(p, (ax + x + i + 0.5f) * 0.5f, (ay + y + k + 0.5f) * 0.5f, &part);
					if (tint.part > 0)
						c[k * 2 + i] = mixed(c[k * 2 + i], tint.rgb, tint.part);
					a[k * 2 + i] = r[k][x + i] * part;
				}
			o->put(o->arg, (ax + x) >> 1, (ay + y) >> 1, a, c);
		}
	}
}

static void bounds(float *x1, float *y1, float *x2, float *y2)
{
	int i;

	*x1 = *y1 = 1e9f;
	*x2 = *y2 = -1e9f;
	for (i = 0; i < path.n; i++)
	{
		POINT q = path.p[i];

		*x1 = q.x < *x1 ? q.x : *x1;
		*y1 = q.y < *y1 ? q.y : *y1;
		*x2 = q.x > *x2 ? q.x : *x2;
		*y2 = q.y > *y2 ? q.y : *y2;
	}
}

static void line(POINT p, POINT q)
{
	edge(p.x * 2 - ax, p.y * 2 - ay, q.x * 2 - ax, q.y * 2 - ay);
}

static void fill(SHAPE_OUT *o, const PAINT *p, bool evenodd)
{
	float x1, y1, x2, y2;
	int i, k, n;

	bounds(&x1, &y1, &x2, &y2);
	if (!p->kind || path.n < 3 || !area(o, x1, y1, x2, y2))
		return;
	for (i = 0; i < path.starts; i++)
	{
		n = path_end(i);
		for (k = path.start[i]; k + 1 < n; k++)
			line(path.p[k], path.p[k + 1]);
		if (n > path.start[i])
			line(path.p[n - 1], path.p[path.start[i]]);
	}
	paint(o, p, evenodd ? EVENODD : NONZERO);
}

/* a piece of an outline: always the same way round, so that they add up */
static void piece(const POINT *q, int n)
{
	float turn = 0;
	int i;

	for (i = 0; i < n; i++)
		turn += q[i].x * q[(i + 1) % n].y - q[(i + 1) % n].x * q[i].y;
	for (i = 0; i < n; i++)
		if (turn > 0)
			line(q[i], q[(i + 1) % n]);
		else
			line(q[(i + 1) % n], q[i]);
}

static void dot(POINT p, float r)
{
	POINT q[24];
	int i, n = r < 1.5f ? 12 : 24;

	for (i = 0; i < n; i++)
		q[i] = (POINT){ p.x + r * cosf(i * 6.2831853f / n), p.y + r * sinf(i * 6.2831853f / n) };
	piece(q, n);
}

/* how: 0 pointed, 1 round, 2 cut off; ends: 0 cut off, 1 round, 2 square */
static void corner(POINT a, POINT b, POINT c, float r, int how)
{
	float x1 = b.x - a.x, y1 = b.y - a.y, x2 = c.x - b.x, y2 = c.y - b.y;
	float l1 = hypotf(x1, y1), l2 = hypotf(x2, y2), turn, cs, side, m;
	POINT q[4];

	if (how == 1)
	{
		dot(b, r);
		return;
	}
	if (l1 < 1e-4f || l2 < 1e-4f)
		return;
	x1 /= l1, y1 /= l1, x2 /= l2, y2 /= l2;
	turn = x1 * y2 - y1 * x2;
	cs = x1 * x2 + y1 * y2;
	if (fabsf(turn) < 1e-3f)
		return;
	side = turn > 0 ? r : -r;               /* the outer side */
	q[0] = b;
	q[1] = (POINT){ b.x + y1 * side, b.y - x1 * side };
	q[3] = (POINT){ b.x + y2 * side, b.y - x2 * side };
	if (how == 0 && (1 + cs) / 2 > 1 / 16.0f)
	{
		m = side / (1 + cs);
		q[2] = (POINT){ b.x + (y1 + y2) * m, b.y - (x1 + x2) * m };
		piece(q, 4);
		return;
	}
	q[2] = q[3];
	piece(q, 3);
}

static void stroke(SHAPE_OUT *o, const PAINT *p, float width, int joins, int ends)
{
	float x1, y1, x2, y2, r = width / 2;
	int i, k;

	bounds(&x1, &y1, &x2, &y2);
	if (!p->kind || !path.n || r <= 0)
		return;
	x1 -= joins ? r : 4 * r, y1 -= joins ? r : 4 * r, x2 += joins ? r : 4 * r, y2 += joins ? r : 4 * r;
	if (!area(o, x1, y1, x2, y2))
		return;
	for (i = 0; i < path.starts; i++)
	{
		POINT *q = path.p + path.start[i];
		int n = path_end(i) - path.start[i];
		bool closed = path.closed[i];

		if (n > 1 && closed && hypotf(q[n - 1].x - q[0].x, q[n - 1].y - q[0].y) < 1e-3f)
			n--;
		for (k = 0; k + (closed ? 0 : 1) < n; k++)
		{
			POINT a = q[k], b = q[(k + 1) % n], s[4];
			float dx = b.x - a.x, dy = b.y - a.y, l = hypotf(dx, dy);

			if (l < 1e-4f)
				continue;
			dx *= r / l, dy *= r / l;
			if (!closed && ends == 2 && k == 0)
				a.x -= dx, a.y -= dy;
			if (!closed && ends == 2 && k + 2 == n)
				b.x += dx, b.y += dy;
			s[0] = (POINT){ a.x + dy, a.y - dx };
			s[1] = (POINT){ b.x + dy, b.y - dx };
			s[2] = (POINT){ b.x - dy, b.y + dx };
			s[3] = (POINT){ a.x - dy, a.y + dx };
			piece(s, 4);
			if (closed || k + 2 < n)
				corner(q[k], q[(k + 1) % n], q[(k + 2) % n], r, joins);
		}
		if (!closed && ends == 1)
		{
			dot(q[0], r);
			dot(q[n - 1], r);
		}
	}
	paint(o, p, NONZERO);
}

/* a box with round corners: upper left, upper right, lower right, lower left */
static void path_corners(const MATRIX *m, float x, float y, float w, float h, const float r[4])
{
	static const float K = 0.5522847f;
	float k, most = 1;
	float c[4];
	int i;

	for (i = 0; i < 4; i++)                 /* no more than there is room for */
	{
		float side = i & 1 ? h : w, two = r[i] + r[(i + 1) & 3];

		if (two > side && two > 0)
			most = side / two < most ? side / two : most;
	}
	for (i = 0; i < 4; i++)
		c[i] = (r[i] > 0 ? r[i] : 0) * (most > 0 ? most : 0);
#define P(X, Y) at(m, X, Y)
	path_move(P(x + c[0], y).x, P(x + c[0], y).y);
	path_add(P(x + w - c[1], y).x, P(x + w - c[1], y).y);
	k = c[1] * (1 - K);
	if (c[1] > 0)
		path_cubic(P(x + w - c[1], y), P(x + w - k, y), P(x + w, y + k), P(x + w, y + c[1]));
	path_add(P(x + w, y + h - c[2]).x, P(x + w, y + h - c[2]).y);
	k = c[2] * (1 - K);
	if (c[2] > 0)
		path_cubic(P(x + w, y + h - c[2]), P(x + w, y + h - k), P(x + w - k, y + h), P(x + w - c[2], y + h));
	path_add(P(x + c[3], y + h).x, P(x + c[3], y + h).y);
	k = c[3] * (1 - K);
	if (c[3] > 0)
		path_cubic(P(x + c[3], y + h), P(x + k, y + h), P(x, y + h - k), P(x, y + h - c[3]));
	path_add(P(x, y + c[0]).x, P(x, y + c[0]).y);
	k = c[0] * (1 - K);
	if (c[0] > 0)
		path_cubic(P(x, y + c[0]), P(x, y + k), P(x + k, y), P(x + c[0], y));
#undef P
	path_close();
}

static void path_ellipse(const MATRIX *m, float cx, float cy, float rx, float ry)
{
	static const float K = 0.5522847f;
	static const float u[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
	POINT p;
	int i;

	p = at(m, cx + rx, cy);
	path_move(p.x, p.y);
	for (i = 0; i < 4; i++)
	{
		const float *a = u[i], *b = u[(i + 1) & 3];

		path_cubic(at(m, cx + rx * a[0], cy + ry * a[1]),
		           at(m, cx + rx * (a[0] + K * b[0]), cy + ry * (a[1] + K * b[1])),
		           at(m, cx + rx * (b[0] + K * a[0]), cy + ry * (b[1] + K * a[1])),
		           at(m, cx + rx * b[0], cy + ry * b[1]));
	}
	path_close();
}

/* a box with round corners whose edge fades: half inside, half outside */
static void shadow(SHAPE_OUT *o, const PAINT *p, float x, float y, float w, float h, float r, float blur)
{
	int i, k;

	if (blur < 0.5f)
		blur = 0.5f;
	r = r + blur / 2;
	r = r > w / 2 ? w / 2 : r;
	r = r > h / 2 ? h / 2 : r;
	if (!p->kind || w <= 0 || h <= 0 || !area(o, x - blur, y - blur, x + w + blur, y + h + blur))
		return;
	for (k = 0; k < ah; k++)
		for (i = 0; i < aw; i++)
		{
			float dx = fabsf((ax + i + 0.5f) * 0.5f - x - w / 2) - w / 2 + r;
			float dy = fabsf((ay + k + 0.5f) * 0.5f - y - h / 2) - h / 2 + r;
			float d = hypotf(dx > 0 ? dx : 0, dy > 0 ? dy : 0) + (dx > dy ? dx < 0 ? dx : 0 : dy < 0 ? dy : 0) - r;
			float t = 0.5f - d / (2 * blur);

			t = t < 0 ? 0 : t > 1 ? 1 : t;
			acc[(size_t)k * (aw + 2) + i] = t * t * (3 - 2 * t);
		}
	paint(o, p, AS_IT_IS);
}

void shape_measure(SHAPE_OUT *o)
{
	o->measure = true;
	o->mx1 = o->my1 = 1 << 20;
	o->mx2 = o->my2 = -(1 << 20);
}

bool shape_nothing(const SHAPE_OUT *o) { return o->mx1 > o->mx2 || o->my1 > o->my2; }

/* ---- the list of the VDI's call ---- */

static int get(const uint8_t *p) { return (int16_t)(p[0] << 8 | p[1]); }
static uint32_t get2(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

enum
{
	SH_END, SH_PEN, SH_RGB, SH_ALPHA, SH_LINEAR, SH_RADIAL, SH_FILL, SH_STROKE, SH_RULE, SH_MOVE,
	SH_BOX, SH_ROUND, SH_CORNERS, SH_ELLIPSE, SH_PATH, SH_SVG, SH_SHADOW, SH_FRESH, SH_TINT
};

void shape_tint(uint32_t rgb, float part)
{
	tint.rgb = rgb;
	tint.part = part;
}

bool shape_list(const uint8_t *w, int n, int ox, int oy, SHAPE_OUT *o, SHAPE_PEN *pen, SHAPE_TEXT *text, void *arg)
{
	static const int8_t args[] = { 0, 1, 2, 1, 5, 4, 0, 2, 1, 2, 4, 5, 8, 4, 1, 8, 6, 4, 3 };
	PAINT p = { .kind = 1, .rgb = 0, .alpha = 1 };
	MATRIX m = same();
	float width = 0, v[8], r[4];
	bool evenodd = false;
	int i = 0, k, op, joins = 0;

	tint.part = 0;
	p.back = same();
	m.e = ox;
	m.f = oy;
#define W(K) get(w + 2 * (i + (K)))
	while (i < n)
	{
		op = W(0);
		i++;
		if (op == SH_END)
			break;
		if (op < 0 || op > SH_TINT || i + args[op] > n)
			return false;
		for (k = 0; k < args[op] && k < 8; k++)
			v[k] = W(k) / 16.0f;
		path_new();
		switch (op)
		{
		case SH_PEN:
			p.kind = 1;
			p.rgb = pen(arg, W(0)) & 0xffffff;
			break;
		case SH_RGB:
			p.kind = 1;
			p.rgb = get2(w + 2 * i) & 0xffffff;
			break;
		case SH_ALPHA:
			k = W(0);
			p.alpha = (k < 0 ? 0 : k > 256 ? 256 : k) / 256.0f;
			break;
		case SH_LINEAR:
		case SH_RADIAL:
		{
			int s = W(args[op] - 1), at_ = i + args[op];

			if (s < 1 || s > STOPS || at_ + s * 4 > n)
				return false;
			p.kind = op == SH_LINEAR ? 2 : 3;
			p.x1 = v[0] + m.e;
			p.y1 = v[1] + m.f;
			p.x2 = v[2] + m.e;
			p.y2 = v[3] + m.f;
			p.r = v[2];
			p.stops = s;
			for (k = 0; k < s; k++)
			{
				const uint8_t *q = w + 2 * (at_ + k * 4);

				p.stop[k].at = get(q) / 256.0f;
				p.stop[k].alpha = get(q + 2) / 256.0f;
				p.stop[k].rgb = (q[4] & 0x80 ? pen(arg, get(q + 6)) : get2(q + 4)) & 0xffffff;
			}
			i += s * 4;
			break;
		}
		case SH_FILL:
			width = 0;
			break;
		case SH_STROKE:
			width = v[0];
			joins = W(1);
			break;
		case SH_RULE:
			evenodd = W(0) != 0;
			break;
		case SH_MOVE:
			m.e = ox + v[0];
			m.f = oy + v[1];
			break;
		case SH_BOX:
			r[0] = r[1] = r[2] = r[3] = 0;
			path_corners(&m, v[0], v[1], v[2], v[3], r);
			break;
		case SH_ROUND:
			r[0] = r[1] = r[2] = r[3] = v[4];
			path_corners(&m, v[0], v[1], v[2], v[3], r);
			break;
		case SH_CORNERS:
			path_corners(&m, v[0], v[1], v[2], v[3], v + 4);
			break;
		case SH_ELLIPSE:
			path_ellipse(&m, v[0] + v[2] / 2, v[1] + v[3] / 2, v[2] / 2, v[3] / 2);
			break;
		case SH_PATH:
		{
			int e = i + 1 + W(0), j = i + 1, c;
			POINT q[3], was = { 0, 0 };

			if (W(0) < 0 || e > n)
				return false;
			while (j < e)
			{
				static const int8_t pts[] = { 0, 1, 1, 2, 3 };

				c = get(w + 2 * j++);
				if (c < 0 || c > 4 || j + 2 * pts[c] > e)
					return false;
				for (k = 0; k < pts[c]; k++, j += 2)
					q[k] = at(&m, get(w + 2 * j) / 16.0f, get(w + 2 * j + 2) / 16.0f);
				if (c && c != 1 && !path.starts)
					return false;
				if (c == 0)
					path_close();
				else if (c == 1)
					path_move(q[0].x, q[0].y);
				else if (c == 2)
					path_add(q[0].x, q[0].y);
				else if (c == 3)
					path_cubic(was, (POINT){ was.x + (q[0].x - was.x) * 2 / 3, was.y + (q[0].y - was.y) * 2 / 3 },
					           (POINT){ q[1].x + (q[0].x - q[1].x) * 2 / 3, q[1].y + (q[0].y - q[1].y) * 2 / 3 }, q[1]);
				else
					path_cubic(was, q[0], q[1], q[2]);
				if (c)
					was = q[pts[c] - 1];
			}
			i += W(0);
			break;
		}
		case SH_SVG:
		{
			uint32_t len = get2(w + 2 * (i + 6));
			const char *t = text(arg, get2(w + 2 * (i + 4)), len);

			o->picture = true;
			if (!t || !shape_svg(t, len, v[0] + m.e, v[1] + m.f, v[2], v[3], p.rgb, p.alpha, o))
				return false;
			o->picture = false;
			path_new();             /* it has drawn its own */
			break;
		}
		case SH_SHADOW:
			shadow(o, &p, v[0] + m.e, v[1] + m.f, v[2], v[3], v[4], v[5]);
			break;
		case SH_FRESH:
			if (!o->measure && o->fresh)
				o->fresh(o->arg, W(0) / 16 + ox, W(1) / 16 + oy, W(2) / 16, W(3) / 16);
			break;
		case SH_TINT:
			tint.rgb = get2(w + 2 * i) & 0xffffff;
			tint.part = W(2) < 0 ? 0 : W(2) > 256 ? 1 : W(2) / 256.0f;
			break;
		}
		if (path.n && width > 0)
			stroke(o, &p, width, joins, joins == 1 ? 1 : 0);
		else if (path.n)
			fill(o, &p, evenodd);
		i += args[op];
	}
#undef W
	return true;
}

/* ---- SVG: what drawing programs write for icons ---- */

typedef struct
{
	PAINT fill, stroke;
	float width, alpha, fill_alpha, stroke_alpha;
	int joins, ends;
	bool evenodd, hidden;
	uint32_t ink;
	MATRIX m;
} STYLE;

typedef struct { char id[48], other[48]; PAINT p; bool box, spread; MATRIX m; } GRADIENT;

#define GRADIENTS 32
#define DEPTH 32

static GRADIENT gradient[GRADIENTS];
static int gradients;

static bool space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

/* the value of an attribute of the tag from s to e; false: it has none */
static bool attribute(const char *s, const char *e, const char *name, char *to, size_t room)
{
	size_t n = strlen(name);

	while (s < e)
	{
		const char *a, *b;
		char quote;

		while (s < e && !space(*s))
			s++;
		while (s < e && space(*s))
			s++;
		a = s;
		while (s < e && *s != '=' && !space(*s) && *s != '>')
			s++;
		b = s;
		while (s < e && space(*s))
			s++;
		if (s >= e || *s != '=')
			continue;
		s++;
		while (s < e && space(*s))
			s++;
		if (s >= e || (*s != '"' && *s != '\''))
			return false;
		quote = *s++;
		if ((size_t)(b - a) == n && !memcmp(a, name, n))
		{
			size_t k = 0;

			while (s < e && *s != quote && k + 1 < room)
				to[k++] = *s++;
			to[k] = '\0';
			return true;
		}
		while (s < e && *s != quote)
			s++;
		s++;
		if (s < e)
			s--;                    /* the quote: a space may be missing behind it */
	}
	return false;
}

/* the same, also from style="..." */
static bool property(const char *s, const char *e, const char *name, char *to, size_t room)
{
	static char style[2048];
	size_t n = strlen(name);
	char *p, *q;

	if (attribute(s, e, "style", style, sizeof(style)))
		for (p = style; *p; p = q + (*q != 0))
		{
			for (q = p; *q && *q != ';'; q++)
				;
			while (space(*p))
				p++;
			if (!strncmp(p, name, n))
			{
				p += n;
				while (space(*p))
					p++;
				if (*p == ':')
				{
					size_t k = 0;

					p++;
					while (space(*p))
						p++;
					while (p < q && k + 1 < room)
						to[k++] = *p++;
					to[k] = '\0';
					return true;
				}
			}
		}
	return attribute(s, e, name, to, room);
}

static float number(const char *s, const char *e, const char *name, float otherwise)
{
	char t[64], *end;
	float v;

	if (!attribute(s, e, name, t, sizeof(t)))
		return otherwise;
	v = strtof(t, &end);
	return end == t || !isfinite(v) ? otherwise : *end == '%' ? v / 100 : v;
}

/* false: it is none of these */
bool (*shape_colour)(const char *name, size_t len, uint32_t *rgb);

static bool colour_of(const char *t, uint32_t ink, uint32_t *rgb)
{
	static const struct { const char *name; uint32_t rgb; } known[] = {
		{ "black", 0 }, { "white", 0xffffff }, { "red", 0xff0000 }, { "green", 0x008000 }, { "blue", 0x0000ff },
		{ "yellow", 0xffff00 }, { "gray", 0x808080 }, { "grey", 0x808080 }, { "orange", 0xffa500 }, { "silver", 0xc0c0c0 },
		{ "navy", 0x000080 }, { "teal", 0x008080 }, { "maroon", 0x800000 }, { "purple", 0x800080 }, { "lime", 0x00ff00 },
		{ "aqua", 0x00ffff }, { "cyan", 0x00ffff }, { "magenta", 0xff00ff }, { "brown", 0xa52a2a }, { "gold", 0xffd700 } };
	unsigned i, n;
	uint32_t v;

	/* var(--name, another colour): the theme may have one of that name */
	if (!strncmp(t, "var(--", 6))
	{
		char other[64];

		t += 6;
		n = (unsigned)strcspn(t, ", )");
		if (shape_colour && shape_colour(t, n, rgb))
			return true;
		t += n;
		t += strspn(t, ", ");
		for (n = 0; t[n] && n < sizeof(other) - 1 && (t[n] != ')' || strchr(t + n + 1, ')')); n++)
			other[n] = t[n];
		other[n] = '\0';
		return n && colour_of(other, ink, rgb);
	}
	if (*t == '#')
	{
		for (n = 0; strchr("0123456789abcdefABCDEF", t[1 + n]) && t[1 + n]; n++)
			;
		v = (uint32_t)strtoul(t + 1, NULL, 16);
		if (n == 3)
			v = (v & 0xf00) * 0x1100 | (v & 0xf0) * 0x110 | (v & 15) * 0x11;
		else if (n == 8)
			v >>= 8;
		else if (n != 6)
			return false;
		*rgb = v;
		return true;
	}
	if (!strncmp(t, "rgb", 3))
	{
		int k;
		char *p = strchr((char *)t, '(');

		for (k = 0, v = 0; p && k < 3; k++)
		{
			float x = strtof(p + 1, &p);

			if (*p == '%')
				x *= 2.55f, p++;
			v = v << 8 | (uint32_t)(x < 0 ? 0 : x > 255 ? 255 : x + 0.5f);
			while (*p == ' ')
				p++;
		}
		*rgb = v;
		return p != NULL;
	}
	if (!strncmp(t, "currentColor", 12))
	{
		*rgb = ink;
		return true;
	}
	for (i = 0; i < sizeof(known) / sizeof(*known); i++)
		if (!strcmp(t, known[i].name))
		{
			*rgb = known[i].rgb;
			return true;
		}
	return false;
}

static const char *numbers(const char *p, float *v, int n)
{
	int i;

	for (i = 0; i < n; i++)
	{
		char *end;

		while (space(*p) || *p == ',')
			p++;
		v[i] = strtof(p, &end);
		if (end == p || !isfinite(v[i]))
			return NULL;
		p = end;
	}
	return p;
}

static MATRIX transform(const char *t, MATRIX m)
{
	while (t && *t)
	{
		MATRIX n = same();
		float v[6] = { 0, 0, 0, 0, 0, 0 };
		const char *p, *q;
		char name[12] = "";
		int k = 0;

		while (space(*t) || *t == ',')
			t++;
		while (*t && *t != '(' && !space(*t) && k < 11)
			name[k++] = *t++;
		p = strchr(t, '(');
		if (!p)
			break;
		for (k = 0, q = p + 1; k < 6 && (p = numbers(q, v + k, 1)) != NULL; k++)
			q = p;
		if (!strcmp(name, "translate"))
			n.e = v[0], n.f = v[1];
		else if (!strcmp(name, "scale"))
			n.a = v[0], n.d = k > 1 ? v[1] : v[0];
		else if (!strcmp(name, "matrix"))
			n = (MATRIX){ v[0], v[1], v[2], v[3], v[4], v[5] };
		else if (!strcmp(name, "rotate"))
		{
			float a = v[0] * 0.017453293f, c = cosf(a), s = sinf(a);

			n = (MATRIX){ c, s, -s, c, v[1] - c * v[1] + s * v[2], v[2] - s * v[1] - c * v[2] };
		}
		else if (!strcmp(name, "skewX"))
			n.c = tanf(v[0] * 0.017453293f);
		else if (!strcmp(name, "skewY"))
			n.b = tanf(v[0] * 0.017453293f);
		m = times(&m, &n);
		t = strchr(q, ')');
		if (t)
			t++;
	}
	return m;
}

static void paint_of(const char *t, STYLE *s, PAINT *p)
{
	int i;

	if (!strncmp(t, "url(", 4))
	{
		size_t n;

		t += 4;
		while (*t == '#' || *t == '"' || *t == '\'')
			t++;
		n = strcspn(t, ")\"'");
		p->kind = 0;
		for (i = 0; i < gradients; i++)
			if (strlen(gradient[i].id) == n && !memcmp(gradient[i].id, t, n))
			{
				p->kind = 100 + i;
				return;
			}
		return;
	}
	if (!strcmp(t, "none") || !strcmp(t, "transparent"))
		p->kind = 0;
	else if (colour_of(t, s->ink, &p->rgb))
		p->kind = 1;
}

static void style_of(const char *a, const char *e, STYLE *s)
{
	char t[512];
	uint32_t c;

	if (property(a, e, "color", t, sizeof(t)) && colour_of(t, s->ink, &c))
		s->ink = c;
	if (property(a, e, "fill", t, sizeof(t)))
		paint_of(t, s, &s->fill);
	if (property(a, e, "stroke", t, sizeof(t)))
		paint_of(t, s, &s->stroke);
	if (property(a, e, "stroke-width", t, sizeof(t)))
		s->width = strtof(t, NULL);
	if (property(a, e, "opacity", t, sizeof(t)))
		s->alpha *= strtof(t, NULL);
	if (property(a, e, "fill-opacity", t, sizeof(t)))
		s->fill_alpha = strtof(t, NULL);
	if (property(a, e, "stroke-opacity", t, sizeof(t)))
		s->stroke_alpha = strtof(t, NULL);
	if (property(a, e, "fill-rule", t, sizeof(t)))
		s->evenodd = t[0] == 'e';
	if (property(a, e, "stroke-linejoin", t, sizeof(t)))
		s->joins = t[0] == 'r' ? 1 : t[0] == 'b' ? 2 : 0;
	if (property(a, e, "stroke-linecap", t, sizeof(t)))
		s->ends = t[0] == 'r' ? 1 : t[0] == 's' ? 2 : 0;
	if (property(a, e, "display", t, sizeof(t)))
		s->hidden = !strcmp(t, "none");
	if (attribute(a, e, "transform", t, sizeof(t)))
		s->m = transform(t, s->m);
}

/* the arc of a path: as SVG's appendix has it, in pieces of at most a quarter */
static void path_arc(const MATRIX *m, POINT a, float rx, float ry, float turn, bool large, bool sweep, POINT b)
{
	float c = cosf(turn * 0.017453293f), s = sinf(turn * 0.017453293f);
	float dx = (a.x - b.x) / 2, dy = (a.y - b.y) / 2, x = c * dx + s * dy, y = -s * dx + c * dy;
	float k, cx, cy, from, by, step;
	int i, n;

	rx = fabsf(rx);
	ry = fabsf(ry);
	if (rx < 1e-6f || ry < 1e-6f || (dx == 0 && dy == 0))
	{
		b = at(m, b.x, b.y);
		path_add(b.x, b.y);
		return;
	}
	k = x * x / (rx * rx) + y * y / (ry * ry);
	if (k > 1)
		rx *= sqrtf(k), ry *= sqrtf(k);
	k = rx * rx * ry * ry - rx * rx * y * y - ry * ry * x * x;
	k = sqrtf(k > 0 ? k / (rx * rx * y * y + ry * ry * x * x) : 0) * (large == sweep ? -1 : 1);
	cx = k * rx * y / ry;
	cy = -k * ry * x / rx;
	from = atan2f((y - cy) / ry, (x - cx) / rx);
	by = atan2f((-y - cy) / ry, (-x - cx) / rx) - from;
	if (sweep && by < 0)
		by += 6.2831853f;
	if (!sweep && by > 0)
		by -= 6.2831853f;
	n = (int)ceilf(fabsf(by) / 1.5708f - 1e-4f);
	n = n < 1 ? 1 : n;
	step = by / n;
	k = 4.0f / 3 * tanf(step / 4);
	for (i = 0; i < n; i++)
	{
		float t0 = from + i * step, t1 = t0 + step;
		float q[4][2] = { { cosf(t0), sinf(t0) }, { cosf(t0) - k * sinf(t0), sinf(t0) + k * cosf(t0) },
		                  { cosf(t1) + k * sinf(t1), sinf(t1) - k * cosf(t1) }, { cosf(t1), sinf(t1) } };
		POINT p[4];
		int j;

		for (j = 0; j < 4; j++)
		{
			float u = q[j][0] * rx + cx, v = q[j][1] * ry + cy;

			p[j] = at(m, c * u - s * v + (a.x + b.x) / 2, s * u + c * v + (a.y + b.y) / 2);
		}
		path_cubic(p[0], p[1], p[2], p[3]);
	}
}

/* a flag of an arc: "0" or "1", also without a space behind it */
static const char *flag(const char *p, float *v)
{
	while (space(*p) || *p == ',')
		p++;
	if (*p != '0' && *p != '1')
		return NULL;
	*v = *p - '0';
	return p + 1;
}

static void path_data(const char *p, const MATRIX *m)
{
	POINT now = { 0, 0 }, start = { 0, 0 }, last = { 0, 0 }, q;
	char c = 0, was = 0;
	bool open = false;
	float v[7];

	while (p && *p)
	{
		bool rel;
		char u;

		while (space(*p) || *p == ',')
			p++;
		if (!*p)
			break;
		if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z'))
			c = *p++;
		else if (!c || c == 'z' || c == 'Z')
			break;
		rel = c >= 'a';
		u = rel ? c - 32 : c;
		if (u != 'M' && u != 'Z' && !open)      /* behind a z it goes on from the start */
		{
			q = at(m, now.x, now.y);
			path_move(q.x, q.y);
			open = true;
		}
#define X(K) (v[K] + (rel ? now.x : 0))
#define Y(K) (v[K] + (rel ? now.y : 0))
		switch (u)
		{
		case 'Z':
			path_close();
			now = start;
			open = false;
			break;
		case 'M':
		case 'L':
		case 'T':
			p = numbers(p, v, 2);
			if (!p)
				return;
			q = (POINT){ X(0), Y(1) };
			if (u == 'M')
			{
				start = q;
				open = true;
				path_move(at(m, q.x, q.y).x, at(m, q.x, q.y).y);
				c = rel ? 'l' : 'L';
			}
			else if (u == 'L')
				path_add(at(m, q.x, q.y).x, at(m, q.x, q.y).y);
			else
			{
				POINT k = was == 'Q' || was == 'T' ? (POINT){ 2 * now.x - last.x, 2 * now.y - last.y } : now;

				path_cubic(at(m, now.x, now.y), at(m, now.x + (k.x - now.x) * 2 / 3, now.y + (k.y - now.y) * 2 / 3),
				           at(m, q.x + (k.x - q.x) * 2 / 3, q.y + (k.y - q.y) * 2 / 3), at(m, q.x, q.y));
				last = k;
			}
			now = q;
			break;
		case 'H':
		case 'V':
			p = numbers(p, v, 1);
			if (!p)
				return;
			if (u == 'H')
				now.x = X(0);
			else
				now.y = Y(0);
			path_add(at(m, now.x, now.y).x, at(m, now.x, now.y).y);
			break;
		case 'C':
		case 'S':
		{
			POINT k1, k2;

			p = numbers(p, u == 'C' ? v : v + 2, u == 'C' ? 6 : 4);
			if (!p)
				return;
			k1 = u == 'C' ? (POINT){ X(0), Y(1) } : was == 'C' || was == 'S' ? (POINT){ 2 * now.x - last.x, 2 * now.y - last.y } : now;
			k2 = (POINT){ X(2), Y(3) };
			q = (POINT){ X(4), Y(5) };
			path_cubic(at(m, now.x, now.y), at(m, k1.x, k1.y), at(m, k2.x, k2.y), at(m, q.x, q.y));
			last = k2;
			now = q;
			break;
		}
		case 'Q':
		{
			POINT k;

			p = numbers(p, v, 4);
			if (!p)
				return;
			k = (POINT){ X(0), Y(1) };
			q = (POINT){ X(2), Y(3) };
			path_cubic(at(m, now.x, now.y), at(m, now.x + (k.x - now.x) * 2 / 3, now.y + (k.y - now.y) * 2 / 3),
			           at(m, q.x + (k.x - q.x) * 2 / 3, q.y + (k.y - q.y) * 2 / 3), at(m, q.x, q.y));
			last = k;
			now = q;
			break;
		}
		case 'A':
			p = numbers(p, v, 3);
			p = p ? flag(p, v + 3) : NULL;
			p = p ? flag(p, v + 4) : NULL;
			p = p ? numbers(p, v + 5, 2) : NULL;
			if (!p)
				return;
			q = (POINT){ X(5), Y(6) };
			path_arc(m, now, v[0], v[1], v[2], v[3] != 0, v[4] != 0, q);
			now = q;
			break;
		default:
			return;
		}
#undef X
#undef Y
		was = u;
	}
}

/* first all gradients: they may stand behind what uses them */
static void find_gradients(const char *t, const char *end, uint32_t ink)
{
	GRADIENT *g = NULL;
	const char *p, *e;
	char v[128];
	int i, k;

	gradients = 0;
	for (p = t; (p = memchr(p, '<', end - p)) != NULL; p = e)
	{
		e = memchr(p, '>', end - p);
		if (!e)
			break;
		p++;
		if (!strncmp(p, "linearGradient", 14) || !strncmp(p, "radialGradient", 14))
		{
			bool radial = *p == 'r';

			if (gradients == GRADIENTS)
				break;
			g = &gradient[gradients++];
			memset(g, 0, sizeof(*g));
			attribute(p, e, "id", g->id, sizeof(g->id));
			if ((attribute(p, e, "href", v, sizeof(v)) || attribute(p, e, "xlink:href", v, sizeof(v))) && v[0] == '#')
				snprintf(g->other, sizeof(g->other), "%.47s", v + 1);
			g->box = !attribute(p, e, "gradientUnits", v, sizeof(v)) || v[0] == 'o';
			g->m = same();
			if (attribute(p, e, "gradientTransform", v, sizeof(v)))
				g->m = transform(v, g->m);
			g->p.kind = radial ? 3 : 2;
			g->p.x1 = number(p, e, radial ? "cx" : "x1", radial ? 0.5f : 0);
			g->p.y1 = number(p, e, radial ? "cy" : "y1", radial ? 0.5f : 0);
			g->p.x2 = number(p, e, "x2", 1);
			g->p.y2 = number(p, e, "y2", 0);
			g->p.r = number(p, e, "r", 0.5f);
			if (e[-1] == '/')
				g = NULL;
		}
		else if (!strncmp(p, "/linearG", 8) || !strncmp(p, "/radialG", 8))
			g = NULL;
		else if (g && !strncmp(p, "stop", 4) && g->p.stops < STOPS)
		{
			STOP *s = &g->p.stop[g->p.stops++];

			s->at = number(p, e, "offset", 0);
			s->alpha = property(p, e, "stop-opacity", v, sizeof(v)) ? strtof(v, NULL) : 1;
			if (!property(p, e, "stop-color", v, sizeof(v)) || !colour_of(v, ink, &s->rgb))
				s->rgb = 0;
		}
	}
	for (i = 0; i < gradients; i++)
		for (k = 0; k < gradients && !gradient[i].p.stops && gradient[i].other[0]; k++)
			if (!strcmp(gradient[k].id, gradient[i].other))
			{
				memcpy(gradient[i].p.stop, gradient[k].p.stop, sizeof(gradient[i].p.stop));
				gradient[i].p.stops = gradient[k].p.stops;
			}
}

/* a paint as it is for the path that is there now: x1.. is its box, without the transformation */
static PAINT ready(const PAINT *p, const STYLE *s, float alpha, const float b[4])
{
	PAINT r = *p;

	if (r.kind >= 100)
	{
		const GRADIENT *g = &gradient[r.kind - 100];
		MATRIX m = s->m;

		r = g->p;
		if (g->box)
		{
			MATRIX n = { b[2] - b[0], 0, 0, b[3] - b[1], b[0], b[1] };

			m = times(&m, &n);
		}
		m = times(&m, &g->m);
		r.back = inverse(&m);
	}
	r.alpha = alpha;
	return r;
}

static bool svg(const char *text, size_t len, float x, float y, float w, float h, uint32_t ink, float alpha, SHAPE_OUT *o)
{
	static STYLE stack[DEPTH];
	static char data[65536];
	const char *p, *e, *end = text + len;
	STYLE *s = stack, one;
	int depth = 0, defs = 0;
	bool any = false;

	find_gradients(text, end, ink);
	memset(s, 0, sizeof(*s));
	s->fill.kind = 1;
	s->width = s->alpha = s->fill_alpha = s->stroke_alpha = 1;
	s->alpha = alpha;
	s->ink = ink;
	s->m = same();
	for (p = text; p < end && (p = memchr(p, '<', end - p)) != NULL; p = e)
	{
		bool shut;
		float box[4], r[4];
		POINT q;

		if (end - p > 4 && !memcmp(p, "<!--", 4))
		{
			for (e = p + 4; e + 3 <= end && memcmp(e, "-->", 3); e++)
				;
			continue;
		}
		e = memchr(p, '>', end - p);
		if (!e)
			break;
		p++;
		shut = e[-1] == '/';
#define TAG(NAME) (!strncmp(p, NAME, sizeof(NAME) - 1) && (space(p[sizeof(NAME) - 1]) || p[sizeof(NAME) - 1] == '>' || p[sizeof(NAME) - 1] == '/'))
		if (*p == '/')
		{
			if (!strncmp(p, "/g>", 3) && depth)
				s = &stack[--depth];
			if (!strncmp(p, "/defs>", 6) || !strncmp(p, "/clipPath>", 10) || !strncmp(p, "/mask>", 6) || !strncmp(p, "/symbol>", 8))
				defs -= defs > 0;
			continue;
		}
		if ((TAG("defs") || TAG("clipPath") || TAG("mask") || TAG("symbol")) && !shut)
		{
			defs++;
			continue;
		}
		if (TAG("svg"))
		{
			float v[4], k;

			if (!attribute(p, e, "viewBox", data, sizeof(data)) || !numbers(data, v, 4) || v[2] <= 0 || v[3] <= 0)
			{
				v[0] = v[1] = 0;
				v[2] = number(p, e, "width", 0);
				v[3] = number(p, e, "height", 0);
				if (v[2] <= 0 || v[3] <= 0)
					return false;
			}
			k = w / v[2] < h / v[3] ? w / v[2] : h / v[3];
			s->m = (MATRIX){ k, 0, 0, k, x + (w - v[2] * k) / 2 - v[0] * k, y + (h - v[3] * k) / 2 - v[1] * k };
			style_of(p, e, s);
			any = true;
			continue;
		}
		if (!any)
			continue;
		if (TAG("g") && !shut)
		{
			if (depth + 1 == DEPTH)
				return false;
			stack[depth + 1] = *s;
			s = &stack[++depth];
			style_of(p, e, s);
			continue;
		}
		if (defs)
			continue;
		one = *s;
		path_new();
		if (TAG("path"))
		{
			style_of(p, e, &one);
			if (attribute(p, e, "d", data, sizeof(data)))
				path_data(data, &one.m);
		}
		else if (TAG("rect"))
		{
			float rx = number(p, e, "rx", number(p, e, "ry", 0));

			style_of(p, e, &one);
			r[0] = r[1] = r[2] = r[3] = rx;
			path_corners(&one.m, number(p, e, "x", 0), number(p, e, "y", 0), number(p, e, "width", 0), number(p, e, "height", 0), r);
		}
		else if (TAG("circle") || TAG("ellipse"))
		{
			float rr = number(p, e, "r", 0);

			style_of(p, e, &one);
			path_ellipse(&one.m, number(p, e, "cx", 0), number(p, e, "cy", 0), number(p, e, "rx", rr), number(p, e, "ry", rr));
		}
		else if (TAG("line"))
		{
			style_of(p, e, &one);
			q = at(&one.m, number(p, e, "x1", 0), number(p, e, "y1", 0));
			path_move(q.x, q.y);
			q = at(&one.m, number(p, e, "x2", 0), number(p, e, "y2", 0));
			path_add(q.x, q.y);
		}
		else if (TAG("polygon") || TAG("polyline"))
		{
			bool closed = p[4] == 'g';
			const char *d = data;
			float v[2];

			style_of(p, e, &one);
			if (attribute(p, e, "points", data, sizeof(data)))
				while ((d = numbers(d, v, 2)) != NULL)
				{
					q = at(&one.m, v[0], v[1]);
					if (path.starts)
						path_add(q.x, q.y);
					else
						path_move(q.x, q.y);
				}
			if (closed)
				path_close();
		}
		if (!path.n || one.hidden)
			continue;
		{
			MATRIX back = inverse(&one.m);
			PAINT paint1, paint2;
			int i;

			box[0] = box[1] = 1e9f;
			box[2] = box[3] = -1e9f;
			for (i = 0; i < path.n; i++)
			{
				q = at(&back, path.p[i].x, path.p[i].y);
				box[0] = q.x < box[0] ? q.x : box[0];
				box[1] = q.y < box[1] ? q.y : box[1];
				box[2] = q.x > box[2] ? q.x : box[2];
				box[3] = q.y > box[3] ? q.y : box[3];
			}
			paint1 = ready(&one.fill, &one, one.alpha * one.fill_alpha, box);
			fill(o, &paint1, one.evenodd);
			if (one.stroke.kind && one.width > 0)
			{
				float scale = sqrtf(fabsf(one.m.a * one.m.d - one.m.b * one.m.c));

				paint2 = ready(&one.stroke, &one, one.alpha * one.stroke_alpha, box);
				stroke(o, &paint2, one.width * scale, one.joins, one.ends);
			}
		}
	}
	return any;
#undef TAG
}

/* (with a zero at the end, which it needn't have in the machine) */
bool shape_svg(const char *text, size_t len, float x, float y, float w, float h, uint32_t ink, float alpha, SHAPE_OUT *o)
{
	char *t;
	bool ret;

	if (len < 6 || len > 1000000 || !(t = malloc(len + 1)))
		return false;
	memcpy(t, text, len);
	t[len] = '\0';
	ret = svg(t, strlen(t), x, y, w, h, ink, alpha, o);
	free(t);
	return ret;
}
