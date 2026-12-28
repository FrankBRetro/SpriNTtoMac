/*
 * midi.c - what the machine sends to its MIDI port, and what comes from there
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * On the cable are bytes, and a program may leave out the first one of a message if it is
 * the same as before. The Mac wants whole messages: they are put together here.
 */
#include <pthread.h>
#include <string.h>
#include "midi.h"
#include "audio.h"

#define EXCLUSIVE 65536         /* the longest system exclusive message */
/* the instruments of an MT-32, as numbers of General MIDI that sound like them */
static const uint8_t mt32[128] =
{
	0, 1, 0, 2, 4, 4, 5, 3,         16, 17, 18, 16, 16, 19, 20, 21,
	6, 6, 6, 7, 7, 7, 8, 112,       62, 62, 63, 63, 38, 38, 39, 39,
	88, 95, 52, 98, 97, 99, 14, 54, 102, 96, 53, 102, 81, 100, 14, 80,
	48, 48, 49, 45, 41, 40, 42, 42, 43, 46, 45, 24, 25, 28, 27, 104,
	32, 32, 34, 33, 36, 37, 35, 35, 79, 73, 72, 72, 74, 75, 64, 65,
	66, 67, 71, 71, 68, 69, 70, 22, 56, 59, 57, 57, 60, 60, 58, 61,
	61, 11, 11, 98, 14, 9, 14, 13,  12, 107, 107, 77, 78, 78, 76, 76,
	47, 117, 127, 118, 118, 116, 115, 119, 115, 112, 55, 124, 123, 0, 14, 117
};

#define IN 4096                 /* a power of two */

static void (*send)(const uint8_t *message, int n);
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static uint8_t message[EXCLUSIVE];
static int have, need;
static uint8_t running;                 /* the last first byte, or 0 */
static bool exclusive;
static uint8_t in[IN];
static unsigned in_put, in_get;
static volatile bool old;
bool midi_at_once = true;

void host_midi(void (*to)(const uint8_t *message, int n))
{
	send = to;
}

void host_midi_in(const uint8_t *bytes, int n)
{
	pthread_mutex_lock(&lock);
	/* all of it, or nothing: half a message would only confuse */
	if (IN - (in_put - in_get) >= (unsigned)n)
		while (n-- > 0)
			in[in_put++ % IN] = *bytes++;
	pthread_mutex_unlock(&lock);
}

void host_midi_mt32(bool on)
{
	old = on;
}

int midi_in(void)
{
	int c = -1;

	if (in_put == in_get)
		return -1;
	pthread_mutex_lock(&lock);
	if (in_put != in_get)
		c = in[in_get++ % IN];
	pthread_mutex_unlock(&lock);
	return c;
}

void midi_instrument(uint8_t *m, int n)
{
	if (old && n == 2 && (m[0] & 0xf0) == 0xc0 && m[0] != 0xc9)
		m[1] = mt32[m[1] & 127];
}

static int length(uint8_t first)
{
	switch (first & 0xf0)
	{
	case 0xc0: case 0xd0:
		return 2;
	case 0xf0:
		return first == 0xf2 ? 3 : first == 0xf1 || first == 0xf3 ? 2 : 1;
	}
	return 3;
}

static void whole(void)
{
	midi_instrument(message, have);
	audio_note(message, have);
	if (send && have)
		send(message, have);
	have = 0;
}

void midi_out(uint8_t byte)
{
	if (byte >= 0xf8)               /* a clock: may come in the middle of another message */
	{
		if (send)
			send(&byte, 1);
		return;
	}
	if (byte & 0x80)
	{
		if (exclusive)
		{
			exclusive = false;
			if (byte == 0xf7 && have < EXCLUSIVE)
			{
				message[have++] = byte;
				whole();
				return;
			}
		}
		have = 0;
		if (byte == 0xf7)
			return;
		running = byte < 0xf0 ? byte : 0;
		exclusive = byte == 0xf0;
		message[have++] = byte;
		need = length(byte);
		if (!exclusive && need == 1)
			whole();
		return;
	}
	if (exclusive)
	{
		if (have < EXCLUSIVE - 1)
			message[have++] = byte;
		else
			exclusive = false, have = 0;
		return;
	}
	if (!have)
	{
		if (!running)
			return;
		message[have++] = running;
		need = length(running);
	}
	message[have++] = byte;
	if (have == need)
		whole();
}

void midi_quiet(void)
{
	uint8_t m[3];
	int i;

	have = 0;
	running = 0;
	exclusive = false;
	in_get = in_put;
	for (i = 0; send && i < 16; i++)
	{
		m[0] = 0xb0 | i;
		m[1] = 120;             /* all sound off */
		m[2] = 0;
		send(m, 3);
		m[1] = 121;             /* all controllers as at the start */
		send(m, 3);
	}
}
