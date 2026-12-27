/*
 * gl.c - 3D for the machine's programs: see gl.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "layer.h"
#include "macvdi.h"
#include "gpu.h"
#include "gl.h"
#include "live.h"
#define SPRGL_NUMBERS
#include "../apps/sprgl/sprgl.h"
#include "../apps/sprgl/sprglop.h"

const PAINTER *gl_gpu;

enum { CONTEXTS = 32, DEEP = 32, LISTS = 4096, TEXTURES = 1024, NESTED = 16 };
#define L_MESH 0x4000                   /* in a list, in place of glBegin() and so on: first, count, what, has colours */

typedef struct
{
	uint32_t *op;
	int ops, room;
	CORNER3 *mesh;                  /* from gpu_room(), when it is complete */
	CORNER3 *raw;                   /* until then */
	int corners, raw_room;
} LIST;

typedef struct
{
	bool used;
	int pid;
	uint32_t last;                  /* when it was used */

	/* what glPushMatrix() and so on work on: columns */
	float model[DEEP][16], project[4][16], texture[2][16];
	int models, projects;
	int mode;

	/* a corner is made of */
	float n[3], uv[2];
	uint32_t colour;
	bool coloured;                  /* glColor() since glBegin(), or since the list began */

	/* glBegin() */
	int prim;
	CORNER3 *c;
	int cs, c_room;

	WORLD w;                        /* the light, the material, the fog */
	LAMP lamp[GL_LIGHTS];
	int lamps;                      /* bits */
	bool blend, depth, write, equal, cull, flat, clockwise, front;
	int source, dest;
	float clear[4];
	int vx, vy, vw, vh;             /* vw 0: all of it */

	TEXTURE *tex[TEXTURES];
	int bound;
	LIST *list[LISTS];
	LIST *now;                      /* it is recorded */
	bool also;                      /* and done */

	/* this picture */
	DRAW *draw;
	int draws, draw_room;
	CORNER3 *arena[2];              /* corners that are in no list; the GPU may still have the other one */
	int used_corners[2], arena_room[2], turn;
	void **grave;                   /* memory that goes when it is drawn */
	TEXTURE **tgrave;
	int graves, tgraves;
	long triangles, shown;

	const PAINTER *painter;
	void *own;
	bool pending;                   /* the painter has a picture that nobody has seen */
	const uint32_t *pic;
	int w1, h1;
	/* a live picture that had to be made to fit, and the last one of those */
	uint32_t *fit;
	size_t fit_room;
	const uint32_t *scene_was;
} GLC;

static GLC *context[CONTEXTS + 1];
static uint32_t uses;

/* ---- matrices ---- */

static const float one16[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };

static void multiply(float *r, const float *a, const float *b)
{
	float t[16];
	int i, k;

	for (i = 0; i < 4; i++)
		for (k = 0; k < 4; k++)
			t[i * 4 + k] = a[k] * b[i * 4] + a[4 + k] * b[i * 4 + 1] + a[8 + k] * b[i * 4 + 2] + a[12 + k] * b[i * 4 + 3];
	memcpy(r, t, sizeof(t));
}

static float *matrix(GLC *g)
{
	return g->mode == GL_PROJECTION ? g->project[g->projects] : g->mode == GL_TEXTURE ? g->texture[0] : g->model[g->models];
}

static void rotate(float *m, float angle, float x, float y, float z)
{
	float l = sqrtf(x * x + y * y + z * z), s, c, r[16];

	if (l < 1e-12f)
		return;
	x /= l;
	y /= l;
	z /= l;
	angle *= (float)M_PI / 180;
	s = sinf(angle);
	c = cosf(angle);
	memcpy(r, one16, sizeof(r));
	r[0] = x * x * (1 - c) + c;
	r[1] = y * x * (1 - c) + z * s;
	r[2] = x * z * (1 - c) - y * s;
	r[4] = x * y * (1 - c) - z * s;
	r[5] = y * y * (1 - c) + c;
	r[6] = y * z * (1 - c) + x * s;
	r[8] = x * z * (1 - c) + y * s;
	r[9] = y * z * (1 - c) - x * s;
	r[10] = z * z * (1 - c) + c;
	multiply(m, m, r);
}

/* for normals: the inverse of the upper left part, turned over */
static void normals(float *r, const float *m)
{
	float a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
	float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
	float k = fabsf(det) > 1e-20f ? 1 / det : 0;

	r[0] = (e * i - f * h) * k;
	r[1] = (c * h - b * i) * k;
	r[2] = (b * f - c * e) * k;
	r[3] = (f * g - d * i) * k;
	r[4] = (a * i - c * g) * k;
	r[5] = (c * d - a * f) * k;
	r[6] = (d * h - e * g) * k;
	r[7] = (b * g - a * h) * k;
	r[8] = (a * e - b * d) * k;
}

/* ---- memory that something may still be drawn from ---- */

static void bury(GLC *g, void *p)
{
	if (!p)
		return;
	g->grave = realloc(g->grave, (g->graves + 1) * sizeof(void *));
	g->grave[g->graves++] = p;
}

static void bury_texture(GLC *g, TEXTURE *t)
{
	if (!t)
		return;
	g->tgrave = realloc(g->tgrave, (g->tgraves + 1) * sizeof(TEXTURE *));
	g->tgrave[g->tgraves++] = t;
}

