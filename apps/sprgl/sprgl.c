/*
 * sprgl.c - SprGL, a program's side: see sprgl.h
 *
 * SprGL.  Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * The commands are collected and sent to the Mac together, as each time is a system call.  This is
 * plain C for any compiler that has gem.h and osbind.h.
 */
#include <gem.h>
#include <osbind.h>
#include <math.h>
#ifdef __SPRINT64__                     /* a native program with SpIDE's library */
#define g_x x
#define g_y y
#define g_w w
#define g_h h
#endif
#ifdef __LP64__
#include <string.h>
#include <sprint64.h>
#endif
#include "sprgl.h"
#include "sprglop.h"

#ifdef __LP64__
typedef unsigned int LONGWORD;
#define ADDRESS(p) nv_addr(p)
#else
typedef unsigned long LONGWORD;
#define ADDRESS(p) ((LONGWORD)(p))
#endif

/* the cookie __NF: how a program finds and calls what the Mac's side has */
typedef struct
{
    LONGWORD magic;
    long (*id)(const char *name);
    long (*call)(long id, ...);
} NATFEATS;

#define ROOM 16384L

static NATFEATS *nf;
static long feature, context;
static LONGWORD buffer[ROOM];
static long used;

static long ask[7], answer;
static GLuint textures = 1, lists = 1;

static struct
{
    int on;
    const void *p;
    long stride;
} array[4];                             /* vertices, normals, colours, texture coordinates */


/* ---- the way to the Mac ---- */

#ifdef __LP64__                         /* a native program: SpriNTtoMac's library calls for us */
static long mac(long what, long a, long b, long c, long d, long e)
{
    int32_t v[7] = { (int32_t)what, (int32_t)context, (int32_t)a, (int32_t)b, (int32_t)c, (int32_t)d, (int32_t)e };

    return nv_feature(GL_FEATURE, v, 7);
}


/* the commands go into the machine's memory, highest byte first */
static void flush(void)
{
    static LONGWORD *there;
    long i;

    if (used && context && (there || (there = Mxalloc(sizeof(buffer), 0x23)) != 0))
    {
        for (i = 0; i < used; i++)
            nv_set_long(there + i, (int32_t)buffer[i]);
        mac(GLN_RUN, (long)nv_addr(there), used, 0, 0, 0);
    }
    used = 0;
}

#else

static long find_cookie(void)
{
    LONGWORD *c = *(LONGWORD **)0x5a0L;

    nf = 0;
    for ( ; c && c[0]; c += 2)
        if (c[0] == 0x5f5f4e46UL)       /* __NF */
            nf = (NATFEATS *)c[1];
    if (nf && (nf->magic == 0x20021021UL))
        feature = nf->id("SPRINTTOMAC");

    return 0;
}


static long call_mac(void)
{
    answer = nf->call(feature + GL_FEATURE, ask[0], ask[1], ask[2], ask[3], ask[4], ask[5], ask[6]);

    return 0;
}


static long mac(long what, long a, long b, long c, long d, long e)
{
    ask[0] = what;
    ask[1] = context;
    ask[2] = a;
    ask[3] = b;
    ask[4] = c;
    ask[5] = d;
    ask[6] = e;
    answer = 0;
    Supexec(call_mac);

    return answer;
}


static void flush(void)
{
    if (used && context)
        mac(GLN_RUN, (long)buffer, used, 0, 0, 0);
    used = 0;
}

#endif


/* room for a command with n longs */
static LONGWORD *command(int op, int n)
{
    LONGWORD *p;

    if (used + n + 1 > ROOM)
        flush();
    p = buffer + used;
    used += n + 1;
    *p++ = ((LONGWORD)op << 16) | n;

    return p;
}


static void with_floats(int op, int n, const GLfloat *v)
{
    GLfloat *p = (GLfloat *)command(op, n);

    while (--n >= 0)
        *p++ = *v++;
}


static void with_one(int op, long v)
{
    *command(op, 1) = v;
}


/* a number, then what, then four floats of which n are there */
static void with_what(int op, long number, long what, int n, const GLfloat *v)
{
    LONGWORD *p = command(op, number >= 0 ? 6 : 5);
    GLfloat *f;
    int i;

    if (number >= 0)
        *p++ = number;
    *p++ = what;
    f = (GLfloat *)p;
    for (i = 0; i < 4; i++)
        f[i] = i < n ? v[i] : (GLfloat)0;
}


/* ---- the window ---- */

