/*
 * crew.h - work for several of the Mac's cores at once
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One helper for each of the machine's processors beside the first, which is whoever calls.
 * The user can switch processors off (Pulse does it, through SpriNT): their helpers rest, too,
 * and what they do counts as the work of that processor.
 */
#ifndef CREW_H
#define CREW_H

#include <stdint.h>

#define CREW_MOST 16

/* job(arg, 0) to job(arg, count - 1), in any order; it is back when all are done */
void crew_for(int count, void (*job)(void *arg, int i), void *arg);
/* bit n: processor n is there and on; the first always is */
void crew_mask(uint32_t mask);
int crew_size(void);
/* how long that processor's helper has worked, in ticks of 5 ms */
uint32_t crew_worked(int cpu);

#endif
