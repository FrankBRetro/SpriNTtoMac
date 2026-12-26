/*
 * wall.h - pictures for the desktop
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef WALL_H
#define WALL_H

#include <stdint.h>
#include <stdbool.h>

/* the folder with them, or NULL */
void wall_folder(const char *path);
bool wall_native(uint32_t what, uint32_t stack, uint32_t *ret);

#endif
