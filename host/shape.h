/*
 * shape.h - shapes with the Mac's pixels: boxes, circles, paths, gradients, shadows, SVG
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SHAPE_H
#define SHAPE_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/*
 * Who gets the result: a pixel of the machine in four quarters (upper left, upper right,
 * lower left, lower right), how much of each is covered, 0 to 1, and its colour, 0xRRGGBB
 */
typedef void SHAPE_PUT(void *arg, int x, int y, const float a[4], const uint32_t c[4]);

typedef struct
{
	SHAPE_PUT *put;
	void (*fresh)(void *arg, int x, int y, int w, int h);   /* what shapes have drawn there goes; or NULL */
	void *arg;
	int x1, y1, x2, y2;             /* only here, both included */
	bool picture;                   /* set by it: this is part of an SVG */
	bool measure;                   /* only find out how large it is: */
	int mx1, my1, mx2, my2;
} SHAPE_OUT;

void shape_measure(SHAPE_OUT *o);
bool shape_nothing(const SHAPE_OUT *o);

/* a list of commands for the VDI's call: see doc/SHAPES-FOR-SPIDE.txt.  x,y: its origin */
typedef uint32_t SHAPE_PEN(void *arg, int pen);
typedef const char *SHAPE_TEXT(void *arg, uint32_t addr, uint32_t len);
bool shape_list(const uint8_t *words, int n, int x, int y, SHAPE_OUT *o,
                SHAPE_PEN *pen, SHAPE_TEXT *text, void *arg);

/* a picture in SVG, as large as fits into the box; ink: what "currentColor" is */
/* the colour that var(--name, ...) is in an SVG now, false: there is none.  NULL: never */
extern bool (*shape_colour)(const char *name, size_t len, uint32_t *rgb);
/* for shape_svg() from now on: everything with so much (0 to 1) of this colour in it */
void shape_tint(uint32_t rgb, float part);
bool shape_svg(const char *text, size_t len, float x, float y, float w, float h, uint32_t ink, float alpha, SHAPE_OUT *o);

#endif
