/*
 * audio.c - sound of several programs at once
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each U:\DEV\AUDIO that a program has open is a stream here, and so is what it plays
 * with the XBIOS (src/audio.c in SpriNT has both). A stream has its own rate, format and
 * volume, and either gets its sound in pieces (AU_WRITE), or plays it from the program's
 * memory (AU_BUFFER). audio_mix() puts all of them together. Nothing here waits: what
 * cannot be done at once is EAGAIN, and the kernel asks with AU_CHANGED when somebody waits.
 *
 * Version 2 (AU_SHARE): the program's rings in its own memory, with counters that both sides
 * read; frame n is due when 'played' is n.  The microphone goes to those who want it, bent to
 * the clock of the loudspeaker, as two devices never run equally fast. MIDI waits here until its
 * frame is mixed, and is handed over with the time that is left.
 */
#include <math.h>
#include <pthread.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "configuration.h"
#include "mfp.h"
#include "stMemory.h"
#include "audio.h"

#define MOST 64
#define LEN 65536u              /* frames, a power of two */
#define M_EAGAIN (-326)
#define M_EIHNDL (-37)
#define M_ENHNDL (-35)
#define M_ERANGE (-64)
#define M_EACCDN (-36)
#define M_ENSMEM (-39)
#define ASK 0xffffffffu

enum { AU_OP = 100 };
enum { AU_THERE, AU_OPEN, AU_CLOSE, AU_WRITE, AU_ROOM, AU_CHANGED, AU_RATE, AU_FORMAT, AU_CHANNELS,
       AU_VOLUME, AU_PAUSE, AU_FLUSH, AU_WAITING, AU_PLAYED, AU_LENGTH, AU_BUFFER, AU_PLAY, AU_PLACE,
       AU_MASTER, AU_LIST, AU_VOLUME_OF, AU_KILL,
       AU_SHARE, AU_WATCH, AU_DEVICES, AU_CHOOSE, AU_PORTS, AU_MOPEN, AU_MCLOSE, AU_MSEND, AU_MREAD,
       AU_MFORGET, AU_MREADY, AU_RBUFFER, AU_RECORD, AU_RPLACE };

#define PORTS 64
#define MIC 32768u              /* frames, a power of two */
#define EVENTS 4096             /* that wait, for each stream */

/* AUDIOSHARE in spraudio.h: the offsets */
enum { S_RATE = 0, S_FRAMES = 4, S_OUT = 8, S_IN = 12, S_CHANNELS = 16, S_WRITTEN = 32, S_PLAYED = 36, S_MISSED = 40,
       S_RECORDED = 44, S_LOST = 48, S_OUT_LATE = 52, S_IN_LATE = 56, S_IN_STATE = 60, S_SIZE = 80 };

typedef struct EVENT
{
	struct EVENT *next;
	uint32_t frame;
	int port, n;
	uint8_t bytes[];
} EVENT;

/* where somebody is in what the microphone has said */
typedef struct
{
	bool runs;
	uint64_t at;                    /* frames << 32 */
	double level;                   /* how much there is in hand, smoothed */
} TAP;

/* formats: the bits, and ... */
#define UNSIGNED 0x100          /* 8 bits: 128 is silence */
#define LITTLE   0x100          /* 16 bits: the low byte first */

typedef struct
{
	bool used, closing, paused;
	int pid;
	char name[16];
	uint32_t rate, format, channels;
	int left, right;                /* 0 to 256 */
	uint32_t phase;                 /* between two frames, in 1/65536 */
	int peak;                       /* the loudest since somebody has asked */
	uint32_t played;                /* frames */
	bool plain;                     /* nobody has said what it is: look for a WAV's head */
	uint32_t skip;                  /* bytes of that head */
	uint8_t part[4];                /* of a frame */
	int parts;

	int16_t (*ring)[2];
	unsigned in, out, limit;
	bool watch, lets;               /* somebody waits for room; it flows */

	/* or from the program's memory */
	const uint8_t *ram, *at, *end;
	uint32_t base;                  /* where 'ram' is for the program */
	const uint8_t *next, *next_end; /* what comes after this round */
	uint32_t next_base;
	bool on, loop;
	int tell;                       /* bit 0: timer A, bit 1: MFP's line 7, at the end of a round */

	/* recording into the program's memory, with the XBIOS */
	uint8_t *rec, *rec_at, *rec_end, *rec_next, *rec_next_end;
	uint32_t rec_base, rec_next_base;
	bool rec_on, rec_loop;
	int rec_tell;
	uint32_t rec_phase;
	TAP rec_tap;

	/* version 2 */
	uint8_t *share, *s_out, *s_in;
	uint32_t s_frames, s_channels, s_missed, s_lost;
	TAP tap;
	bool until;                     /* somebody waits for ... */
	uint32_t until_frame;
	int64_t mixed;                  /* when 'played' was last changed */
	uint64_t opened;                /* a bit for each MIDI port */
	uint16_t rang[PORTS];           /* the channels that were used on it */
	EVENT *due, *came, **came_end;  /* due: the earliest first */
	int dues, cames;
	bool mwatch;
} STREAM;

static STREAM stream[MOST];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int master = 256;
static int rounds_a, rounds_7;          /* ends of buffers that the machine does not know yet */
static bool line_low;

static SOUND_FRONT front;
static int16_t mic[MIC][2];
static uint64_t mic_in;                 /* frames that have come */
static int mic_rate, mic_state, mic_chunk;
static bool mic_wanted;
static int64_t late_out, late_in;
static struct { char name[64]; bool input, there; } port[PORTS];

static int64_t now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000LL + t.tv_nsec;
}

/* longs in the program's memory, which it reads and writes meanwhile */
static uint32_t get(const uint8_t *p)
{
	if ((uintptr_t)p & 3)
		return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
	return __builtin_bswap32(__atomic_load_n((const uint32_t *)(const void *)p, __ATOMIC_ACQUIRE));
}