static void no_texture(TEXTURE *t)
{
	if (gl_gpu && t->own)
		gl_gpu->forget(t);
	gpu_drop(t->p);
	free(t);
}

static void dig(GLC *g)
{
	int i;

	for (i = 0; i < g->graves; i++)
		gpu_drop(g->grave[i]);
	for (i = 0; i < g->tgraves; i++)
		no_texture(g->tgrave[i]);
	g->graves = g->tgraves = 0;
}

static void no_list(GLC *g, int n)
{
	LIST *l = g->list[n];

	if (!l)
		return;
	bury(g, l->mesh);
	free(l->raw);
	free(l->op);
	free(l);
	g->list[n] = NULL;
}

/* ---- corners ---- */

static CORNER3 *more_corners(GLC *g, int n)
{
	LIST *l = g->now;
	CORNER3 *p;

	if (l)
	{
		if (l->corners + n > l->raw_room)
		{
			int room = (l->corners + n) * 2 + 256;

			p = realloc(l->raw, room * sizeof(CORNER3));
			if (!p)
				return NULL;
			l->raw = p;
			l->raw_room = room;
		}
		p = l->raw + l->corners;
		l->corners += n;
		return p;
	}
	if (g->used_corners[g->turn] + n > g->arena_room[g->turn])
	{
		int room = (g->used_corners[g->turn] + n) * 2 + 4096;

		p = gpu_room(room * sizeof(CORNER3));
		if (!p)
			return NULL;
		if (g->arena[g->turn])
			memcpy(p, g->arena[g->turn], g->used_corners[g->turn] * sizeof(CORNER3));
		gpu_drop(g->arena[g->turn]);
		g->arena[g->turn] = p;
		g->arena_room[g->turn] = room;
	}
	p = g->arena[g->turn] + g->used_corners[g->turn];
	g->used_corners[g->turn] += n;
	return p;
}

static void record(LIST *l, int op, int n, const uint32_t *a)
{
	if (l->ops + n + 1 > l->room)
	{
		uint32_t *p = realloc(l->op, (l->room * 2 + n + 64) * 4);

		if (!p)
			return;
		l->op = p;
		l->room = l->room * 2 + n + 64;
	}
	l->op[l->ops++] = (uint32_t)op << 16 | n;
	memcpy(l->op + l->ops, a, n * 4);
	l->ops += n;
}

static void world(GLC *g, WORLD *w, bool coloured, int what)
{
	const float *m = g->model[g->models], *t = g->texture[0];
	int i, k;

	*w = g->w;
	memcpy(w->eye, m, sizeof(w->eye));
	multiply(w->all, g->project[g->projects], m);
	normals(w->normal, m);
	w->tex[0] = t[0];
	w->tex[1] = t[5];
	w->tex[2] = t[12];
	w->tex[3] = t[13];
	if (!coloured)
	{
		w->flags |= W_ONECOLOUR;
		for (k = 0; k < 4; k++)
			w->colour[k] = (g->colour >> k * 8 & 255) / 255.0f;
	}
	if (what != D_TRIANGLES)        /* these have no side that could have light */
		w->flags &= ~W_LIGHT;
	if (w->flags & W_TEXTURE && (what == D_POINTS || !g->tex[g->bound]))
		w->flags &= ~W_TEXTURE;
	w->lamps = 0;
	for (i = 0; i < GL_LIGHTS; i++)
		if (g->lamps & 1 << i)
			w->lamp[w->lamps++] = g->lamp[i];
}

static void add_draw(GLC *g, const CORNER3 *mesh, int first, int count, int what, bool coloured)
{
	DRAW *d;

	if (g->draws == g->draw_room)
	{
		d = realloc(g->draw, (g->draw_room * 2 + 64) * sizeof(DRAW));
		if (!d)
			return;
		g->draw = d;
		g->draw_room = g->draw_room * 2 + 64;
	}
	d = &g->draw[g->draws++];
	d->corner = mesh;
	d->first = first;
	d->count = count;
	d->what = what;
	d->blend = !g->blend ? B_NONE : g->dest != GL_ONE ? B_ALPHA : g->source == GL_ONE ? B_ADDALL : B_ADD;
	d->cull = !g->cull ? 0 : g->front ? 2 : 1;
	d->clockwise = g->clockwise;
	d->depth = g->depth;
	d->write = g->write && g->depth;
	d->equal = g->equal;
	d->vx = g->vx;
	d->vy = g->vy;
	d->vw = g->vw;
	d->vh = g->vh;
	d->texture = g->tex[g->bound];
	world(g, &d->world, coloured, what);
	if (!(d->world.flags & W_TEXTURE))
		d->texture = NULL;
	if (what == D_TRIANGLES)
		g->triangles += count / 3;
}

/* a corner of a triangle, flat: all three have what the last one has */
static void flat3(CORNER3 *t)
{
	int i;

	for (i = 0; i < 2; i++)
	{
		t[i].nx = t[2].nx;
		t[i].ny = t[2].ny;
		t[i].nz = t[2].nz;
		t[i].colour = t[2].colour;
	}
}

