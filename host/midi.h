/*
 * midi.h - what the machine sends to its MIDI port, and what comes from there
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef MIDI_HOST_H
#define MIDI_HOST_H

#include <stdint.h>
#include <stdbool.h>

/* for the front end: gets whole messages, from any thread; n may be large (system exclusive) */
void host_midi(void (*to)(const uint8_t *message, int n));
/* programs from the time before General MIDI mean the instruments of the Roland MT-32 */
void host_midi_mt32(bool on);
void host_midi_in(const uint8_t *bytes, int n); /* from an instrument, for the machine */

/* the engine's MIDI port (src/midi.c there), byte by byte */
void midi_out(uint8_t byte);
int midi_in(void);                      /* the next one, or -1 */
void midi_instrument(uint8_t *message, int n);  /* another number, if host_midi_mt32() says so */
extern bool midi_at_once;               /* the port is always free */
void midi_quiet(void);                  /* the machine starts again: no note may stay */

#endif
