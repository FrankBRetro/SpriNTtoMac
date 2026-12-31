/*
 * robot.c - see robot.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "main.h"
#include "stMemory.h"
#include "host.h"
#include "small.h"
#include "clip.h"
#include "robot.h"

enum { MV_ROBOT = 51,           /* 0: is it busy?  1, x, y (of 65536), ms: go there;  2, button, down; */
                                /* 3, ms: wait;  4, scan code, another one or 0, ms: a key;  5: forget all of it */
       MV_CAPTION = 52,         /* text or 0; 2: the user has clicked on it */
       MOST = 64 };

typedef struct
{
	int what, a, b, ms;
} JOB;

static JOB job[MOST];
static int first, jobs;
static double at, from_x, from_y, x = 0.5, y = 0.5;     /* ms since this one began; where it began; now */
static bool began, moving;
static _Atomic bool last_one;           /* it has moved the mouse, not the user */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char *text;
static uint32_t number;
static bool stop;

void robot_saw(double nx, double ny)
{
	last_one = moving;
	if (!moving)
	{
		x = nx;
		y = ny;
	}
}

bool robot_hand(void)
{
	return last_one;
}

void robot_step(double rate)
{
	double ms = 1000 / (rate > 10 ? rate : 60), t;
	JOB *j;

	if (!jobs)
		return;
	j = &job[first];
	if (!began)
	{
		began = true;
		at = 0;
		from_x = x;
		from_y = y;
		if (j->what == 2)
			host_button(j->a, j->b);
		if (j->what == 4)
		{
			host_key(j->a, true);
			if (j->b)
				host_key(j->b, true);
		}
	}
	at += ms;
	if (j->what == 1)
	{
		t = j->ms > 0 && at < j->ms ? at / j->ms : 1;
		t = t * t * (3 - 2 * t);                /* as a hand: it starts and stops gently */
		x = from_x + (j->a / 65536.0 - from_x) * t;
		y = from_y + (j->b / 65536.0 - from_y) * t;
		moving = true;
		host_mouse_at(x, y);
		moving = false;
	}
	if (at < j->ms + (j->what == 1 ? 60 : 0))       /* the machine must see where it is before a click */
		return;
	if (j->what == 4)
	{
		if (j->b)
			host_key(j->b, false);
		host_key(j->a, false);
	}
	first = (first + 1) % MOST;
	jobs--;
	began = false;
}

static void add(int what, int a, int b, int ms)
{
	JOB *j = &job[(first + jobs) % MOST];

	if (jobs == MOST)
		return;
	j->what = what;
	j->a = a;
	j->b = b;
	j->ms = ms < 0 ? 0 : ms > 60000 ? 60000 : ms;
	jobs++;
}

static void say(const uint8_t *s, int n)
{
	char *t;

	t = s ? clip_text(s, n) : strdup("");
	pthread_mutex_lock(&lock);
	if (!s)
		stop = false;
	if (t && text && !strcmp(t, text))
	{
		pthread_mutex_unlock(&lock);
		free(t);
		return;
	}
	if (t && *t)
		fprintf(stderr, "caption: %s\n", t);
	free(text);
	text = t;
	number++;
	pthread_mutex_unlock(&lock);
}

bool robot_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t a[4];
	int i;

	if (what != MV_ROBOT && what != MV_CAPTION)
		return false;
	for (i = 0; i < 4; i++)
		a[i] = STMemory_ReadLong(stack + i * 4);
	*ret = 1;
	if (what == MV_CAPTION)
	{
		say(a[0] ? small_memory(a[0], 1000) : NULL, 1000);
		if (stop)
			*ret = 2;
		return true;
	}
	switch (a[0])
	{
	case 0:
		*ret = jobs != 0;
		break;
	case 1:
		add(1, (int)a[1], (int)a[2], (int)a[3]);
		break;
	case 2:
		add(2, a[1] & 1, a[2] != 0, 80);
		break;
	case 3:
		add(3, 0, 0, (int)a[1]);
		break;
	case 4:
		add(4, a[1] & 127, a[2] & 127, a[3] ? (int)a[3] : 80);
		break;
	case 5:
		robot_reset();
		break;
	}
	return true;
}

void robot_reset(void)
{
	jobs = 0;
	began = false;
	if (text && *text)
		say(NULL, 0);
}

char *robot_caption(uint32_t *serial)
{
	char *t = NULL;

	pthread_mutex_lock(&lock);
	if (*serial != number)
	{
		*serial = number;
		t = strdup(text ? text : "");
	}
	pthread_mutex_unlock(&lock);
	return t;
}

void robot_stop(void)
{
	stop = true;
}
