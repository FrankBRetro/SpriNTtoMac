/*
 * theme.h - the frames of windows in the manner of other systems, with all pixels of the
 * display: title bar and gadgets, the line for information, scroll bars, size box, shadow
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef THEME_H
#define THEME_H

#include <stdint.h>
#include <stdbool.h>
#include "shape.h"

/* as in the AES: AIS_THEME */
enum { T_GEM, T_HAIKU, T_WIN95, T_AMIGA1, T_AMIGA3, T_CLASSIC, T_PLATINUM, T_AQUA, T_NEXT, T_RISCOS, THEMES };

enum { G_CLOSE, G_FULL, G_ICON, G_DEPTH, G_GADGETS };

/* the parts of a frame, as the AES tells them: MV_FRAME of layer.c.  P_BODY: the work area with the bars */
enum { P_INFO, P_VBAR, P_UP, P_DOWN, P_VTHUMB, P_HBAR, P_LEFT, P_RIGHT, P_HTHUMB, P_SIZER, P_BODY, P_PARTS };

typedef struct { short x, y, w, h; } PLACE;             /* w 0: it has none */

/* all numbers in pixels of the machine, from the corner of the window */
typedef struct
{
	int theme;
	int w, h;                       /* the window without the AES's shadow */
	int bar, tab;                   /* how high the title bar is, 0: there is none; how wide */
	bool active;
	uint32_t tint;                  /* 0x01RRGGBB: the program's own colour, or 0 */
	int cell;                       /* how wide a gadget's place is */
	int x[G_GADGETS];               /* where each one is, -1: there is none */
	bool down[G_GADGETS];           /* pressed */
	bool front;                     /* the Amiga's 1.3: the other half of the depth is */
	bool arrow[4];                  /* up, down, left, right: they are */
	int from, to;                   /* where its name is; to 0: there is none */
	PLACE part[P_PARTS];
} FRAME;

/* so far from the window there may be something: its shadow */
#define THEME_LEFT  14
#define THEME_ABOVE 8
#define THEME_BELOW 20

/* how wide the place of one is: as in the AES, title_wide() */
int theme_wide(int theme, int cell, int gadget);

/* paints it; x, y: where the corner of the window is for o.  The names are not in it */
void theme_frame(const FRAME *f, int x, int y, SHAPE_OUT *o);

/*
 * What icons take from the theme (n: as AIS_THEME): in an SVG var(--folder, #ffe08a) and the
 * like; the names are in doc/ICONS.txt
 */
void theme_icons(int n);

/* the colours of the names: of the window, and in the line below it */
void theme_ink(const FRAME *f, uint32_t *name, uint32_t *info);

/* dots of a name that are missing if the window is not the active one, as on the Amiga */
bool theme_ghost(const FRAME *f, int x, int y);

#endif