/* what is between glBegin() and glEnd(), as triangles, lines or points */
static void primitive(GLC *g, int mode, const CORNER3 *c, int n, bool coloured)
{
	int what = D_TRIANGLES, count = 0, i, k;
	CORNER3 *d;

	switch (mode)
	{
	case GL_POINTS:         what = D_POINTS; count = n; break;
	case GL_LINES:          what = D_LINES; count = n & ~1; break;
	case GL_LINE_STRIP:     what = D_LINES; count = n > 1 ? (n - 1) * 2 : 0; break;
	case GL_LINE_LOOP:      what = D_LINES; count = n > 1 ? n * 2 : 0; break;
	case GL_TRIANGLES:      count = n / 3 * 3; break;
	case GL_TRIANGLE_STRIP:
	case GL_TRIANGLE_FAN:
	case GL_POLYGON:        count = n > 2 ? (n - 2) * 3 : 0; break;
	case GL_QUADS:          count = n / 4 * 6; break;
	case GL_QUAD_STRIP:     count = n > 3 ? (n / 2 - 1) * 6 : 0; break;
	}
	d = count ? more_corners(g, count) : NULL;
	if (!d)
		return;
	switch (mode)
	{
	case GL_POINTS:
	case GL_LINES:
	case GL_TRIANGLES:
		memcpy(d, c, count * sizeof(CORNER3));
		break;
	case GL_LINE_STRIP:
	case GL_LINE_LOOP:
		for (i = 0; i < count / 2; i++)
		{
			d[i * 2] = c[i];
			d[i * 2 + 1] = c[(i + 1) % n];
		}
		break;
	case GL_TRIANGLE_STRIP:
		for (i = 0; i < n - 2; i++)
		{
			d[i * 3] = c[i & 1 ? i + 1 : i];
			d[i * 3 + 1] = c[i & 1 ? i : i + 1];
			d[i * 3 + 2] = c[i + 2];
		}
		break;
	case GL_TRIANGLE_FAN:
	case GL_POLYGON:
		for (i = 0; i < n - 2; i++)
		{
			d[i * 3] = c[0];
			d[i * 3 + 1] = c[i + 1];
			d[i * 3 + 2] = c[i + 2];
		}
		break;
	case GL_QUADS:
	case GL_QUAD_STRIP:
		for (i = 0; i < count / 6; i++)
		{
			static const int one[6] = { 0, 1, 2, 0, 2, 3 }, strip[6] = { 0, 1, 3, 0, 3, 2 };

			for (k = 0; k < 6; k++)
				d[i * 6 + k] = mode == GL_QUADS ? c[i * 4 + one[k]] : c[i * 2 + strip[k]];
		}
		break;
	}
	if (g->flat && what == D_TRIANGLES)
		for (i = 0; i < count; i += 3)
			flat3(d + i);

	if (g->now)
	{
		LIST *l = g->now;
		uint32_t a[4] = { l->corners - count, count, what, coloured };

		/* together with the one before it, if nothing was in between */
		if (l->ops >= 5 && l->op[l->ops - 5] == (L_MESH << 16 | 4) && l->op[l->ops - 2] == a[2]
		    && l->op[l->ops - 1] == a[3] && l->op[l->ops - 4] + l->op[l->ops - 3] == a[0])
			l->op[l->ops - 3] += count;
		else
			record(l, L_MESH, 4, a);
	}
	else
	{
		int first = g->used_corners[g->turn] - count;

		add_draw(g, NULL, first, count, what, coloured);
	}
}

static void corner(GLC *g, float x, float y, float z)
{
	CORNER3 *c;

	if (g->cs == g->c_room)
	{
		c = realloc(g->c, (g->c_room * 2 + 256) * sizeof(CORNER3));
		if (!c)
			return;
		g->c = c;
		g->c_room = g->c_room * 2 + 256;
	}
	c = &g->c[g->cs++];
	c->x = x;
	c->y = y;
	c->z = z;
	c->nx = g->n[0];
	c->ny = g->n[1];
	c->nz = g->n[2];
	c->u = g->uv[0];
	c->v = g->uv[1];
	c->colour = g->colour;
}

/* ---- the program's memory ---- */

static const uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0 || (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt : addr + len > st))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static inline uint32_t get32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static inline float real(uint32_t v)
{
	float f;

	memcpy(&f, &v, 4);
	return f == f ? f : 0;          /* no NaN */
}

static uint32_t rgba(const float *c)
{
	uint32_t r = 0;
	int i;

	for (i = 0; i < 4; i++)
		r |= (uint32_t)(s_clamp(c[i]) * 255 + 0.5f) << i * 8;
	return r;
}

