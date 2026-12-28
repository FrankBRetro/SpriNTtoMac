/*
 * usage.h - what goes through: files, network, system calls.  For all processors together
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef USAGE_H
#define USAGE_H

#include <stdint.h>
#include <stdbool.h>
#include <stdatomic.h>

enum { USE_READ, USE_WRITTEN, USE_FILES, USE_IN, USE_OUT, USE_PICTURES, USE_MOST };

typedef struct { atomic_ullong n[USE_MOST]; } USAGE;

extern USAGE *usage;                    /* smp.c puts it where all processors see it */
void usage_add(int what, uint64_t n);
bool usage_native(uint32_t what, uint32_t stack, uint32_t *ret);

#endif
