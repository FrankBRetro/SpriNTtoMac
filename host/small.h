/*
 * small.h - a workspace with a small screen, in a window on top of a larger one
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SMALL_H
#define SMALL_H

#include <stdint.h>
#include <stdbool.h>

bool small_native(uint32_t what, uint32_t stack, uint32_t *ret);
void small_reset(void);

/*
 * The machine shows 'p', w x h pixels ('base': where, or 0 for a screen of VIDEL).  If that
 * is a small workspace, this makes the picture with the large one behind it; else NULL.
 */
extern bool small_same;
uint32_t *small_picture(const uint32_t *p, int w, int h, int pitch, uint32_t base, int *width, int *height, int *scale);
/* the ones that are not in front, as they were left: above the desktop 'd' of the large
 * one, below its windows */
bool small_there(uint32_t base);         /* is there one of them on that screen? */
void small_under(uint32_t *d, int width, int height, uint32_t base);
void small_fresh(void);

/*
 * The mouse is at fx,fy (0..1) of the picture; the machine's screen is w x h.  Where is
 * that for the machine?  false: nowhere, its pointer stays.
 */
bool small_pointer(double fx, double fy, int w, int h, int *x, int *y);
/* a mouse button: 0 it is for the machine; 1 it was for us; 2 the machine gets it, and
 * the AES will ask small_clicked() what it was about */
int small_button(bool down);
/* the workspace to be shown now, from one where only the keyboard gets through; or 0 */
int small_wants(void);
int small_clicked(void);
bool small_ready(void);
bool small_through(bool take);
bool small_in_front(void);
/*
 * One that fills the picture stays there while the other workspace has the mouse: windows of
 * that one which are for all (layer_every()) are above it.  The number of the one that is
 * shown like this, or 0
 */
int small_staged(void);
/* a program without a menu bar has the whole picture: the gadget, if the mouse asks for it */
bool small_corner(uint32_t *d, int w, int h);
/* the one in front: in its window, or the whole picture */
void small_toggle(void);

/* for spread.c */
const uint8_t *small_memory(uint32_t addr, int64_t len);
void small_font(uint32_t header);
void small_canvas(uint32_t *d, int width, int height, int scale);
void small_box(int x, int y, int w, int h, uint32_t c);
void small_text(int x, int y, const char *t, uint32_t c);
uint32_t *small_last(int number, int *w, int *h);       /* its last picture */
/* the lines y1 to y2 of a picture show its first ones; down: it begins there, else it is as when it fills the picture */
void small_draw(int number, uint32_t *d, int width, int height, int scale, int y1, int y2, bool down);

#endif
