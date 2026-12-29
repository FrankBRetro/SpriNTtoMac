/*
 * procs.c - what is running, as a small universe: each process is a body that goes around the
 * one that has started it, and its threads are its moons
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 *
 * How large it is: its memory.  How bright it is and how fast it turns: the processor time it
 * gets.  Sparks go from it to its parent while it calls the kernel.  Needs SpriNT's spr_list().
 */
#include <gem.h>
#include <osbind.h>
#include <mintbind.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fpu.h"
#include "gltools.h"

const char demo_name[] = "Processes";
const int demo_w = 620, demo_h = 420, demo_depth = 0, demo_glass = -1;
const char demo_menu[] = "N Names|A All or the top one's|0 Back to the middle|+ More priority|- Less priority|K End the process...";
const char demo_help[] = "Click on a process: name, memory, time.|Hold the mouse button and turn it all.|Size: memory, light: processor time";

#define PI      3.14159265f
#define MOST    400
#define SPARKS  160

typedef struct
{
    short pid, tgid, ppid;
    char state, cpu;
    unsigned long user, sys, mem;
    char name[16];
    short nice;
    short reserved[3];
} PLIST;

typedef struct
{
    short pid, tgid, up;                /* up: the number of the one that it goes around, or -1 */
    short kids, order;                  /* it is the order-th of those that go around 'up' */
    short nice, cpu, known;
    char name[16];
    unsigned long user, sys, mem;
    float x, y, z;                      /* where it is now */
    float r, reach;                     /* its size; how far its own ones go */
    float hot, kernel;                  /* 0 to 1: its processor time, and the kernel's for it */
    float turn, orbit, grown;
    float red, green, blue;
    float sx, sy, sr;                   /* in the window */
} BODY;

static PLIST list[MOST];
static BODY body[MOST];
static int bodies, chosen = -1, names = 1, held, moved, hx, hy;
static struct { float at; short from; } spark[SPARKS];
static GLuint ball, rough, stars;
static float ax = 24, ay = 20, away = 30, since = 9, went = 1;


static long spr_list(short what, void *buf, short max)
{
    register long ret __asm__("d0");

    __asm__ volatile ("move.w %3,-(%%sp)\n\tmove.l %2,-(%%sp)\n\tmove.w %1,-(%%sp)\n\tmove.w #0x1fe,-(%%sp)\n\ttrap #1\n\tlea 10(%%sp),%%sp"
        : "=r"(ret) : "d"(what), "a"(buf), "d"(max) : "d1", "d2", "a0", "a1", "a2", "memory", "cc");

    return ret;
}


static BODY *of(int pid)
{
    int i;

    for (i = 0; i < bodies; i++)
        if (body[i].pid == pid)
            return &body[i];

    return NULL;
}


/* a colour that stays the same for a name */
static void paint(BODY *b)
{
    unsigned h = 7;
    const char *p;
    float a;

    for (p = b->name; *p; p++)
        h = h * 31 + (unsigned char)*p;
    a = (h % 360) * PI / 180;
    b->red = 0.58f + 0.40f * cosf(a);
    b->green = 0.58f + 0.40f * cosf(a - 2.094f);
    b->blue = 0.58f + 0.40f * cosf(a + 2.094f);
    if (b->pid == 0)                    /* the kernel is the sun */
    {
        b->red = 1;
        b->green = 0.78f;
        b->blue = 0.36f;
    }
}


