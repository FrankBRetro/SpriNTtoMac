/*
 * shade.h - from a corner in a program's 3D world to a pixel: matrices, light, fog
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * As pixel.h, this is C and Metal at the same time: mac/gl.metal has the GPU run it,
 * host/glsoft.c the processor.  So both give the same light.
 */
#ifndef SHADE_H
#define SHADE_H

#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
#define FIX constant
#define OWN thread
#define FN static inline
#define F_POW(a, b) pow(a, b)
#undef F_SQRT
#define F_SQRT(a)   sqrt(a)
#undef F_EXP
#define F_EXP(a)    exp(a)
#else
#include <math.h>
#include <sys/types.h>
#define FIX const
#define OWN
#define FN static inline
#define F_POW(a, b) powf(a, b)
#undef F_SQRT
#define F_SQRT(a)   sqrtf(a)
#undef F_EXP
#define F_EXP(a)    expf(a)
#endif

#define GL_LIGHTS 8

/* what is on (WORLD.flags) */
#define W_LIGHT     1
#define W_TEXTURE   2
#define W_FOG       4
#define W_COLOUR    8           /* the material has the colour of the corners */
#define W_TWOSIDE   16
#define W_ONECOLOUR 32          /* the corners have none: WORLD.colour */
#define W_NORMALISE 64          /* (always done) */

typedef struct
{
	float x, y, z;
	float nx, ny, nz;
	float u, v;
	uint colour;                    /* 0xAABBGGRR */
} CORNER3;

typedef struct { float x, y, z; } P3;
typedef struct { float r, g, b, a; } C4;

typedef struct
{
	float at[4];                    /* where, for the eye; [3] is 0: far away in that direction */
	float ambient[3], diffuse[3], specular[3];
	float fade[3];                  /* constant, linear, quadratic */
} LAMP;

typedef struct
{
	float all[16];                  /* the world to the picture, column after column */
	float eye[16];                  /* ... to the eye */
	float normal[9];
	float tex[4];                   /* scale and offset for u, v (the texture matrix) */
	float colour[4];
	float ambient[3];               /* everywhere */
	float mambient[3], mdiffuse[3], mspecular[3], memission[3];     /* the material */
	float alpha, shininess;
	float fog[3], fogstart, fogend, fogdensity;
	int fogmode;                    /* 0 linear, 1 exp, 2 exp2 */
	int flags, lamps;
	float pointsize;                /* pixels at a distance of 1, or if fixed is not 0: anywhere */
	int fixed;
	LAMP lamp[GL_LIGHTS];
} WORLD;

FN float s_dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

FN P3 s_unit(P3 a)
{
	float l = s_dot(a, a);

	l = l > 1e-20f ? 1.0f / F_SQRT(l) : 0.0f;
	a.x *= l;
	a.y *= l;
	a.z *= l;
	return a;
}

/* the corner for the eye */
FN P3 s_eye(FIX WORLD *w, float x, float y, float z)
{
	P3 p;

	p.x = w->eye[0] * x + w->eye[4] * y + w->eye[8] * z + w->eye[12];
	p.y = w->eye[1] * x + w->eye[5] * y + w->eye[9] * z + w->eye[13];
	p.z = w->eye[2] * x + w->eye[6] * y + w->eye[10] * z + w->eye[14];
	return p;
}

FN P3 s_normal(FIX WORLD *w, float x, float y, float z)
{
	P3 p;

	p.x = w->normal[0] * x + w->normal[3] * y + w->normal[6] * z;
	p.y = w->normal[1] * x + w->normal[4] * y + w->normal[7] * z;
	p.z = w->normal[2] * x + w->normal[5] * y + w->normal[8] * z;
	return p;
}

/* one line of the matrix to the picture */
FN float s_all(FIX WORLD *w, int line, float x, float y, float z)
{
	return w->all[line] * x + w->all[4 + line] * y + w->all[8 + line] * z + w->all[12 + line];
}

FN C4 s_colour(FIX WORLD *w, uint c)
{
	C4 r;

	if (w->flags & W_ONECOLOUR)
	{
		r.r = w->colour[0];
		r.g = w->colour[1];
		r.b = w->colour[2];
		r.a = w->colour[3];
		return r;
	}
	r.r = (float)(c & 255u) / 255.0f;
	r.g = (float)(c >> 8 & 255u) / 255.0f;
	r.b = (float)(c >> 16 & 255u) / 255.0f;
	r.a = (float)(c >> 24) / 255.0f;
	return r;
}

FN float s_clamp(float a) { return a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a; }