static void set(uint8_t *p, uint32_t v)
{
	if ((uintptr_t)p & 3)
	{
		p[0] = (uint8_t)(v >> 24);
		p[1] = (uint8_t)(v >> 16);
		p[2] = (uint8_t)(v >> 8);
		p[3] = (uint8_t)v;
		return;
	}
	__atomic_store_n((uint32_t *)(void *)p, __builtin_bswap32(v), __ATOMIC_RELEASE);
}

static uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0)
		return NULL;
	if (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt
	                       : addr + len > st && (addr < 0x00e00000 || addr + len > 0x00f00000))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static uint32_t framesize(const STREAM *s)
{
	return (s->format & 255) / 8 * s->channels;
}

static int one(const STREAM *s, const uint8_t *p)
{
	if ((s->format & 255) == 8)
		return (s->format & UNSIGNED ? *p - 128 : (int8_t)*p) * 256;
	return s->format & LITTLE ? (int16_t)(p[1] << 8 | p[0]) : (int16_t)(p[0] << 8 | p[1]);
}

static void frame(const STREAM *s, const uint8_t *p, int16_t f[2])
{
	f[0] = (int16_t)one(s, p);
	f[1] = s->channels == 2 ? (int16_t)one(s, p + (s->format & 255) / 8) : f[0];
}

/* ---- the mixer: the thread of the sound ---- */

/* the frame that is n behind the one that plays now, or false */
static bool look(STREAM *s, unsigned n, int16_t f[2])
{
	uint32_t size;
	const uint8_t *p;

	if (!s->ram)
	{
		if (s->in - s->out <= n)
			return false;
		memcpy(f, s->ring[(s->out + n) % LEN], 4);
		return true;
	}
	size = framesize(s);
	p = s->at + n * size;
	if (p + size > s->end)
	{
		if (!s->loop || !s->next)
			return false;
		p = s->next;
		if (p + size > s->next_end)
			return false;
	}
	frame(s, p, f);
	return true;
}

static void step(STREAM *s)
{
	s->played++;
	if (!s->ram)
	{
		s->out++;
		return;
	}
	s->at += framesize(s);
	if (s->at + framesize(s) <= s->end)
		return;
	if (s->tell & 1)
		rounds_a++;
	if (s->tell & 2)
		rounds_7++;
	if (s->loop && s->next && s->next < s->next_end)
	{
		s->ram = s->at = s->next;
		s->end = s->next_end;
		s->base = s->next_base;
	}
	else
	{
		s->on = false;
	}
}

static void add(STREAM *s, int32_t (*sum)[2], int n, int rate)
{
	uint32_t by = (uint32_t)((uint64_t)s->rate * 65536 / (unsigned)rate);
	int i, c, v, vol[2];

	vol[0] = s->left * master / 256;
	vol[1] = s->right * master / 256;
	for (i = 0; i < n; i++)
	{
		int16_t a[2], b[2];

		if (s->ram ? !s->on : false)
			return;
		if (!look(s, 0, a))
		{
			s->lets = false;
			if (s->ram)
				s->on = false;
			return;
		}
		if (!look(s, 1, b))
			memcpy(b, a, 4);
		for (c = 0; c < 2; c++)
		{
			v = a[c] + (int)(((int64_t)(b[c] - a[c]) * s->phase) >> 16);
			v = v * vol[c] / 256;
			if (abs(v) > s->peak)
				s->peak = abs(v);
			sum[i][c] += v;
		}
		s->phase += by;
		while (s->phase >= 65536)
		{
			s->phase -= 65536;
			if (!look(s, 0, a))
				break;
			step(s);
			if (s->ram && !s->on)
				break;
		}
	}
}

/* ---- the microphone ---- */

/* what shall be in hand: two pieces as it comes, for the two clocks never meet */
static double in_hand(void)
{
	return mic_chunk * 2 + 64;
}

/* the next n frames of the microphone at 'rate', to 'put'; without a microphone it is silence */
static void tap(TAP *t, uint32_t rate, int n, uint32_t *lost, void (*to)(STREAM *, int, int), STREAM *s)
{
	uint64_t by;
	double have, off;
	int i, c, v[2];

	if (mic_state != 2 || !mic_rate || (!t->runs && mic_in < in_hand()))
	{
		t->runs = false;
		while (n-- > 0)
			to(s, 0, 0);
		return;
	}
	have = mic_in - (t->at >> 32);
	if (!t->runs || have > MIC / 2)
	{
		if (t->runs && lost)
			*lost += (uint32_t)((have - in_hand()) * rate / mic_rate);
		t->at = (mic_in - (uint64_t)in_hand()) << 32;
		t->level = in_hand();
		t->runs = true;
	}
	t->level += (have - t->level) * 0.02;
	/* a little faster or slower: nobody hears one part in 200 */
	off = (t->level - in_hand()) / mic_rate * 0.5;
	off = off > 0.005 ? 0.005 : off < -0.005 ? -0.005 : off;
	by = (uint64_t)((double)mic_rate / rate * (1 + off) * 4294967296.0);
	for (i = 0; i < n; i++)
	{
		uint64_t k = t->at >> 32;
		int part = (int)(t->at >> 16 & 65535);

		if (k + 1 >= mic_in)            /* it is late */
		{
			if (lost)
				*lost += (uint32_t)(n - i);
			t->runs = false;
			for (; i < n; i++)
				to(s, 0, 0);
			return;
		}
		for (c = 0; c < 2; c++)
			v[c] = mic[k % MIC][c] + (int)((int64_t)(mic[(k + 1) % MIC][c] - mic[k % MIC][c]) * part >> 16);
		to(s, v[0], v[1]);
		t->at += by;
	}
}

