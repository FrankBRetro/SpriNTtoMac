/*
 * live.h - pictures that are calculated all the time: host/scenes/
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef LIVE_H
#define LIVE_H

#include <stdint.h>
#include <stdbool.h>

/* as LIVE in scenes/scene.h */
typedef struct
{
	int w, h;
	float time, day;
	int quality;
	float turn, look;
} LIVEPIC;

#ifdef __cplusplus
extern "C" {
#endif

int live_scenes(void);
const char *live_name(int n);           /* what the user sees */
const char *live_file(int n);           /* its file in scenes/, without .h */
/* the processor does it, with some threads: 0xffRRGGBB */
void live_soft(int n, const LIVEPIC *s, uint32_t *to);

/*
 * The background: the newest picture that is complete, and its size; also begins with the next
 * one if it is time for that.  NULL: there is none (yet)
 */
const uint32_t *live_background(int n, int w, int h, int *pw, int *ph);
extern bool live_slow;                  /* on battery: fewer pictures */

/*
 * For a program: like live_background(), but what it shows is the program's.  Each user has a
 * number from 1 on; 0 of n: it needs it no more.  soft: by the processor, small
 */
const uint32_t *live_program(int user, int n, const LIVEPIC *s, bool soft, int *pw, int *ph);
void live_forget(int user);

#ifdef __cplusplus
}
#endif

/*
 * A pixel of the screen where one sees the live picture has 0xe0 + its number in the first
 * byte, which no program uses; whatever is drawn there has 0
 */
#define LIVE_MARK(b)  (((b) & 0xf0) == 0xe0)

#endif