int sglOpen(void)
{
    int i;

    if (context)
        return 1;
#ifndef __LP64__
    feature = 0;
    Supexec(find_cookie);
    if (!feature)
        return 0;
#endif
    if ((mac(GLN_THERE, 0, 0, 0, 0, 0) < 1))
        return 0;
    used = 0;
    textures = lists = 1;
    for (i = 0; i < 4; i++)
        array[i].on = 0;
    context = mac(GLN_OPEN, 0, 0, 0, 0, 0);

    return context != 0;
}


void sglClose(void)
{
    if (context)
        mac(GLN_CLOSE, 0, 0, 0, 0, 0);
    context = 0;
    used = 0;
}


/* the picture that is there goes into the window */
static void picture(short window, const GRECT *work)
{
    GRECT r;
    long screen = (long)ADDRESS(Logbase());

    wind_update(BEG_UPDATE);
    wind_get(window, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h)
    {
        mac(GLN_COPY, screen, ((long)work->g_x << 16) | (unsigned short)work->g_y,
            ((long)r.g_x << 16) | (unsigned short)r.g_y,
            ((long)(r.g_x + r.g_w - 1) << 16) | (unsigned short)(r.g_y + r.g_h - 1), 0);
        wind_get(window, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    wind_update(END_UPDATE);
}


void sglShow(short window)
{
    GRECT work;

    if (!context)
        return;
    flush();
    wind_get(window, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    if (mac(GLN_SHOW, work.g_w, work.g_h, 0, 0, 0))
        picture(window, &work);
}


int sglScene(short window, int scene, double seconds, double day, int quality, double turn, double look, int by_processor)
{
    static LONGWORD p[9];
    GRECT work;
    int is;

    if (!context)
        return 0;
    wind_get(window, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    p[0] = scene;
    p[1] = work.g_w;
    p[2] = work.g_h;
    p[3] = (LONGWORD)(seconds * 1000);
    p[4] = day < 0 ? -1 : (LONGWORD)(day * 1000);
    p[5] = quality;
    p[6] = (LONGWORD)(turn * 1000);
    p[7] = (LONGWORD)(look * 1000);
    p[8] = by_processor;
#ifdef __LP64__
    {
        static LONGWORD *there;
        int i;

        if (!there && !(there = Mxalloc(sizeof(p), 0x23)))
            return 0;
        for (i = 0; i < 9; i++)
            nv_set_long(there + i, (int32_t)p[i]);
        is = (int)mac(GLN_SCENE, (long)nv_addr(there), 0, 0, 0, 0);
    }
#else
    is = (int)mac(GLN_SCENE, (long)p, 0, 0, 0, 0);
#endif
    if (is > 1)
        picture(window, &work);

    return is;
}


void sglGPU(int on)
{
    if (context)
        mac(GLN_BY, on, 0, 0, 0, 0);
}


int sglIsGPU(void)
{
    return context && mac(GLN_INFO, 0, 0, 0, 0, 0);
}


long sglTriangles(void)
{
    return context ? mac(GLN_INFO, 1, 0, 0, 0, 0) : 0;
}


/* ---- corners ---- */

void glBegin(GLenum mode)
{
    with_one(GLC_BEGIN, mode);
}


void glEnd(void)
{
    command(GLC_END, 0);
}


void glVertex3f(GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat *p = (GLfloat *)command(GLC_VERTEX, 3);

    p[0] = x;
    p[1] = y;
    p[2] = z;
}


void glVertex2f(GLfloat x, GLfloat y)
{
    glVertex3f(x, y, 0);
}


void glVertex3fv(const GLfloat *v)
{
    with_floats(GLC_VERTEX, 3, v);
}


void glNormal3f(GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat *p = (GLfloat *)command(GLC_NORMAL, 3);

    p[0] = x;
    p[1] = y;
    p[2] = z;
}


void glNormal3fv(const GLfloat *v)
{
    with_floats(GLC_NORMAL, 3, v);
}


void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
    GLfloat *p = (GLfloat *)command(GLC_COLOR, 4);

    p[0] = r;
    p[1] = g;
    p[2] = b;
    p[3] = a;
}


void glColor3f(GLfloat r, GLfloat g, GLfloat b)
{
    glColor4f(r, g, b, 1);
}


void glColor3ub(GLubyte r, GLubyte g, GLubyte b)
{
    glColor4f(r / (GLfloat)255, g / (GLfloat)255, b / (GLfloat)255, 1);
}


void glTexCoord2f(GLfloat u, GLfloat v)
{
    GLfloat *p = (GLfloat *)command(GLC_TEXCOORD, 2);

    p[0] = u;
    p[1] = v;
}


/* ---- matrices ---- */

void glMatrixMode(GLenum mode)
{
    with_one(GLC_MATRIXMODE, mode);
}


void glLoadMatrixf(const GLfloat *m)
{
    with_floats(GLC_LOADMATRIX, 16, m);
}


void glMultMatrixf(const GLfloat *m)
{
    with_floats(GLC_MULTMATRIX, 16, m);
}


void glLoadIdentity(void)
{
    static const GLfloat one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };

    glLoadMatrixf(one);
}


void glPushMatrix(void)
{
    command(GLC_PUSH, 0);
}


void glPopMatrix(void)
{
    command(GLC_POP, 0);
}


void glTranslatef(GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat *p = (GLfloat *)command(GLC_TRANSLATE, 3);

    p[0] = x;
    p[1] = y;
    p[2] = z;
}


void glScalef(GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat *p = (GLfloat *)command(GLC_SCALE, 3);

    p[0] = x;
    p[1] = y;
    p[2] = z;
}


void glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z)
{
    GLfloat *p = (GLfloat *)command(GLC_ROTATE, 4);

    p[0] = angle;
    p[1] = x;
    p[2] = y;
    p[3] = z;
}


void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f)
{
    GLfloat m[16];
    int i;

    for (i = 0; i < 16; i++)
        m[i] = 0;
    m[0] = 2 * n / (r - l);
    m[5] = 2 * n / (t - b);
    m[8] = (r + l) / (r - l);
    m[9] = (t + b) / (t - b);
    m[10] = -(f + n) / (f - n);
    m[11] = -1;
    m[14] = -2 * f * n / (f - n);
    glMultMatrixf(m);
}