/* who is there now, and what have they done since the last time? */
static void ask(float seconds)
{
    long n = spr_list(1, list, MOST), i, k;
    BODY *b;

    if (n <= 0)
        return;
    if (n > MOST)
        n = MOST;
    for (i = 0; i < bodies; i++)
        body[i].known = 0;
    for (i = 0; i < n; i++)
    {
        const PLIST *p = &list[i];
        float ms;

        b = of(p->pid);
        if (b && strncmp(b->name, p->name, 15))         /* another one with this number, or it has a new program */
            b->grown = 0;
        if (!b)
        {
            if (bodies == MOST)
                continue;
            b = &body[bodies++];
            memset(b, 0, sizeof(*b));
            b->pid = p->pid;
            b->user = p->user;
            b->sys = p->sys;
            b->turn = (p->pid * 77) % 360;
            b->orbit = p->pid * 2.4f;
        }
        strncpy(b->name, p->name, 15);
        paint(b);
        ms = seconds * 1000;
        b->hot += ((float)(p->user + p->sys - b->user - b->sys) / ms - b->hot) * 0.5f;
        b->kernel += ((float)(p->sys - b->sys) / ms - b->kernel) * 0.5f;
        b->hot = b->hot > 1 ? 1 : b->hot < 0 ? 0 : b->hot;
        b->user = p->user;
        b->sys = p->sys;
        b->mem = p->mem;
        b->nice = p->nice;
        b->cpu = p->cpu;
        b->tgid = p->tgid;
        b->known = 1;
        b->up = p->tgid && (p->tgid != p->pid) ? p->tgid : p->ppid;
    }
    /* those that have ended */
    for (i = k = 0; i < bodies; i++)
    {
        if (!body[i].known)
        {
            if (body[i].pid == chosen)
                chosen = -1;
            continue;
        }
        if (i != k)
            body[k] = body[i];
        k++;
    }
    bodies = k;
    /* numbers of processes into places in the list */
    for (i = 0; i < bodies; i++)
        body[i].kids = 0;
    for (i = 0; i < bodies; i++)
    {
        BODY *up = of(body[i].up);

        if (!up || (up == &body[i]))
            up = body[i].pid ? of(0) : NULL;
        body[i].up = up && (up != &body[i]) ? up - body : -1;
        if (body[i].up >= 0)
            body[i].order = up->kids++;
    }
}


static float cube_root(float x)
{
    float r = 1 + x / 60;
    int i;

    for (i = 0; i < 16; i++)
        r = (2 * r + x / (r * r)) / 3;

    return r;
}


static int is_thread(const BODY *b)
{
    return b->tgid && (b->tgid != b->pid);
}


/* how far its own ones go: from the outside to the inside */
static void sizes(void)
{
    int round, i;

    for (i = 0; i < bodies; i++)
    {
        BODY *b = &body[i];

        b->r = is_thread(b) ? 0.16f : 0.24f + 0.042f * cube_root((float)(b->mem >> 10) + 1);
        if (b->r > 1.5f)
            b->r = 1.5f;
        if (!b->pid)
            b->r = 1.6f;
        b->reach = b->r;
    }
    for (round = 0; round < 6; round++)
        for (i = 0; i < bodies; i++)
        {
            BODY *b = &body[i];

            if (b->up >= 0)
            {
                BODY *up = &body[b->up];
                float want = up->r + 0.55f + b->order * (up->pid ? 0.85f : 1.25f) + b->reach * 1.1f;

                if (up->reach < want)
                    up->reach = want > 22 ? 22 : want;
            }
        }
}


/* where everyone is at this moment */
static void places(float step)
{
    int round, i;

    for (i = 0; i < bodies; i++)
    {
        BODY *b = &body[i];
        float far = b->up >= 0 ? body[b->up].r + 0.55f + b->order * (body[b->up].pid ? 0.85f : 1.25f) + b->reach : 0;

        b->turn += step * (12 + 700 * b->hot);
        b->orbit += step * 1.5f / (1 + 0.55f * far);
        b->grown += (1 - b->grown) * (step * 4 > 1 ? 1 : step * 4);
        if (b->up < 0)
            b->x = b->y = b->z = 0;
    }
    for (round = 0; round < 6; round++)
        for (i = 0; i < bodies; i++)
        {
            BODY *b = &body[i], *up;
            float far, lean;

            if (b->up < 0)
                continue;
            up = &body[b->up];
            far = (up->r + 0.55f + b->order * (up->pid ? 0.85f : 1.25f) + b->reach) * b->grown;
            lean = 0.42f * sinf(b->pid * 1.7f);
            b->x = up->x + far * cosf(b->orbit);
            b->z = up->z + far * sinf(b->orbit);
            b->y = up->y + far * lean * sinf(b->orbit + b->pid);
        }
}


