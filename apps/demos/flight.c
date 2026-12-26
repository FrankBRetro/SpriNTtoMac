/*
 * flight.c - over mountains and lochs that never end
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdlib.h>
#include "fpu.h"
#include "gltools.h"

const char demo_name[] = "Flight";
const int demo_w = 480, demo_h = 320, demo_depth = 0, demo_glass = -1;
const char demo_menu[] = "";
const char demo_help[] = "The mouse steers, its button is faster.|S: by the GPU or the Mac's processor";

#define LAND    160                     /* so many squares by so many; it repeats after that */
#define SIZE    96.0f                   /* how long that is */
#define WATER   0.0f
#define SKIN    256                     /* the texture */
#define LOOK    150.0f                  /* how far one sees */

static float height[LAND][LAND];
static GLuint land, skin, water;
static float px, pz, py = 8, dir, bank;
static int frames;


static float up(int x, int z)
{
    return height[(z + LAND) % LAND][(x + LAND) % LAND];
}


/* how high is it there? */
static float ground(float x, float z)
{
    float gx = x * LAND / SIZE, gz = z * LAND / SIZE, fx, fz, a, b;
    int ix = (int)floorf(gx), iz = (int)floorf(gz);

    fx = gx - ix;
    fz = gz - iz;
    ix = ((ix % LAND) + LAND) % LAND;
    iz = ((iz % LAND) + LAND) % LAND;
    a = up(ix, iz) + (up(ix + 1, iz) - up(ix, iz)) * fx;
    b = up(ix, iz + 1) + (up(ix + 1, iz + 1) - up(ix, iz + 1)) * fx;

    return a + (b - a) * fz;
}


static void corner(int x, int z)
{
    float h = up(x, z), s = SIZE / LAND, nx = up(x - 1, z) - up(x + 1, z), nz = up(x, z - 1) - up(x, z + 1), ny = 2 * s, l, k, r, g, b;

    l = sqrtf(nx * nx + ny * ny + nz * nz);
    ny /= l;
    /* sand, grass, heather, rock, snow; what is steep is rock */
    if (h < 0.35f)
        r = 0.76f, g = 0.70f, b = 0.50f;
    else if (h < 4.5f)
        r = 0.27f, g = 0.46f, b = 0.18f;
    else if (h < 8)
        r = 0.42f, g = 0.36f, b = 0.30f;
    else
        r = 0.93f, g = 0.94f, b = 0.97f;
    k = (0.80f - ny) * 5;
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    if (h < 0.35f)
        k = 0;
    glColor3f(r + (0.44f - r) * k, g + (0.41f - g) * k, b + (0.39f - b) * k);
    glNormal3f(nx / l, ny, nz / l);
    glTexCoord2f(x * 20.0f / LAND, z * 20.0f / LAND);
    glVertex3f(x * s, h, z * s);
}


static void make(void)
{
    unsigned char *p = malloc(SKIN * SKIN * 3L), *d = p;
    float a, b;
    int x, z;

    for (z = 0; z < LAND; z++)
        for (x = 0; x < LAND; x++)
        {
            a = gl_cloud(x * 5.0f / LAND, z * 5.0f / LAND, 5, 7, 5);
            b = gl_noise(x * 3.0f / LAND, z * 3.0f / LAND, 3, 99);
            a = (a - 0.42f) * 22;
            height[z][x] = a > 0 ? a * (0.35f + b * 1.3f) + a * a * 0.12f * b : a * 0.6f;
        }
    land = glGenLists(1);
    glNewList(land, GL_COMPILE);
    for (z = 0; z < LAND; z++)
    {
        glBegin(GL_TRIANGLE_STRIP);
        for (x = 0; x <= LAND; x++)
        {
            corner(x, z);
            corner(x, z + 1);
        }
        glEnd();
    }
    glEndList();

    water = glGenLists(1);
    glNewList(water, GL_COMPILE);
    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    glVertex3f(0, WATER, 0);
    glVertex3f(0, WATER, SIZE);
    glVertex3f(SIZE, WATER, SIZE);
    glVertex3f(SIZE, WATER, 0);
    glEnd();
    glEndList();

    glGenTextures(1, &skin);
    if (p)
    {
        for (z = 0; z < SKIN; z++)
            for (x = 0; x < SKIN; x++)
            {
                a = 0.62f + 0.38f * gl_cloud(x * 16.0f / SKIN, z * 16.0f / SKIN, 16, 31, 3);
                *d++ = (unsigned char)(a * 255);
                *d++ = (unsigned char)(a * 255);
                *d++ = (unsigned char)(a * 250);
            }
        glBindTexture(GL_TEXTURE_2D, skin);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, SKIN, SKIN, 0, GL_RGB, GL_UNSIGNED_BYTE, p);
        free(p);
    }
}


