/*
 * teapot.c - the teapot, turning, and as many more as one likes in the same place: they go through
 * each other.  Each can be taken with the mouse, and turns on as it was left.
 * S: drawn by the 68030, each pixel of it, or by the Mac's processor or GPU
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdio.h>
#include <string.h>
#include "fpu.h"
#include "pot.h"
#include "gltools.h"
#include "crew.h"

const char demo_name[] = "Teapot";
const int demo_w = 340, demo_h = 280, demo_depth = 1, demo_glass = 25;
const char demo_menu[] = "A Add a teapot|R Remove one|+ Add 50|- Remove 50|C Other colour|F Facets";
const char demo_help[] = "Take one with the mouse and turn it.|A, R: one more, one less   +, -: 50|S: GPU, CPU, 68030   C, F: looks";

#define FINE_CPU 8
#define FINE_GPU 32
#define MOST     400
#define FAR      10.2f                  /* where they are */

static MESH *pot;
static GLuint list;
static int colour, facets, gpu = -1;
static int pots;
static int taken = -1, hx, hy;          /* the one that the mouse has */

static struct
{
    float ax, ay;                       /* how it is turned */
    float sx, sy;                       /* ... and goes on turning, in a second */
    VEC at;
    PAINT paint;
} one[MOST];

static const PAINT paint[] =
{
    { 0.86f, 0.42f, 0.18f, 0.75f }, { 0.55f, 0.68f, 0.92f, 0.95f }, { 0.35f, 0.78f, 0.42f, 0.6f },
    { 0.92f, 0.86f, 0.80f, 0.85f }, { 0.80f, 0.30f, 0.62f, 0.7f }
};
#define PAINTS (int)(sizeof(paint) / sizeof(paint[0]))


static float part(float a)              /* what is behind the point */
{
    return a - (int)a;
}


/* the colours go round the circle in steps that never meet again */
static void colours(void)
{
    int i, k;

    for (i = 0; i < MOST; i++)
    {
        float hue = part(0.06f + (i + colour) * 0.618034f) * 6, c[3], shine = 0.75f;

        if (i + colour < PAINTS)
        {
            one[i].paint = paint[i + colour];
            continue;
        }
        for (k = 0; k < 3; k++)
        {
            float d = hue - k * 2;

            d = d < 0 ? -d : d;
            d = d > 3 ? 6 - d : d;      /* how far it is from red, green, blue */
            c[k] = d < 1 ? 0.92f : d > 2 ? 0.24f : 0.24f + (2 - d) * 0.68f;
        }
        one[i].paint.r = c[0];
        one[i].paint.g = c[1];
        one[i].paint.b = c[2];
        one[i].paint.shine = shine;
    }
}


/* one more: near the first one, so that they go through each other */
static void more(void)
{
    int i = pots;

    if (i >= MOST)
        return;
    pots++;
    one[i].ax = i ? part(i * 0.37f) * 6.28f : 0.35f;
    one[i].ay = i * 0.9f;
    one[i].sx = i ? (part(i * 0.71f) - 0.5f) * 2.2f : 0;
    one[i].sy = i ? (part(i * 0.43f) - 0.5f) * 2.4f : 0.7f;
    one[i].at.x = i ? (part(0.75f + i * 0.819173f) - 0.5f) * 4.6f : 0;
    one[i].at.y = i ? (part(0.70f + i * 0.671044f) - 0.5f) * 3.2f : 0;
    one[i].at.z = i ? (part(0.45f + i * 0.549700f) - 0.5f) * 2.2f + FAR : FAR;
}


static void note(void)
{
    static const char *const who[] = { "  68030  (S: GPU)", "  GPU  (S: CPU)", "  Mac's CPU  (S: 68030)" };

    demo_note[0] = 0;
    if (pots > 1)
        sprintf(demo_note, "  %d teapots", pots);
    if (gpu <= 0 && crew_size() > 1)
        sprintf(demo_note + strlen(demo_note), "  %d x 68030  (S: GPU)", crew_size());
    else
        strcat(demo_note, who[gpu <= 0 ? 0 : sglIsGPU() ? 1 : 2]);
}


