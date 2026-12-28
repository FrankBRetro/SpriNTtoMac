/*
 * usage.c - what goes through: files, network, system calls.  Dasher shows it
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <time.h>
#include <sys/resource.h>
#include "main.h"
#include "stMemory.h"
#include "small.h"
#include "net.h"
#include "smp.h"
#include "usage.h"

enum { MV_USAGE = 105 };        /* address, how many longs: fills them in, returns how many there are.  0: the time in ms; */
                                /* 1, 2: KB read from the Mac's folders and written, 3: how many times; 4, 5: bytes */
                                /* from the network and to it, 6: sockets; 7: pictures on the display; 8: system calls */
                                /* that the other processors did themselves, 9: that they sent to the first; */
                                /* 10: KB of the Mac's memory that we have.  All of them only grow, but 6 and 10 */

static USAGE own;
USAGE *usage = &own;

void usage_add(int what, uint64_t n)
{
	atomic_fetch_add_explicit(&usage->n[what], n, memory_order_relaxed);
}

/* for the engine */
void SprintHost_File(long bytes, int written);
void SprintHost_File(long bytes, int written)
{
	if (bytes > 0)
		usage_add(written ? USE_WRITTEN : USE_READ, bytes);
	usage_add(USE_FILES, 1);
}

bool usage_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t v[11], n;
	struct timespec ts;
	struct rusage r;
	uint64_t did = 0, sent = 0;
	uint8_t *p;
	int i;

	if (what != MV_USAGE)
		return false;
	n = STMemory_ReadLong(stack + 4);
	n = n > 11 ? 11 : n;
	*ret = 11;
	p = n ? (uint8_t *)small_memory(STMemory_ReadLong(stack), n * 4) : NULL;
	if (!p)
		return true;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	getrusage(RUSAGE_SELF, &r);
	smp_calls(&did, &sent);
	v[0] = (uint32_t)((uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
	v[1] = (uint32_t)(atomic_load(&usage->n[USE_READ]) >> 10);
	v[2] = (uint32_t)(atomic_load(&usage->n[USE_WRITTEN]) >> 10);
	v[3] = (uint32_t)atomic_load(&usage->n[USE_FILES]);
	v[4] = (uint32_t)atomic_load(&usage->n[USE_IN]);
	v[5] = (uint32_t)atomic_load(&usage->n[USE_OUT]);
	v[6] = (uint32_t)net_sockets();
	v[7] = (uint32_t)atomic_load(&usage->n[USE_PICTURES]);
	v[8] = (uint32_t)did;
	v[9] = (uint32_t)sent;
#ifdef __APPLE__
	v[10] = (uint32_t)(r.ru_maxrss >> 10);
#else
	v[10] = (uint32_t)r.ru_maxrss;
#endif
	for (i = 0; i < (int)n; i++, p += 4)
	{
		p[0] = v[i] >> 24;
		p[1] = v[i] >> 16;
		p[2] = v[i] >> 8;
		p[3] = v[i];
	}
	return true;
}
