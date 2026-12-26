/*
 * gl.h - 3D for the machine's programs: what gl.c gives to whoever draws
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program with SprGL (apps/sprgl) sends commands with the names of OpenGL's.  gl.c does the
 * matrices, the lists and the states, and is left with corners and a few DRAWs.  Those are for
 * mac/gl.m (the GPU) or glsoft.c (the processor).
 */
#ifndef GL_H
#define GL_H

#include <stdint.h>
#include <stdbool.h>
#include "shade.h"

enum { D_TRIANGLES, D_LINES, D_POINTS };
enum { B_NONE, B_ALPHA, B_ADD, B_ADDALL };      /* 1: as much as alpha says; 2: that, on top; 3: all, on top */

typedef struct
{
	int w, h;
	uint32_t *p;                    /* 0xAABBGGRR, w * h; from gpu_room() */
	void *own;                      /* what the GPU has made of it */
	bool changed;
} TEXTURE;

typedef struct
{
	const CORNER3 *corner;          /* from gpu_room() */
	int first, count;
	int what, blend, cull;          /* cull: 0 none, 1 the back, 2 the front */
	bool clockwise;                 /* that is the front */
	bool depth, write, equal;       /* look at the depth; change it; <= and not < */
	int vx, vy, vw, vh;             /* the viewport, from below */
	TEXTURE *texture;
	WORLD world;
} DRAW;

typedef struct
{
	int w, h;
	float clear[4];
	const DRAW *draw;
	int draws;
} SCENE;

typedef struct
{
	void *(*open)(void);                    /* for one program */
	void (*close)(void *own);
	bool (*draw)(void *own, const SCENE *s);        /* begins with it */
	/* waits until it is ready; 0xAARRGGBB, how much of it is there and with that in the colours */
	const uint32_t *(*ready)(void *own, int *w, int *h);
	void (*forget)(TEXTURE *t);             /* it goes, or gets another size */
	bool gpu;
} PAINTER;

extern const PAINTER *gl_gpu;                   /* NULL: there is none */
extern const PAINTER gl_soft;

bool gl_native(uint32_t what, uint32_t stack, uint32_t *ret);
void gl_reset(void);

#endif
