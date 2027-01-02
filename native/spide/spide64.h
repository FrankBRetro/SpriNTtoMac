/*
 * spide64.h - between the parts that SpIDE's library needs in a native program
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#ifndef SPIDE64_H
#define SPIDE64_H
#include <stdbool.h>
#include <stdint.h>

extern int _nv_threads;                 /* how many there are beside the first one */
bool _nv_others(void);                  /* is there another thread, or a message of one that has ended? */
bool _nv_message(short *msg);           /* one that a thread of ours has sent */
void _nv_let_others(void);              /* other threads that want to call the system get their turn */
int gemtrap(void *block, int which);

#endif
