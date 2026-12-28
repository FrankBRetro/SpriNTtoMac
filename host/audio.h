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
void audio_note(const uint8_t *m, int n);       /* a MIDI message goes out: for the mixer */


/*
 * For the front end.  Times are in ns: of a sound it gives to host_sound() until it is heard, and
 * of one that is at the microphone until it comes to host_sound_in().
 */
void host_sound_in(const int16_t *stereo, int n, int rate);     /* the microphone, from any thread */
void host_sound_in_state(int state);            /* AUDIO_IN_... of spraudio.h */
void host_sound_late(int64_t out, int64_t in);
typedef struct
{
	void (*record)(bool on);                /* somebody wants the microphone, or nobody any more */
	/* the k-th device from 0; false: there is none.  k 0 is what the system says */
	bool (*device)(bool input, int k, char name[64], bool *chosen);
	void (*choose)(bool input, int k);
	void (*midi)(int port, const uint8_t *m, int n, int64_t after);  /* to be sent in so many ns */
	void (*midi_listen)(int port, bool on);
	void (*instruments)(int volume);        /* how loud the notes of port 1 are, 0 to 256 */
} SOUND_FRONT;
void host_sound_front(const SOUND_FRONT *f);
void host_midi_port(int port, bool input, bool there, const char *name);        /* port 1 to 64 */
void host_midi_from(int port, const uint8_t *m, int n, int64_t ago);

#endif
