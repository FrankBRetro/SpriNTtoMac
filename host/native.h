/*
 * native.h - programs for the computer's own processor, as processes of SpriNT
 *
 * SpriNTtoMac. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef NATIVE_H
#define NATIVE_H

#include <stdint.h>
#include <stdbool.h>

enum { NATIVE_OP = 120 };               /* the number of the native call; what: see native.c */

/* struct at arg: seven longs, see kernel/native.c */
uint32_t native_call(uint32_t op);
bool native_changed(void);              /* since the last time: has one of them a wish, or ended? */
bool native_busy(void);                 /* does one of them work for somebody who waits? */
int native_bell(void);                  /* a pipe that has a byte in it then, or -1 */
void native_quiet(void);                /* empties it */
void native_key(int code, bool down);
bool native_move(int dx, int dy);       /* the captured mouse; true: a program has taken it */
void native_mouse_free(void);
void native_forget(void);               /* the machine begins again */
void native_end(void);                  /* all of them: the machine stops */

/* smp.c: the memory that others can have, its size, or -1 */
int SprintHost_MemoryFile(uint64_t *size);
#endif
