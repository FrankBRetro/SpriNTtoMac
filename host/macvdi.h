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

#endif
