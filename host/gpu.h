/*
 * gpu.h - the machine's windows put together by the GPU
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * layer.c says what to do, step by step; mac/gpu.m has the GPU do it.  Without one, layer.c
 * does it by itself, as before.
 */
#ifndef GPU_H
#define GPU_H

#include <stddef.h>
#include <stdbool.h>
#include "pixel.h"

enum { GPU_PLAIN, GPU_SMALL, GPU_ACROSS, GPU_DOWN, GPU_GLASS, GPU_BAR, GPU_TWICE, GPU_ONCE, GPU_FLY, GPU_KEEP, GPU_WATER, GPU_STEPS };
#define GPU_ROOMS 7             /* at most so many pieces of memory for a step, in the order of pixel.h */

typedef struct
{
	/* memory that both have; zero or NULL: none */
	void *(*room)(size_t bytes);
	void (*drop)(void *p);
	/* steps, one after the other; nothing happens before finish(), and that waits for it */
	void (*begin)(void);
	bool (*step)(int what, const STEP *o, void *const *room, int rooms);
	bool (*finish)(void);           /* false: nothing was done */
} GPU;

extern const GPU *gpu;                  /* NULL: there is none */
extern const GPU gpu_soft;              /* the processor does the same, for the tests */
extern bool gpu_stop;                   /* it has failed: only its memory is still of use */
extern bool gpu_check;                  /* both ways, and compare */

void *gpu_room(size_t bytes);           /* also without a GPU */
void gpu_drop(void *p);

#endif
