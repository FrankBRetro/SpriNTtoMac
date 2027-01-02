/*
 * nv.h - inside the library for native programs: letters to the stub
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#ifndef NV_H
#define NV_H

#include <stdint.h>
#include <stddef.h>
#include "../include/sprint64.h"

/* highest byte first, as the 68030 has it */
static inline void nv_w(void *p, int v)       { uint8_t *b = p; b[0] = (uint8_t)(v >> 8); b[1] = (uint8_t)v; }
static inline void nv_l(void *p, uint32_t v)  { uint8_t *b = p; b[0] = (uint8_t)(v >> 24); b[1] = (uint8_t)(v >> 16); b[2] = (uint8_t)(v >> 8); b[3] = (uint8_t)v; }
static inline short nv_gw(const void *p)      { const uint8_t *b = p; return (short)(b[0] << 8 | b[1]); }
static inline uint32_t nv_gl(const void *p)   { const uint8_t *b = p; return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }

/*
 * One call of the program: nv_begin(), then what it needs in the mailbox with nv_room() and nv_text(), then
 * nv_add(), and nv_send() sends it with all that are waiting.  Without it, it waits for the next one that is
 * sent, or nv_flush().  nv_done() at the end.  Between nv_begin() and nv_done() no other thread gets in.
 */
void nv_begin(size_t room);             /* so much will be wanted at most */
void *nv_room(size_t n);
uint32_t nv_text(const char *s);        /* the machine's address of a copy, or of s itself if it is there */
uint8_t *nv_add(int trap, const void *args, int bytes);   /* where the result will be */
int32_t nv_send(const uint8_t *result);
void nv_done(void);
int32_t nv_end(const uint8_t *result);                    /* nv_send() and nv_done() */

/* arguments: w a word, l a long */
int32_t nv_call(int trap, const char *fmt, ...);
/* this part of the machine's memory is the program's to write into (whole pages of this computer), or not any more */
void nv_writable(const void *p, size_t n, int yes);
#define NV_PAGE 16384

void nv_folders(void);                  /* paths.c */

#endif