static void globe(GLuint n, int steps)
{
    int i, k;

    glNewList(n, GL_COMPILE);
    for (i = 0; i < steps; i++)
    {
        float a = PI * i / steps - PI / 2, b = PI * (i + 1) / steps - PI / 2;

        glBegin(GL_TRIANGLE_STRIP);
        for (k = 0; k <= 2 * steps; k++)
        {
            float c = PI * k / steps;

            glNormal3f(cosf(b) * cosf(c), sinf(b), cosf(b) * sinf(c));
            glVertex3f(cosf(b) * cosf(c), sinf(b), cosf(b) * sinf(c));
            glNormal3f(cosf(a) * cosf(c), sinf(a), cosf(a) * sinf(c));
            glVertex3f(cosf(a) * cosf(c), sinf(a), cosf(a) * sinf(c));
        }
        glEnd();
    }
    glEndList();
}


static void sky(void)
{
    int i;

    glNewList(stars, GL_COMPILE);
    glBegin(GL_POINTS);
    for (i = 0; i < 1400; i++)
    {
        float a = (rand() & 0x7fff) / 32767.0f * 2 * PI, y = (rand() & 0x7fff) / 16383.5f - 1, r = sqrtf(1 - y * y), k = (rand() & 0x7fff) / 32767.0f;

        glColor4f(0.75f + 0.25f * k, 0.85f, 1.0f - 0.2f * k, 0.12f + 0.75f * k * k * k);
        glVertex3f(140 * r * cosf(a), 140 * y, 140 * r * sinf(a));
    }
    glEnd();
    glEndList();
}


int demo_size(VIEW *v)
{
    if (!ball)
    {
        if (!gl_begin())
            return 0;
        ball = glGenLists(3);
        rough = ball + 1;
        stars = ball + 2;
        sky();
        globe(ball, 18);
        globe(rough, 8);
        ask(1);
    }
    gl_view(v, 42, 0.5, 300);

    return 1;
}


/* a circle for a path */
static void path(const BODY *up, const BODY *b, float far)
{
    float lean = 0.42f * sinf(b->pid * 1.7f);
    int i;

    glBegin(GL_LINE_STRIP);
    for (i = 0; i <= 48; i++)
    {
        float a = 2 * PI * i / 48;

        glVertex3f(up->x + far * cosf(a), up->y + far * lean * sinf(a + b->pid), up->z + far * sinf(a));
    }
    glEnd();
}


static void light_dots(VIEW *v, float t)
{
    int i;

    /* what shines, and the sparks: light on light */
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(0);
    glEnable(SGL_POINT_DISTANCE);
    for (i = 0; i < bodies; i++)
    {
        const BODY *b = &body[i];
        float glow = b->pid ? b->hot : 0.35f + 0.65f * b->hot;

        if (glow < 0.01f)
            continue;
        glPointSize(v->h * 1.3f * b->r * b->grown * (4.2f + 0.3f * sinf(t * 5 + i)));
        glColor4f(b->red, b->green, b->blue, 0.20f + 0.70f * glow);
        glBegin(GL_POINTS);
        glVertex3f(b->x, b->y, b->z);
        glEnd();
    }
    glPointSize(v->h * 0.42f);
    glBegin(GL_POINTS);
    for (i = 0; i < SPARKS; i++)
    {
        const BODY *b, *up;
        float a = spark[i].at;

        if (a <= 0 || spark[i].from >= bodies)
            continue;
        b = &body[spark[i].from];
        if (b->up < 0)
            continue;
        up = &body[b->up];
        glColor4f(0.6f + 0.4f * b->red, 0.6f + 0.4f * b->green, 0.6f + 0.4f * b->blue, 0.9f);
        glVertex3f(b->x + (up->x - b->x) * a, b->y + (up->y - b->y) * a + 0.7f * sinf(a * PI), b->z + (up->z - b->z) * a);
    }
    glEnd();
    glDepthMask(1);
    glDisable(GL_BLEND);
}


