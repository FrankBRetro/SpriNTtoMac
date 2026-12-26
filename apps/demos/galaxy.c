/*
 * galaxy.c - a hundred thousand suns: light on top of light
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "fpu.h"
#include "gltools.h"

const char demo_name[] = "Galaxy";
const int demo_w = 460, demo_h = 320, demo_depth = 0, demo_glass = 55;
const char demo_menu[] = "";
const char demo_help[] = "Hold the mouse button and turn it.|S: by the GPU or the Mac's processor";

#define PI      3.14159265f
#define RINGS   12                      /* what is further out is slower */
#define SUNS    9000                    /* in each */
#define CLOUDS  120

static GLuint list;
static float ax = 38, ay;
static int held, hx, hy, frames;


static float any(void)
{
    return (rand() & 0x7fff) / 32767.0f;
}


static void make(void)
{
    int k, i;

    list = glGenLists(RINGS * 2);
    for (k = 0; k < RINGS; k++)
    {
        float in = k * 10.0f / RINGS, wide = 10.0f / RINGS;

        glNewList(list + k, GL_COMPILE);
        glBegin(GL_POINTS);
        for (i = 0; i < SUNS; i++)
        {
            float r = in + wide * any(), arm = (rand() & 1) * PI, off = (any() + any() + any() - 1.5f) * (0.5f + 1.6f / (r + 0.8f));
            float a = arm + off - r * 0.55f, thick = 0.9f * expf(-r * 0.35f) + 0.12f, hot = any(), b = 0.05f + 0.28f * any() * any() * any();

            if (rand() % 5 == 0)
                a = any() * 2 * PI;             /* between the arms */
            if (r < 2)
                glColor4f(1, 0.82f, 0.55f, b);
            else if (hot < 0.08f)
                glColor4f(1, 0.35f, 0.45f, b);
            else
                glColor4f(0.55f + 0.4f * hot, 0.68f + 0.2f * hot, 1, b);
            if (rand() % 400 == 0)
                glColor4f(0.9f, 0.95f, 1, 0.9f);
            glVertex3f(r * cosf(a), (any() + any() - 1) * thick, r * sinf(a));
        }
        glEnd();
        glEndList();

        /* gas: large, and hardly there */
        glNewList(list + RINGS + k, GL_COMPILE);
        glBegin(GL_POINTS);
        for (i = 0; i < CLOUDS; i++)
        {
            float r = in + wide * any(), a = (rand() & 1) * PI + (any() - 0.5f) * 0.9f - r * 0.55f;

            if (r < 2.2f)
                glColor4f(1, 0.72f, 0.42f, 0.030f);
            else if (rand() % 4 == 0)
                glColor4f(0.95f, 0.25f, 0.50f, 0.018f);
            else
                glColor4f(0.25f, 0.42f, 1, 0.018f);
            glVertex3f(r * cosf(a), (any() - 0.5f) * 0.2f, r * sinf(a));
        }
        glEnd();
        glEndList();
    }
}


int demo_size(VIEW *v)
{
    if (!list)
    {
        if (!gl_begin())
            return 0;
        make();
    }
    gl_view(v, 45, 0.3, 200);

    return 1;
}


void demo_draw(VIEW *v)
{
    float t = v->time;
    int k;

    if (v->down && held)
    {
        ay += (v->mx - hx) * 0.5f;
        ax += (v->my - hy) * 0.5f;
    }
    held = v->down;
    hx = v->mx;
    hy = v->my;

    glLoadIdentity();
    glTranslatef(0, 0, -17 + 5 * sin(t * 0.13));
    glRotatef(ax + 14 * sin(t * 0.17), 1, 0, 0);
    glRotatef(ay, 0, 1, 0);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glEnable(SGL_POINT_DISTANCE);
    for (k = 0; k < RINGS; k++)
    {
        glPushMatrix();
        glRotatef(t * 26 / (1.6f + k * 0.75f), 0, 1, 0);
        glPointSize(v->h * 1.9f);
        glCallList(list + RINGS + k);
        glPointSize(v->h * 0.11f);
        glCallList(list + k);
        glPopMatrix();
    }
    sglShow(demo_window);
    demo_shown = 1;
    if (frames++ % 30 == 2)
        sprintf(demo_note, "  %d suns, %s", RINGS * SUNS, gl_who());
}


void demo_key(int key)
{
    if ((key == 's') || (key == 'S'))
        gl_other(0);
    frames = 0;
}

const int demo_makers = 1 << MAKE_GPU | 1 << MAKE_MAC;

int demo_maker(int who)
{
    if (who >= 0)
        frames = 0;
    return gl_maker(who);
}
