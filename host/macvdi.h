/*
 * macvdi.h - the 16 and 32-bit screen, and the VDI's drawing on it
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef MACVDI_H
#define MACVDI_H

#include "host.h"
#include <stdint.h>
#include <stdbool.h>

/* before the machine starts. planes: 16 or 32, or 0 to start with VIDEL's screen */
void macvdi_init(int width, int height, int planes);
/* what the machine shows now as 0xffRRGGBB; false: VIDEL has the screen */
bool macvdi_picture(uint32_t **pixels, int *width, int *height, int *scale);
/* how fine letters can be: 1 or 2 pixels of the Mac for one of ours; red, green, blue apart? */
void macvdi_dots(int n, bool apart);

/*
 * A screen that is dragged down by its menu bar, with another workspace behind it.
 * The mouse is at x,y of the picture and the button is down or not. Makes that a
 * place on the machine's screen, on which the mouse is at at_y; false: it has to
 * stay where it is.
 */
bool macvdi_pointer(int *x, int *y, int at_y, bool button);
/* the same for a mouse that only says how far it goes; false: it was for the screen */
bool macvdi_pointer_by(int dy, bool button);

/* is the machine's screen in a window of the picture? How large is it? */
int macvdi_retina(void);
uint32_t macvdi_shown(void);        /* pixels of the Mac for one of ours, across: 1 or 2 */
bool macvdi_small(int *width, int *height);
/* for small.c: a workspace that is not shown; the same with finer letters; the pointer */
bool macvdi_other(uint32_t base, int w, int h, int planes, uint32_t **pixels);
/* the same picture with its finer letters, as large as the display has pixels */
uint32_t *macvdi_finer(uint32_t *p, int *width, int *height, int *scale);
bool macvdi_behind(uint32_t base, int w, int h, int planes, uint32_t **pixels, int *width, int *height, int *scale);
/* screens that are down: all of them; how far, and to there; which workspace is seen in a line */
bool macvdi_screens(int width, int height, uint32_t **pixels, int *w, int *h, int *scale);
int macvdi_by(int ws);
bool macvdi_set_by(int ws, int by);
int macvdi_ws_at(int y, bool click);
void macvdi_arrow(uint32_t *d, int width, int height, int scale, int mx, int my);

bool macvdi_size(uint32_t base, int *width, int *height);

int macvdi_shape(HOSTPOINTER *p);
void macvdi_mac_shows(bool it);
extern bool macvdi_same;
/* it was made again although nothing seemed to have changed, to be sure.  other: it is another one all the same */
extern bool macvdi_proof;
void macvdi_proved(bool other);

#endif
