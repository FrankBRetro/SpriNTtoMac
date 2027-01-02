/*
 * sprint64.h - native programs: what they have beside GEM and GEMDOS
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * Pointers have 64 bits here and 32 in the machine.  The functions of gem.h and mint/osbind.h take
 * and give pointers as usual.  Only who reads addresses out of the machine's memory himself
 * needs nv_ptr() and nv_addr(), and nv_word() and nv_long(), as the highest byte comes first there.
 */
#ifndef SPRINT64_H
#define SPRINT64_H

#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

void *nv_ptr(uint32_t address);         /* 0: NULL */
uint32_t nv_addr(const void *p);        /* 0: it is not in the machine's memory (malloc() is not, Malloc() is) */
int nv_word(const void *p);
int32_t nv_long(const void *p);
void nv_set_word(void *p, int v);
void nv_set_long(void *p, int32_t v);

/* fopen(), open(), stat(), opendir() and the others of the C library take SpriNT's names, too: "C:\\FOLDER\\NAME",
   "FOLDER\\NAME" in the current folder.  They go straight to the computer's files.  nv_fopen() opens with
   SpriNT: pipes, devices and all that is in "U:\\..." */
FILE *nv_fopen(const char *name, const char *mode);

/* what was drawn is shown at the latest with the next call that has a result; this sends it at once */
void nv_flush(void);

/* a pixel of a screen with 32 bits, as it is in memory */
static inline uint32_t nv_rgb(unsigned r, unsigned g, unsigned b)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	return r << 16 | g << 8 | b;
#else
	return b << 24 | g << 16 | r << 8;
#endif
}

int nv_processors(void);

/* the next key that was pressed or let go: its scan code, + 128 when it was let go; -1: none.  All keys,
   also those for other programs: only use them while your window is in front */
int nv_key(void);
int nv_stick(void);                     /* the joystick in port 1: up 1, down 2, left 4, right 8, fire 128 */

/* A game's mouse can go on for ever, GEM's stops at the edge of the screen.  front: the program's window is in
   front.  1: the user has given the mouse to it alone (Command-M on a Mac), and it went so far since the last call */
int nv_mouse(int front, int *dx, int *dy);

/* A native feature of SpriNTtoMac: its number, and n longs.  Those that are addresses need nv_addr() */
int32_t nv_feature(int what, const int32_t *args, int n);

/* the computer's name of a file of SpriNT.  to: as large as PATH_MAX.  NULL: it is not in one of the computer's folders */
char *nv_path(const char *name, char *to, size_t size);

#define SPRINT64 1

#ifdef __cplusplus
}
#endif
#endif
