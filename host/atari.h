/*
 * atari.h - the few looks into the emulated machine itself
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef ATARI_H
#define ATARI_H

#include <stdint.h>
#include <stdbool.h>

void atari_key(int stcode, bool down);
/* where the Atari's mouse is, and the size of its screen; false before the VDI is up */
bool atari_mouse(uint32_t linea, int *x, int *y, int *w, int *h);
uint32_t atari_long(uint32_t addr);     /* for tests */
void atari_zoom(int *zx, int *zy);

#endif
