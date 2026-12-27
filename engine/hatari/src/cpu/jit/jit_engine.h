/*
 * jit_engine.h - what our engine needs from the JIT
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef JIT_ENGINE_H
#define JIT_ENGINE_H

extern uae_u8 *jit_natmem;      /* the 68k's address 0 is there, and all other memory where it belongs */
extern uae_u8 *jit_readable;    /* for each 64 KB: may compiled code read there itself? */
extern uae_u8 *jit_writable;
extern uae_u8 jit_code_at[];    /* for each 64 KB: has there ever been a block? */
extern uae_u8 jit_code_in[];    /* the same for each 4 KB */
extern int jit_countdown;       /* how many instructions until the clock is looked at */
extern bool jit_on;

uae_u8 *jit_memory(uae_u8 *base);       /* the 68k's 4 GB start there */
void jit_map(uaecptr addr, bool readable, bool writable);
void jit_init(void);            /* after the tables of the interpreter were built */
void jit_run(void);             /* until it has to look at regs.spcflags or the clock */
void jit_flush(void);           /* code may have changed */
void jit_flush_part(uaecptr a, uae_u32 n);
void jit_report(void);

#endif