/* glDrawArrays() and glDrawElements() */
static void arrays(GLC *g, const uint32_t *a)
{
	const uint8_t *p[4], *index = NULL;
	int mode = a[0], first = a[1], count = a[2], type = a[3], i, k, n, size = type == GL_UNSIGNED_INT ? 4 : 2;
	static const int longs[4] = { 3, 3, 4, 2 };
	uint32_t top = 0;
	float v[4];

	if (count <= 0 || count > 1 << 24 || first < 0)
		return;
	if (type)
	{
		index = memory(a[4], (int64_t)count * size);
		if (!index)
			return;
		for (i = 0; i < count; i++)
		{
			uint32_t at = size == 4 ? get32(index + i * 4) : (uint32_t)index[i * 2] << 8 | index[i * 2 + 1];

			top = at > top ? at : top;
		}
	}
	else
	{
		top = first + count - 1;
	}
	for (k = 0; k < 4; k++)
	{
		p[k] = a[5 + k * 2] ? memory(a[5 + k * 2], (int64_t)top * a[6 + k * 2] + longs[k] * 4) : NULL;
		if (a[5 + k * 2] && !p[k])
			return;
	}
	if (!p[0])
		return;
	g->cs = 0;
	for (i = 0; i < count; i++)
	{
		n = !index ? first + i : size == 4 ? (int)get32(index + i * 4) : index[i * 2] << 8 | index[i * 2 + 1];
		if (p[1])
			for (k = 0; k < 3; k++)
				g->n[k] = real(get32(p[1] + (size_t)n * a[8] + k * 4));
		if (p[2])
		{
			for (k = 0; k < 4; k++)
				v[k] = real(get32(p[2] + (size_t)n * a[10] + k * 4));
			g->colour = rgba(v);
		}
		if (p[3])
			for (k = 0; k < 2; k++)
				g->uv[k] = real(get32(p[3] + (size_t)n * a[12] + k * 4));
		for (k = 0; k < 3; k++)
			v[k] = real(get32(p[0] + (size_t)n * a[6] + k * 4));
		corner(g, v[0], v[1], v[2]);
	}
	primitive(g, mode, g->c, g->cs, p[2] != NULL);
	g->cs = 0;
}

static void teximage(GLC *g, int w, int h, int bytes, uint32_t addr)
{
	const uint8_t *s;
	TEXTURE *t;
	int i;

	if (w < 1 || h < 1 || w > 8192 || h > 8192 || (bytes != 3 && bytes != 4) || !g->bound)
		return;
	s = memory(addr, (int64_t)w * h * bytes);
	t = calloc(1, sizeof(TEXTURE));
	if (!s || !t)
	{
		free(t);
		return;
	}
	t->p = gpu_room((size_t)w * h * 4);
	if (!t->p)
	{
		free(t);
		return;
	}
	t->w = w;
	t->h = h;
	t->changed = true;
	for (i = 0; i < w * h; i++, s += bytes)
		t->p[i] = s[0] | (uint32_t)s[1] << 8 | (uint32_t)s[2] << 16 | (bytes == 4 ? (uint32_t)s[3] << 24 : 0xff000000u);
	bury_texture(g, g->tex[g->bound]);
	g->tex[g->bound] = t;
}

/* ---- commands ---- */

static void copy(float *d, const uint32_t *a, int n)
{
	int i;

	for (i = 0; i < n; i++)
		d[i] = real(a[i]);
}

static void enable(GLC *g, uint32_t what, bool on)
{
	int f = 0;

	switch (what)
	{
	case GL_LIGHTING:       f = W_LIGHT; break;
	case GL_TEXTURE_2D:     f = W_TEXTURE; break;
	case GL_FOG:            f = W_FOG; break;
	case GL_COLOR_MATERIAL: f = W_COLOUR; break;
	case GL_DEPTH_TEST:     g->depth = on; break;
	case GL_CULL_FACE:      g->cull = on; break;
	case GL_BLEND:          g->blend = on; break;
	case SGL_POINT_DISTANCE: g->w.fixed = !on; break;
	default:
		if (what >= GL_LIGHT0 && what < GL_LIGHT0 + GL_LIGHTS)
			g->lamps = on ? g->lamps | 1 << (what - GL_LIGHT0) : g->lamps & ~(1 << (what - GL_LIGHT0));
		return;
	}
	g->w.flags = on ? g->w.flags | f : g->w.flags & ~f;
}

static void light(GLC *g, int n, int what, const float *v)
{
	LAMP *l;

	if (n < 0 || n >= GL_LIGHTS)
		return;
	l = &g->lamp[n];
	switch (what)
	{
	case GL_AMBIENT:  memcpy(l->ambient, v, 12); break;
	case GL_DIFFUSE:  memcpy(l->diffuse, v, 12); break;
	case GL_SPECULAR: memcpy(l->specular, v, 12); break;
	case GL_POSITION:                       /* where the matrix puts it now */
	{
		const float *m = g->model[g->models];
		int i;

		for (i = 0; i < 3; i++)
			l->at[i] = m[i] * v[0] + m[4 + i] * v[1] + m[8 + i] * v[2] + m[12 + i] * v[3];
		l->at[3] = v[3];
		break;
	}
	case GL_CONSTANT_ATTENUATION:  l->fade[0] = v[0]; break;
	case GL_LINEAR_ATTENUATION:    l->fade[1] = v[0]; break;
	case GL_QUADRATIC_ATTENUATION: l->fade[2] = v[0]; break;
	}
}

static void material(GLC *g, int what, const float *v)
{
	if (what == GL_AMBIENT || what == GL_AMBIENT_AND_DIFFUSE)
		memcpy(g->w.mambient, v, 12);
	if (what == GL_DIFFUSE || what == GL_AMBIENT_AND_DIFFUSE)
	{
		memcpy(g->w.mdiffuse, v, 12);
		g->w.alpha = v[3];
	}
	if (what == GL_SPECULAR)
		memcpy(g->w.mspecular, v, 12);
	if (what == GL_EMISSION)
		memcpy(g->w.memission, v, 12);
	if (what == GL_SHININESS)
		g->w.shininess = v[0] < 1 ? 1 : v[0];
}

