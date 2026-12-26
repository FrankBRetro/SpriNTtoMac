/*
 * audio.h - sound of several programs at once
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AUDIO_H
#define AUDIO_H

#include <stdint.h>
#include <stdbool.h>

bool audio_native(uint32_t what, uint32_t arg, uint32_t *ret);
void audio_mix(int16_t *out, int n, int rate);  /* adds what the programs play, from any thread */
void audio_stop(void);                          /* the machine starts again */

#endif
