/*
 * planet.c - a world with seas, clouds and a moon; one sees the desktop between the stars
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdlib.h>
#include "fpu.h"
#include "gltools.h"

const char demo_name[] = "Planet";
const int demo_w = 400, demo_h = 340, demo_depth = 0, demo_glass = 40;
const char demo_menu[] = "";
const char demo_help[] = "Hold the mouse button and turn it.|S: by the GPU or the Mac's processor";

#define PI  3.14159265f
#define MW  512
#define MH  256
#define STARS 1200

static GLuint ball, stars, ring, map, clouds, moon;
static float ax = 18, ay;
static int held, hx, hy, frames;


static void sphere(int u, int v)
{
    int i, k, j;

    for (k = 0; k < v; k++)
    {
        glBegin(GL_TRIANGLE_STRIP);
        for (i = 0; i <= u; i++)
            for (j = 0; j < 2; j++)
            {
                float a = i * 2 * PI / u, b = (k + j) * PI / v, x = sinf(b) * cosf(a), y = cosf(b), z = -sinf(b) * sinf(a);

                glNormal3f(x, y, z);
                glTexCoord2f((float)i / u, (float)(k + j) / v);
                glVertex3f(x, y, z);
            }
        glEnd();
    }
}


static float mix(float a, float b, float t)
{
    t = t < 0 ? 0 : t > 1 ? 1 : t;

    return a + (b - a) * t;
}


static void textures(void)
{
    unsigned char *p = malloc(MW * MH * 4L), *d;
    GLuint t[3];
    int x, y;

    if (!p)
        return;
    glGenTextures(3, t);
    map = t[0];
    clouds = t[1];
    moon = t[2];

    for (y = 0, d = p; y < MH; y++)
        for (x = 0; x < MW; x++)
        {
            float h = gl_cloud(x * 8.0f / MW, y * 4.0f / MH, 8, 5, 6), n = gl_noise(x * 32.0f / MW, y * 16.0f / MH, 32, 77);
            float cold = fabsf(y - MH / 2.0f) / (MH / 2.0f) + (n - 0.5f) * 0.12f, k = (h - 0.52f) * 9, r, g, b;

            if (h < 0.52f)
            {
                r = mix(0.10f, 0.02f, (0.52f - h) * 7);
                g = mix(0.38f, 0.12f, (0.52f - h) * 7);
                b = mix(0.58f, 0.34f, (0.52f - h) * 7);
            }
            else
            {
                float dry = 1 - fabsf(cold - 0.28f) * 6;

                r = mix(mix(0.16f, 0.66f, dry), 0.48f, k - 0.5f);
                g = mix(mix(0.40f, 0.56f, dry), 0.42f, k - 0.5f);
                b = mix(mix(0.14f, 0.32f, dry), 0.36f, k - 0.5f);
            }
            k = (cold - 0.80f) * 12;
            r = mix(r, 0.94f, k);
            g = mix(g, 0.96f, k);
            b = mix(b, 0.98f, k);
            *d++ = (unsigned char)(r * 255);
            *d++ = (unsigned char)(g * 255);
            *d++ = (unsigned char)(b * 255);
        }
    glBindTexture(GL_TEXTURE_2D, map);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, MW, MH, 0, GL_RGB, GL_UNSIGNED_BYTE, p);

    for (y = 0, d = p; y < MH; y++)
        for (x = 0; x < MW; x++)
        {
            float bend = gl_noise(x * 6.0f / MW, y * 3.0f / MH, 6, 50) * 1.4f;
            float h = gl_cloud(x * 8.0f / MW + bend, y * 9.0f / MH + bend * 0.5f, 8, 200, 5);

            *d++ = 255;
            *d++ = 255;
            *d++ = 255;
            *d++ = (unsigned char)(255 * mix(0, 0.95f, (h - 0.50f) * 5));
        }
    glBindTexture(GL_TEXTURE_2D, clouds);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, MW, MH, 0, GL_RGBA, GL_UNSIGNED_BYTE, p);

    for (y = 0, d = p; y < MH / 2; y++)
        for (x = 0; x < MW / 2; x++)
        {
            float h = gl_cloud(x * 32.0f / MW, y * 16.0f / MH, 8, 300, 5);

            h = 0.35f + 0.6f * h;
            *d++ = (unsigned char)(255 * h);
            *d++ = (unsigned char)(250 * h);
            *d++ = (unsigned char)(240 * h);
        }
    glBindTexture(GL_TEXTURE_2D, moon);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, MW / 2, MH / 2, 0, GL_RGB, GL_UNSIGNED_BYTE, p);
    free(p);
}


static void make(void)
{
    int i;

    ball = glGenLists(3);
    stars = ball + 1;
    ring = ball + 2;
    glNewList(ball, GL_COMPILE);
    sphere(96, 48);
    glEndList();

    glNewList(stars, GL_COMPILE);
    glBegin(GL_POINTS);
    for (i = 0; i < STARS; i++)
    {
        float a = rand() % 6283 / 1000.0f, y = rand() % 2001 / 1000.0f - 1, r = sqrtf(1 - y * y), k = 0.3f + rand() % 70 / 100.0f;

        glColor3f(k, k * (0.8f + rand() % 20 / 100.0f), k * (0.85f + rand() % 15 / 100.0f));
        glVertex3f(r * cosf(a) * 60, y * 60, r * sinf(a) * 60);
    }
    glEnd();
    glEndList();

    /* the air: brightest where it meets the planet, nothing outside */
    glNewList(ring, GL_COMPILE);
    glBegin(GL_QUAD_STRIP);
    for (i = 0; i <= 96; i++)
    {
        float a = i * 2 * PI / 96;

        glColor4f(0.35f, 0.62f, 1, 0.75f);
        glVertex3f(0.985f * cosf(a), 0.985f * sinf(a), 0);
        glColor4f(0.2f, 0.45f, 1, 0);
        glVertex3f(1.12f * cosf(a), 1.12f * sinf(a), 0);
    }
    glEnd();
    glEndList();
    textures();
}