/* the colour of a pixel; p: where it is for the eye, tex: what the texture has there */
FN C4 s_pixel(FIX WORLD *w, P3 p, P3 n, C4 c, C4 tex)
{
	C4 r = c;
	float sr = 0.0f, sg = 0.0f, sb = 0.0f, f;
	int i;

	if (w->flags & W_LIGHT)
	{
		float ar = w->mambient[0], ag = w->mambient[1], ab = w->mambient[2];
		float dr = w->mdiffuse[0], dg = w->mdiffuse[1], db = w->mdiffuse[2];
		P3 v;

		if (w->flags & W_COLOUR)
		{
			ar = dr = c.r;
			ag = dg = c.g;
			ab = db = c.b;
		}
		else
		{
			r.a = w->alpha;
		}
		n = s_unit(n);
		if (w->flags & W_TWOSIDE && s_dot(n, p) > 0.0f)
		{
			n.x = -n.x;
			n.y = -n.y;
			n.z = -n.z;
		}
		v = s_unit(p);
		r.r = w->memission[0] + w->ambient[0] * ar;
		r.g = w->memission[1] + w->ambient[1] * ag;
		r.b = w->memission[2] + w->ambient[2] * ab;
		for (i = 0; i < w->lamps; i++)
		{
			P3 l, h;
			float d, s, fade = 1.0f, far;

			l.x = w->lamp[i].at[0];
			l.y = w->lamp[i].at[1];
			l.z = w->lamp[i].at[2];
			if (w->lamp[i].at[3] != 0.0f)
			{
				l.x -= p.x;
				l.y -= p.y;
				l.z -= p.z;
				far = F_SQRT(s_dot(l, l));
				fade = 1.0f / (w->lamp[i].fade[0] + far * (w->lamp[i].fade[1] + far * w->lamp[i].fade[2]));
			}
			l = s_unit(l);
			d = s_dot(n, l);
			d = d > 0.0f ? d : 0.0f;
			h.x = l.x - v.x;
			h.y = l.y - v.y;
			h.z = l.z - v.z;
			h = s_unit(h);
			s = s_dot(n, h);
			s = d > 0.0f && s > 0.0f ? F_POW(s, w->shininess) : 0.0f;
			r.r += fade * (w->lamp[i].ambient[0] * ar + d * w->lamp[i].diffuse[0] * dr);
			r.g += fade * (w->lamp[i].ambient[1] * ag + d * w->lamp[i].diffuse[1] * dg);
			r.b += fade * (w->lamp[i].ambient[2] * ab + d * w->lamp[i].diffuse[2] * db);
			sr += fade * s * w->lamp[i].specular[0] * w->mspecular[0];
			sg += fade * s * w->lamp[i].specular[1] * w->mspecular[1];
			sb += fade * s * w->lamp[i].specular[2] * w->mspecular[2];
		}
	}
	if (w->flags & W_TEXTURE)
	{
		r.r *= tex.r;
		r.g *= tex.g;
		r.b *= tex.b;
		r.a *= tex.a;
	}
	r.r = s_clamp(r.r + sr);        /* the highlight is on top of the texture */
	r.g = s_clamp(r.g + sg);
	r.b = s_clamp(r.b + sb);
	r.a = s_clamp(r.a);
	if (w->flags & W_FOG)
	{
		f = p.z < 0.0f ? -p.z : p.z;
		if (w->fogmode == 0)
			f = (w->fogend - f) / (w->fogend - w->fogstart);
		else if (w->fogmode == 1)
			f = F_EXP(-w->fogdensity * f);
		else
			f = F_EXP(-w->fogdensity * w->fogdensity * f * f);
		f = s_clamp(f);
		r.r = r.r * f + w->fog[0] * (1.0f - f);
		r.g = r.g * f + w->fog[1] * (1.0f - f);
		r.b = r.b * f + w->fog[2] * (1.0f - f);
	}
	return r;
}

/* points are round and soft: how much is left at dx, dy, -1 to 1 */
FN float s_point(float dx, float dy)
{
	float d = 1.0f - (dx * dx + dy * dy);

	return d > 0.0f ? d * d : 0.0f;
}

/* one that is not larger than a pixel is one pixel, with this much light; 0: it is larger */
FN float s_pointlight(FIX WORLD *w, float far)
{
	float s = w->fixed ? w->pointsize : w->pointsize / (far > 0.05f ? far : 0.05f);

	return s > 1.5f ? 0.0f : w->fixed ? 1.0f : 0.26f * s * s + 0.001f;
}

FN float s_pointsize(FIX WORLD *w, float far)
{
	float s = w->fixed ? w->pointsize : w->pointsize / (far > 0.05f ? far : 0.05f);

	return s <= 1.5f ? 1.0f : s > 256.0f ? 256.0f : s;
}

#endif