void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f)
{
    GLfloat m[16];
    int i;

    for (i = 0; i < 16; i++)
        m[i] = 0;
    m[0] = 2 / (r - l);
    m[5] = 2 / (t - b);
    m[10] = -2 / (f - n);
    m[12] = -(r + l) / (r - l);
    m[13] = -(t + b) / (t - b);
    m[14] = -(f + n) / (f - n);
    m[15] = 1;
    glMultMatrixf(m);
}


void gluPerspective(GLdouble angle, GLdouble aspect, GLdouble n, GLdouble f)
{
    GLdouble a = angle * 3.14159265358979 / 360, t = n * sin(a) / cos(a);

    glFrustum(-t * aspect, t * aspect, -t, t, n, f);
}


void gluLookAt(GLdouble ex, GLdouble ey, GLdouble ez, GLdouble x, GLdouble y, GLdouble z,
               GLdouble ux, GLdouble uy, GLdouble uz)
{
    GLdouble fx = x - ex, fy = y - ey, fz = z - ez, sx, sy, sz, l;
    GLfloat m[16];

    l = sqrt(fx * fx + fy * fy + fz * fz);
    if (l > 0)
    {
        fx /= l;
        fy /= l;
        fz /= l;
    }
    sx = fy * uz - fz * uy;
    sy = fz * ux - fx * uz;
    sz = fx * uy - fy * ux;
    l = sqrt(sx * sx + sy * sy + sz * sz);
    if (l > 0)
    {
        sx /= l;
        sy /= l;
        sz /= l;
    }
    m[0] = sx;
    m[4] = sy;
    m[8] = sz;
    m[1] = sy * fz - sz * fy;
    m[5] = sz * fx - sx * fz;
    m[9] = sx * fy - sy * fx;
    m[2] = -fx;
    m[6] = -fy;
    m[10] = -fz;
    m[3] = m[7] = m[11] = m[12] = m[13] = m[14] = 0;
    m[15] = 1;
    glMultMatrixf(m);
    glTranslatef(-ex, -ey, -ez);
}


/* ---- how it is drawn ---- */

static void enable(GLenum what, long on)
{
    LONGWORD *p = command(GLC_ENABLE, 2);

    p[0] = what;
    p[1] = on;
}


void glEnable(GLenum what)
{
    enable(what, 1);
}


void glDisable(GLenum what)
{
    enable(what, 0);
}


void glLightfv(GLenum light, GLenum what, const GLfloat *v)
{
    with_what(GLC_LIGHT, (long)light - GL_LIGHT0, what, what >= GL_CONSTANT_ATTENUATION ? 1 : 4, v);
}


void glLightf(GLenum light, GLenum what, GLfloat v)
{
    with_what(GLC_LIGHT, (long)light - GL_LIGHT0, what, 1, &v);
}