static void fog(GLC *g, int what, const float *v)
{
	switch (what)
	{
	case GL_FOG_COLOR:   memcpy(g->w.fog, v, 12); break;
	case GL_FOG_START:   g->w.fogstart = v[0]; break;
	case GL_FOG_END:     g->w.fogend = v[0]; break;
	case GL_FOG_DENSITY: g->w.fogdensity = v[0]; break;
	case GL_FOG_MODE:    g->w.fogmode = v[0] == GL_EXP ? 1 : v[0] == GL_EXP2 ? 2 : 0; break;
	}
}

static const uint8_t length[GLC_LAST] =
{
	[GLC_BEGIN] = 1, [GLC_VERTEX] = 3, [GLC_NORMAL] = 3, [GLC_COLOR] = 4, [GLC_TEXCOORD] = 2,
	[GLC_MATRIXMODE] = 1, [GLC_LOADMATRIX] = 16, [GLC_MULTMATRIX] = 16, [GLC_TRANSLATE] = 3, [GLC_ROTATE] = 4,
	[GLC_SCALE] = 3, [GLC_ENABLE] = 2, [GLC_LIGHT] = 6, [GLC_MATERIAL] = 5, [GLC_LIGHTMODEL] = 5, [GLC_FOG] = 5,
	[GLC_BLENDFUNC] = 2, [GLC_DEPTHFUNC] = 1, [GLC_DEPTHMASK] = 1, [GLC_CULLFACE] = 1, [GLC_FRONTFACE] = 1,
	[GLC_SHADEMODEL] = 1, [GLC_POINTSIZE] = 1, [GLC_CLEARCOLOR] = 4, [GLC_CLEAR] = 1, [GLC_VIEWPORT] = 4,
	[GLC_BINDTEXTURE] = 1, [GLC_TEXIMAGE] = 4, [GLC_DELTEXTURE] = 1, [GLC_NEWLIST] = 2, [GLC_CALLLIST] = 1,
	[GLC_DELLIST] = 1, [GLC_ARRAYS] = 13
};

static void command(GLC *g, int op, int n, const uint32_t *a, const LIST *in, int deep);

static void play(GLC *g, int n, int deep)
{
	const LIST *l;
	int i;

	if (n <= 0 || n >= LISTS || deep > NESTED || !g->list[n] || g->list[n] == g->now)
		return;
	l = g->list[n];
	for (i = 0; i < l->ops; i += 1 + (l->op[i] & 0xffff))
		command(g, l->op[i] >> 16, l->op[i] & 0xffff, l->op + i + 1, l, deep + 1);
}

