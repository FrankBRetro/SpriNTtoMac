/*
 * body.c - what Stapley looks like, with SprGL: a stapler with eyes
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdlib.h>
#include "../demos/fpu.h"
#include "../sprgl/sprgl.h"
#include "stapley.h"

FPU(ln, "flogn")

#define ACROSS  28
#define DOWN    18
#define YAW     52.0f                   /* he looks out of the picture to the left */

enum { L_BOX, L_BALL, LISTS };          /* a box with round edges; both from -1 to 1 */
static GLuint list;


static float power(float x, float e)
{
    float a = fabsf(x);

    if (a < 1e-5f)
        return 0;
    a = expf(e * (float)ln(a));

    return x < 0 ? -a : a;
}


/* e: 1 is a ball, near 0 a box */
static void corner(int i, int k, float e)
{
    float u = i * 2 * (float)M_PI / ACROSS, v = (k - DOWN / 2.0f) * (float)M_PI / DOWN;
    float cu = cosf(u), su = sinf(u), cv = cosf(v), sv = sinf(v);

    if (k == 0 || k == DOWN)
        cv = 0;
    glNormal3f(power(cv, 2 - e) * power(cu, 2 - e), power(sv, 2 - e), power(cv, 2 - e) * power(su, 2 - e));
    glVertex3f(power(cv, e) * power(cu, e), power(sv, e), power(cv, e) * power(su, e));
}


static void solid(GLuint l, float e)
{
    int i, k;

    glNewList(l, GL_COMPILE);
    glBegin(GL_QUADS);
    for (k = 0; k < DOWN; k++)
        for (i = 0; i < ACROSS; i++)
        {
            corner(i, k, e);
            corner(i, k + 1, e);
            corner(i + 1, k + 1, e);
            corner(i + 1, k, e);
        }
    glEnd();
    glEndList();
}


int body_begin(void)
{
    if (!sglOpen())
        return 0;
    list = glGenLists(LISTS);
    solid(list + L_BOX, 0.32f);
    solid(list + L_BALL, 1.0f);

    return 1;
}


static void paint(float r, float g, float b, float shine)
{
    GLfloat c[4], s[4];

    c[0] = r;
    c[1] = g;
    c[2] = b;
    c[3] = 1;
    s[0] = s[1] = s[2] = shine;
    s[3] = 1;
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE, c);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, s);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 40);
}


/* one of them, w x h x d, its middle at x, y, z */
static void part(int which, float x, float y, float z, float w, float h, float d)
{
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(w / 2, h / 2, d / 2);
    glCallList(list + which);
    glPopMatrix();
}


static void eye(const BODY *b, float z)
{
    /* where he looks, seen from him: he is turned, and his head may be, too */
    float a = -YAW * (float)M_PI / 180, lx = b->look_x, ly = b->look_y, lz = 1, n, x, y, w;

    n = 1 / sqrtf(lx * lx + ly * ly + 1);
    lx *= n;
    ly *= n;
    lz *= n;
    x = lx * cosf(a) + lz * sinf(a);
    w = -lx * sinf(a) + lz * cosf(a);
    y = ly;
    glPushMatrix();
    glTranslatef(-0.95f, 0.62f, z);
    paint(0.96f, 0.96f, 0.94f, 0.7f);
    part(L_BALL, 0, 0, 0, 0.74f, 0.80f, 0.74f);
    paint(0.05f, 0.05f, 0.08f, 0.9f);
    part(L_BALL, x * 0.235f, y * 0.255f, w * 0.235f, 0.36f, 0.38f, 0.36f);
    if (b->lid > 0.02f)                 /* the lid comes from above, in his colour */
    {
        paint(0.05f, 0.42f, 0.44f, 0.5f);
        glPushMatrix();
        glRotatef(-YAW, 0, 1, 0);
        part(L_BALL, 0, 0.44f - 0.42f * b->lid, 0.03f, 0.84f, 0.84f * b->lid + 0.06f, 0.84f);
        glPopMatrix();
    }
    glPopMatrix();
}


static void staple(const STAPLE *s)
{
    glPushMatrix();
    glTranslatef(s->x, s->y, s->z);
    glRotatef(s->turn, 0.3f, 1, 0.5f);
    paint(0.78f, 0.80f, 0.84f, 0.9f);
    part(L_BOX, 0, 0.12f, 0, 0.44f, 0.06f, 0.06f);
    part(L_BOX, -0.19f, 0, 0, 0.06f, 0.28f, 0.06f);
    part(L_BOX, 0.19f, 0, 0, 0.06f, 0.28f, 0.06f);
    glPopMatrix();
}


