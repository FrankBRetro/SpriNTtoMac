/*
 * teapot.c - the teapot, turning.  S: drawn by the 68030, each pixel of it, or by the Mac's GPU
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <string.h>
#include "fpu.h"
#include "pot.h"
#include "gltools.h"

const char demo_name[] = "Teapot";
const int demo_w = 340, demo_h = 280, demo_depth = 1, demo_glass = 25;
const char demo_menu[] = "C Other colour|F Facets";
const char demo_help[] = "Hold the mouse button and turn it.|S: GPU, Mac's CPU, 68030|C: colour   F: facets";

#define FINE_CPU 8
#define FINE_GPU 32

static MESH *pot;
static GLuint list;
static int colour, facets, gpu = -1;
static float ax = 0.35f, ay, spin = 0.7f;
static int held, hx, hy;

static const PAINT paint[] =
{
    { 0.86f, 0.42f, 0.18f, 0.75f }, { 0.55f, 0.68f, 0.92f, 0.95f }, { 0.35f, 0.78f, 0.42f, 0.6f },
    { 0.92f, 0.86f, 0.80f, 0.85f }, { 0.80f, 0.30f, 0.62f, 0.7f }
};


static void note(void)
{
    strcpy(demo_note, gpu <= 0 ? "  68030  (S: GPU)" : sglIsGPU() ? "  GPU  (S: CPU)" : "  Mac's CPU  (S: 68030)");
}


int demo_size(VIEW *v)
{
    if (gpu < 0)
    {
        gpu = sglOpen();
        demo_over = sglClose;
        pot = pot_mesh(FINE_CPU);
        note();
    }
    if (gpu > 0)
        gl_view(v, 38, 1, 100);

    return 1;
}


static void by_gpu(VIEW *v)
{
    static const GLfloat sun[4] = { -0.48f, 0.62f, 0.62f, 0 };
    const PAINT *c = &paint[colour];

    if (!list)
        list = gl_list(pot_mesh(FINE_GPU), 0);
    glEnable(GL_DEPTH_TEST);
    gl_material(c->r, c->g, c->b, c->shine, 32);
    glLoadIdentity();
    gl_light(0, sun, 1.0f);
    glTranslatef(0, 0, -10.2f);
    glRotatef(ax * 57.2958f, 1, 0, 0);
    glRotatef(ay * 57.2958f, 0, 1, 0);
    glCallList(list);
    sglShow(demo_window);
    demo_shown = 1;
}


void demo_draw(VIEW *v)
{
    POSE p;

    if (v->down && held)
    {
        ay += (v->mx - hx) * 0.012f;
        ax += (v->my - hy) * 0.012f;
    }
    else if (!v->down)
        ay += spin * v->step;
    held = v->down;
    hx = v->mx;
    hy = v->my;

    if (gpu > 0 && !facets)
    {
        by_gpu(v);
        return;
    }
    s3_begin(v);
    pose_turn(&p, ax, ay, 0);
    p.at.x = 0;
    p.at.y = 0;
    p.at.z = 10.2f;
    s3_draw(v, pot, &p, &paint[colour], facets);
}


void demo_key(int key)
{
    if ((key == 'c') || (key == 'C'))
        colour = (colour + 1) % (sizeof(paint) / sizeof(paint[0]));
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
