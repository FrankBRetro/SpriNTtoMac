/*
 * prelude.h - comes first in every file of a SpIDE project that becomes a native program: what its C library has and others do not
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#ifndef PRELUDE_H
#define PRELUDE_H
#include <stddef.h>
#include <strings.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>
#include <ctype.h>
#include <math.h>
/* programs copy a text onto itself some letters further left: there that works, in every C library it does not */
#undef strcpy
#undef memcpy
#define strcpy(d, s) _sp_strcpy(d, s)
#define memcpy(d, s, n) memmove(d, s, n)
static inline char *_sp_strcpy(char *d, const char *s) { return (char *)memmove(d, s, strlen(s) + 1); }
/* 15 bits, and the same numbers as on an Atari */
#undef RAND_MAX
#define RAND_MAX 32767
#define rand() _sp_rand()
#define srand(n) _sp_srand(n)
int _sp_rand(void);
void _sp_srand(unsigned n);
extern void (*_lib_lock)(int on);
extern short _debugged;
/* names of the computer's C library that programs have for something else */
#define daemon _sp_daemon
#define logl _sp_logl
#define stricmp strcasecmp
#define strnicmp strncasecmp
#ifndef __LITTLE_ENDIAN__
#define __LITTLE_ENDIAN__ 1
#endif
#endif
