/*
 * teapots.c - hundreds of teapots, each one turning by itself: triangles for the GPU
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "fpu.h"
#include "pot.h"
#include "gltools.h"

const char demo_name[] = "Teapots";
const int demo_w = 480, demo_h = 340, demo_depth = 0, demo_glass = 25;
const char demo_menu[] = "+ More of them|- Fewer of them";
const char demo_help[] = "+ and -: more or fewer of them|S: by the GPU or the Mac's processor";

static GLuint list;
static int side, frames;


int demo_size(VIEW *v)
{
    if (!list)
    {
        if (!gl_begin())
            return 0;
        side = sglIsGPU() ? 8 : 3;
        list = gl_list(pot_mesh(sglIsGPU() ? 14 : 6), 1);
    }
    gl_view(v, 50, 1, 200);

    return 1;
}


void demo_draw(VIEW *v)
{
    static const GLfloat sun[4] = { -0.5f, 0.7f, 0.6f, 0 };
    float t = v->time, step = 7, mid = (side - 1) * step / 2, far = side * step * 0.62f + 9;
    int x, y, z;

    glEnable(GL_DEPTH_TEST);
    glLoadIdentity();
    gl_light(0, sun, 1);
    glTranslatef(0, 0, -far);
    glRotatef(20 * sin(t * 0.21), 1, 0, 0);
    glRotatef(t * 9, 0, 1, 0);
    for (z = 0; z < side; z++)
        for (y = 0; y < side; y++)
            for (x = 0; x < side; x++)
            {
                float a = (float)x / side, b = (float)y / side, c = (float)z / side;

                gl_material(0.25f + 0.7f * a, 0.25f + 0.65f * b, 0.95f - 0.7f * c, 0.7f, 40);
                glPushMatrix();
                glTranslatef(x * step - mid, (y * step - mid) * 0.7f, z * step - mid);
                glRotatef(t * (30 + ((x * 7 + y * 5 + z * 3) & 15) * 4) + x * 40 + z * 70, 0, 1, 0);
                glRotatef(14 * sin(t + x + y), 0, 0, 1);
                glCallList(list);
                glPopMatrix();
            }
    sglShow(demo_window);
    demo_shown = 1;
    if (frames++ % 30 == 2)
        gl_note();
}


void demo_key(int key)
{
    if ((key == '+') && (side < 12))
        side++;
    if ((key == '-') && (side > 1))
        side--;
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
