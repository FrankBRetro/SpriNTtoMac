/*
 * soft3d.h - a little of what OpenGL does, by the processor alone: triangles with light on
 * them, the nearer one in front
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef SOFT3D_H
#define SOFT3D_H

#include "demo.h"

typedef struct { float x, y, z; } VEC;
typedef struct { float m[3][3]; VEC at; } POSE;         /* turned, then moved */

typedef struct
{
    int points, faces;
    VEC *p, *n;                         /* points, and which way the surface looks there */
    int (*f)[3];
    /* on the screen */
    float *sx, *sy, *sz;
    float *l, *s;                       /* light: matt, and the highlight */
} MESH;

typedef struct { float r, g, b, shine; } PAINT;         /* 0 to 1 */

MESH *mesh_new(int points, int faces);
void mesh_normals(MESH *m);             /* from the faces; points at one place have one */
MESH *mesh_grid(int u, int v, void (*at)(float u, float v, VEC *p));    /* 0 to 1; a closed surface or not */

void pose_turn(POSE *p, float ax, float ay, float az);
void s3_begin(VIEW *v);
void s3_draw(VIEW *v, MESH *m, const POSE *p, const PAINT *c, int flat);

#endif
