/*
 * files.h - files and folders that are cut, copied and pasted: between our desktop and the Mac
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef FILES_H
#define FILES_H

#include <stdbool.h>
#include <stdint.h>

/* ---- the app's side, in its own thread ---- */

/* what the desktop has cut or copied since the last time, as paths of the Mac; the last one is NULL.  NULL: nothing.
 * Free each of them and the list */
char **files_to_mac(void);
/* the desktop wants to paste: answer with one of the two below */
bool files_wanted(void);
void files_from_mac(char *const *path, int n);  /* these are on the clipboard; 0: no files */
void files_still_ours(void);                    /* what files_to_mac() has given is still there */

/* ---- the machine's side ---- */
bool files_native(uint32_t what, uint32_t stack, uint32_t *ret);

#endif
