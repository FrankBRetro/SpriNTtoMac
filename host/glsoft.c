/*
 * glsoft.c - 3D drawn by the processor: see gl.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * For a Mac without a GPU that we can use, for comparing, and for the tests.  Light and fog are
 * those of shade.h, the same as on the GPU.
 */
#include <stdlib.h>
#include <string.h>
#include "gl.h"
#include "crew.h"

/*
 * All of the machine's processors draw, if they are on: first each takes a part of the
 * triangles and finds out in which strips of the picture they are, then each takes a strip
 * and draws what is there, in the order in which it came.  So the picture is the same,
 * whoever draws.
 */
#define STRIP   16              /* lines */
#define SHARE   2048            /* triangles, lines or points */

typedef struct { uint32_t *p; int n, room; } HEAP;      /* what is in one strip, of one share: its number */

typedef struct { int draw, first, count; } WORK;        /* a share: things first to first + count of a DRAW */

typedef struct
{
	int w, h;
	size_t room;
	uint32_t *pic;                  /* 0xAARRGGBB */
	float *depth;
	/* for the picture that is drawn now */
	const SCENE *scene;
	uint32_t clear;
	WORK *work;
	int works, workroom, strips;
	HEAP *heap;                     /* works * strips */
	int heaps;
	bool lost;                      /* there was no memory for one of them */
} SOFT;

/* a corner on its way: where it is in the picture before the division, and what goes with it */
enum { V_EX, V_EY, V_EZ, V_NX, V_NY, V_NZ, V_U, V_V, V_R, V_G, V_B, V_A, V_PARTS };

typedef struct
{
	float x, y, z, w;
	float a[V_PARTS];
} V;

static void *soft_open(void)
{
	return calloc(1, sizeof(SOFT));
}

static void soft_close(void *own)
{
	SOFT *s = own;
	int i;

	for (i = 0; i < s->heaps; i++)
		free(s->heap[i].p);
	free(s->heap);
	free(s->work);
	free(s->pic);
	free(s->depth);
	free(s);
}

static V vertex(const WORLD *w, const CORNER3 *c)
{
	P3 e = s_eye(w, c->x, c->y, c->z), n = s_normal(w, c->nx, c->ny, c->nz);
	C4 k = s_colour(w, c->colour);
	V v;

	v.x = s_all(w, 0, c->x, c->y, c->z);
	v.y = s_all(w, 1, c->x, c->y, c->z);
	v.z = s_all(w, 2, c->x, c->y, c->z);
	v.w = s_all(w, 3, c->x, c->y, c->z);
	v.a[V_EX] = e.x;
	v.a[V_EY] = e.y;
	v.a[V_EZ] = e.z;
	v.a[V_NX] = n.x;
	v.a[V_NY] = n.y;
	v.a[V_NZ] = n.z;
	v.a[V_U] = c->u * w->tex[0] + w->tex[2];
	v.a[V_V] = c->v * w->tex[1] + w->tex[3];
	v.a[V_R] = k.r;
	v.a[V_G] = k.g;
	v.a[V_B] = k.b;
	v.a[V_A] = k.a;
	return v;
}

static V between(const V *a, const V *b, float t)
{
	V r;
	int i;

	r.x = a->x + (b->x - a->x) * t;
	r.y = a->y + (b->y - a->y) * t;
	r.z = a->z + (b->z - a->z) * t;
	r.w = a->w + (b->w - a->w) * t;
	for (i = 0; i < V_PARTS; i++)
		r.a[i] = a->a[i] + (b->a[i] - a->a[i]) * t;
	return r;
}

