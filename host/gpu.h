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
#include "live.h"

enum { GPU_PLAIN, GPU_SMALL, GPU_ACROSS, GPU_DOWN, GPU_GLASS, GPU_BAR, GPU_TWICE, GPU_ONCE, GPU_FLY, GPU_KEEP, GPU_WATER, GPU_LIVE, GPU_FINER, GPU_LENS, GPU_STEPS };
#define GPU_ROOMS 7             /* at most so many pieces of memory for a step, in the order of pixel.h */

/* how busy it is: for the program GPUPULSE */
enum { FOR_WINDOWS, FOR_3D, FOR_LIVE, GPU_FOR };
typedef struct
{
	uint64_t ns[GPU_FOR];           /* it has worked so long for each of these */
	char name[32];
} GPUUSE;

typedef struct
{
	/* memory that both have; zero or NULL: none */
	void *(*room)(size_t bytes);
	void (*drop)(void *p);
	/* steps, one after the other; nothing happens before finish(), and that waits for it */
	void (*begin)(void);
	bool (*step)(int what, const STEP *o, void *const *room, int rooms);
	bool (*finish)(void);           /* false: nothing was done */
	/* a live picture (scenes/) into memory of room(); that goes on by itself.  NULL: not possible (yet) */
	void *(*scene)(int n, const LIVEPIC *s, uint32_t *to);
	bool (*no_scene)(int n);        /* it can not do this one, also not later */
	void (*use)(GPUUSE *u);
	int (*scene_state)(void *ticket);       /* 0: not yet complete; 1: it is, -1: it failed, and the ticket is gone */
} GPU;

extern const GPU *gpu;                  /* NULL: there is none */
extern const GPU gpu_soft;              /* the processor does the same, for the tests */
extern bool gpu_stop;                   /* it has failed: only its memory is still of use */
extern bool gpu_check;                  /* both ways, and compare */

void *gpu_room(size_t bytes);           /* also without a GPU */
void gpu_drop(void *p);

#endif
