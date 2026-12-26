/*
 * layer.h - the windows of the machine as layers, one above the other
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef LAYER_H
#define LAYER_H

#include <stdint.h>
#include <stdbool.h>

/*
 * A pixel is as the machine has it with 32 bits: 0, red, green, blue. In a layer the
 * first byte says more: 0 is the picture, CLEAR means that nobody has drawn there and
 * one sees what is below, INVERT the same, but inverted (outlines that are dragged).
 */
#define L_CLEAR  0xff
#define L_INVERT 0xfe

#define GLASS_BLUR 1            /* what is below is blurred */
#define GLASS_MOST 4            /* the colour is the one there is most of */
#define GLASS_ALL  2            /* one sees through all of it, not only through the colour */

typedef struct
{
	int id, pid;
	int x, y, w, h;         /* on the screen */
	int bw, bh;             /* the buffer: at least so big */
	uint8_t *p;
	bool stray;             /* outlines and other drawing outside of windows */
	bool seen;
	int opaque;             /* 0 to 100: how much one sees of ... */
	int flags;              /* GLASS_xxx */
	uint8_t key[3];         /* ... this colour, */
	int gx, gy, gw, gh;     /* in this part of the window */
} LAYER;

bool layer_native(uint32_t what, uint32_t stack, uint32_t *ret);
/* where does the running program draw, if it is from x1,y1 to x2,y2? NULL: the screen itself */
LAYER *layer_at(uint32_t base, int x1, int y1, int x2, int y2);
/* something is going to be filled there: before layer_at() */
void layer_box(uint32_t base, int x1, int y1, int x2, int y2);
void layer_rim(uint32_t base, int x1, int y1, int x2, int y2, const uint8_t *from);
bool layer_there(uint32_t base);
/* the screen with windows that this address is in */
bool layer_screen(uint32_t addr, uint32_t *base, int *width, int *height);
/* everything above the screen itself, into a picture of 0xffRRGGBB */
void layer_compose(uint32_t base, uint32_t *out, int width, int height);
void layer_reset(void);

static inline uint8_t *layer_pixel(const LAYER *l, int x, int y)
{
	return l->p + ((int64_t)(y - l->y) * l->bw + (x - l->x)) * 4;
}

#endif