/* the mean of the four texels around it; the texture goes on in all directions */
static C4 texel(const TEXTURE *t, float u, float v)
{
	float x = u * t->w - 0.5f, y = v * t->h - 0.5f, fx = x - floorf(x), fy = y - floorf(y), k[4], c[4] = { 0, 0, 0, 0 };
	int x0 = (int)floorf(x) % t->w, y0 = (int)floorf(y) % t->h, i, j, x1, y1;
	C4 r;

	x0 = x0 < 0 ? x0 + t->w : x0;
	y0 = y0 < 0 ? y0 + t->h : y0;
	x1 = x0 + 1 == t->w ? 0 : x0 + 1;
	y1 = y0 + 1 == t->h ? 0 : y0 + 1;
	k[0] = (1 - fx) * (1 - fy);
	k[1] = fx * (1 - fy);
	k[2] = (1 - fx) * fy;
	k[3] = fx * fy;
	for (i = 0; i < 4; i++)
	{
		uint32_t p = t->p[(size_t)(i & 2 ? y1 : y0) * t->w + (i & 1 ? x1 : x0)];

		for (j = 0; j < 4; j++)
			c[j] += k[i] * (p >> j * 8 & 255) / 255.0f;
	}
	r.r = c[0];
	r.g = c[1];
	r.b = c[2];
	r.a = c[3];
	return r;
}

static void pixel(SOFT *s, const DRAW *d, int x, int y, float z, C4 c)
{
	size_t i = (size_t)y * s->w + x;
	uint32_t p = s->pic[i];
	float b[3], part = d->blend == B_NONE || d->blend == B_ADDALL ? 1 : c.a, left = d->blend == B_NONE ? 0 : d->blend == B_ALPHA ? 1 - c.a : 1;
	float n[3] = { c.r, c.g, c.b };
	int k;

	if (d->write)
		s->depth[i] = z;
	p = p & 0xffffff;
	b[0] = (p >> 16) / 255.0f;
	b[1] = (p >> 8 & 255) / 255.0f;
	b[2] = (p & 255) / 255.0f;
	/* light that is added does not hide what is behind the window */
	p = d->blend == B_NONE ? 0xff : d->blend == B_ALPHA ? (uint32_t)(s_clamp(c.a + (s->pic[i] >> 24) / 255.0f * left) * 255 + 0.5f) : s->pic[i] >> 24;
	for (k = 0; k < 3; k++)
		p = p << 8 | (uint32_t)(s_clamp(n[k] * part + b[k] * left) * 255 + 0.5f);
	s->pic[i] = p;
}

static inline bool visible(const SOFT *s, const DRAW *d, int x, int y, float z)
{
	float was = s->depth[(size_t)y * s->w + x];

	return z >= 0 && z <= 1 && (!d->depth || z < was || (d->equal && z <= was));
}

typedef struct { float x, y, z, q; } S;         /* in the picture, and 1 / w */

static S place(const DRAW *d, const SOFT *s, const V *v)
{
	int vw = d->vw ? d->vw : s->w, vh = d->vw ? d->vh : s->h;
	S r;

	r.q = 1 / v->w;
	r.x = d->vx + (v->x * r.q + 1) * 0.5f * vw;
	r.y = s->h - (d->vy + (v->y * r.q + 1) * 0.5f * vh);
	r.z = (v->z * r.q + 1) * 0.5f;
	return r;
}

