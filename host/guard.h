/*
 * guard.h - does a program only touch what is its own?
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GUARD_H
#define GUARD_H

#include <stdbool.h>
#include <stdint.h>

#define GUARD_TABLE 80                  /* from the kernel, for native(): kernel/mem.c, mem_guard() */

/* the setting memprot: "log" writes down each instruction that does what protection would not allow, and lets it
 * go on.  Then there is one processor, and no JIT.  Before the machine starts */
void guard_set(const char *how);
bool guard_on(void);
bool guard_native(uint32_t what, uint32_t arg, uint32_t *ret);

#endif
