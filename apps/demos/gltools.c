/*
 * gltools.c - see gltools.h
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <gem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fpu.h"
#include "gltools.h"

int gl_begin(void)
{
    if (sglOpen())
    {
        demo_over = sglClose;
        return 1;
    }
    form_alert(1, "[1][This demo needs a newer SpriNTtoMac.][ OK ]");

    return 0;
}


void gl_view(VIEW *v, float angle, float n, float f)
{
    glViewport(0, 0, v->w, v->h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(angle, (double)v->w / v->h, n, f);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}


static GLuint make_list(MESH *m, int flat)
{
    GLuint l = glGenLists(1);
    VEC side;
    int i, k;

    glNewList(l, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    for (i = 0; i < m->faces; i++)
    {
        const VEC *a = &m->p[m->f[i][0]], *b = &m->p[m->f[i][1]], *c = &m->p[m->f[i][2]];
        float ux = b->x - a->x, uy = b->y - a->y, uz = b->z - a->z, wx = c->x - a->x, wy = c->y - a->y, wz = c->z - a->z;

        side.x = uy * wz - uz * wy;
        side.y = uz * wx - ux * wz;
        side.z = ux * wy - uy * wx;
        if (side.x * (a->x + b->x + c->x) + side.y * (a->y + b->y + c->y) + side.z * (a->z + b->z + c->z) < 0)
        {
            side.x = -side.x;
            side.y = -side.y;
            side.z = -side.z;
        }
        for (k = 0; k < 3; k++)
        {
            const VEC *p = &m->p[m->f[i][k]], *n = flat ? &side : &m->n[m->f[i][k]];

            glNormal3f(n->x, -n->y, -n->z);
            glVertex3f(p->x, -p->y, -p->z);
        }
    }
    glEnd();
    glEndList();

    return l;
}


GLuint gl_facets(MESH *m)
{
    return make_list(m, 1);
}


GLuint gl_list(MESH *m, int free_it)
{
    GLuint l = make_list(m, 0);

    if (free_it)
    {
        free(m->p);
        free(m->n);
        free(m->f);
        free(m->sx);
        free(m);
    }

    return l;
}


/* call it with the matrix that the light has: glLoadIdentity() for one that goes with the eye */
void gl_light(int n, const GLfloat *at, float bright)
{
    GLfloat c[4];

    c[0] = c[1] = c[2] = bright;
    c[3] = 1;
    glLightfv(GL_LIGHT0 + n, GL_POSITION, at);
    glLightfv(GL_LIGHT0 + n, GL_DIFFUSE, c);
    glLightfv(GL_LIGHT0 + n, GL_SPECULAR, c);
    glEnable(GL_LIGHT0 + n);
    glEnable(GL_LIGHTING);
}


void gl_material(float r, float g, float b, float shine, float shininess)
{
    GLfloat c[4];

    c[0] = r;
    c[1] = g;
    c[2] = b;
    c[3] = 1;
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, c);
    c[0] = c[1] = c[2] = shine;
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, c);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
}


const char *gl_who(void)
{
    return sglIsGPU() ? "GPU  (S: CPU)" : "Mac's CPU  (S: GPU)";
}


int gl_maker(int who)
{
    if (who >= 0)
        sglGPU(who == MAKE_GPU);

    return sglIsGPU() ? MAKE_GPU : MAKE_MAC;
}


/* GPU, the Mac's processor, and if it can the 68030; and again */
int gl_other(int by_68030)
{
    if (sglIsGPU())
    {
        sglGPU(0);
        return 1;
    }
    sglGPU(1);

    return !by_68030;
}


void gl_note(void)
{
    long n = sglTriangles();
    const char *who = gl_who();

    if (n >= 1000000L)
        sprintf(demo_note, "  %ld.%ld million triangles, %s", n / 1000000L, n / 100000L % 10, who);
    else if (n)
        sprintf(demo_note, "  %ld triangles, %s", n, who);
    else
        sprintf(demo_note, "  %s", who);
}


static float at(int x, int y, int every, int seed)
{
    unsigned long n;

    x %= every;
    y %= every;
    x = x < 0 ? x + every : x;
    y = y < 0 ? y + every : y;
    n = (unsigned long)(x * 374761393L + y * 668265263L + seed * 69069L);
    n = (n ^ (n >> 13)) * 1274126177UL;

    return ((n ^ (n >> 16)) & 0xffff) / 65535.0f;
}


float gl_noise(float x, float y, int every, int seed)
{
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy, a, b;

    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    a = at(ix, iy, every, seed);
    a += (at(ix + 1, iy, every, seed) - a) * fx;
    b = at(ix, iy + 1, every, seed);
    b += (at(ix + 1, iy + 1, every, seed) - b) * fx;

    return a + (b - a) * fy;
}


float gl_cloud(float x, float y, int every, int seed, int octaves)
{
    float sum = 0, size = 0.5f, all = 0;

    while (--octaves >= 0)
    {
        sum += size * gl_noise(x, y, every, seed++);
        all += size;
        size *= 0.5f;
        x *= 2;
        y *= 2;
        every *= 2;
    }

    return sum / all;
}