/* in: the list that it is from, or NULL */
static void command(GLC *g, int op, int n, const uint32_t *a, const LIST *in, int deep)
{
	float v[16], *m;
	LIST *l;

	if (op == L_MESH && in)
	{
		add_draw(g, in->mesh, a[0], a[1], a[2], a[3]);
		return;
	}
	if (op <= 0 || op >= GLC_LAST || n < length[op])
		return;

	/* what makes corners has an effect at once, into the list or the picture */
	switch (op)
	{
	case GLC_BEGIN:
		g->prim = a[0];
		g->cs = 0;
		if (!g->now)
			g->coloured = false;
		return;
	case GLC_END:
		if (g->prim >= 0)
			primitive(g, g->prim, g->c, g->cs, g->coloured);
		g->prim = -1;
		g->cs = 0;
		return;
	case GLC_VERTEX:
		if (g->prim >= 0)
			corner(g, real(a[0]), real(a[1]), real(a[2]));
		return;
	case GLC_NORMAL:
		copy(g->n, a, 3);
		return;
	case GLC_TEXCOORD:
		copy(g->uv, a, 2);
		return;
	case GLC_COLOR:
		copy(v, a, 4);
		g->colour = rgba(v);
		if (g->prim >= 0 || g->now)
		{
			/* (corners before the first one had the colour from before, and have it still) */
			g->coloured = true;
			if (g->prim >= 0)
				return;
		}
		break;
	case GLC_ARRAYS:
		arrays(g, a);
		return;
	case GLC_NEWLIST:
		if (g->now || a[0] == 0 || a[0] >= LISTS)
			return;
		no_list(g, a[0]);
		g->now = g->list[a[0]] = calloc(1, sizeof(LIST));
		g->also = a[1] == GL_COMPILE_AND_EXECUTE;
		g->coloured = false;
		return;
	case GLC_ENDLIST:
		l = g->now;
		if (!l)
			return;
		if (l->corners)
		{
			l->mesh = gpu_room(l->corners * sizeof(CORNER3));
			if (l->mesh)
				memcpy(l->mesh, l->raw, l->corners * sizeof(CORNER3));
			else
				l->ops = 0;
		}
		free(l->raw);
		l->raw = NULL;
		l->raw_room = 0;
		g->now = NULL;
		if (g->also)
		{
			int i;

			for (i = 1; i < LISTS; i++)
				if (g->list[i] == l)
					play(g, i, 0);
		}
		return;
	case GLC_DELLIST:
		if (!g->now && a[0] < LISTS)
			no_list(g, a[0]);
		return;
	case GLC_TEXIMAGE:
		teximage(g, a[0], a[1], a[2], a[3]);
		return;
	case GLC_DELTEXTURE:
		if (a[0] > 0 && a[0] < TEXTURES)
		{
			bury_texture(g, g->tex[a[0]]);
			g->tex[a[0]] = NULL;
		}
		return;
	}

	if (g->now)                     /* everything else waits for glCallList() */
	{
		record(g->now, op, n, a);
		return;
	}

	switch (op)
	{
	case GLC_MATRIXMODE:
		g->mode = a[0];
		break;
	case GLC_LOADMATRIX:
		copy(matrix(g), a, 16);
		break;
	case GLC_MULTMATRIX:
		copy(v, a, 16);
		multiply(matrix(g), matrix(g), v);
		break;
	case GLC_PUSH:
		if (g->mode == GL_PROJECTION)
		{
			if (g->projects < 3)
				memcpy(g->project[g->projects + 1], g->project[g->projects], 64), g->projects++;
		}
		else if (g->mode == GL_MODELVIEW && g->models < DEEP - 1)
		{
			memcpy(g->model[g->models + 1], g->model[g->models], 64);
			g->models++;
		}
		break;
	case GLC_POP:
		if (g->mode == GL_PROJECTION && g->projects > 0)
			g->projects--;
		else if (g->mode == GL_MODELVIEW && g->models > 0)
			g->models--;
		break;
	case GLC_TRANSLATE:
	case GLC_SCALE:
	{
		int i;

		copy(v, a, 3);
		m = matrix(g);
		for (i = 0; i < 4; i++)
		{
			if (op == GLC_TRANSLATE)
			{
				m[12 + i] += m[i] * v[0] + m[4 + i] * v[1] + m[8 + i] * v[2];
				continue;
			}
			m[i] *= v[0];
			m[4 + i] *= v[1];
			m[8 + i] *= v[2];
		}
		break;
	}
	case GLC_ROTATE:
		rotate(matrix(g), real(a[0]), real(a[1]), real(a[2]), real(a[3]));
		break;
	case GLC_ENABLE:
		enable(g, a[0], a[1] != 0);
		break;
	case GLC_LIGHT:
		copy(v, a + 2, 4);
		light(g, a[0], a[1], v);
		break;
	case GLC_MATERIAL:
		copy(v, a + 1, 4);
		material(g, a[0], v);
		break;
	case GLC_LIGHTMODEL:
		copy(v, a + 1, 4);
		if (a[0] == GL_LIGHT_MODEL_AMBIENT)
			memcpy(g->w.ambient, v, 12);
		else if (a[0] == GL_LIGHT_MODEL_TWO_SIDE)
			g->w.flags = v[0] != 0 ? g->w.flags | W_TWOSIDE : g->w.flags & ~W_TWOSIDE;
		break;
	case GLC_FOG:
		copy(v, a + 1, 4);
		fog(g, a[0], v);
		break;
	case GLC_BLENDFUNC:
		g->source = a[0];
		g->dest = a[1];
		break;
	case GLC_DEPTHFUNC:
		g->equal = a[0] == GL_LEQUAL;
		break;
	case GLC_DEPTHMASK:
		g->write = a[0] != 0;
		break;
	case GLC_CULLFACE:
		g->front = a[0] == GL_FRONT;
		break;
	case GLC_FRONTFACE:
		g->clockwise = a[0] == GL_CW;
		break;
	case GLC_SHADEMODEL:
		g->flat = a[0] == GL_FLAT;
		break;
	case GLC_POINTSIZE:
		g->w.pointsize = real(a[0]);
		break;
	case GLC_CLEARCOLOR:
		copy(g->clear, a, 4);
		break;
	case GLC_VIEWPORT:
		g->vx = a[0];
		g->vy = a[1];
		g->vw = a[2];
		g->vh = a[3];
		break;
	case GLC_BINDTEXTURE:
		g->bound = a[0] < TEXTURES ? a[0] : 0;
		break;
	case GLC_CALLLIST:
		play(g, a[0], deep);
		break;
	}
}

/* ---- contexts ---- */