int demo_size(VIEW *v)
{
    if (!land)
    {
        if (!gl_begin())
            return 0;
        make();
    }
    gl_view(v, 60, 0.3, LOOK * 1.3);

    return 1;
}


void demo_draw(VIEW *v)
{
    static const GLfloat sun[4] = { -0.5f, 0.6f, 0.45f, 0 }, light[4] = { 1.0f, 0.95f, 0.85f, 1 };
    static const GLfloat dusk[4] = { 0.42f, 0.45f, 0.55f, 1 }, sky[4] = { 0.62f, 0.74f, 0.88f, 1 }, no[4] = { 0, 0, 0, 1 };
    float speed = v->down ? 22 : 9, turn = 0, want, s, c;
    int x, z, fx, fz;

    if (v->mx >= 0)
        turn = (v->mx - v->w / 2) * 2.0f / v->w;
    else
        turn = 0.35f * sin(v->time * 0.23);
    bank += (turn - bank) * (v->step < 0.3 ? v->step * 2.5f : 0.7f);
    dir += bank * 0.8f * v->step;
    s = sinf(dir);
    c = cosf(dir);
    px += s * speed * v->step;
    pz -= c * speed * v->step;
    want = ground(px + s * 5, pz - c * 5);
    if (ground(px, pz) > want)
        want = ground(px, pz);
    want = (want < 0 ? 0 : want) + 3.2f;
    py += (want - py) * (v->step < 0.5 ? v->step * 1.4f : 0.7f);
    px -= SIZE * floorf(px / SIZE);
    pz -= SIZE * floorf(pz / SIZE);

    glClearColor(sky[0], sky[1], sky[2], 1);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, LOOK * 0.25f);
    glFogf(GL_FOG_END, LOOK);
    glFogfv(GL_FOG_COLOR, sky);

    glLoadIdentity();
    glRotatef(bank * 28, 0, 0, 1);
    glRotatef(12, 1, 0, 0);
    glRotatef(dir * 57.2958f, 0, 1, 0);
    glLightfv(GL_LIGHT0, GL_POSITION, sun);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, light);
    glLightfv(GL_LIGHT0, GL_SPECULAR, light);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, dusk);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHTING);
    glEnable(GL_COLOR_MATERIAL);
    glTranslatef(-px, -py, -pz);

    glMaterialfv(GL_FRONT, GL_SPECULAR, no);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, skin);
    for (z = -2; z <= 2; z++)
        for (x = -2; x <= 2; x++)
        {
            /* only what is in front of us */
            float mx = (x + 0.5f) * SIZE - px, mz = (z + 0.5f) * SIZE - pz;

            if ((mx * s - mz * c < -SIZE * 0.75f) || (mx * mx + mz * mz > (LOOK + SIZE * 0.71f) * (LOOK + SIZE * 0.71f)))
                continue;
            glPushMatrix();
            glTranslatef(x * SIZE, 0, z * SIZE);
            glCallList(land);
            glPopMatrix();
        }
    glDisable(GL_TEXTURE_2D);

    /* the water: one sees the ground where it is not deep */
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glMaterialfv(GL_FRONT, GL_SPECULAR, light);
    glMaterialf(GL_FRONT, GL_SHININESS, 60);
    glColor4f(0.10f, 0.28f, 0.42f, 0.78f);
    fx = 2;
    fz = 2;
    for (z = -fz; z <= fz; z++)
        for (x = -fx; x <= fx; x++)
        {
            glPushMatrix();
            glTranslatef(x * SIZE, 0.05f * sin(v->time), z * SIZE);
            glCallList(water);
            glPopMatrix();
        }
    glDisable(GL_BLEND);
    sglShow(demo_window);
    demo_shown = 1;
    if (frames++ % 30 == 2)
        gl_note();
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