static void triangle(SOFT *s, const DRAW *d, int top, int end, const V *a, const V *b, const V *c)
{
	const V *v[3] = { a, b, c };
	S p[3];
	float area, x1, x2, y1, y2, k[3], part[V_PARTS], z, q;
	int i, j, x, y, ix1, ix2, iy1, iy2;
	C4 white = { 1, 1, 1, 1 };

	for (i = 0; i < 3; i++)
		p[i] = place(d, s, v[i]);
	/* y goes down here, so this is negative for one that is counter-clockwise */
	area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
	if (fabsf(area) < 1e-9f)
		return;
	if (d->cull && ((area < 0) != d->clockwise) == (d->cull == 2))
		return;
	x1 = fminf(p[0].x, fminf(p[1].x, p[2].x));
	x2 = fmaxf(p[0].x, fmaxf(p[1].x, p[2].x));
	y1 = fminf(p[0].y, fminf(p[1].y, p[2].y));
	y2 = fmaxf(p[0].y, fmaxf(p[1].y, p[2].y));
	if (!(x2 >= 0) || !(y2 >= 0) || !(x1 < s->w) || !(y1 < s->h))
		return;
	ix1 = x1 < 0 ? 0 : (int)x1;
	iy1 = y1 < top ? top : (int)y1;
	ix2 = x2 > s->w - 1 ? s->w - 1 : (int)x2;
	iy2 = y2 > end - 1 ? end - 1 : (int)y2;
	for (y = iy1; y <= iy2; y++)
		for (x = ix1; x <= ix2; x++)
		{
			float fx = x + 0.5f, fy = y + 0.5f;
			P3 e, n;
			C4 col;

			k[0] = ((p[1].x - fx) * (p[2].y - fy) - (p[2].x - fx) * (p[1].y - fy)) / area;
			k[1] = ((p[2].x - fx) * (p[0].y - fy) - (p[0].x - fx) * (p[2].y - fy)) / area;
			k[2] = 1 - k[0] - k[1];
			if (k[0] < 0 || k[1] < 0 || k[2] < 0)
				continue;
			z = k[0] * p[0].z + k[1] * p[1].z + k[2] * p[2].z;
			if (!visible(s, d, x, y, z))
				continue;
			q = k[0] * p[0].q + k[1] * p[1].q + k[2] * p[2].q;
			for (i = 0; i < 3; i++)
				k[i] *= p[i].q / q;
			for (j = 0; j < V_PARTS; j++)
				part[j] = k[0] * a->a[j] + k[1] * b->a[j] + k[2] * c->a[j];
			e.x = part[V_EX];
			e.y = part[V_EY];
			e.z = part[V_EZ];
			n.x = part[V_NX];
			n.y = part[V_NY];
			n.z = part[V_NZ];
			col.r = part[V_R];
			col.g = part[V_G];
			col.b = part[V_B];
			col.a = part[V_A];
			pixel(s, d, x, y, z, s_pixel(&d->world, e, n, col,
			      d->texture ? texel(d->texture, part[V_U], part[V_V]) : white));
		}
}

static float inside(const V *v) { return v->z + v->w; }         /* not negative: in front of the near plane */

static void clipped(SOFT *s, const DRAW *d, int top, int end, const V *v)
{
	V out[4];
	int i, n = 0;

	for (i = 0; i < 3; i++)
	{
		const V *a = &v[i], *b = &v[(i + 1) % 3];
		float da = inside(a), db = inside(b);

		if (da > 1e-6f)
			out[n++] = *a;
		if ((da > 1e-6f) != (db > 1e-6f))
			out[n++] = between(a, b, (da - 1e-6f) / (da - db));
	}
	for (i = 2; i < n; i++)
		if (out[0].w > 0 && out[i - 1].w > 0 && out[i].w > 0)
			triangle(s, d, top, end, &out[0], &out[i - 1], &out[i]);
}

static void line(SOFT *s, const DRAW *d, int top, int end, V a, V b)
{
	C4 white = { 1, 1, 1, 1 };
	S p, q;
	int i, n;

	if (inside(&a) <= 0 && inside(&b) <= 0)
		return;
	if (inside(&a) <= 0)
		a = between(&a, &b, inside(&a) / (inside(&a) - inside(&b)) + 1e-5f);
	else if (inside(&b) <= 0)
		b = between(&b, &a, inside(&b) / (inside(&b) - inside(&a)) + 1e-5f);
	if (a.w <= 0 || b.w <= 0)
		return;
	p = place(d, s, &a);
	q = place(d, s, &b);
	n = (int)fmaxf(fabsf(q.x - p.x), fabsf(q.y - p.y)) + 1;
	n = n > 20000 ? 20000 : n;
	for (i = 0; i <= n; i++)
	{
		float t = (float)i / n, z = p.z + (q.z - p.z) * t;
		int x = (int)floorf(p.x + (q.x - p.x) * t), y = (int)floorf(p.y + (q.y - p.y) * t);
		V m;
		P3 e, no = { 0, 0, 1 };
		C4 c;

		if (x < 0 || y < top || x >= s->w || y >= end || !visible(s, d, x, y, z))
			continue;
		m = between(&a, &b, t);
		e.x = m.a[V_EX];
		e.y = m.a[V_EY];
		e.z = m.a[V_EZ];
		c.r = m.a[V_R];
		c.g = m.a[V_G];
		c.b = m.a[V_B];
		c.a = m.a[V_A];
		pixel(s, d, x, y, z, s_pixel(&d->world, e, no, c, white));
	}
}