static void to_ring(STREAM *s, int l, int r)
{
	uint32_t k = s->played++ & (s->s_frames - 1);
	uint8_t *p = s->s_in + k * 2 * s->s_channels;

	if (s->s_channels == 1)
		l = (l + r) / 2;
	p[0] = (uint8_t)(l >> 8);
	p[1] = (uint8_t)l;
	if (s->s_channels == 2)
	{
		p[2] = (uint8_t)(r >> 8);
		p[3] = (uint8_t)r;
	}
}

static void to_buffer(STREAM *s, int l, int r)
{
	int size = (int)framesize(s);

	if (!s->rec_on)
		return;
	if (s->channels == 1)
		l = (l + r) / 2;
	if ((s->format & 255) == 8)
	{
		s->rec_at[0] = (uint8_t)(l >> 8);
		if (size > 1)
			s->rec_at[1] = (uint8_t)(r >> 8);
	}
	else
	{
		s->rec_at[0] = (uint8_t)(l >> 8);
		s->rec_at[1] = (uint8_t)l;
		if (size > 2)
		{
			s->rec_at[2] = (uint8_t)(r >> 8);
			s->rec_at[3] = (uint8_t)r;
		}
	}
	s->rec_at += size;
	if (s->rec_at + size <= s->rec_end)
		return;
	if (s->rec_tell & 1)
		rounds_a++;
	if (s->rec_tell & 2)
		rounds_7++;
	if (s->rec_loop && s->rec_next && s->rec_next + size <= s->rec_next_end)
	{
		s->rec = s->rec_at = s->rec_next;
		s->rec_end = s->rec_next_end;
		s->rec_base = s->rec_next_base;
	}
	else
	{
		s->rec_on = false;
	}
}

static void record(STREAM *s, int n, int rate)
{
	uint64_t f = s->rec_phase + (uint64_t)n * (uint64_t)((double)s->rate / rate * 65536);

	s->rec_phase = (uint32_t)(f & 65535);
	tap(&s->rec_tap, s->rate, (int)(f >> 16), NULL, to_buffer, s);
}

/* somebody wants it, or nobody any more: with the lock; the answer is for want_mic() after it */
static bool mic_needed(void)
{
	int k;

	for (k = 0; k < MOST; k++)
		if (stream[k].used && (stream[k].s_in || stream[k].rec_on))
			return true;
	return false;
}

/* ---- version 2: rings in the program's memory ---- */

static void add_share(STREAM *s, int32_t (*sum)[2], int n, int rate)
{
	uint32_t by = (uint32_t)((uint64_t)s->rate * 65536 / (unsigned)rate), first = s->played, at = first, mask = s->s_frames - 1, written = get(s->share + S_WRITTEN);
	int i, c, v, vol[2], loud = 0;

	vol[0] = s->left * master / 256;
	vol[1] = s->right * master / 256;
	for (i = 0; i < n; i++)
	{
		if (s->s_out && (int32_t)(written - at) > 0)
		{
			const uint8_t *a = s->s_out + (at & mask) * 4, *b = (int32_t)(written - at) > 1 ? s->s_out + ((at + 1) & mask) * 4 : a;

			for (c = 0; c < 2; c++)
			{
				int x = (int16_t)(a[c * 2] << 8 | a[c * 2 + 1]), y = (int16_t)(b[c * 2] << 8 | b[c * 2 + 1]);

				v = (x + (int)((int64_t)(y - x) * s->phase >> 16)) * vol[c] / 256;
				if (abs(v) > loud)
					loud = abs(v);
				sum[i][c] += v;
			}
		}
		s->phase += by;
		for (; s->phase >= 65536; s->phase -= 65536, at++)
			if (s->s_out && written && (int32_t)(written - at) <= 0)
				s->s_missed++;
	}
	if (loud > s->peak)
		s->peak = loud;
	if (s->s_in)
	{
		set(s->share + S_IN_STATE, (uint32_t)mic_state);
		tap(&s->tap, s->rate, (int)(at - first), &s->s_lost, to_ring, s);      /* counts 'played' */
		set(s->share + S_LOST, s->s_lost);
		set(s->share + S_RECORDED, at);
		set(s->share + S_IN_LATE, mic_state == 2 && mic_rate ? (uint32_t)((late_in + (int64_t)(in_hand() * 1e9 / mic_rate)) * s->rate / 1000000000LL) : 0);
	}
	s->played = at;
	s->mixed = now();
	set(s->share + S_MISSED, s->s_missed);
	set(s->share + S_OUT_LATE, (uint32_t)(late_out * s->rate / 1000000000LL));
	set(s->share + S_PLAYED, at);
}

/* what is due while these frames play; they are sent when the lock is free again */
static EVENT *due(STREAM *s, EVENT **last)
{
	EVENT *e, *first = s->due;

	for (e = NULL; s->due && (int32_t)(s->due->frame - s->played) < 0; s->due = s->due->next, s->dues--)
		e = s->due;
	if (!e)
		return NULL;
	*last = e;
	return first;
}

static void drop_events(STREAM *s)
{
	EVENT *e;

	while ((e = s->due))
	{
		s->due = e->next;
		free(e);
	}
	while ((e = s->came))
	{
		s->came = e->next;
		free(e);
	}
	s->dues = s->cames = 0;
	s->came_end = &s->came;
}

/* the notes that a stream has begun on port p end */
static void quiet(STREAM *s, int p)
{
	uint8_t m[3] = { 0, 0, 0 };
	int c;

	for (c = 0; c < 16; c++)
	{
		if (!(s->rang[p] & 1 << c) || !front.midi)
			continue;
		m[0] = (uint8_t)(0xb0 | c);
		m[1] = 64;                      /* the pedal */
		front.midi(p + 1, m, 3, 0);
		m[1] = 123;                     /* all notes off */
		front.midi(p + 1, m, 3, 0);
	}
	s->rang[p] = 0;
}

