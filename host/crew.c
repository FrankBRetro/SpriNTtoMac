/*
 * crew.c - work for several of the Mac's cores at once: see crew.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <time.h>
#ifdef __APPLE__
#include <pthread/qos.h>
#endif
#include "crew.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, busy = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t begin = PTHREAD_COND_INITIALIZER, ready = PTHREAD_COND_INITIALIZER;
static bool there[CREW_MOST];
static atomic_uint on = 1;
static atomic_ullong worked[CREW_MOST];         /* ns */

/* what is to be done now: under the lock, but for 'next' */
static struct { void (*job)(void *, int); void *arg; int count; } now;
static unsigned round, called;                  /* called: who shall help with it */
static int away;                                /* helpers that are still at it */
static atomic_int next;

static uint64_t ns(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}

static void work(void (*job)(void *, int), void *arg, int count)
{
	int i;

	while ((i = atomic_fetch_add(&next, 1)) < count)
		job(arg, i);
}

static void *helper(void *me)
{
	int n = (int)(intptr_t)me;
	unsigned done = 0;

	pthread_mutex_lock(&lock);
	for (;;)
	{
		uint64_t t;
		void (*job)(void *, int);
		void *arg;
		int count;

		while (round == done || !(called >> n & 1))
			pthread_cond_wait(&begin, &lock);
		done = round;
		called &= ~(1u << n);
		job = now.job;
		arg = now.arg;
		count = now.count;
		pthread_mutex_unlock(&lock);
		t = ns();
		work(job, arg, count);
		atomic_fetch_add(&worked[n], ns() - t);
		pthread_mutex_lock(&lock);
		if (!--away)
			pthread_cond_signal(&ready);
	}
	return NULL;
}

void crew_for(int count, void (*job)(void *arg, int i), void *arg)
{
	unsigned who = atomic_load(&on) & ~1u;
	int i, n = 0;

	/* alone, or somebody else has them: that is no reason to wait */
	if (!who || count < 2 || pthread_mutex_trylock(&busy))
	{
		for (i = 0; i < count; i++)
			job(arg, i);
		return;
	}
	pthread_mutex_lock(&lock);
	for (i = 1; i < CREW_MOST; i++)
		if (who >> i & 1)
		{
			if (!there[i])
			{
				pthread_t t;
				pthread_attr_t a;

				pthread_attr_init(&a);
#ifdef __APPLE__
				pthread_attr_set_qos_class_np(&a, QOS_CLASS_USER_INITIATED, 0);
#endif
				pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
				there[i] = pthread_create(&t, &a, helper, (void *)(intptr_t)i) == 0;
				pthread_attr_destroy(&a);
			}
			if (there[i])
				n++;
			else
				who &= ~(1u << i);
		}
	now.job = job;
	now.arg = arg;
	now.count = count;
	atomic_store(&next, 0);
	away = n;
	called = who;
	round++;
	pthread_cond_broadcast(&begin);
	pthread_mutex_unlock(&lock);
	work(job, arg, count);
	pthread_mutex_lock(&lock);
	/* who has not even begun is not needed any more */
	for (i = 1; i < CREW_MOST; i++)
		if (called >> i & 1)
			away--;
	called = 0;
	while (away > 0)
		pthread_cond_wait(&ready, &lock);
	pthread_mutex_unlock(&lock);
	pthread_mutex_unlock(&busy);
}

void crew_mask(uint32_t mask)
{
	atomic_store(&on, (mask & ((1u << CREW_MOST) - 1)) | 1);
}

int crew_size(void)
{
	unsigned m = atomic_load(&on);
	int n = 0;

	for (; m; m >>= 1)
		n += m & 1;
	return n;
}

uint32_t crew_worked(int cpu)
{
	return cpu < 0 || cpu >= CREW_MOST ? 0 : (uint32_t)(atomic_load(&worked[cpu]) / 5000000);
}
