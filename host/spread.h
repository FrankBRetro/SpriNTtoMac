/*
 * spread.h - all windows, or all workspaces, side by side: one is chosen with the mouse
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SPREAD_H
#define SPREAD_H

#include <stdint.h>
#include <stdbool.h>

bool spread_native(uint32_t what, uint32_t stack, uint32_t *ret);
void spread_reset(void);
bool spread_on(void);
/* it is only a panel that has come out of an icon, and everything goes on beside it */
bool spread_panel(void);
/* p with the panel on it, or p itself */
uint32_t *spread_over(uint32_t *p, int w, int h, int dots);
/* the picture to show; 'desk' is the desktop without windows, w x h; dots: 1 or 2 for each */
uint32_t *spread_picture(const uint32_t *desk, int w, int h, int dots);
/* the mouse, 0..1 of the picture, and a click */
void spread_pointer(double fx, double fy);
void spread_click(void);
/* a key; true if it was for us, as all of them are */
bool spread_key(int scan, bool down);

#endif
