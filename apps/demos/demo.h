/*
 * demo.h - what the demos of SpriNTtoMac have in common: a window with a picture in it
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef DEMO_H
#define DEMO_H

typedef unsigned long pixel;            /* 0x00rrggbb */

typedef struct
{
    int w, h;
    int line;                           /* pixels from one line to the next */
    pixel *pix;
    float *z;                           /* as many: how near, if the demo has 'demo_depth' */
    double time;                        /* seconds since the start */
    double step;                        /* ... and since the last picture */
    int mx, my;                         /* the mouse in the window, or -1 */
    int down;                           /* the left button is pressed there */
} VIEW;

/* each demo has these */
extern const char demo_name[];
extern const int demo_w, demo_h;        /* the size at the start */
extern const int demo_depth;
extern const int demo_glass;            /* -1, or how solid the black background is: 0 to 100; */
                                        /* + 1000: all of the picture */
extern const char demo_help[];          /* for the alert: up to three lines, with | */
int demo_size(VIEW *v);                 /* the window has this size now; 0: no memory */
void demo_draw(VIEW *v);
void demo_key(int key);                 /* a letter */
extern const char demo_menu[];          /* the same letters for the menu: "C Other colours|F Facets" */
int demo_maker(int who);                /* who draws from now on: MAKE_xxx, -1: as it is; returns who does */
extern const int demo_makers;           /* those that can: 1 << MAKE_xxx, added */

enum { MAKE_GPU, MAKE_MAC, MAKE_68030, MAKERS };

/* for a demo that uses SprGL: it shows its picture by itself */
extern short demo_window, demo_vdi;     /* what the VDI draws after sglShow() is on top */
extern int demo_shown;                  /* set by demo_draw(): v->pix is not wanted */
extern char demo_note[];                /* comes behind the pictures a second, 40 characters */
extern void (*demo_over)(void);         /* called at the end */

#endif