static void listen_to(int p, bool on)
{
	int k;

	for (k = 0; !on && k < MOST; k++)
		if (stream[k].used && (stream[k].opened & 1ULL << p))
			return;
	if (port[p].input && front.midi_listen)
		front.midi_listen(p + 1, on);
}

static void end_stream(STREAM *s)
{
	uint64_t was = s->opened;
	int p;

	drop_events(s);
	for (p = 0; p < PORTS; p++)
		if (was & 1ULL << p)
			quiet(s, p);
	free(s->ring);
	memset(s, 0, sizeof(*s));
	for (p = 0; p < PORTS; p++)
		if (was & 1ULL << p)
			listen_to(p, false);
}

static pthread_mutex_t notes = PTHREAD_MUTEX_INITIALIZER;

void audio_mix(int16_t *out, int n, int rate)
{
	static float gain = 1;                  /* lower while all together is too loud */
	static int32_t sum[4096][2];
	int i, k, c;
	bool any = false;
	EVENT *send = NULL, **end = &send, *e;
	struct { int64_t played; uint32_t rate; } of[MOST];

	if (n > 4096)
		n = 4096;
	pthread_mutex_lock(&lock);
	for (k = 0; k < MOST; k++)
	{
		STREAM *s = &stream[k];

		if (s->used && s->rec_on)
			record(s, n, rate);
		if (!s->used || s->paused || (s->ram && !s->on))
			continue;
		if (!s->share && !s->ram && !s->lets)
		{
			/* a little in hand first, or all there is if no more comes */
			unsigned want = s->rate / 25 < s->limit / 2 ? s->rate / 25 : s->limit / 2;

			if (s->in == s->out || (!s->closing && s->in - s->out < want && s->peak >= 0))
			{
				if (s->closing && s->in == s->out)
				{
					end_stream(s);
				}
				else if (s->in != s->out)
				{
					s->peak = -1;           /* the next time it starts with what it has */
				}
				continue;
			}
			if (s->peak < 0)
				s->peak = 0;
			s->lets = true;
		}
		if (!any)
		{
			for (i = 0; i < n; i++)
				for (c = 0; c < 2; c++)
					sum[i][c] = out[i * 2 + c];
			any = true;
		}
		if (s->share)
		{
			EVENT *last;
			uint32_t from = s->played;

			add_share(s, sum, n, rate);
			*end = due(s, &last);
			for (e = *end; e; e = e == last ? NULL : e->next)
			{
				e->n |= k << 24;        /* whose it is: for the time that is left */
				of[k].played = from;
				of[k].rate = s->rate;
			}
			if (*end)
			{
				end = &last->next;
				*end = NULL;
			}
			continue;
		}
		add(s, sum, n, rate);
	}
	pthread_mutex_unlock(&lock);
	while ((e = send))
	{
		int64_t after = (int32_t)(e->frame - (uint32_t)of[e->n >> 24].played);

		send = e->next;
		after = after < 0 ? 0 : after * 1000000000LL / of[e->n >> 24].rate + late_out;
		if (front.midi)
		{
			if (e->port == 1)
				audio_note(e->bytes, e->n & 0xffffff);
			front.midi(e->port, e->bytes, e->n & 0xffffff, after);
		}
		free(e);
	}
	if (!any && gain > 0.999f)
		return;
	for (i = 0; i < n; i++)
	{
		float l = any ? sum[i][0] : out[i * 2], r = any ? sum[i][1] : out[i * 2 + 1];
		float m = l < 0 ? -l : l, q = r < 0 ? -r : r;

		if (q > m)
			m = q;
		gain += (1 - gain) * 0.00005f;
		if (m * gain > 32767)
			gain = 32767 / m;
		out[i * 2] = (int16_t)(l * gain);
		out[i * 2 + 1] = (int16_t)(r * gain);
	}
}

/* ---- what the kernel asks ---- */

static unsigned room(const STREAM *s)
{
	if (s->share)
	{
		int32_t w = (int32_t)(get(s->share + S_WRITTEN) - s->played);

		return w <= 0 ? s->limit : (unsigned)w >= s->limit ? 0 : s->limit - (unsigned)w;
	}
	return s->in - s->out >= s->limit ? 0 : s->limit - (s->in - s->out);
}

