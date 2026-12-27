/*
 * sprgl.h - SprGL: 3D in a GEM window, drawn by the Mac's GPU (SpriNTtoMac)
 *
 * SprGL.  Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * The functions, their names and numbers are those of OpenGL 1.1 as far as they are here, and so
 * what is known about these from books is true for them.  What is not here, and what is
 * different: SPRGL.TXT.
 *
 *     if (!sglOpen()) ...              no SpriNTtoMac, or an older one
 *     glEnable(GL_DEPTH_TEST); ...     as always
 *     sglShow(window);                 at the end of each picture, in place of SwapBuffers
 *     sglClose();
 */
#ifndef SPRGL_H
#define SPRGL_H

#define GL_POINTS           0x0000
#define GL_LINES            0x0001
#define GL_LINE_LOOP        0x0002
#define GL_LINE_STRIP       0x0003
#define GL_TRIANGLES        0x0004
#define GL_TRIANGLE_STRIP   0x0005
#define GL_TRIANGLE_FAN     0x0006
#define GL_QUADS            0x0007
#define GL_QUAD_STRIP       0x0008
#define GL_POLYGON          0x0009

#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_COLOR_BUFFER_BIT 0x4000

#define GL_NEVER            0x0200
#define GL_LESS             0x0201
#define GL_LEQUAL           0x0203
#define GL_ALWAYS           0x0207

#define GL_ZERO             0
#define GL_ONE              1
#define GL_SRC_ALPHA        0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303

#define GL_FRONT            0x0404
#define GL_BACK             0x0405
#define GL_FRONT_AND_BACK   0x0408
#define GL_CW               0x0900
#define GL_CCW              0x0901

#define GL_CULL_FACE        0x0B44
#define GL_LIGHTING         0x0B50
#define GL_LIGHT_MODEL_TWO_SIDE 0x0B52
#define GL_LIGHT_MODEL_AMBIENT  0x0B53
#define GL_COLOR_MATERIAL   0x0B57
#define GL_FOG              0x0B60
#define GL_FOG_DENSITY      0x0B62
#define GL_FOG_START        0x0B63
#define GL_FOG_END          0x0B64
#define GL_FOG_MODE         0x0B65
#define GL_FOG_COLOR        0x0B66
#define GL_DEPTH_TEST       0x0B71
#define GL_NORMALIZE        0x0BA1
#define GL_BLEND            0x0BE2
#define GL_TEXTURE_2D       0x0DE1

#define GL_LIGHT0           0x4000      /* to 7 */
#define GL_AMBIENT          0x1200
#define GL_DIFFUSE          0x1201
#define GL_SPECULAR         0x1202
#define GL_POSITION         0x1203
#define GL_CONSTANT_ATTENUATION  0x1207
#define GL_LINEAR_ATTENUATION    0x1208
#define GL_QUADRATIC_ATTENUATION 0x1209
#define GL_EMISSION         0x1600
#define GL_SHININESS        0x1601
#define GL_AMBIENT_AND_DIFFUSE   0x1602

#define GL_COMPILE          0x1300
#define GL_COMPILE_AND_EXECUTE   0x1301

#define GL_UNSIGNED_BYTE    0x1401
#define GL_UNSIGNED_SHORT   0x1403
#define GL_UNSIGNED_INT     0x1405
#define GL_FLOAT            0x1406

#define GL_MODELVIEW        0x1700
#define GL_PROJECTION       0x1701
#define GL_TEXTURE          0x1702
#define GL_RGB              0x1907
#define GL_RGBA             0x1908
#define GL_FLAT             0x1D00
#define GL_SMOOTH           0x1D01
#define GL_LINEAR           0x2601
#define GL_EXP              0x0800
#define GL_EXP2             0x0801

#define GL_VERTEX_ARRAY     0x8074
#define GL_NORMAL_ARRAY     0x8075
#define GL_COLOR_ARRAY      0x8076
#define GL_TEXTURE_COORD_ARRAY   0x8078

#define SGL_POINT_DISTANCE  0x5301      /* glEnable(): points far away are smaller (at first they are) */

#ifndef SPRGL_NUMBERS

typedef unsigned short  GLushort;
typedef short           GLshort;
typedef signed char     GLbyte;
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned long GLbitfield;
typedef float GLfloat;
typedef double GLdouble;
typedef unsigned char GLubyte;
typedef unsigned char GLboolean;

