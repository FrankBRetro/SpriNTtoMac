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
#define L_SEE(f) ((f) >= 2 && (f) < 252)        /* 3D has drawn this much of it: see pixel.h */
#define L_FINE   0x01           /* a letter that XGDOS has drawn finer: see CELL.  Whatever is drawn */
                                /* there later has 0 again, so a CELL is good as long as this is there */

#define GLASS_BLUR 1            /* what is below is blurred */
#define GLASS_MOST 4            /* the colour is the one there is most of */
#define GLASS_ALL  2            /* one sees through all of it, not only through the colour */

/*
 * One of the machine's pixels in a letter: six steps across and two down of how much of
 * it the letter covers, 0 to 64, and the two colours.  The pixel itself has the mean.
 *
 * Or a pixel of a shape (shape.c), if fg has CELL_SHAPE: then c has the colours of its four
 * quarters, three bytes each, fg how much of them is covered, six bits each from the upper
 * left on, and bg is what is below it.
 */
typedef struct
{
	uint8_t c[2][6];
	uint32_t fg, bg;
} CELL;

#define CELL_SHAPE 0x01000000u
/* as bg: nobody has drawn there, one sees what is below the window.  On the desktop: the live picture,
 * bits 4 to 7 of the first byte are its number, and the rest is what the machine has as its colour */
#define CELL_NOTHING 0x02000000u
#define NOTHING(bg) (((bg) >> 24 & 15) == 2)

typedef struct
{
	int id, pid;
	int x, y, w, h;         /* on the screen */
	int bw, bh;             /* the buffer: at least so big */
	uint8_t *p;
	CELL *f;                /* as many as pixels, or NULL: nothing finer yet */
	bool stray;             /* outlines and other drawing outside of windows */
	bool seen;
	int opaque;             /* 0 to 100: how much one sees of ... */
	int flags;              /* GLASS_xxx */
	uint8_t key[3];         /* ... this colour, */
	int gx, gy, gw, gh;     /* in this part of the window */
	int moved;              /* it is dragged, and shown at ... 1: now; more: pictures since then */
	int mx, my;             /* ... this place */
	int tw, th;             /* the title bar; if it is less wide than the window, there is nothing beside it */
	int theme, cell, at[4]; /* of the title bar: see themed() */
	uint32_t tint;          /* 0x01RRGGBB: its colour, or 0: as it is */
	uint8_t *was;           /* its program is drawing a new picture: until it is ready one sees this one, */
	CELL *fwas;             /* as large as the buffers were then */
	int still, wbw, wbh;    /* so many pictures more; the size of those */
} LAYER;

bool layer_native(uint32_t what, uint32_t stack, uint32_t *ret);
/* where does the running program draw, if it is from x1,y1 to x2,y2? NULL: the screen itself */
LAYER *layer_at(uint32_t base, int x1, int y1, int x2, int y2);
/* something is going to be filled there: before layer_at() */
void layer_box(uint32_t base, int x1, int y1, int x2, int y2);
void layer_rim(uint32_t base, int x1, int y1, int x2, int y2, const uint8_t *from);
bool layer_there(uint32_t base);
/* n characters (words) of the system font: see there; done: for each of them, 0: draw it as a bitmap */
void layer_letters(uint32_t dst, int wrap, const uint8_t *str, int n, int first, int step, int y, int w, int h, int effects, int mode,
	uint32_t fg, uint32_t bg, const int clip[4], uint8_t *done);
/* its finer letters there get half as strong; false: there are none.  And: is this one of their pixels? */
bool layer_fade(uint32_t dst, LAYER *l, int x1, int y1, int x2, int y2);
bool layer_faded(uint32_t dst, const LAYER *l, int x, int y);
void layer_inverted(uint32_t dst, int x, int y);
/* shapes: a list of commands (see shape.h) from the VDI; 0: draw it yourself */
uint32_t layer_shape(uint32_t op);
/* the screen with windows that this address is in */
bool layer_screen(uint32_t addr, uint32_t *base, int *width, int *height);
/* everything above the screen itself, into a picture of 0xffRRGGBB */
void layer_compose(uint32_t base, uint32_t *out, int width, int height);
/*
 * Would layer_compose() make the same picture again?  *sum gets a number for all that it shows; false: something
 * moves by itself, so it would not.  What is missing in that number: the finer letters' own pixels
 */
bool layer_sum(uint32_t base, uint64_t *sum);
uint64_t sum_of(const void *p, size_t n, uint64_t seed);        /* quick: for large pieces of memory */
const LAYER *layer_window(uint32_t base, int id);
/* the windows, the lowest first; NULL: no more.  And: layer_compose() leaves them out */
const LAYER *layer_nth(uint32_t base, int i);
extern bool layer_bare;
/* all of it with the frame that one sees on the screen, that of its theme: l->w times l->h pixels 0xffRRGGBB, 0 where nothing is */
void layer_seen(uint32_t base, const LAYER *l, uint32_t *d);
/*
 * Windows that are for all workspaces (WF_TAB + 16 of the AES), above the picture of one that has
 * no windows as layers: are there any (at x, y), and only these, on top of 'out'
 */
bool layer_every(uint32_t base);
bool layer_every_at(uint32_t base, int x, int y);
void layer_compose_every(uint32_t base, uint32_t *out, int width, int height);
bool layer_covers(uint32_t base, int x, int y);
void layer_active(uint32_t base);
void layer_reset(void);
void layer_real_time(void);              /* what moves goes by the clock, not by the pictures */
int layer_who(void);                    /* the number of the running process */
uint32_t layer_running(void);           /* for the tests: where the kernel's 'curproc' is */
/* for the next pictures: as layer_fine() will be asked for them */
void layer_dots(int dots, bool colour);
/*
 * The finer letters, once the picture is ready: 'down' is how far it has been dragged.
 * dots: pixels of the Mac for one of the machine, 1 or 2; colour: red, green and blue of
 * the display apart.  With 2 it returns a picture twice as wide and high, else NULL.
 */
uint32_t *layer_fine(uint32_t *out, int width, int height, int down, int dots, bool colour);

static inline CELL *layer_cell(const LAYER *l, int x, int y)
{
	return l->f + (int64_t)(y - l->y) * l->bw + (x - l->x);
}

static inline uint8_t *layer_pixel(const LAYER *l, int x, int y)
{
	return l->p + ((int64_t)(y - l->y) * l->bw + (x - l->x)) * 4;
}

#endif
