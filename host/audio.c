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
 */
#include <pthread.h>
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
#define ASK 0xffffffffu

enum { AU_OP = 100 };
enum { AU_THERE, AU_OPEN, AU_CLOSE, AU_WRITE, AU_ROOM, AU_CHANGED, AU_RATE, AU_FORMAT, AU_CHANNELS,
       AU_VOLUME, AU_PAUSE, AU_FLUSH, AU_WAITING, AU_PLAYED, AU_LENGTH, AU_BUFFER, AU_PLAY, AU_PLACE,
       AU_MASTER, AU_LIST, AU_VOLUME_OF, AU_KILL };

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
} STREAM;

static STREAM stream[MOST];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int master = 256;
static int rounds_a, rounds_7;          /* ends of buffers that the machine does not know yet */
static bool line_low;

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

void audio_mix(int16_t *out, int n, int rate)
{
	static float gain = 1;                  /* lower while all together is too loud */
	static int32_t sum[4096][2];
	int i, k, c;
	bool any = false;

	if (n > 4096)
		n = 4096;
	pthread_mutex_lock(&lock);
	for (k = 0; k < MOST; k++)
	{
		STREAM *s = &stream[k];

		if (!s->used || s->paused || (s->ram && !s->on))
			continue;
		if (!s->ram && !s->lets)
		{
			/* a little in hand first, or all there is if no more comes */
			unsigned want = s->rate / 25 < s->limit / 2 ? s->rate / 25 : s->limit / 2;

			if (s->in == s->out || (!s->closing && s->in - s->out < want && s->peak >= 0))
			{
				if (s->closing && s->in == s->out)
				{
					free(s->ring);
					memset(s, 0, sizeof(*s));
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
		add(s, sum, n, rate);
	}
	pthread_mutex_unlock(&lock);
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

static int32_t list(uint32_t n, uint32_t addr)
{
	uint8_t *p = memory(addr, 48);
	STREAM *s;

	if (!p || n >= MOST)
		return 0;
	for (s = &stream[n]; n < MOST; n++, s++)
		if (s->used && (!s->ram || s->on))
			break;
	if (n >= MOST)
		return 0;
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
		if (s->ram && s->on && s->tell)
			waits = true;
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
	case AU_MASTER:
		if (a != ASK)
			master = a > 256 ? 256 : (int)a;
		return master;
	case AU_VOLUME_OF:
		return a >= 1 && a <= MOST && stream[a - 1].used ? volume(&stream[a - 1], b) : M_EIHNDL;
	}
	if (n < 1 || n > MOST || !stream[n - 1].used)
		return M_EIHNDL;
	s = &stream[n - 1];
	switch (o[0])
	{
	case AU_CLOSE:
		if (s->ram || s->paused || s->in == s->out)
		{
			free(s->ring);
			memset(s, 0, sizeof(*s));
		}
		else
		{
			s->closing = true;
		}
		return 0;
	case AU_KILL:
		free(s->ring);
		memset(s, 0, sizeof(*s));
		return 0;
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
	int i;

	if (what != AU_OP)
		return false;
	for (i = 0; i < 5; i++)
		o[i] = STMemory_ReadLong(arg + i * 4);
	pthread_mutex_lock(&lock);
	*ret = (uint32_t)call(o);
	pthread_mutex_unlock(&lock);
	return true;
}

void audio_stop(void)
{
	int k;

	pthread_mutex_lock(&lock);
	for (k = 0; k < MOST; k++)
		free(stream[k].ring);
	memset(stream, 0, sizeof(stream));
	pthread_mutex_unlock(&lock);
}