int demo_size(VIEW *v)
{
    if (!ball)
    {
        if (!gl_begin())
            return 0;
        make();
    }
    gl_view(v, 40, 0.5, 200);

    return 1;
}


void demo_draw(VIEW *v)
{
    static const GLfloat sun[4] = { -0.85f, 0.35f, 0.55f, 0 }, night[4] = { 0.03f, 0.03f, 0.05f, 1 };
    float t = v->time, far = 3.9f, k;

    if (v->down && held)
    {
        ay += (v->mx - hx) * 0.5f;
        ax += (v->my - hy) * 0.5f;
    }
    held = v->down;
    hx = v->mx;
    hy = v->my;

    glEnable(GL_DEPTH_TEST);
    glLoadIdentity();
    glPushMatrix();
    glRotatef(ax * 0.3f, 1, 0, 0);
    glRotatef(ay * 0.3f + t * 0.4f, 0, 1, 0);
    glDisable(GL_LIGHTING);
    glDepthMask(0);
    glPointSize(1.6f);
    glCallList(stars);
    glDepthMask(1);
    glPopMatrix();

    gl_light(0, sun, 1.25f);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, night);
    glEnable(GL_CULL_FACE);
    glTranslatef(0, 0, -far);

    glPushMatrix();
    glRotatef(ax, 1, 0, 0);
    glRotatef(ay, 0, 1, 0);
    glEnable(GL_TEXTURE_2D);

    glPushMatrix();
    glRotatef(23, 0, 0, 1);
    glRotatef(t * 7, 0, 1, 0);
    gl_material(1, 1, 1, 0.22f, 18);
    glBindTexture(GL_TEXTURE_2D, map);
    glCallList(ball);
    glRotatef(t * 2.2f, 0, 1, 0);
    k = 1.018f;
    glScalef(k, k, k);
    gl_material(1, 1, 1, 0, 1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, clouds);
    glCallList(ball);
    glDisable(GL_BLEND);
    glPopMatrix();

    /* the moon */
    glPushMatrix();
    glRotatef(-8, 1, 0, 0);
    glRotatef(t * 16, 0, 1, 0);
    glTranslatef(1.75f, 0, 0);
    glScalef(0.17f, 0.17f, 0.17f);
    glBindTexture(GL_TEXTURE_2D, moon);
    glCallList(ball);
    glPopMatrix();
    glPopMatrix();

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(0);
    /* as large as the edge of the ball looks from here */
    k = far / sqrtf(far * far - 1);
    glScalef(k, k, k);
    glCallList(ring);
    glDepthMask(1);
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
