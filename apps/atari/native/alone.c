/*
 * alone.c - what Hatari's engine asks SpriNTtoMac for, if it is a program of its own
 *
 * SpriNTtoMac. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * In SpriNTtoMac several processors share the machine's memory, files are counted for
 * each program, and so on (host/smp.c, clip.c, usage.c).  This Atari has one processor.
 */
#define _GNU_SOURCE
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "main.h"
#include "m68000.h"

#define ALL_4GB ((size_t)1 << 32)

void SprintHost_Opens(const char *name);
void SprintHost_FileIs(int i, int fd);
void SprintHost_FileUsed(int i, int fd);
void SprintHost_File(long bytes, int written);

void SprintHost_Opens(const char *name)         { (void)name; }
void SprintHost_FileIs(int i, int fd)           { (void)i; (void)fd; }
void SprintHost_FileUsed(int i, int fd)         { (void)i; (void)fd; }
void SprintHost_File(long bytes, int written)   { (void)bytes; (void)written; }
bool SprintHost_Poll(bool wait)                 { (void)wait; return false; }
void SprintHost_OthersStop(void)                { }
void SprintHost_CodeChanged(void)               { }          /* the JIT's, for the others */

/* the 68k's 4 GB in one piece, for the JIT; only what is used takes memory */
uint8_t *SprintHost_Memory(void)
{
	static uint8_t *base;
	int flags = MAP_PRIVATE | MAP_ANONYMOUS;
	void *p;

#ifdef MAP_NORESERVE
	flags |= MAP_NORESERVE;
#endif
	if (!base)
	{
		p = mmap(NULL, ALL_4GB, PROT_READ | PROT_WRITE, flags, -1, 0);
		if (p != MAP_FAILED)
			base = p;
	}
	return base;
}