/* where the camera is, and the light */
static void scene(int width, int height, int x, int y, int w, int h)
{
    static const GLfloat sun[4] = { -0.45f, 0.75f, 0.6f, 0 }, side[4] = { 0.8f, 0.1f, 0.4f, 0 };
    static const GLfloat white[4] = { 0.95f, 0.95f, 0.92f, 1 }, faint[4] = { 0.18f, 0.2f, 0.26f, 1 };
    static const GLfloat around[4] = { 0.34f, 0.34f, 0.36f, 1 };
    float t = 0.26795f, dot = 2 * t / h, r = w * dot / 2;       /* 30 degrees */

    glViewport(0, 0, width, height);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    /* what is in w x h dots at x, y looks as it would in a window of its own */
    glFrustum(-r - x * dot, r + (width - x - w) * dot, -t - (height - y - h) * dot, t + y * dot, 1, 40);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_NORMALIZE);
    glLightfv(GL_LIGHT0, GL_POSITION, sun);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, white);
    glLightfv(GL_LIGHT0, GL_SPECULAR, white);
    glLightfv((GL_LIGHT0 + 1), GL_POSITION, side);
    glLightfv((GL_LIGHT0 + 1), GL_DIFFUSE, faint);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, around);
    gluLookAt(0, 2.4, 9.0, 0, 0.95, 0, 0, 1, 0);
}


void body_draw(const BODY *b, short window, int width, int height)
{
    float k;
    int i;

    scene(width, height, 0, 0, width, height);

    /* his shadow: smaller when he is in the air */
    k = 1 / (1 + b->up * 0.7f);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(0);
    for (i = 0; i < 5; i++)
    {
        glColor4f(0, 0, 0, 0.09f * k);
        glPushMatrix();
        glTranslatef(0.05f, -0.13f, 0);
        glRotatef(YAW, 0, 1, 0);
        glScalef((1.95f - i * 0.13f) * k, 0.004f, (0.95f - i * 0.11f) * k);
        glCallList(list + L_BALL);
        glPopMatrix();
    }
    glDepthMask(1);
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable((GL_LIGHT0 + 1));

    glTranslatef(0, b->up, 0);
    glRotatef(YAW + b->turn, 0, 1, 0);
    glRotatef(b->lean, 0, 0, 1);
    glScalef(1 + b->squash * 0.35f, 1 - b->squash, 1 + b->squash * 0.35f);

    for (i = 0; i < STAPLES; i++)
        if (b->staple[i].on)
            staple(&b->staple[i]);

    /* what stands on the desk */
    paint(0.13f, 0.14f, 0.17f, 0.25f);
    part(L_BOX, 0, 0, 0, 3.5f, 0.24f, 1.06f);
    paint(0.70f, 0.72f, 0.76f, 0.9f);
    part(L_BOX, -1.2f, 0.14f, 0, 0.56f, 0.06f, 0.5f);
    paint(0.05f, 0.42f, 0.44f, 0.6f);
    part(L_BOX, 1.42f, 0.36f, 0, 0.5f, 0.72f, 0.92f);

    /* what opens: the staples in their rail, and the head */
    glTranslatef(1.42f, 0.55f, 0);
    glPushMatrix();
    glRotatef(-b->jaw * 0.45f, 0, 0, 1);
    paint(0.62f, 0.64f, 0.69f, 0.95f);
    part(L_BOX, -1.50f, -0.02f, 0, 2.95f, 0.20f, 0.52f);
    glPopMatrix();
    glRotatef(-b->jaw, 0, 0, 1);
    paint(0.07f + 0.85f * b->hot, 0.62f - 0.5f * b->hot, 0.62f - 0.52f * b->hot, 0.8f);
    part(L_BOX, -1.42f, 0.30f, 0, 3.40f, 0.50f, 0.98f);
    paint(0.96f, 0.76f, 0.18f, 0.7f);
    part(L_BOX, -1.10f, 0.50f, 0, 0.9f, 0.18f, 0.72f);
    glTranslatef(-1.45f, 0.05f, 0);
    eye(b, 0.36f);
    eye(b, -0.36f);
    sglShow(window);
}


/* ---- the end of him ---- */

