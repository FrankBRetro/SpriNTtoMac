/*
 * smp.h - more than one 68030
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef SMP_H
#define SMP_H

#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

/* what the other processors need to know to be the same machine; count: with the first */
void smp_init(char *const *settings, int n, int count);
int smp_cpus(void);                      /* how many processors the machine has now */
void smp_stop(void);                    /* all of them, now */
void smp_hold(bool hold);               /* the machine pauses */
/* a call from the machine: SMP_... */
bool smp_native(uint32_t what, uint32_t arg, uint32_t arg2, uint32_t *ret);

/* system calls that the other processors did themselves, and those that they left to the first one */
void smp_calls(uint64_t *did, uint64_t *sent);
/* all processes of the kernel, for tests */
void smp_list(FILE *out);

/* main() asks first: is this process one of the others? Then it does not return */
void smp_main(int argc, const char *const *argv);

#endif