static void point(SOFT *s, const DRAW *d, int top, int end, const V *v)
{
	C4 white = { 1, 1, 1, 1 }, c;
	P3 e, n = { 0, 0, 1 };
	float r, f, small;
	int x, y;
	S p;

	if (v->w <= 0 || inside(v) <= 0)
		return;
	p = place(d, s, v);
	e.x = v->a[V_EX];
	e.y = v->a[V_EY];
	e.z = v->a[V_EZ];
	r = s_pointsize(&d->world, -e.z) / 2;
	small = s_pointlight(&d->world, -e.z);
	c.r = v->a[V_R];
	c.g = v->a[V_G];
	c.b = v->a[V_B];
	c.a = v->a[V_A];
	c = s_pixel(&d->world, e, n, c, white);
	if (small > 0)
	{
		p.x = floorf(p.x);
		p.y = floorf(p.y);
		r = 0;
	}
	for (y = (int)floorf(p.y - r); y <= p.y + r; y++)
		for (x = (int)floorf(p.x - r); x <= p.x + r; x++)
		{
			C4 k = c;

			if (x < 0 || y < top || x >= s->w || y >= end || !visible(s, d, x, y, p.z))
				continue;
			f = small > 0 ? small : s_point((x + 0.5f - p.x) / r, (y + 0.5f - p.y) / r);
			if (f <= 0 || (d->blend == B_NONE && !small && f < 0.1f))
				continue;
			if (d->blend != B_NONE)
				k.a *= f;
			if (d->blend == B_ADDALL)
			{
				k.r *= f;
				k.g *= f;
				k.b *= f;
			}
			pixel(s, d, x, y, p.z, k);
		}
}

static int corners(const DRAW *d)
{
	return d->what == D_TRIANGLES ? 3 : d->what == D_LINES ? 2 : 1;
}

/* Which lines of the picture may it touch?  false: none.  Rather too many than too few. */
static bool lines_of(SOFT *s, const DRAW *d, const CORNER3 *c, int *y1, int *y2)
{
	int i, of = corners(d);
	float low = 1e9f, high = -1e9f, wide = 1, area;
	S p[3];
	V v;

	for (i = 0; i < of; i++)
	{
		v.x = s_all(&d->world, 0, c[i].x, c[i].y, c[i].z);
		v.y = s_all(&d->world, 1, c[i].x, c[i].y, c[i].z);
		v.z = s_all(&d->world, 2, c[i].x, c[i].y, c[i].z);
		v.w = s_all(&d->world, 3, c[i].x, c[i].y, c[i].z);
		if (!(v.z + v.w > 1e-6f) || !(v.w > 0))         /* it is cut: let the others see */
		{
			*y1 = 0;
			*y2 = s->h - 1;
			return true;
		}
		p[i] = place(d, s, &v);
		low = fminf(low, p[i].y);
		high = fmaxf(high, p[i].y);
	}
	if (of == 1)
	{
		P3 e = s_eye(&d->world, c->x, c->y, c->z);

		wide += s_pointsize(&d->world, -e.z);
	}
	if (of == 3)
	{
		area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
		/* a side that is not shown; not for thin ones, where a rounding error decides */
		if (d->cull && fabsf(area) > 1e-3f && ((area < 0) != d->clockwise) == (d->cull == 2))
			return false;
	}
	if (!(high + wide >= 0) || !(low - wide < s->h))
		return false;
	*y1 = low - wide < 0 ? 0 : (int)(low - wide);
	*y2 = high + wide > s->h - 1 ? s->h - 1 : (int)(high + wide);
	return true;
}