enum { PIECES = 26, SPARKS = 1400, PUFFS = 90 };

typedef struct
{
    float x, y, z, vx, vy, vz;
    float w, h, d, turn, spin, ax, ay;
    float r, g, b;
    int which;
} PIECE;

typedef struct { float x, y, z, vx, vy, vz, life; } SPARK;
typedef struct { float x, y, z, vx, vy, vz, size, grow, late, grey; } PUFF;

static PIECE piece[PIECES];
static SPARK spark[SPARKS];
static PUFF puff[PUFFS];
static float gone;                      /* seconds since then */


/* -1 to 1 */
static float some(void)
{
    return (rand() & 0x3fff) / 8192.0f - 1;
}


static void bit(PIECE *p, int which, float x, float y, float z, float w, float h, float d, float r, float g, float b)
{
    float a = YAW * (float)M_PI / 180, n;

    p->which = which;
    p->x = x * cosf(a) + z * sinf(a);   /* he is turned */
    p->y = y;
    p->z = -x * sinf(a) + z * cosf(a);
    p->w = w;
    p->h = h;
    p->d = d;
    p->r = r;
    p->g = g;
    p->b = b;
    n = 2.6f + 2.4f * fabsf(some());
    p->vx = (p->x * 0.9f + some()) * n;
    p->vy = (p->y * 0.5f + 1.1f + fabsf(some())) * n;
    p->vz = (p->z * 0.6f + some() * 0.8f) * n;
    p->turn = YAW;
    p->spin = some() * 900;
    p->ax = some();
    p->ay = some();
}


void boom_begin(const BODY *b)
{
    int i;
    float a, e, v;
    PIECE *p = piece;

    gone = 0;
    for (i = 0; i < 4; i++)             /* the foot, the rail and the head, in pieces */
        bit(p++, L_BOX, -1.3f + i * 0.87f, 0, 0, 0.86f, 0.24f, 1.06f, 0.13f, 0.14f, 0.17f);
    for (i = 0; i < 3; i++)
        bit(p++, L_BOX, -1.0f + i * 0.9f, 0.6f, 0, 0.9f, 0.2f, 0.52f, 0.62f, 0.64f, 0.69f);
    for (i = 0; i < 6; i++)
        bit(p++, L_BOX, -1.3f + (i / 2) * 1.1f, 1.0f, (i & 1) ? 0.25f : -0.25f, 1.0f, 0.5f, 0.5f, 0.07f, 0.62f, 0.62f);
    bit(p++, L_BOX, 0.3f, 1.3f, 0, 0.9f, 0.18f, 0.72f, 0.96f, 0.76f, 0.18f);
    bit(p++, L_BOX, 1.4f, 0.4f, 0, 0.5f, 0.72f, 0.92f, 0.05f, 0.42f, 0.44f);
    bit(p++, L_BALL, -0.95f, 1.6f, 0.36f, 0.76f, 0.78f, 0.76f, 0.96f, 0.96f, 0.94f);
    bit(p++, L_BALL, -0.95f, 1.6f, -0.36f, 0.76f, 0.78f, 0.76f, 0.96f, 0.96f, 0.94f);
    while (p < piece + PIECES)          /* what he had in him */
        bit(p++, L_BOX, some(), 0.8f, some() * 0.3f, 0.44f, 0.07f, 0.07f, 0.8f, 0.82f, 0.86f);
    for (i = 0; i < PIECES; i++)
        piece[i].y += b->up;

    for (i = 0; i < SPARKS; i++)
    {
        SPARK *s = &spark[i];

        a = some() * (float)M_PI;
        e = some();
        v = 2 + 13 * fabsf(some() * some()) + 3 * fabsf(some());
        s->x = some() * 0.5f;
        s->y = 0.7f + b->up + some() * 0.3f;
        s->z = some() * 0.4f;
        s->vx = cosf(a) * sqrtf(1 - e * e * 0.98f) * v;
        s->vz = sinf(a) * sqrtf(1 - e * e * 0.98f) * v * 0.6f;
        s->vy = e * v + 1.5f;
        s->life = 0.5f + 1.3f * fabsf(some());
    }
    for (i = 0; i < PUFFS; i++)
    {
        PUFF *f = &puff[i];

        a = some() * (float)M_PI;
        v = 0.5f + 3.2f * fabsf(some());
        f->x = cosf(a) * 0.4f;
        f->y = 0.6f + b->up + some() * 0.4f;
        f->z = sinf(a) * 0.3f;
        f->vx = cosf(a) * v;
        f->vy = 0.3f + 1.7f * fabsf(some());
        f->vz = sinf(a) * v * 0.4f;
        f->size = 0.22f + 0.22f * fabsf(some());
        f->grow = 0.25f + 0.45f * fabsf(some());
        f->grey = 0.30f + 0.42f * i / PUFFS;    /* the light ones are in front */
        f->late = 0.25f * fabsf(some());
    }
}