/* the same way through the matrices as the picture goes: where does one see it? */
static void where(VIEW *v)
{
    float cx = cosf(ax * PI / 180), dx = sinf(ax * PI / 180), cy = cosf(ay * PI / 180), dy = sinf(ay * PI / 180);
    float f = v->h / (2 * 0.383864f);
    int i;

    for (i = 0; i < bodies; i++)
    {
        BODY *b = &body[i];
        float x = cy * b->x + dy * b->z, z = -dy * b->x + cy * b->z, y = cx * b->y - dx * z;

        z = dx * b->y + cx * z - away;
        b->sr = 0;
        if (z > -0.6f)
            continue;
        b->sx = v->w / 2.0f - f * x / z;
        b->sy = v->h / 2.0f + f * y / z;
        b->sr = -f * b->r * b->grown / z;
    }
}


static void words(VIEW *v)
{
    short pts[4], d, wx, wy, ww, wh;
    char line[80];
    const BODY *b;
    int i;

    wind_get(demo_window, WF_WORKXYWH, &wx, &wy, &ww, &wh);
    pts[0] = wx;
    pts[1] = wy;
    pts[2] = wx + ww - 1;
    pts[3] = wy + wh - 1;
    graf_mouse(M_OFF, NULL);
    vs_clip(demo_vdi, 1, pts);
    vswr_mode(demo_vdi, MD_TRANS);
    vst_alignment(demo_vdi, 1, 5, &d, &d);
    vst_height(demo_vdi, 6, &d, &d, &d, &d);
    vst_color(demo_vdi, 0);
    if (names)
        for (i = 0; i < bodies; i++)
        {
            b = &body[i];
            if (b->sr <= 0 || (is_thread(b) && b->pid != chosen) || (b->sr < 2.2f && b->pid != chosen))
                continue;
            v_gtext(demo_vdi, wx + (short)b->sx, wy + (short)(b->sy + b->sr + 3), (char *)b->name);
        }
    b = chosen >= 0 ? of(chosen) : NULL;
    vst_alignment(demo_vdi, 0, 5, &d, &d);
    vst_height(demo_vdi, 13, &d, &d, &d, &d);
    if (b)
    {
        sprintf(line, "%s  %s %d  %lu KB  %d%%  %s  processor %d", b->name, is_thread(b) ? "thread" : "process", b->pid, b->mem >> 10,
                (int)(b->hot * 100 + 0.5f), b->nice <= -20 ? "Real time" : b->nice < 0 ? "Display" : b->nice < 20 ? "Normal" : "Low", b->cpu + 1);
        v_gtext(demo_vdi, wx + 8, wy + wh - 22, line);
    }
    graf_mouse(M_ON, NULL);
}


static void click(int x, int y)
{
    float best = 14;
    int i;

    chosen = -1;
    for (i = 0; i < bodies; i++)
    {
        BODY *b = &body[i];
        float dx = b->sx - x, dy = b->sy - y, far;

        if (b->sr <= 0)
            continue;
        far = sqrtf(dx * dx + dy * dy) - b->sr;
        if (far < best)
        {
            best = far;
            chosen = b->pid;
        }
    }
}