/* ---- the window ---- */

int  sglOpen(void);                     /* 0: it is not there */
void sglClose(void);
void sglShow(short window);             /* all of its work area; the workspace needs 32 bits */
int  sglScene(short window, int scene, double seconds, double day, int quality, double turn, double look, int by_processor);
                                        /* one of the live pictures in place of what is drawn; day below 0: */
                                        /* it goes by.  Returns 0: not yet, 1: as before, 2: a new picture */
void sglGPU(int on);                    /* 0: the processor shall draw, 1: the GPU, if there is one */
int  sglIsGPU(void);
long sglTriangles(void);                /* in the last picture */

/* ---- OpenGL ---- */

void glBegin(GLenum mode);
void glEnd(void);
void glVertex2f(GLfloat x, GLfloat y);
void glVertex3f(GLfloat x, GLfloat y, GLfloat z);
void glVertex3fv(const GLfloat *v);
void glNormal3f(GLfloat x, GLfloat y, GLfloat z);
void glNormal3fv(const GLfloat *v);
void glColor3f(GLfloat r, GLfloat g, GLfloat b);
void glColor4f(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void glColor3ub(GLubyte r, GLubyte g, GLubyte b);
void glTexCoord2f(GLfloat u, GLfloat v);

void glMatrixMode(GLenum mode);
void glLoadIdentity(void);
void glLoadMatrixf(const GLfloat *m);
void glMultMatrixf(const GLfloat *m);
void glPushMatrix(void);
void glPopMatrix(void);
void glTranslatef(GLfloat x, GLfloat y, GLfloat z);
void glRotatef(GLfloat angle, GLfloat x, GLfloat y, GLfloat z);
void glScalef(GLfloat x, GLfloat y, GLfloat z);
void glFrustum(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void glOrtho(GLdouble l, GLdouble r, GLdouble b, GLdouble t, GLdouble n, GLdouble f);
void gluPerspective(GLdouble angle, GLdouble aspect, GLdouble n, GLdouble f);
void gluLookAt(GLdouble ex, GLdouble ey, GLdouble ez, GLdouble x, GLdouble y, GLdouble z,
               GLdouble ux, GLdouble uy, GLdouble uz);

void glEnable(GLenum what);
void glDisable(GLenum what);
void glLightf(GLenum light, GLenum what, GLfloat v);
void glLightfv(GLenum light, GLenum what, const GLfloat *v);
void glLightModelfv(GLenum what, const GLfloat *v);
void glLightModeli(GLenum what, GLint v);
void glMaterialf(GLenum face, GLenum what, GLfloat v);
void glMaterialfv(GLenum face, GLenum what, const GLfloat *v);
void glFogf(GLenum what, GLfloat v);
void glFogi(GLenum what, GLint v);
void glFogfv(GLenum what, const GLfloat *v);
void glBlendFunc(GLenum source, GLenum destination);
void glDepthFunc(GLenum what);
void glDepthMask(GLboolean on);
void glCullFace(GLenum which);
void glFrontFace(GLenum which);
void glShadeModel(GLenum what);
void glPointSize(GLfloat size);
void glClearColor(GLfloat r, GLfloat g, GLfloat b, GLfloat a);
void glClear(GLbitfield mask);
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h);

void glGenTextures(GLsizei n, GLuint *t);
void glBindTexture(GLenum target, GLuint t);
void glTexImage2D(GLenum target, GLint level, GLint inside, GLsizei w, GLsizei h, GLint border,
                  GLenum format, GLenum type, const void *pixels);
void glDeleteTextures(GLsizei n, const GLuint *t);

GLuint glGenLists(GLsizei n);
void glNewList(GLuint list, GLenum mode);
void glEndList(void);
void glCallList(GLuint list);
void glDeleteLists(GLuint list, GLsizei n);

void glEnableClientState(GLenum what);
void glDisableClientState(GLenum what);
void glVertexPointer(GLint size, GLenum type, GLsizei stride, const void *p);
void glNormalPointer(GLenum type, GLsizei stride, const void *p);
void glColorPointer(GLint size, GLenum type, GLsizei stride, const void *p);
void glTexCoordPointer(GLint size, GLenum type, GLsizei stride, const void *p);
void glDrawArrays(GLenum mode, GLint first, GLsizei count);
void glDrawElements(GLenum mode, GLsizei count, GLenum type, const void *indices);

#endif
#endif
