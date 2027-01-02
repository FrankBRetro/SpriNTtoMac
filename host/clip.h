/*
 * clip.h - text from the Mac's clipboard to GEM's, and back
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef CLIP_H
#define CLIP_H

#include <stdbool.h>
#include <stdint.h>

/* 'drive' is the folder that is C:, 'text' is UTF-8 with \n */
bool clip_put(const char *drive, const char *text);
/* the text that a program has put there since the last time, or NULL.  Ask twice a
 * second; free() it */
char *clip_changed(const char *drive);

/* a program opens SCRAP.TXT to read it: 'want' can put something newer there first.  It is called by the machine's thread */
void clip_ask(void (*want)(void));
/* has a program put text there that clip_changed() has not told yet? */
bool clip_waiting(const char *drive);

/* the same characters, as if somebody had typed them: for any program */
void clip_type(const char *text);
bool clip_native(uint32_t what, uint32_t number, uint32_t *ret);

char *clip_text(const unsigned char *s, size_t n);        /* the Atari's characters as UTF-8; free() it */

#endif