/* a share of the triangles into the strips */
static void sort(void *own, int n)
{
	SOFT *s = own;
	const WORK *w = &s->work[n];
	const DRAW *d = &s->scene->draw[w->draw];
	int i, k, y1, y2, of = corners(d);

	for (i = 0; i < w->count; i++)
		if (lines_of(s, d, d->corner + d->first + (w->first + i) * of, &y1, &y2))
			for (k = y1 / STRIP; k <= y2 / STRIP; k++)
			{
				HEAP *h = &s->heap[n * s->strips + k];

				if (h->n == h->room)
				{
					uint32_t *more = realloc(h->p, (size_t)(h->room * 2 + 64) * sizeof(*more));

					if (!more)
					{
						s->lost = true;
						continue;
					}
					h->p = more;
					h->room = h->room * 2 + 64;
				}
				h->p[h->n++] = (uint32_t)(w->first + i);
			}
}

/* all that is in one strip */
static void strip(void *own, int k)
{
	SOFT *s = own;
	int top = k * STRIP, end = top + STRIP > s->h ? s->h : top + STRIP, n, i, j;
	size_t x;

	for (x = (size_t)top * s->w; x < (size_t)end * s->w; x++)
	{
		s->pic[x] = s->clear;
		s->depth[x] = 1;
	}
	for (n = 0; n < s->works; n++)
	{
		const DRAW *d = &s->scene->draw[s->work[n].draw];
		const HEAP *h = &s->heap[n * s->strips + k];
		int of = corners(d);
		V v[3];

		for (i = 0; i < h->n; i++)
		{
			const CORNER3 *c = d->corner + d->first + (size_t)h->p[i] * of;

			for (j = 0; j < of; j++)
				v[j] = vertex(&d->world, c + j);
			if (of == 3)
				clipped(s, d, top, end, v);
			else if (of == 2)
				line(s, d, top, end, v[0], v[1]);
			else
				point(s, d, top, end, v);
		}
	}
}

static bool soft_draw(void *own, const SCENE *sc)
{
	SOFT *s = own;
	size_t n = (size_t)sc->w * sc->h;
	uint32_t c = (uint32_t)(s_clamp(sc->clear[3]) * 255 + 0.5f);
	int k, i, need;

	if (n > s->room)
	{
		free(s->pic);
		free(s->depth);
		s->pic = malloc(n * 4);
		s->depth = malloc(n * sizeof(float));
		s->room = s->pic && s->depth ? n : 0;
		if (!s->room)
			return false;
	}
	s->w = sc->w;
	s->h = sc->h;
	for (k = 0; k < 3; k++)
		c = c << 8 | (uint32_t)(s_clamp(sc->clear[k]) * s_clamp(sc->clear[3]) * 255 + 0.5f);
	s->clear = c;
	s->scene = sc;
	s->strips = (s->h + STRIP - 1) / STRIP;
	s->works = 0;
	s->lost = false;
	for (k = 0; k < sc->draws; k++)
	{
		int all = sc->draw[k].count / corners(&sc->draw[k]);

		for (i = 0; i < all; i += SHARE)
		{
			if (s->works == s->workroom)
			{
				WORK *more = realloc(s->work, (size_t)(s->workroom * 2 + 64) * sizeof(*more));

				if (!more)
					return false;
				s->work = more;
				s->workroom = s->workroom * 2 + 64;
			}
			s->work[s->works].draw = k;
			s->work[s->works].first = i;
			s->work[s->works++].count = all - i < SHARE ? all - i : SHARE;
		}
	}
	need = s->works * s->strips;
	if (need > s->heaps)
	{
		HEAP *more = realloc(s->heap, (size_t)need * sizeof(*more));

		if (!more)
			return false;
		memset(more + s->heaps, 0, (size_t)(need - s->heaps) * sizeof(*more));
		s->heap = more;
		s->heaps = need;
	}
	for (i = 0; i < need; i++)
		s->heap[i].n = 0;
	crew_for(s->works, sort, s);
	crew_for(s->strips, strip, s);
	return true;
}

static const uint32_t *soft_ready(void *own, int *w, int *h)
{
	SOFT *s = own;

	*w = s->w;
	*h = s->h;
	return s->pic;
}

static void soft_forget(TEXTURE *t)
{
	(void)t;
}

const PAINTER gl_soft = { soft_open, soft_close, soft_draw, soft_ready, soft_forget, false };