int demo_size(VIEW *v)
{
    if (gpu < 0)
    {
        gpu = sglOpen();
        demo_over = sglClose;
        pot = pot_mesh(FINE_CPU);
        colours();
        more();
        note();
    }
    if (gpu > 0)
        gl_view(v, 38, 1, 100);

    return 1;
}


static void by_gpu(VIEW *v)
{
    static const GLfloat sun[4] = { -0.48f, 0.62f, 0.62f, 0 };
    const PAINT *c;
    int i;

    if (!list)
        list = gl_list(pot_mesh(FINE_GPU), 0);
    glEnable(GL_DEPTH_TEST);
    glLoadIdentity();
    gl_light(0, sun, 1.0f);
    for (i = 0; i < pots; i++)
    {
        c = &one[i].paint;
        gl_material(c->r, c->g, c->b, c->shine, 32);
        glLoadIdentity();
        glTranslatef(one[i].at.x, -one[i].at.y, -one[i].at.z);
        glRotatef(one[i].ax * 57.2958f, 1, 0, 0);
        glRotatef(one[i].ay * 57.2958f, 0, 1, 0);
        glCallList(list);
    }
    sglShow(demo_window);
    demo_shown = 1;
}


/* the one that is in front there */
static int under(const VIEW *v)
{
    float size = (v->w < v->h ? v->w : v->h) * 1.5f, best = 1e9f, x, y, d;
    int i, who = 0;

    for (i = 0; i < pots; i++)
    {
        x = (v->mx - v->w * 0.5f) * one[i].at.z / size - one[i].at.x;
        y = (v->my - v->h * 0.5f) * one[i].at.z / size - one[i].at.y;
        d = x * x + y * y;
        d = d < 4 ? one[i].at.z : 100 + d;      /* not on one: the next to it */
        if (d < best)
        {
            best = d;
            who = i;
        }
    }

    return who;
}


static void by_mouse(VIEW *v)
{
    float step = v->step > 0.004 ? (float)v->step : 0.004f, dx, dy;

    if (!v->down)
        taken = -1;
    else if (taken < 0 || taken >= pots)
        taken = under(v);
    else
    {
        dx = (v->mx - hx) * 0.012f;
        dy = (v->my - hy) * 0.012f;
        one[taken].ay += dx;
        one[taken].ax += dy;
        /* it is left with the speed of the last moments */
        one[taken].sy += (dx / step - one[taken].sy) * 0.4f;
        one[taken].sx += (dy / step - one[taken].sx) * 0.4f;
    }
    hx = v->mx;
    hy = v->my;
}


void demo_draw(VIEW *v)
{
    POSE p;
    int i;

    by_mouse(v);
    for (i = 0; i < pots; i++)
        if (i != taken)
        {
            one[i].ax += one[i].sx * v->step;
            one[i].ay += one[i].sy * v->step;
        }
    if (gpu > 0 && !facets)
    {
        by_gpu(v);
        return;
    }
    s3_begin(v);
    for (i = 0; i < pots; i++)
    {
        pose_turn(&p, one[i].ax, one[i].ay, 0);
        p.at = one[i].at;
        s3_draw(v, pot, &p, &one[i].paint, facets);
    }
    s3_end(v);
}


void demo_key(int key)
{
    int want = pots;

    switch (key)
    {
    case 'a': case 'A':
        want++;
        break;
    case 'r': case 'R':
        want--;
        break;
    case '+':
        want += 50;
        break;
    case '-':
        want -= 50;
        break;
    }
    want = want < 1 ? 1 : want > MOST ? MOST : want;
    while (pots < want)
        more();
    pots = want;
    note();
    if ((key == 'c') || (key == 'C'))
    {
        colour = (colour + 1) % PAINTS;
        colours();
    }
    if ((key == 'f') || (key == 'F'))
        facets = !facets;
    if (((key == 's') || (key == 'S')) && sglOpen())
    {
        gpu = (gpu > 0) ? gl_other(1) : 1;
        note();
    }
}


const int demo_makers = 1 << MAKE_GPU | 1 << MAKE_MAC | 1 << MAKE_68030;

int demo_maker(int who)
{
    if ((who >= 0) && sglOpen())
    {
        gpu = who != MAKE_68030;
        if (gpu)
            gl_maker(who);
        note();
    }

    return (gpu > 0) ? gl_maker(-1) : MAKE_68030;
}
