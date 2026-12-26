/*
 * gltools.h - what the demos with SprGL have in common
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef GLTOOLS_H
#define GLTOOLS_H

#include "soft3d.h"
#include "../sprgl/sprgl.h"

int  gl_begin(void);                    /* the start of a demo that has nothing else; 0: an alert was there */
void gl_view(VIEW *v, float angle, float n, float f);   /* the window has this size; the eye is at 0 */
GLuint gl_list(MESH *m, int free_it);   /* y goes down in a MESH, and up in OpenGL */
GLuint gl_facets(MESH *m);              /* the same, but one sees its flat sides */
void gl_light(int n, const GLfloat *at, float bright);
void gl_material(float r, float g, float b, float shine, float shininess);
void gl_note(void);                     /* triangles, and who draws them */
const char *gl_who(void);
int  gl_maker(int who);                 /* demo_maker() for a demo without the 68030 */
int  gl_other(int by_68030);            /* the key S. by_68030: the demo can do without; 0: it shall */

/* a kind of noise that repeats after 'every' steps: 0 to 1 */
float gl_noise(float x, float y, int every, int seed);
float gl_cloud(float x, float y, int every, int seed, int octaves);

#endif
