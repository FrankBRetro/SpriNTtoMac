/*
 * sysfont.h - the system font (8x16, 8x8, 6x6) as finer letters
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SYSFONT_H
#define SYSFONT_H

#include <stdint.h>
#include <stdbool.h>

/* one of the machine's pixels in a letter: see CELL in layer.h */
typedef struct
{
	uint8_t c[2][6];        /* how much is covered, 0 to 64 */
	uint8_t mean;           /* of all that */
	uint8_t near;           /* 0: there is nothing, nor right beside it */
} LETTERPIXEL;

enum { LETTER_BOLD = 1, LETTER_LIGHT = 2, LETTER_SKEW = 4 };    /* as in vst_effects() */

/* w * h of them, for a cell of that size, or NULL: that character is only there as a bitmap */
const LETTERPIXEL *sysfont_letter(int c, int w, int h, int effects);

#endif
