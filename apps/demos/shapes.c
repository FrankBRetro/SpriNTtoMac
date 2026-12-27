/*
 * shapes.c - five bodies that turn and go round each other
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "fpu.h"
#include "soft3d.h"
#include "gltools.h"
#include <string.h>

const char demo_name[] = "Shapes";
const int demo_w = 380, demo_h = 300, demo_depth = 1, demo_glass = 25;
const char demo_menu[] = "";
const char demo_help[] = "S: by the GPU, the Mac's CPU,|or the 68030, each pixel of it";

#define PI 3.14159265f
#define BODIES 5
static MESH *body[BODIES];
static GLuint list[BODIES];
static int gpu = -1;


static void torus(float u, float v, VEC *p)
{
    float a = u * 2 * PI, b = v * 2 * PI, r = 0.75f + 0.3f * cosf(b);

    p->x = r * cosf(a);
    p->y = r * sinf(a);
    p->z = 0.3f * sinf(b);
}


/* a line that is tied: twice round one way and three times the other */
static void middle(float t, VEC *p)
{
    float r = 0.62f + 0.27f * cosf(3 * t);

    p->x = r * cosf(2 * t);
    p->y = r * sinf(2 * t);
    p->z = 0.36f * sinf(3 * t);
}


static void knot(float u, float v, VEC *p)
{
    float t = u * 2 * PI, b = v * 2 * PI, l;
    VEC c, d, n, s;

    middle(t, &c);
    middle(t + 0.01f, &d);
    d.x -= c.x; d.y -= c.y; d.z -= c.z;
    l = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    d.x /= l; d.y /= l; d.z /= l;
    /* two directions across the line */
    n.x = c.x; n.y = c.y; n.z = 0;
    l = n.x * d.x + n.y * d.y + n.z * d.z;
    n.x -= d.x * l; n.y -= d.y * l; n.z -= d.z * l;
    l = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
    n.x /= l; n.y /= l; n.z /= l;
    s.x = d.y * n.z - d.z * n.y;
    s.y = d.z * n.x - d.x * n.z;
    s.z = d.x * n.y - d.y * n.x;
    p->x = c.x + 0.15f * (n.x * cosf(b) + s.x * sinf(b));
    p->y = c.y + 0.15f * (n.y * cosf(b) + s.y * sinf(b));
    p->z = c.z + 0.15f * (n.z * cosf(b) + s.z * sinf(b));
}


