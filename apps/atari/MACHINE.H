/*
 * MACHINE.H - the Atari behind the window
 *
 * SpriNTtoMac. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * native/machine.c is the real one, with Hatari's engine: it is a part of this program, and
 * runs in threads of it.  MACHINE.C stands in its place on a 68030, which is too slow for it.
 */
#ifndef MACHINE_H
#define MACHINE_H

enum { MACHINE_NOT_HERE = -1, MACHINE_FOLDER = -3, MACHINE_TOS = -4, MACHINE_DISK = -5, MACHINE_START = -6 };
enum { I_UP, I_SERIAL, I_WIDE, I_HIGH, I_REAL_W, I_REAL_H, I_FPS, I_BUSY };

typedef struct { void *to; short wrap, planes, x, y, w, h, all_w, all_h, flags; } PICTURE_OP;

int machine_here(void);                         /* can there be one? */
int machine_open(const char *settings);         /* lines "name=value".  1, or why not. Only once in a program's life */
void machine_close(void);
int machine_info(short *info);                  /* I_...; 0: it has switched itself off */
int machine_draw(const PICTURE_OP *op);         /* the picture, or a part of it, as the screen has pixels */
/* again and again. front: its window is, so the keys are its own; over: the mouse is over the picture, or was
   when the button went down.  x and y: in 1/65536 of the picture */
void machine_input(int front, int over, long x, long y, int buttons);
int machine_disk(int drive, const char *name);  /* NULL: none. 0: it cannot be read */
void machine_reset(void);
void machine_pause(int on);
void machine_joystick(int on);                  /* the arrow keys and Alternate are one */
#endif