static uint32_t little(const uint8_t *p, int n)
{
	return n == 2 ? (uint32_t)(p[0] | p[1] << 8) : (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/* somebody copies a WAV to U:\DEV\AUDIO */
static void head(STREAM *s, const uint8_t *p, uint32_t n)
{
	uint32_t at = 12, len;

	s->plain = false;
	if (n < 44 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "WAVE", 4))
		return;
	while (at + 8 <= n)
	{
		len = little(p + at + 4, 4);
		if (!memcmp(p + at, "data", 4))
		{
			s->skip = at + 8;
			return;
		}
		if (!memcmp(p + at, "fmt ", 4) && at + 24 <= n)
		{
			uint32_t bits = little(p + at + 22, 2), chans = little(p + at + 10, 2), rate = little(p + at + 12, 4);

			if ((bits == 8 || bits == 16) && (chans == 1 || chans == 2) && rate >= 1000 && rate <= 192000)
			{
				s->format = bits == 8 ? 8 | UNSIGNED : 16 | LITTLE;
				s->channels = chans;
				s->rate = rate;
			}
		}
		if (len > n)
			return;
		at += 8 + len + (len & 1);
	}
}

static int32_t put(STREAM *s, uint32_t addr, uint32_t n)
{
	const uint8_t *p = memory(addr, n);
	uint32_t size, done = 0, k;

	if (!p)
		return M_ERANGE;
	if (!n)
		return 0;
	if (s->share)
		return M_EACCDN;
	if (s->plain)
		head(s, p, n);
	if (s->skip)
	{
		k = s->skip < n ? s->skip : n;
		s->skip -= k;
		done = k;
	}
	size = framesize(s);
	while (done < n && room(s))
	{
		k = size - s->parts < n - done ? size - s->parts : n - done;
		memcpy(s->part + s->parts, p + done, k);
		s->parts += k;
		done += k;
		if (s->parts < (int)size)
			break;
		s->parts = 0;
		frame(s, s->part, s->ring[s->in % LEN]);
		s->in++;
	}
	if (done)
		return (int32_t)done;
	s->watch = true;
	return M_EAGAIN;
}

/*
 * The Mac's instruments play what goes to the MIDI port, and their sound never comes here.  For
 * the mixer they are one more line, after those of the programs, for a minute after the last note.
 * What it shows is not measured: it is how hard the keys were struck, fading.
 */
#define NOTES (MOST + 1)

static int notes_volume = 256, struck;
static int64_t struck_at;

/* half of it is gone after a quarter of a second */
static int fading(void)
{
	int64_t gone = struck_at ? (now() - struck_at) / 1000000 : 1 << 20;

	return gone > 4000 ? 0 : (int)(struck * exp2(-gone / 250.0));
}

void audio_note(const uint8_t *m, int n)
{
	int loud;

	if (n < 3 || (m[0] & 0xf0) != 0x90 || !m[2])
		return;
	pthread_mutex_lock(&notes);
	loud = m[2] * m[2] * 2;                 /* 127: 32258 */
	if (loud > fading())
	{
		struck = loud;
		struck_at = now();
	}
	pthread_mutex_unlock(&notes);
}

static void tell_instruments(void)
{
	if (front.instruments)
		front.instruments(notes_volume * master / 256);
}

static int32_t list_notes(uint32_t addr, uint8_t *p)
{
	int loud;

	pthread_mutex_lock(&notes);
	loud = struck_at && now() - struck_at < 60000000000LL ? fading() : -1;
	pthread_mutex_unlock(&notes);
	if (loud < 0)
		return 0;
	memset(p, 0, 48);
	STMemory_WriteLong(addr, NOTES);
	STMemory_WriteLong(addr + 8, 44100);
	STMemory_WriteWord(addr + 12, 0x10);
	STMemory_WriteWord(addr + 14, 2);
	STMemory_WriteWord(addr + 16, (uint16_t)notes_volume);
	STMemory_WriteWord(addr + 18, (uint16_t)notes_volume);
	STMemory_WriteWord(addr + 20, (uint16_t)(loud * notes_volume / 256 * master / 256));
	memcpy(p + 28, "Instruments", 12);
	return NOTES;
}

static int32_t list(uint32_t n, uint32_t addr)
{
	uint8_t *p = memory(addr, 48);
	STREAM *s;

	if (!p || n > MOST)
		return 0;
	if (n == MOST)
		return list_notes(addr, p);
	for (s = &stream[n]; n < MOST; n++, s++)
		if (s->used && (!s->ram || s->on))
			break;
	if (n >= MOST)
		return list_notes(addr, p);
	memset(p, 0, 48);
	STMemory_WriteLong(addr, n + 1);
	STMemory_WriteLong(addr + 4, (uint32_t)s->pid);
	STMemory_WriteLong(addr + 8, s->rate);
	STMemory_WriteWord(addr + 12, (uint16_t)s->format);
	STMemory_WriteWord(addr + 14, (uint16_t)s->channels);
	STMemory_WriteWord(addr + 16, (uint16_t)s->left);
	STMemory_WriteWord(addr + 18, (uint16_t)s->right);
	STMemory_WriteWord(addr + 20, (uint16_t)(s->peak < 0 ? 0 : s->peak > 32767 ? 32767 : s->peak));
	STMemory_WriteWord(addr + 22, (uint16_t)((s->paused ? 1 : 0) | (s->ram ? 2 : 0) | (s->closing ? 4 : 0)));
	STMemory_WriteLong(addr + 24, s->played);
	memcpy(p + 28, s->name, 16);
	if (s->peak > 0)
		s->peak = 0;
	return (int32_t)n + 1;
}

/* the ends of buffers, as the DMA sound tells them */
static void tell(void)
{
	if (line_low)
	{
		MFP_GPIP_Set_Line_Input(pMFP_Main, MFP_GPIP_LINE7, MFP_GPIP_STATE_HIGH);
		line_low = false;
	}
	if (rounds_a)
	{
		rounds_a = 0;
		MFP_TimerA_Set_Line_Input(pMFP_Main, MFP_GPIP_STATE_LOW);
		MFP_TimerA_Set_Line_Input(pMFP_Main, MFP_GPIP_STATE_HIGH);
	}
	if (rounds_7)
	{
		rounds_7 = 0;
		MFP_GPIP_Set_Line_Input(pMFP_Main, MFP_GPIP_LINE7, MFP_GPIP_STATE_LOW);
		line_low = true;
	}
}

/* 0: nothing new, 1: somebody can go on, 2: nobody waits */
static int32_t changed(void)
{
	bool waits = line_low || rounds_a || rounds_7;
	int k;

	tell();
	for (k = 0; k < MOST; k++)
	{
		STREAM *s = &stream[k];

		if (!s->used)
			continue;
		if ((s->ram && s->on && s->tell) || (s->rec_on && s->rec_tell))
			waits = true;
		if (s->until)
		{
			if (s->paused || (int32_t)(s->played - s->until_frame) >= 0)
			{
				s->until = false;
				return 1;
			}
			waits = true;
		}
		if (s->mwatch)
		{
			if (s->came)
			{
				s->mwatch = false;
				return 1;
			}
			waits = true;
		}
		if (!s->watch)
			continue;
		if (room(s) >= s->limit / 4)
		{
			s->watch = false;
			return 1;
		}
		waits = true;
	}
	return waits ? 0 : 2;
}

static int32_t open_one(uint32_t name, uint32_t pid)
{
	const uint8_t *p = memory(name, 16);
	STREAM *s;
	int k;

	for (k = 0; k < MOST && stream[k].used; k++)
		;
	if (k == MOST)
		return M_ENHNDL;
	s = &stream[k];
	memset(s, 0, sizeof(*s));
	s->ring = calloc(LEN, 4);
	if (!s->ring)
		return M_ENHNDL;
	s->used = s->plain = true;
	s->pid = (int)pid;
	if (p)
		memcpy(s->name, p, 15);
	s->rate = 44100;
	s->format = 16;
	s->channels = 2;
	s->left = s->right = 256;
	s->limit = 8192;
	s->came_end = &s->came;
	return k + 1;
}

static int32_t volume(STREAM *s, uint32_t v)
{
	if (v != ASK)
	{
		s->left = (v >> 16) > 256 ? 256 : (int)(v >> 16);
		s->right = (v & 0xffff) > 256 ? 256 : (int)(v & 0xffff);
	}
	return s->left << 16 | s->right;
}

static int32_t share(STREAM *s, uint32_t addr)
{
	uint8_t *p = memory(addr, S_SIZE);
	uint32_t rate, frames, out, in, channels;

	if (!p || (addr & 3) || s->share)
		return M_ERANGE;
	rate = get(p + S_RATE);
	frames = get(p + S_FRAMES);
	out = get(p + S_OUT);
	in = get(p + S_IN);
	channels = get(p + S_CHANNELS);
	if (rate < 8000 || rate > 96000 || frames < 256 || frames > 1048576 || (frames & (frames - 1)) || ((out | in) & 1)
	    || (in && channels != 1 && channels != 2))
		return M_ERANGE;
	if ((out && !memory(out, (int64_t)frames * 4)) || (in && !memory(in, (int64_t)frames * 2 * channels)))
		return M_ERANGE;
	s->rate = rate;
	s->format = 16;
	s->channels = 2;
	s->phase = 0;
	s->played = 0;
	s->s_frames = frames;
	s->s_channels = channels;
	s->s_out = out ? memory(out, (int64_t)frames * 4) : NULL;
	s->s_in = in ? memory(in, (int64_t)frames * 2 * channels) : NULL;
	s->limit = frames / 2 < 1024 ? frames / 2 : 1024;
	s->ram = NULL;
	s->mixed = now();
	set(p + S_PLAYED, 0);
	set(p + S_MISSED, 0);
	set(p + S_RECORDED, 0);
	set(p + S_LOST, 0);
	set(p + S_OUT_LATE, (uint32_t)(late_out * rate / 1000000000LL));
	set(p + S_IN_LATE, 0);
	set(p + S_IN_STATE, in ? 1 : 0);
	s->share = p;
	return 0;
}

static int32_t send_at(STREAM *s, uint32_t addr)
{
	const uint8_t *p = memory(addr, 16), *m;
	EVENT *e, **q;
	uint32_t n;
	int which, i;

	if (!p)
		return M_ERANGE;
	which = (int)get(p) - 1;
	n = get(p + 8);
	m = memory(get(p + 12), n);
	if (which < 0 || which >= PORTS || port[which].input || !(s->opened & 1ULL << which))
		return M_EIHNDL;
	if (!m || !n || n > 65536 || !(m[0] & 0x80))
		return M_ERANGE;
	if (!s->share)
		return M_EACCDN;
	if (s->dues >= EVENTS)
		return M_EAGAIN;
	e = malloc(sizeof(*e) + n);
	if (!e)
		return M_ENSMEM;
	e->frame = get(p + 4);
	e->port = which + 1;
	e->n = (int)n;
	memcpy(e->bytes, m, n);
	for (i = 0; i < (int)n && m[i] != 0xf0; i++)
		if ((m[i] & 0xf0) == 0x90)
			s->rang[which] |= (uint16_t)(1 << (m[i] & 15));
	/* mostly it comes after all others; equal ones stay in order */
	for (q = &s->due; *q && (int32_t)((*q)->frame - e->frame) <= 0; q = &(*q)->next)
		;
	e->next = *q;
	*q = e;
	s->dues++;
	return 0;
}

static int32_t read_one(STREAM *s, uint32_t addr)
{
	uint8_t *p = memory(addr, 16), *m;
	EVENT *e = s->came;
	uint32_t room;

	if (!p)
		return M_ERANGE;
	if (!e)
		return 0;
	room = get(p + 8);
	m = memory(get(p + 12), room);
	if (!m)
		return M_ERANGE;
	set(p, (uint32_t)e->port);
	set(p + 4, e->frame);
	set(p + 8, (uint32_t)e->n < room ? (uint32_t)e->n : room);
	memcpy(m, e->bytes, (uint32_t)e->n < room ? (uint32_t)e->n : room);
	s->came = e->next;
	if (!s->came)
		s->came_end = &s->came;
	s->cames--;
	free(e);
	return 1;
}

/* number, two shorts and a name, for both lists */
static int32_t entry(uint32_t addr, uint32_t number, bool a, bool b, const char *name)
{
	uint8_t *p = memory(addr, 72);

	if (!p)
		return M_ERANGE;
	memset(p, 0, 72);
	set(p, number);
	p[5] = a;
	p[7] = b;
	memcpy(p + 8, name, strnlen(name, 63));
	return (int32_t)number;
}

/* the loudspeakers are 1, 2, 3..., the microphones 1001, 1002... */
static int32_t devices(uint32_t number, uint32_t addr)
{
	char name[64] = "";
	bool chosen = false;

	if (!front.device)
		return 0;
	if (number < 1000)
	{
		if (front.device(false, (int)number, name, &chosen))
			return entry(addr, number + 1, false, chosen, name);
		number = 1000;
	}
	number -= 1000;
	return number < 1000 && front.device(true, (int)number, name, &chosen) ? entry(addr, 1001 + number, true, chosen, name) : 0;
}

static int32_t open_port(STREAM *s, uint32_t a, bool on)
{
	uint64_t bit;

	if (a < 1 || a > PORTS || !*port[a - 1].name)
		return M_EIHNDL;
	bit = 1ULL << (a - 1);
	if (on == !!(s->opened & bit))
		return 0;
	if (!on)
	{
		EVENT *e, **q;

		for (q = &s->due; (e = *q);)
		{
			if (e->port != (int)a)
			{
				q = &e->next;
				continue;
			}
			*q = e->next;
			free(e);
			s->dues--;
		}
		quiet(s, (int)a - 1);
	}
	s->opened ^= bit;
	listen_to((int)a - 1, on);
	return 0;
}

static int32_t call(const uint32_t *o)
{
	uint32_t n = o[1], a = o[2], b = o[3], c = o[4], size;
	STREAM *s;

	switch (o[0])
	{
	case AU_THERE:   return 1;
	case AU_OPEN:    return open_one(a, b);
	case AU_CHANGED: return changed();
	case AU_LIST:    return list(a, b);
	case AU_DEVICES: return devices(a, b);
	case AU_CHOOSE:
		if (!front.choose || a < 1 || a >= 2000)
			return M_EIHNDL;
		front.choose(a > 1000, (int)(a > 1000 ? a - 1001 : a - 1));
		return 0;
	case AU_PORTS:
		for (; a < PORTS && !*port[a].name; a++)
			;
		return a < PORTS ? entry(b, a + 1, port[a].input, port[a].there, port[a].name) : 0;
	case AU_MASTER:
		if (a != ASK)
			master = a > 256 ? 256 : (int)a;
		if (a != ASK)
			tell_instruments();
		return master;
	case AU_VOLUME_OF:
		if (a == NOTES)
		{
			if (b != ASK)
			{
				unsigned l = b >> 16, r = b & 0xffff;

				l = (l + r) / 2;
				notes_volume = l > 256 ? 256 : (int)l;
				tell_instruments();
			}
			return notes_volume << 16 | notes_volume;
		}
		return a >= 1 && a <= MOST && stream[a - 1].used ? volume(&stream[a - 1], b) : M_EIHNDL;
	}
	if (n < 1 || n > MOST || !stream[n - 1].used)
		return M_EIHNDL;
	s = &stream[n - 1];
	switch (o[0])
	{
	case AU_CLOSE:
		if (s->ram || s->share || s->paused || s->in == s->out)
		{
			end_stream(s);
		}
		else
		{
			s->closing = true;
		}
		return 0;
	case AU_KILL:
		end_stream(s);
		return 0;
	case AU_SHARE:
		return share(s, a);
	case AU_WATCH:                  /* until 'played' is a */
		if ((int32_t)(s->played - a) >= 0)
			return 1;
		if (s->paused || !s->share)
			return M_EAGAIN;
		if (!s->until || (int32_t)(a - s->until_frame) < 0)
			s->until_frame = a;
		s->until = true;
		return 0;
	case AU_MOPEN:
		return open_port(s, a, true);
	case AU_MCLOSE:
		return open_port(s, a, false);
	case AU_MSEND:
		return send_at(s, a);
	case AU_MREAD:
		return read_one(s, a);
	case AU_MFORGET:
	{
		EVENT *e;
		int p;

		while ((e = s->due))
		{
			s->due = e->next;
			free(e);
		}
		s->dues = 0;
		for (p = 0; p < PORTS; p++)
			quiet(s, p);
		return 0;
	}
	case AU_MREADY:
		if (s->came)
			return 1;
		s->mwatch = true;
		return 0;
	case AU_RBUFFER:
		size = b > a ? b - a : 0;
		s->rec_next = size ? memory(a, size) : NULL;
		s->rec_next_end = s->rec_next ? s->rec_next + size : NULL;
		s->rec_next_base = a;
		return size && !s->rec_next ? M_ERANGE : 0;
	case AU_RECORD:
		if (a != ASK)
		{
			bool on = (a & 1) && s->rec_next && s->rec_next < s->rec_next_end;

			s->rec_loop = (a & 2) != 0;
			s->rec_tell = (int)b;
			if (on && !s->rec_on)
			{
				s->rec = s->rec_at = s->rec_next;
				s->rec_end = s->rec_next_end;
				s->rec_base = s->rec_next_base;
				s->rec_phase = 0;
				s->rec_tap.runs = false;
			}
			s->rec_on = on;
		}
		return (s->rec_on ? 1 : 0) | (s->rec_on && s->rec_loop ? 2 : 0);
	case AU_RPLACE:
		return s->rec ? (int32_t)(s->rec_base + (uint32_t)(s->rec_at - s->rec)) : 0;
	case AU_WRITE:
		return put(s, a, b);
	case AU_ROOM:                   /* (1: somebody waits for it) in bytes */
		if (room(s) >= s->limit / 4 || (!a && room(s)))
			return (int32_t)(room(s) * framesize(s));
		s->watch |= a != 0;
		return 0;
	case AU_RATE:
		if (a != ASK)
		{
			s->rate = a < 1000 ? 1000 : a > 192000 ? 192000 : a;
			s->plain = false;
		}
		return (int32_t)s->rate;
	case AU_FORMAT:
		if (a == 8 || a == 16 || a == (8 | UNSIGNED) || a == (16 | LITTLE))
		{
			s->format = a;
			s->plain = false;
			s->parts = 0;
		}
		return (int32_t)s->format;
	case AU_CHANNELS:
		if (a == 1 || a == 2)
		{
			s->channels = a;
			s->plain = false;
			s->parts = 0;
		}
		return (int32_t)s->channels;
	case AU_VOLUME:
		return volume(s, a);
	case AU_PAUSE:
		if (a != ASK)
			s->paused = a != 0;
		return s->paused;
	case AU_FLUSH:
		s->out = s->in;
		s->parts = 0;
		s->lets = false;
		return 0;
	case AU_WAITING:
		if (s->share)
			return (int32_t)(get(s->share + S_WRITTEN) - s->played) > 0 ? (int32_t)(get(s->share + S_WRITTEN) - s->played) : 0;
		return (int32_t)(s->in - s->out);
	case AU_PLAYED:
		return (int32_t)s->played;
	case AU_LENGTH:
		if (a != ASK)
			s->limit = a < 256 ? 256 : a > LEN ? LEN : a;
		return (int32_t)s->limit;
	case AU_BUFFER:                 /* (from, to) */
		size = b > a ? b - a : 0;
		s->next = size ? memory(a, size) : NULL;
		s->next_end = s->next ? s->next + size : NULL;
		s->next_base = a;
		if (!s->on)
		{
			s->ram = s->at = s->next;
			s->end = s->next_end;
			s->base = a;
		}
		return size && !s->next ? M_ERANGE : 0;
	case AU_PLAY:                   /* (bit 0: on, bit 1: again and again; whom to tell), or ask */
		if (a != ASK)
		{
			bool was = s->on;

			s->loop = (a & 2) != 0;
			s->tell = (int)b;
			s->on = (a & 1) && s->ram != NULL && s->ram < s->end;
			if (!s->on || !was)
			{
				s->ram = s->at = s->next;
				s->end = s->next_end;
				s->base = s->next_base;
				s->phase = 0;
				s->on = (a & 1) && s->ram != NULL && s->ram < s->end;
			}
		}
		return (s->on ? 1 : 0) | (s->on && s->loop ? 2 : 0);
	case AU_PLACE:                  /* where it is, for the program */
		return s->ram ? (int32_t)(s->base + (uint32_t)(s->at - s->ram)) : 0;
	}
	(void)c;
	return -32;
}

bool audio_native(uint32_t what, uint32_t arg, uint32_t *ret)
{
	uint32_t o[5];
	bool wanted, tell_it;
	int i;

	if (what != AU_OP)
		return false;
	for (i = 0; i < 5; i++)
		o[i] = STMemory_ReadLong(arg + i * 4);
	pthread_mutex_lock(&lock);
	*ret = (uint32_t)call(o);
	wanted = mic_needed();
	tell_it = wanted != mic_wanted;
	mic_wanted = wanted;
	pthread_mutex_unlock(&lock);
	if (tell_it && front.record)
		front.record(wanted);
	return true;
}

void audio_stop(void)
{
	bool tell_it;
	int k;

	pthread_mutex_lock(&lock);
	for (k = 0; k < MOST; k++)
		if (stream[k].used)
			end_stream(&stream[k]);
	tell_it = mic_wanted;
	mic_wanted = false;
	if (notes_volume != 256)
	{
		notes_volume = 256;
		tell_instruments();
	}
	struck_at = 0;
	pthread_mutex_unlock(&lock);
	if (tell_it && front.record)
		front.record(false);
}

/* ---- the front end ---- */

void host_sound_front(const SOUND_FRONT *f)
{
	pthread_mutex_lock(&lock);
	front = *f;
	pthread_mutex_unlock(&lock);
}

void host_sound_in(const int16_t *in, int n, int rate)
{
	int i;

	pthread_mutex_lock(&lock);
	if (mic_rate != rate)
	{
		for (i = 0; i < MOST; i++)
			stream[i].tap.runs = stream[i].rec_tap.runs = false;
		mic_rate = rate;
		mic_in = 0;
		mic_chunk = 0;
	}
	if (n > mic_chunk && n < (int)MIC / 8)
		mic_chunk = n;
	for (i = 0; i < n; i++, mic_in++)
	{
		mic[mic_in % MIC][0] = in[i * 2];
		mic[mic_in % MIC][1] = in[i * 2 + 1];
	}
	mic_state = 2;
	pthread_mutex_unlock(&lock);
}

void host_sound_in_state(int state)
{
	pthread_mutex_lock(&lock);
	mic_state = state;
	if (state != 2)
		mic_in = 0;
	pthread_mutex_unlock(&lock);
}

void host_sound_late(int64_t out, int64_t in)
{
	pthread_mutex_lock(&lock);
	late_out = out;
	late_in = in;
	pthread_mutex_unlock(&lock);
}

void host_midi_port(int p, bool input, bool there, const char *name)
{
	if (p < 1 || p > PORTS)
		return;
	pthread_mutex_lock(&lock);
	port[p - 1].input = input;
	port[p - 1].there = there;
	memset(port[p - 1].name, 0, 64);
	memcpy(port[p - 1].name, name, strnlen(name, 63));
	pthread_mutex_unlock(&lock);
}

void host_midi_from(int p, const uint8_t *m, int n, int64_t ago)
{
	int64_t t = now() - ago;
	int k;

	if (p < 1 || p > PORTS || n < 1)
		return;
	pthread_mutex_lock(&lock);
	for (k = 0; k < MOST; k++)
	{
		STREAM *s = &stream[k];
		EVENT *e;

		if (!s->used || !s->share || !(s->opened & 1ULL << (p - 1)) || s->cames >= EVENTS)
			continue;
		e = malloc(sizeof(*e) + (size_t)n);
		if (!e)
			continue;
		e->next = NULL;
		e->port = p;
		e->n = n;
		/* 'played' is what goes to the loudspeaker next; heard is what went there before */
		e->frame = s->played + (uint32_t)(s->paused ? 0 : ((t - s->mixed) - late_out) * (int64_t)s->rate / 1000000000LL);
		memcpy(e->bytes, m, (size_t)n);
		*s->came_end = e;
		s->came_end = &e->next;
		s->cames++;
	}
	pthread_mutex_unlock(&lock);
}
