/*
 * crew.h - work for all processors: threads of this program that take the next piece by themselves
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef CREW_H
#define CREW_H

int crew_size(void);                    /* how many work: as many as processors are on */
/* f(0, p) to f(n - 1, p), at the same time and in any order; back when all of them are done.
 * f() makes no system calls and changes nothing that another piece uses */
void crew_do(int n, void (*f)(int i, void *p), void *p);

#endif
