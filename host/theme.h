/*
 * theme.h - title bars of windows in the manner of other systems
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef THEME_H
#define THEME_H

#include <stdint.h>
#include <stdbool.h>

/* as in the AES: AIS_THEME */
enum { T_GEM, T_HAIKU, T_WIN95, T_AMIGA1, T_AMIGA3, T_CLASSIC, T_PLATINUM, T_AQUA, T_NEXT, T_RISCOS, THEMES };

enum { G_CLOSE, G_FULL, G_ICON, G_DEPTH, G_GADGETS };

typedef struct
{
	int theme;
	int w, h;
	bool active;
	uint32_t tint;                  /* 0x01RRGGBB: the program's own colour, or 0 */
	int cell;                       /* how wide a gadget's place is */
	int x[G_GADGETS];               /* where each one is, -1: there is none */
	bool down[G_GADGETS];           /* pressed */
	uint8_t *text;                  /* w * h: how much of each pixel its name covers, 0 to 255; a */
	                                /* theme may take away some of it */
} BAR;

#define BAR_MAX_H 64

/*
 * Paints it into out, w * h pixels, 0xAARRGGBB: A is 0 where there is nothing, outside of a
 * round corner.  The name is not in it, only the ground that it stands on: *ink is its colour.
 */
void theme_bar(const BAR *b, uint32_t *out, uint32_t *ink);

#endif