/* a live picture: see live.h.  The size may be another one than the window's: then it is made to fit */
static uint32_t scene(GLC *g, int number, uint32_t at)
{
	LIVEPIC s;
	const uint32_t *p;
	int w, h, pw, ph, x, y, quality;
	bool soft, fresh;

	if (!memory(at, 36))
		return 0;
#define P(i) ((int32_t)STMemory_ReadLong(at + (i) * 4))
	w = P(1);
	h = P(2);
	if (w < 8 || h < 8 || w > 8192 || h > 8192)
		return 0;
	quality = P(5) < 1 ? 1 : P(5) > 3 ? 3 : P(5);
	soft = P(8) != 0;
	s.w = soft ? (w + 2) / 3 : w;
	s.h = soft ? (h + 2) / 3 : h;
	s.time = P(3) / 1000.0f;
	s.day = P(4) < 0 ? -1 : P(4) / 1000.0f;
	s.quality = soft ? 1 : quality;
	s.turn = P(6) / 1000.0f;
	s.look = P(7) / 1000.0f;
	p = live_program(number, P(0), &s, soft, &pw, &ph);
#undef P
	if (!p)
		return 0;
	fresh = soft || p != g->scene_was || g->w1 != w || g->h1 != h;
	g->scene_was = p;
	g->pending = false;
	if (pw != w || ph != h)
	{
		if (g->fit_room < (size_t)w * h)
		{
			free(g->fit);
			g->fit = malloc((size_t)w * h * 4);
			g->fit_room = g->fit ? (size_t)w * h : 0;
			if (!g->fit)
				return 0;
		}
		for (y = 0; y < h && fresh; y++)
			for (x = 0; x < w; x++)
			{
				int fx = (int)(((int64_t)(2 * x + 1) * pw * 128) / w) - 128, fy = (int)(((int64_t)(2 * y + 1) * ph * 128) / h) - 128;
				int ax, ay, bx, by;

				fx = fx < 0 ? 0 : fx;
				fy = fy < 0 ? 0 : fy;
				ax = fx >> 8;
				ay = fy >> 8;
				bx = ax + 1 < pw ? ax + 1 : ax;
				by = ay + 1 < ph ? ay + 1 : ay;
				g->fit[(size_t)y * w + x] = 0xff000000u | px_mix(px_mix(p[(size_t)ay * pw + ax], p[(size_t)ay * pw + bx], fx & 255),
				                                                 px_mix(p[(size_t)by * pw + ax], p[(size_t)by * pw + bx], fx & 255), fy & 255);
			}
		p = g->fit;
	}
	g->pic = p;
	g->w1 = w;
	g->h1 = h;
	return fresh ? 2 : 1;
}

static void close_context(int n)
{
	GLC *g = context[n];
	int i;

	if (!g)
		return;
	if (g->own)
		g->painter->close(g->own);
	live_forget(n);
	free(g->fit);
	for (i = 0; i < LISTS; i++)
		no_list(g, i);
	for (i = 0; i < TEXTURES; i++)
		bury_texture(g, g->tex[i]);
	dig(g);
	free(g->grave);
	free(g->tgrave);
	gpu_drop(g->arena[0]);
	gpu_drop(g->arena[1]);
	free(g->draw);
	free(g->c);
	free(g);
	context[n] = NULL;
}

static uint32_t open_context(int pid)
{
	static const float white[4] = { 1, 1, 1, 1 };
	GLC *g;
	int i, n = 0, old = 1;

	for (i = 1; i <= CONTEXTS; i++)
	{
		if (context[i] && context[i]->pid == pid)       /* one with that number was here before, and has ended */
			close_context(i);
		if (!context[i])
			n = n ? n : i;
		else if (!context[old] || context[i]->last < context[old]->last)
			old = i;
	}
	if (!n)
	{
		close_context(old);
		n = old;
	}
	g = context[n] = calloc(1, sizeof(GLC));
	if (!g)
		return 0;
	g->painter = gl_gpu ? gl_gpu : &gl_soft;
	g->own = g->painter->open();
	if (!g->own)
	{
		g->painter = &gl_soft;
		g->own = g->painter->open();
	}
	g->pid = pid;
	g->last = ++uses;
	g->mode = GL_MODELVIEW;
	memcpy(g->model[0], one16, 64);
	memcpy(g->project[0], one16, 64);
	memcpy(g->texture[0], one16, 64);
	g->prim = -1;
	g->n[2] = 1;
	g->colour = 0xffffffffu;
	g->write = true;
	g->source = GL_ONE;
	g->w.ambient[0] = g->w.ambient[1] = g->w.ambient[2] = 0.2f;
	for (i = 0; i < 3; i++)
	{
		g->w.mambient[i] = 0.2f;
		g->w.mdiffuse[i] = 0.8f;
	}
	g->w.alpha = 1;
	g->w.shininess = 1;
	g->w.fogend = 1;
	g->w.fogdensity = 1;
	g->w.fogmode = 1;
	g->w.pointsize = 1;
	g->w.fixed = 1;
	for (i = 0; i < GL_LIGHTS; i++)
	{
		g->lamp[i].at[2] = 1;
		g->lamp[i].fade[0] = 1;
		if (!i)
		{
			memcpy(g->lamp[i].diffuse, white, 12);
			memcpy(g->lamp[i].specular, white, 12);
		}
	}
	return n;
}

/* the painter changes: textures that the GPU has are its own, the rest stays */
static void by(GLC *g, bool gpu)
{
	const PAINTER *p = gpu && gl_gpu ? gl_gpu : &gl_soft;
	void *own;

	if (p == g->painter || !(own = p->open()))
		return;
	g->painter->close(g->own);
	g->painter = p;
	g->own = own;
	g->pending = false;
	g->pic = NULL;
}