void demo_draw(VIEW *v)
{
    static const GLfloat sun[4] = { 0, 0, 0, 1 }, front[4] = { 0.2f, 0.5f, 1, 0 };
    float step = v->step > 0.1 ? 0.1f : (float)v->step, t = v->time, reach = 8, busy = 0;
    int i, threads = 0;

    since += v->step;
    if (since > 0.4f)
    {
        ask(since);
        sizes();
        since = 0;
    }
    if (v->down)
    {
        if (held)
        {
            moved += abs(v->mx - hx) + abs(v->my - hy);
            ay += (v->mx - hx) * 0.4f;
            ax += (v->my - hy) * 0.4f;
            ax = ax > 89 ? 89 : ax < -89 ? -89 : ax;
        }
        else
            moved = 0;
        hx = v->mx;
        hy = v->my;
    }
    else if (held && moved < 4)
        click(hx, hy);
    held = v->down;
    if (!held)
        ay += step * 2.5f;
    places(step);
    for (i = 0; i < bodies; i++)
    {
        float far = sqrtf(body[i].x * body[i].x + body[i].z * body[i].z) + body[i].r;

        reach = far > reach ? far : reach;
        busy += body[i].hot;
        threads += is_thread(&body[i]);
    }
    away += (reach * 2.05f * went + 3 - away) * step * 1.5f;

    glEnable(GL_DEPTH_TEST);
    glLoadIdentity();
    glTranslatef(0, 0, -away);
    glRotatef(ax, 1, 0, 0);
    glRotatef(ay, 0, 1, 0);

    /* stars, and paths */
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(0);
    glDisable(SGL_POINT_DISTANCE);
    glPointSize(1.6f);
    glCallList(stars);
    glDepthMask(1);
    for (i = 0; i < bodies; i++)
    {
        const BODY *b = &body[i], *up;

        if (b->up < 0 || is_thread(b))
            continue;
        up = &body[b->up];
        glColor4f(b->red, b->green, b->blue, b->pid == chosen ? 0.75f : 0.16f);
        path(up, b, (up->r + 0.55f + b->order * (up->pid ? 0.85f : 1.25f) + b->reach) * b->grown);
    }
    glDisable(GL_BLEND);

    gl_light(0, sun, 1.15f);
    glPushMatrix();
    glLoadIdentity();
    gl_light(1, front, 0.40f);
    glPopMatrix();
    for (i = 0; i < bodies; i++)
    {
        const BODY *b = &body[i];
        float k = b->r * b->grown;
        GLfloat own[4];

        own[0] = b->red * (b->pid ? 0.10f + 0.80f * b->hot : 0.95f);
        own[1] = b->green * (b->pid ? 0.10f + 0.80f * b->hot : 0.95f);
        own[2] = b->blue * (b->pid ? 0.10f + 0.80f * b->hot : 0.95f);
        own[3] = 1;
        gl_material(b->red, b->green, b->blue, 0.5f, 30);
        glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, own);
        glPushMatrix();
        glTranslatef(b->x, b->y, b->z);
        glRotatef(b->turn, 0.2f, 1, 0);
        glScalef(k, k, k);
        glCallList(is_thread(b) ? rough : ball);
        glPopMatrix();
    }
    light_dots(v, t);

    for (i = 0; i < SPARKS; i++)
    {
        if (spark[i].at > 0)
        {
            spark[i].at += step * 1.3f;
            if (spark[i].at > 1)
                spark[i].at = 0;
        }
        else if (bodies && ((rand() >> 4) & 255) < 60)
        {
            int k = (rand() >> 3) % bodies;

            if (body[k].up >= 0 && body[k].kernel * 400 > ((rand() >> 4) & 255))
            {
                spark[i].from = k;
                spark[i].at = 0.01f;
            }
        }
    }
    sglShow(demo_window);
    demo_shown = 1;
    where(v);
    words(v);
    sprintf(demo_note, "  %d + %d threads, %d%% busy", bodies - threads, threads, (int)(busy * 100 + 0.5f));
}


void demo_key(int key)
{
    BODY *b = chosen >= 0 ? of(chosen) : NULL;
    char s[120];

    switch (key)
    {
    case 'n': case 'N':
        names = !names;
        break;
    case 'a': case 'A':
        went = went > 0.6f ? 0.42f : 1;
        break;
    case '0':
        ax = 24;
        went = 1;
        chosen = -1;
        break;
    case '+': case '-':
        if (b)
            (void)Prenice(b->pid, key == '+' ? -5 : 5);
        break;
    case 's': case 'S':
        gl_other(0);
        break;
    case 'k': case 'K':
        if (!b)
        {
            form_alert(1, "[1][Click on a process first.][ OK ]");
            break;
        }
        if (is_thread(b))
            b = of(b->tgid);
        if (!b || b->pid == 0 || b->pid == Pgetpid() || !strcmp(b->name, "GEMAES") || !strcmp(b->name, "SCRENMGR"))
        {
            form_alert(1, "[1][The system needs this one.][ OK ]");
            break;
        }
        sprintf(s, "[2][End %s, process %d?|What is not saved there is lost.][ End it | Cancel ]", b->name, b->pid);
        if (form_alert(2, s) == 1)
            (void)Pkill(b->pid, SIGTERM);
        break;
    }
}


const int demo_makers = 1 << MAKE_GPU | 1 << MAKE_MAC;

int demo_maker(int who)
{
    return gl_maker(who);
}
