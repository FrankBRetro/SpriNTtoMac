/*
 * teapots.c - hundreds of teapots, each one turning by itself: triangles for the GPU
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdio.h>
#include "fpu.h"
#include "pot.h"
#include "gltools.h"

const char demo_name[] = "Teapots";
const int demo_w = 480, demo_h = 340, demo_depth = 0, demo_glass = 25;
const char demo_menu[] = "A Add a teapot|R Remove one|+ Add 50|- Remove 50";
const char demo_help[] = "A and R: one more, one less|+ and -: 50 more, 50 less|S: by the GPU or the Mac's processor";

#define ACROSS  15                      /* places in each direction */
#define STEP    7.0f
#define PLACES  (ACROSS * ACROSS * ACROSS)

/* the places, from the middle to the outside: whoever is added comes outside */
static struct { signed char x, y, z; } place[PLACES];
static float grown[PLACES];             /* 0 to 1: a new one is small at first */
static GLuint list;
static int pots, frames;
static float away;                      /* how far the camera is: it follows slowly */


static int apart(int x, int y, int z)
{
    x -= ACROSS / 2;
    y -= ACROSS / 2;
    z -= ACROSS / 2;

    return x * x + y * y + z * z;
}


static void places(void)
{
    int x, y, z, d, n = 0;

    for (d = 0; n < PLACES; d++)
        for (z = 0; z < ACROSS; z++)
            for (y = 0; y < ACROSS; y++)
                for (x = 0; x < ACROSS; x++)
                    if (apart(x, y, z) == d)
                    {
                        place[n].x = x;
                        place[n].y = y;
                        place[n].z = z;
                        n++;
                    }
}


/* from where one sees all of them */
static float distance(void)
{
    int n = pots > 0 ? pots - 1 : 0;

    return (float)sqrt((double)apart(place[n].x, place[n].y, place[n].z)) * STEP * 1.75f + 11;
}


int demo_size(VIEW *v)
{
    int i;

    if (!list)
    {
        if (!gl_begin())
            return 0;
        places();
        pots = sglIsGPU() ? 512 : 27;
        for (i = 0; i < pots; i++)
            grown[i] = 1;
        away = distance();
        list = gl_list(pot_mesh(sglIsGPU() ? 14 : 6), 1);
    }
    gl_view(v, 50, 1, 300);

    return 1;
}


void demo_draw(VIEW *v)
{
    static const GLfloat sun[4] = { -0.5f, 0.7f, 0.6f, 0 };
    float t = v->time, step = v->step > 0.1 ? 0.1f : (float)v->step;
    int i;

    glEnable(GL_DEPTH_TEST);
    glLoadIdentity();
    gl_light(0, sun, 1);
    away += (distance() - away) * step * 4;
    glTranslatef(0, 0, -away);
    glRotatef(20 * sin(t * 0.21), 1, 0, 0);
    glRotatef(t * 9, 0, 1, 0);
    for (i = 0; i < PLACES; i++)
    {
        int x = place[i].x, y = place[i].y, z = place[i].z;
        float a = (float)x / ACROSS, b = (float)y / ACROSS, c = (float)z / ACROSS;

        if (i < pots)
            grown[i] = grown[i] + step * 3 > 1 ? 1 : grown[i] + step * 3;
        else if (grown[i] <= 0)
            break;                      /* nobody is behind this one */
        else
            grown[i] -= step * 4;
        if (grown[i] <= 0)
            continue;
        gl_material(0.25f + 0.7f * a, 0.25f + 0.65f * b, 0.95f - 0.7f * c, 0.7f, 40);
        glPushMatrix();
        glTranslatef((x - ACROSS / 2) * STEP, (y - ACROSS / 2) * STEP * 0.7f, (z - ACROSS / 2) * STEP);
        glRotatef(t * (30 + ((x * 7 + y * 5 + z * 3) & 15) * 4) + x * 40 + z * 70, 0, 1, 0);
        glRotatef(14 * sin(t + x + y), 0, 0, 1);
        if (grown[i] < 1)
            glScalef(grown[i], grown[i], grown[i]);
        glCallList(list);
        glPopMatrix();
    }
    sglShow(demo_window);
    demo_shown = 1;
    if (frames++ % 30 == 2)
    {
        sprintf(demo_note, "  %d teapot%s, %s", pots, pots == 1 ? "" : "s", gl_who());
    }
}


void demo_key(int key)
{
    int was = pots;

    switch (key)
    {
    case 'a': case 'A':
        pots++;
        break;
    case 'r': case 'R':
        pots--;
        break;
    case '+':
        pots = pots == 1 ? 50 : pots + 50;
        break;
    case '-':
        pots -= 50;
        break;
    case 's': case 'S':
        gl_other(0);
        break;
    }
    pots = pots < 1 ? 1 : pots > PLACES ? PLACES : pots;
    frames = pots == was ? 0 : 2;       /* the number at once */
}

const int demo_makers = 1 << MAKE_GPU | 1 << MAKE_MAC;

int demo_maker(int who)
{
    if (who >= 0)
        frames = 0;
    return gl_maker(who);
}