/* a soft one: nothing at the edge */
static void cloud(float x, float y, float z, float size, float r, float g, float b, float a)
{
    int i;

    glBegin(GL_TRIANGLE_FAN);
    glColor4f(r, g, b, a);
    glVertex3f(x, y, z);
    glColor4f(r, g, b, 0);
    for (i = 0; i <= 14; i++)
        glVertex3f(x + cosf(i * (float)M_PI / 7) * size, y + sinf(i * (float)M_PI / 7) * size, z);
    glEnd();
}


int boom_draw(short window, int width, int height, int x, int y, int w, int h, float dt)
{
    float slow = 1 - fminf(dt * 1.6f, 0.5f), t, k;
    int i, n;

    gone += dt;
    scene(width, height, x, y, w, h);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glEnable((GL_LIGHT0 + 1));
    for (i = 0; i < PIECES; i++)
    {
        PIECE *p = &piece[i];

        p->vy -= 9 * dt;
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        p->z += p->vz * dt;
        p->turn += p->spin * dt;
        k = fminf(1, (2.9f - gone) * 1.4f);
        if (k <= 0)
            continue;
        glPushMatrix();
        glTranslatef(p->x, p->y, p->z);
        glRotatef(p->turn, p->ax, p->ay, 0.5f);
        paint(p->r, p->g, p->b, 0.7f);
        part(p->which, 0, 0, 0, p->w * k, p->h * k, p->d * k);
        if (p->which == L_BALL)         /* it still looks at you */
        {
            paint(0.05f, 0.05f, 0.08f, 0.9f);
            part(L_BALL, 0, 0, p->d * 0.32f * k, 0.36f * k, 0.38f * k, 0.36f * k);
        }
        glPopMatrix();
    }

    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(0);
    for (i = 0; i < PUFFS; i++)         /* fire at first, then smoke that goes up */
    {
        PUFF *f = &puff[i];

        t = gone - f->late;
        if (t <= 0)
            continue;
        f->vx *= slow;
        f->vz *= slow;
        f->x += f->vx * dt;
        f->y += f->vy * dt;
        f->z += f->vz * dt;
        k = fmaxf(0, 1 - t * 2.6f);
        cloud(f->x, f->y, f->z, f->size + f->grow * sqrtf(t) * 1.1f, f->grey + (1 - f->grey) * k, f->grey + (0.7f - f->grey) * k, f->grey * 1.04f + (0.1f - f->grey) * k,
              fmaxf(0, fminf(1, (3.0f - t) * 0.45f)) * (0.42f + 0.5f * k));
    }
    for (n = 0; n < 3; n++)             /* the large ones, the others, and those that are nearly out */
    {
        glPointSize(n == 0 ? 7 : n == 1 ? 5 : 3);
        glBegin(GL_POINTS);
        for (i = n; i < SPARKS; i += 3)
        {
            SPARK *s = &spark[i];

            t = gone / s->life;
            if (t >= 1)
                continue;
            s->vy -= 6 * dt;
            s->vx *= slow;
            s->vy *= slow;
            s->vz *= slow;
            s->x += s->vx * dt;
            s->y += s->vy * dt;
            s->z += s->vz * dt;
            glColor4f(1, fmaxf(0.15f, 1 - t * 0.95f), fmaxf(0.05f, 0.85f - t * 2.4f), 1 - t * t);
            glVertex3f(s->x, s->y, s->z);
        }
        glEnd();
    }
    if (gone < 0.22f)                   /* the flash */
    {
        k = 1 - gone / 0.22f;
        cloud(0, 0.8f, 1.2f, 1.2f + gone * 16, 1, 1, 0.92f, k);
        cloud(0, 0.8f, 1.3f, 0.7f + gone * 9, 1, 1, 1, k);
    }
    glDepthMask(1);
    glDisable(GL_BLEND);
    sglShow(window);

    return gone < 3.3f;
}
