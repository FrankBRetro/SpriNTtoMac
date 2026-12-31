/*
 * robot.h - for a tour: a hand that a script moves, and a caption over all screens
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The AES's port for scripts has MOUSE, BUTTON, TAP, EXPOSE and CAPTION.  The hand does what
 * the Mac's mouse does, by the same way, so everything answers as it does to a user.
 */
#ifndef ROBOT_H
#define ROBOT_H

#include <stdint.h>
#include <stdbool.h>

bool robot_native(uint32_t what, uint32_t stack, uint32_t *ret);
void robot_reset(void);
void robot_step(double rate);                   /* once a picture */
void robot_saw(double x, double y);             /* the user's own mouse is here */
bool robot_hand(void);                          /* the mouse was moved by a script last */

/* the front end: the text if it is another one than 'serial' says, with free(); NULL: the same.
 * "": there is none.  First where: TL, TR, BL or BR and a blank, then lines, the first is the title */
char *robot_caption(uint32_t *serial);
void robot_stop(void);                          /* a click on it: the script is asked to end */

#endif
