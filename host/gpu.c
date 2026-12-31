/*
 * gpu.c - memory for the GPU, and its steps done by the processor: see gpu.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "gpu.h"

const GPU *gpu;
bool gpu_stop;
bool gpu_check;

void *gpu_room(size_t bytes)
{
	return gpu ? gpu->room(bytes) : malloc(bytes);
}

void gpu_drop(void *p)
{
	if (gpu && p)
		gpu->drop(p);
	else
		free(p);
}

/* ---- the tests: as the GPU has it, nothing is done before finish() ---- */

static uint64_t spent[GPU_FOR];

static uint64_t now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000000u + t.tv_nsec;
}

typedef struct
{
	int what;
	STEP o;
	void *r[GPU_ROOMS];
} TODO;

static TODO *todo;
static int todos, todo_room;

static void soft_begin(void)
{
	todos = 0;
}

static bool soft_step(int what, const STEP *o, void *const *room, int rooms)
{
	TODO *t;

	if (todos == todo_room)
	{
		t = realloc(todo, (todo_room + 256) * sizeof(TODO));
		if (!t)
			return false;
		todo = t;
		todo_room += 256;
	}
	t = &todo[todos++];
	t->what = what;
	t->o = *o;
	memset(t->r, 0, sizeof(t->r));
	memcpy(t->r, room, rooms * sizeof(void *));
	return true;
}

static bool soft_finish(void)
{
	uint64_t t = now();
	int i, x, y;

	for (i = 0; i < todos; i++)
	{
		const STEP *o = &todo[i].o;
		void **r = todo[i].r;

		for (y = o->y1; y < o->y2; y++)
			for (x = o->x1; x < o->x2; x++)
				switch (todo[i].what)
				{
				case GPU_PLAIN:  px_plain(x, y, o, r[0], r[1], r[2], r[3]); break;
				case GPU_SMALL:  px_small(x, y, o, r[0], r[1]); break;
				case GPU_ACROSS: px_across(x, y, o, r[0], r[1]); break;
				case GPU_DOWN:   px_downwards(x, y, o, r[0], r[1]); break;
				case GPU_GLASS:  px_glass(x, y, o, r[0], r[1], r[2], r[3], r[4], r[5]); break;
				case GPU_BAR:    px_bar(x, y, o, r[0], r[1], r[2], r[3], r[4], r[5]); break;
				case GPU_TWICE:  px_twice(x, y, o, r[0], r[1], r[2]); break;
				case GPU_ONCE:   px_once(x, y, o, r[0], r[1]); break;
				case GPU_FLY:    px_fly(x, y, o, r[0], r[1]); break;
				case GPU_KEEP:   px_keep(x, y, o, r[0], r[1]); break;
				case GPU_LIVE:   px_live(x, y, o, r[0], r[1], r[2]); break;
				case GPU_FINER:  px_finer(x, y, o, r[0], r[1], r[2]); break;
				case GPU_LENS:   px_lens(x, y, o, r[0], r[1], r[2]); break;
				case GPU_WATER:  px_water(x, y, o, r[0], r[1], r[2]); break;
				}
	}
	spent[FOR_WINDOWS] += now() - t;
	todos = 0;
	return true;
}

/* a real one needs its time: with SLOW_GPU=ms in the environment this one does, too */
static void *soft_scene(int n, const LIVEPIC *s, uint32_t *to)
{
	uint64_t t = now(), *until = malloc(sizeof(uint64_t));
	const char *slow = getenv("SLOW_GPU");

	live_soft(n, s, to);
	spent[FOR_LIVE] += now() - t;
	if (until)
		*until = slow ? now() + (uint64_t)atoi(slow) * 1000000 : 0;
	return until;
}

static bool soft_no_scene(int n)
{
	(void)n;
	return false;
}

static void soft_use(GPUUSE *u)
{
	memcpy(u->ns, spent, sizeof(spent));
	strcpy(u->name, "a test");
}

static int soft_state(void *ticket)
{
	if (now() < *(uint64_t *)ticket)
		return 0;
	free(ticket);
	return 1;
}

const GPU gpu_soft = { malloc, free, soft_begin, soft_step, soft_finish, soft_scene, soft_no_scene, soft_use, soft_state };
