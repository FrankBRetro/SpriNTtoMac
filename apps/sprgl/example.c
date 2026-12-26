/*
 * example.c - SprGL in one page: a cube from arrays above a net of lines.  A key ends it
 *
 * SprGL.  Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 *   m68k-atari-mint-gcc -m68030 -m68881 -O2 -o example.app example.c sprgl.c -lgem -lm
 */
#include <gem.h>
#include "sprgl.h"

static GLfloat corner[24][3], normal[24][3];
static GLushort index[36];


static void cube(void)
{
    static const GLfloat u[4] = { -1, 1, 1, -1 }, v[4] = { -1, -1, 1, 1 };
    int side, i, axis, way, n = 0;

    for (side = 0; side < 6; side++)
    {
        axis = side / 2;
        way = side & 1 ? -1 : 1;
        for (i = 0; i < 4; i++)
        {
            corner[side * 4 + i][axis] = way;
            corner[side * 4 + i][(axis + 1) % 3] = u[i] * way;
            corner[side * 4 + i][(axis + 2) % 3] = v[i];
            normal[side * 4 + i][axis] = way;
        }
        for (i = 0; i < 6; i++)
            index[n++] = side * 4 + "\0\1\2\0\2\3"[i];
    }
}


static void picture(short window, int turn)
{
    static const GLfloat sun[4] = { 1, 2, 3, 0 }, red[4] = { 0.9f, 0.3f, 0.2f, 1 };
    short x, y, w, h;
    int i;

    wind_get(window, WF_WORKXYWH, &x, &y, &w, &h);
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45, (double)w / h, 1, 50);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glClearColor(0.12f, 0.14f, 0.2f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glLightfv(GL_LIGHT0, GL_POSITION, sun);
    gluLookAt(0, 3, 7, 0, 0, 0, 0, 1, 0);

    glDisable(GL_LIGHTING);
    glColor3f(0.4f, 0.6f, 0.8f);
    glBegin(GL_LINES);
    for (i = -5; i <= 5; i++)
    {
        glVertex3f(i, -1.5f, -5);
        glVertex3f(i, -1.5f, 5);
        glVertex3f(-5, -1.5f, i);
        glVertex3f(5, -1.5f, i);
    }
    glEnd();

    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, red);
    glRotatef(turn, 0, 1, 0);
    glRotatef(turn * 0.7f, 1, 0, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, corner);
    glNormalPointer(GL_FLOAT, 0, normal);
    glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_SHORT, index);
    sglShow(window);
}


int main(void)
{
    short window, x, y, w, h, msg[8], d, key, what;
    int turn = 0;

    appl_init();
    if (!sglOpen())
        form_alert(1, "[1][This needs SpriNTtoMac|and 32 bits.][ OK ]");
    else
    {
        cube();
        wind_get(0, WF_WORKXYWH, &x, &y, &w, &h);
        window = wind_create(NAME | CLOSER | MOVER, x, y, w, h);
        wind_set_str(window, WF_NAME, "SprGL");
        wind_open(window, x + 60, y + 40, 360, 300);
        graf_mouse(ARROW, 0);
        do
        {
            what = evnt_multi(MU_MESAG | MU_TIMER | MU_KEYBD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                              msg, 16, &d, &d, &d, &d, &key, &d);
            if ((what & MU_MESAG) && (msg[0] == WM_MOVED))
                wind_set(window, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
            if ((what & MU_MESAG) && (msg[0] == WM_TOPPED))
                wind_set(window, WF_TOP, 0, 0, 0, 0);
            picture(window, turn++);
        } while (!(what & MU_KEYBD) && !((what & MU_MESAG) && (msg[0] == WM_CLOSED)));
        wind_close(window);
        wind_delete(window);
        sglClose();
    }
    appl_exit();

    return 0;
}