static MESH *cube(void)
{
    static const signed char side[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
    MESH *m = mesh_new(8, 12);
    int i;

    for (i = 0; i < 8; i++)
    {
        m->p[i].x = i & 1 ? 0.62f : -0.62f;
        m->p[i].y = i & 2 ? 0.62f : -0.62f;
        m->p[i].z = i & 4 ? 0.62f : -0.62f;
    }
    for (i = 0; i < 6; i++)
    {
        m->f[i * 2][0] = m->f[i * 2 + 1][0] = side[i][0];
        m->f[i * 2][1] = side[i][1];
        m->f[i * 2][2] = m->f[i * 2 + 1][1] = side[i][2];
        m->f[i * 2 + 1][2] = side[i][3];
    }
    return m;
}


/* twenty triangles */
static MESH *ico(void)
{
    static const signed char f[20][3] =
    {
        { 0, 11, 5 }, { 0, 5, 1 }, { 0, 1, 7 }, { 0, 7, 10 }, { 0, 10, 11 }, { 1, 5, 9 }, { 5, 11, 4 },
        { 11, 10, 2 }, { 10, 7, 6 }, { 7, 1, 8 }, { 3, 9, 4 }, { 3, 4, 2 }, { 3, 2, 6 }, { 3, 6, 8 },
        { 3, 8, 9 }, { 4, 9, 5 }, { 2, 4, 11 }, { 6, 2, 10 }, { 8, 6, 7 }, { 9, 8, 1 }
    };
    float a = 0.52f, b = a * 1.618034f;
    const float p[12][3] =
    {
        { -a, b, 0 }, { a, b, 0 }, { -a, -b, 0 }, { a, -b, 0 }, { 0, -a, b }, { 0, a, b },
        { 0, -a, -b }, { 0, a, -b }, { b, 0, -a }, { b, 0, a }, { -b, 0, -a }, { -b, 0, a }
    };
    MESH *m = mesh_new(12, 20);
    int i, k;

    for (i = 0; i < 12; i++)
    {
        m->p[i].x = p[i][0];
        m->p[i].y = p[i][1];
        m->p[i].z = p[i][2];
    }
    for (i = 0; i < 20; i++)
        for (k = 0; k < 3; k++)
            m->f[i][k] = f[i][k];
    return m;
}


static void ball(float u, float v, VEC *p)
{
    float a = u * 2 * PI, b = v * PI;

    p->x = 0.72f * sinf(b) * cosf(a);
    p->y = 0.72f * cosf(b);
    p->z = 0.72f * sinf(b) * sinf(a);
}


static void note(void)
{
    strcpy(demo_note, gpu <= 0 ? "  68030  (S: GPU)" : sglIsGPU() ? "  GPU  (S: CPU)" : "  Mac's CPU  (S: 68030)");
}


int demo_size(VIEW *v)
{
    if (!body[0])
    {
        gpu = sglOpen();
        demo_over = sglClose;
        note();
        body[0] = mesh_grid(96, 12, knot);
        body[1] = cube();
        body[2] = mesh_grid(40, 18, torus);
        body[3] = ico();
        body[4] = mesh_grid(28, 16, ball);
    }
    if (gpu > 0)
        gl_view(v, 38, 1, 100);

    return 1;
}


void demo_draw(VIEW *v)
{
    static const PAINT paint[BODIES] =
    {
        { 0.95f, 0.72f, 0.20f, 0.9f }, { 0.88f, 0.25f, 0.22f, 0.7f }, { 0.25f, 0.55f, 0.95f, 0.8f },
        { 0.35f, 0.80f, 0.40f, 0.7f }, { 0.75f, 0.45f, 0.90f, 0.9f }
    };
    float t = v->time, a;
    POSE p;
    int i;

    static const GLfloat sun[4] = { -0.48f, 0.62f, 0.62f, 0 };

    if (gpu > 0)
    {
        glEnable(GL_DEPTH_TEST);
        glLoadIdentity();
        gl_light(0, sun, 1);
        glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, 1);
    }
    else
        s3_begin(v);
    for (i = 0; i < BODIES; i++)
    {
        pose_turn(&p, t * (0.7f + 0.13f * i), t * (0.9f - 0.11f * i), t * 0.3f);
        if (i == 0)                     /* the knot is in the middle */
        {
            p.at.x = p.at.y = 0;
            p.at.z = 6.4f;
        }
        else
        {
            a = t * 0.6f + (i - 1) * PI / 2;
            p.at.x = 2.0f * cosf(a);
            p.at.y = 0.55f * sinf(t * 0.8f + i);
            p.at.z = 6.6f + 1.7f * sinf(a);
        }
        if (gpu <= 0)
        {
            s3_draw(v, body[i], &p, &paint[i], (i == 1) || (i == 3));
            continue;
        }
        if (!list[i])                   /* the round ones finer than the 68030 likes them */
            list[i] = (i == 1) || (i == 3) ? gl_facets(body[i])
                : gl_list(i == 0 ? mesh_grid(400, 40, knot) : i == 2 ? mesh_grid(128, 48, torus) : mesh_grid(96, 48, ball), 1);
        glPushMatrix();
        glTranslatef(p.at.x, -p.at.y, -p.at.z);
        glRotatef(t * (0.9f - 0.11f * i) * 57.2958f, 0, 1, 0);
        glRotatef(t * (0.7f + 0.13f * i) * 57.2958f, 1, 0, 0);
        glRotatef(t * 0.3f * 57.2958f, 0, 0, 1);
        gl_material(paint[i].r, paint[i].g, paint[i].b, paint[i].shine, 32);
        glCallList(list[i]);
        glPopMatrix();
    }
    if (gpu > 0)
    {
        sglShow(demo_window);
        demo_shown = 1;
    }
    else
        s3_end(v);
}


void demo_key(int key)
{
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