void glLightModelfv(GLenum what, const GLfloat *v)
{
    with_what(GLC_LIGHTMODEL, -1, what, 4, v);
}


void glLightModeli(GLenum what, GLint v)
{
    GLfloat f = v;

    with_what(GLC_LIGHTMODEL, -1, what, 1, &f);
}


void glMaterialfv(GLenum face, GLenum what, const GLfloat *v)
{
    with_what(GLC_MATERIAL, -1, what, what == GL_SHININESS ? 1 : 4, v);
}


void glMaterialf(GLenum face, GLenum what, GLfloat v)
{
    with_what(GLC_MATERIAL, -1, what, 1, &v);
}


void glFogfv(GLenum what, const GLfloat *v)
{
    with_what(GLC_FOG, -1, what, what == GL_FOG_COLOR ? 4 : 1, v);
}


void glFogf(GLenum what, GLfloat v)
{
    with_what(GLC_FOG, -1, what, 1, &v);
}


void glFogi(GLenum what, GLint v)
{
    glFogf(what, v);
}


void glBlendFunc(GLenum source, GLenum destination)
{
    LONGWORD *p = command(GLC_BLENDFUNC, 2);

    p[0] = source;
    p[1] = destination;
}


void glDepthFunc(GLenum what)
{
    with_one(GLC_DEPTHFUNC, what);
}


void glDepthMask(GLboolean on)
{
    with_one(GLC_DEPTHMASK, on);
}


void glCullFace(GLenum which)
{
    with_one(GLC_CULLFACE, which);
}


void glFrontFace(GLenum which)
{
    with_one(GLC_FRONTFACE, which);
}


void glShadeModel(GLenum what)
{
    with_one(GLC_SHADEMODEL, what);
}


void glPointSize(GLfloat size)
{
    with_floats(GLC_POINTSIZE, 1, &size);
}


void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a)
{
    GLfloat *p = (GLfloat *)command(GLC_CLEARCOLOR, 4);

    p[0] = r;
    p[1] = g;
    p[2] = b;
    p[3] = a;
}


void glClear(GLbitfield mask)
{
    with_one(GLC_CLEAR, mask);
}


void glViewport(GLint x, GLint y, GLsizei w, GLsizei h)
{
    LONGWORD *p = command(GLC_VIEWPORT, 4);

    p[0] = x;
    p[1] = y;
    p[2] = w;
    p[3] = h;
}


/* ---- textures ---- */

void glGenTextures(GLsizei n, GLuint *t)
{
    while (--n >= 0)
        *t++ = textures++;
}


void glBindTexture(GLenum target, GLuint t)
{
    with_one(GLC_BINDTEXTURE, t);
}


void glTexImage2D(GLenum target, GLint level, GLint inside, GLsizei w, GLsizei h, GLint border,
                  GLenum format, GLenum type, const void *pixels)
{
    LONGWORD *p;

    if (level || border || (type != GL_UNSIGNED_BYTE) || !pixels)
        return;                         /* the smaller ones are made by the GPU */
    p = command(GLC_TEXIMAGE, 4);
    p[0] = w;
    p[1] = h;
    p[2] = format == GL_RGBA ? 4 : 3;
#ifdef __LP64__
    {
        long n = (long)w * h * p[2];
        char *copy = Mxalloc(n, 0x23);

        if (copy)
            memcpy(copy, pixels, n);
        p[3] = ADDRESS(copy);
        flush();
        if (copy)
            Mfree(copy);
    }
    return;
#endif
    p[3] = ADDRESS(pixels);
    flush();                            /* the program may do what it wants with them now */
}


void glDeleteTextures(GLsizei n, const GLuint *t)
{
    while (--n >= 0)
        with_one(GLC_DELTEXTURE, *t++);
}


/* ---- lists ---- */

GLuint glGenLists(GLsizei n)
{
    GLuint first = lists;

    lists += n;

    return first;
}


void glNewList(GLuint list, GLenum mode)
{
    LONGWORD *p = command(GLC_NEWLIST, 2);

    p[0] = list;
    p[1] = mode;
}


void glEndList(void)
{
    command(GLC_ENDLIST, 0);
}


void glCallList(GLuint list)
{
    with_one(GLC_CALLLIST, list);
}


void glDeleteLists(GLuint list, GLsizei n)
{
    while (--n >= 0)
        with_one(GLC_DELLIST, list++);
}


/* ---- arrays of floats ---- */

