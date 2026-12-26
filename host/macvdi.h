/*
 * macvdi.h - the 16 and 32-bit screen, and the VDI's drawing on it
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef MACVDI_H
#define MACVDI_H

#include <stdint.h>
#include <stdbool.h>

/* before the machine starts. planes: 16 or 32, or 0 to start with VIDEL's screen */
void macvdi_init(int width, int height, int planes);
/* what the machine shows now as 0xffRRGGBB; false: VIDEL has the screen */
bool macvdi_picture(uint32_t **pixels, int *width, int *height);

/*
 * A screen that is dragged down by its menu bar, with another workspace behind it.
 * The mouse is at x,y of the picture and the button is down or not. Makes that a
 * place on the machine's screen, on which the mouse is at at_y; false: it has to
 * stay where it is.
 */
bool macvdi_pointer(int *x, int *y, int at_y, bool button);
/* the same for a mouse that only says how far it goes; false: it was for the screen */
bool macvdi_pointer_by(int dy, bool button);

#endif