static bool show(GLC *g, int w, int h)
{
	SCENE s;
	int i, turn = g->turn;
	bool good;

	if (w < 1 || h < 1 || w > 8192 || h > 8192)
		return false;
	g->pic = NULL;
	if (g->pending)                 /* the one that the GPU has made since */
		g->pic = g->painter->ready(g->own, &g->w1, &g->h1);
	dig(g);

	for (i = 0; i < g->draws; i++)
		if (!g->draw[i].corner)
			g->draw[i].corner = g->arena[turn];
	s.w = w;
	s.h = h;
	memcpy(s.clear, g->clear, sizeof(s.clear));
	s.draw = g->draw;
	s.draws = g->draws;
	good = g->painter->draw(g->own, &s);
	if (!good && g->painter->gpu)
	{
		by(g, false);
		good = g->painter->draw(g->own, &s);
	}
	g->pending = good;
	if (good && (!g->painter->gpu || !g->pic || g->w1 != w || g->h1 != h))
		g->pic = g->painter->ready(g->own, &g->w1, &g->h1);

	/* the next picture */
	g->shown = g->triangles;
	g->triangles = 0;
	g->draws = 0;
	g->turn = !turn;
	g->used_corners[g->turn] = 0;
	return g->pic && g->w1 == w && g->h1 == h;
}

/* a part of the picture to the screen, or where that window is */
static void copy_out(GLC *g, uint32_t base, int px, int py, int x1, int y1, int x2, int y2)
{
	LAYER *l = layer_at(base, x1, y1, x2, y2);
	uint32_t sbase;
	int sw, sh, x, y;
	uint8_t *d;

	if (!g->pic)
		return;
	if (!layer_screen(base, &sbase, &sw, &sh) && !macvdi_size(base, &sw, &sh))
		return;
	for (y = y1; y <= y2; y++)
	{
		const uint32_t *s;
		uint32_t *t;
		int a = x1, b = x2;

		if (y < py || y >= py + g->h1)
			continue;
		if (a < px)
			a = px;
		if (b >= px + g->w1)
			b = px + g->w1 - 1;
		if (l)
		{
			if (y < l->y || y >= l->y + l->h)
				continue;
			a = a < l->x ? l->x : a;
			b = b >= l->x + l->w ? l->x + l->w - 1 : b;
			if (a > b)
				continue;
			d = layer_pixel(l, a, y);
		}
		else
		{
			if (y < 0 || y >= sh)
				continue;
			a = a < 0 ? 0 : a;
			b = b >= sw ? sw - 1 : b;
			if (a > b)
				continue;
			d = (uint8_t *)memory(base + ((uint32_t)y * sw + a) * 4, (int64_t)(b - a + 1) * 4);
			if (!d)
				continue;
		}
		s = g->pic + (size_t)(y - py) * g->w1 + (a - px);
		t = (uint32_t *)d;
		for (x = a; x <= b; x++)
		{
			uint32_t v = *s++, in = v >> 24;

			/* how much of it is there, red, green, blue */
			*t++ = __builtin_bswap32((v & 0xffffff) | (l && in < 255 ? 2 + (in * 250 + 127) / 255 : 0) << 24);
		}
	}
}

static uint32_t run(GLC *g, uint32_t addr, uint32_t n)
{
	static uint32_t *a;
	static uint32_t room;
	const uint8_t *p = memory(addr, (int64_t)n * 4);
	uint32_t i, len;

	if (!p || n > 1 << 24)
		return 0;
	if (n + 16 > room)
	{
		free(a);
		a = malloc((n + 16) * 4);
		room = a ? n + 16 : 0;
		if (!a)
			return 0;
	}
	for (i = 0; i < n; i++)
		a[i] = get32(p + i * 4);
	for (i = 0; i < n; i += len + 1)
	{
		len = a[i] & 0xffff;
		if (i + len >= n || a[i] >> 16 == L_MESH)
			return 0;
		command(g, a[i] >> 16, len, a + i + 1, NULL, 0);
	}
	return 1;
}

bool gl_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t a[7];
	int i;
	GLC *g;

	if (what != GL_FEATURE)
		return false;
	for (i = 0; i < 7; i++)
		a[i] = STMemory_ReadLong(stack + i * 4);
	*ret = 0;
	if (a[0] == GLN_THERE)
	{
		*ret = 1;
		return true;
	}
	if (a[0] == GLN_OPEN)
	{
		*ret = open_context(layer_who());
		return true;
	}
	g = a[1] > 0 && a[1] <= CONTEXTS ? context[a[1]] : NULL;
	if (!g)
		return true;
	g->last = ++uses;
	switch (a[0])
	{
	case GLN_RUN:
		*ret = run(g, a[2], a[3]);
		break;
	case GLN_SHOW:
		*ret = show(g, (int)a[2], (int)a[3]);
		break;
	case GLN_SCENE:
		*ret = scene(g, (int)a[1], a[2]);
		break;
	case GLN_COPY:
		copy_out(g, a[2], (int16_t)(a[3] >> 16), (int16_t)a[3], (int16_t)(a[4] >> 16), (int16_t)a[4],
		         (int16_t)(a[5] >> 16), (int16_t)a[5]);
		break;
	case GLN_CLOSE:
		close_context(a[1]);
		break;
	case GLN_INFO:
		*ret = a[2] == 0 ? g->painter->gpu : (uint32_t)g->shown;
		break;
	case GLN_BY:
		by(g, a[2] != 0);
		*ret = g->painter->gpu;
		break;
	}
	return true;
}

void gl_reset(void)
{
	int i;

	for (i = 1; i <= CONTEXTS; i++)
		close_context(i);
}