static int which(GLenum what)
{
    switch (what)
    {
    case GL_VERTEX_ARRAY:        return 0;
    case GL_NORMAL_ARRAY:        return 1;
    case GL_COLOR_ARRAY:         return 2;
    case GL_TEXTURE_COORD_ARRAY: return 3;
    }

    return -1;
}


void glEnableClientState(GLenum what)
{
    if (which(what) >= 0)
        array[which(what)].on = 1;
}


void glDisableClientState(GLenum what)
{
    if (which(what) >= 0)
        array[which(what)].on = 0;
}


static void pointer(int i, int floats, long stride, const void *p)
{
    array[i].p = p;
    array[i].stride = stride ? stride : floats * 4L;
}


void glVertexPointer(GLint size, GLenum type, GLsizei stride, const void *p)
{
    pointer(0, 3, stride, p);
}


void glNormalPointer(GLenum type, GLsizei stride, const void *p)
{
    pointer(1, 3, stride, p);
}


void glColorPointer(GLint size, GLenum type, GLsizei stride, const void *p)
{
    pointer(2, 4, stride, p);
}


void glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void *p)
{
    pointer(3, 2, stride, p);
}


#ifdef __LP64__
/* a native program has its arrays in its own memory, and its numbers the other way round: what is used of them goes over */
static void arrays(GLenum mode, long first, long count, GLenum type, const void *indices)
{
    static const int floats[4] = { 3, 3, 4, 2 };
    static unsigned char *there;
    static long room;
    int size = type == GL_UNSIGNED_BYTE ? 1 : type == GL_UNSIGNED_SHORT ? 2 : 4;
    long low = first, high = first + count - 1, i, n, want = 0;
    LONGWORD *p, v, at[4] = { 0, 0, 0, 0 }, list = 0;
    unsigned char *to;
    int k, j;

    if (count < 1)
        return;
    for (i = 0; indices && i < count; i++)
    {
        n = size == 1 ? ((const unsigned char *)indices)[i] : size == 2 ? ((const unsigned short *)indices)[i] : (long)((const unsigned int *)indices)[i];
        low = !i || n < low ? n : low;
        high = !i || n > high ? n : high;
    }
    n = high - low + 1;
    for (k = 0; k < 4; k++)
        want += array[k].on ? n * floats[k] * 4 : 0;
    want += indices ? count * 4 : 0;
    if (want > room)
    {
        if (there)
            Mfree(there);
        there = Mxalloc(want + 4096, 0x23);
        room = there ? want + 4096 : 0;
        if (!there)
            return;
    }
    for (k = 0, to = there; k < 4; k++)
    {
        if (!array[k].on)
            continue;
        at[k] = nv_addr(to);
        for (i = low; i <= high; i++)
            for (j = 0; j < floats[k]; j++, to += 4)
            {
                memcpy(&v, (const char *)array[k].p + i * array[k].stride + j * 4, 4);
                v = __builtin_bswap32(v);
                memcpy(to, &v, 4);
            }
    }
    if (indices)
        for (list = nv_addr(to), i = 0; i < count; i++, to += 4)
        {
            v = size == 1 ? ((const unsigned char *)indices)[i] : size == 2 ? ((const unsigned short *)indices)[i] : ((const unsigned int *)indices)[i];
            v = __builtin_bswap32(v - (LONGWORD)low);
            memcpy(to, &v, 4);
        }
    p = command(GLC_ARRAYS, 13);
    p[0] = mode;
    p[1] = 0;
    p[2] = count;
    p[3] = indices ? GL_UNSIGNED_INT : 0;
    p[4] = list;
    for (k = 0; k < 4; k++)
    {
        p[5 + k * 2] = at[k];
        p[6 + k * 2] = floats[k] * 4;
    }
    flush();
}

#else
static void arrays(GLenum mode, long first, long count, GLenum type, const void *indices)
{
    LONGWORD *p = command(GLC_ARRAYS, 13);
    int i;

    p[0] = mode;
    p[1] = first;
    p[2] = count;
    p[3] = type;
    p[4] = ADDRESS(indices);
    for (i = 0; i < 4; i++)
    {
        p[5 + i * 2] = array[i].on ? ADDRESS(array[i].p) : 0;
        p[6 + i * 2] = array[i].stride;
    }
    flush();                            /* they are read now */
}
#endif


void glDrawArrays(GLenum mode, GLint first, GLsizei count)
{
    arrays(mode, first, count, 0, 0);
}


void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices)
{
    arrays(mode, 0, count, type, indices);
}
