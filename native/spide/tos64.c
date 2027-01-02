/*
 * tos64.c - SpIDE's library in native programs: the rest of GEMDOS, threads, sound, and other small things
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "../lib/nv.h"
#include "spide64.h"
#include <tos.h>
#include <sprthrd.h>

/* ---- calls with words and longs only ------------------------------------------------------- */

long Pterm0(void)                       { exit(0); }
long Crawio(int a)                      { return nv_call(1, "ww", 6, a); }
long Super(void *sp)                    { (void)sp; return 0; }
long Supexec(long (*f)(void))           { return f(); }          /* there is no supervisor mode here: what it is mostly for works */
long Ssystem(int m, long a, long b)     { return nv_call(1, "wwll", 0x154, m, (uint32_t)a, (uint32_t)b); }
long Tgetdate(void)                     { return nv_call(1, "w", 0x2a) & 0xffff; }
long Tgettime(void)                     { return nv_call(1, "w", 0x2c) & 0xffff; }
long Setexc(int n, void *v)             { (void)n; (void)v; return 0; }
void *Physbase(void)                    { return NULL; }
long Getrez(void)                       { return 2; }
long Keytbl(void)                       { return 0; }
long Blitmode(int a)                    { (void)a; return 0; }
long Setscreen(void *l, void *p, int r) { (void)l; (void)p; (void)r; return 0; }
long Setpalette(const short *p)         { (void)p; return 0; }
long Setcolor(int a, int b)             { (void)a; (void)b; return 0; }
long Giaccess(int a, int b)             { return nv_call(14, "www", 28, a, b); }
long Dosound(const void *p)             { (void)p; return 0; }
long Fdup(int h)                        { return nv_call(1, "ww", 0x45, h); }
long Fforce(int s, int h)               { return nv_call(1, "www", 0x46, s, h); }
long Finstat(int h)                     { return nv_call(1, "ww", 0x105, h); }
long Prenice(int pid, int by)           { return nv_call(1, "www", 0x127, pid, by); }
long Psetpgrp(int pid, int group)       { return nv_call(1, "www", 0x10e, pid, group); }
/* the 68030 cannot call a function of ours: a signal that has one is ignored */
long Psignal(int s, void (*f)(long))    { return nv_call(1, "wwl", 0x112, s, f ? 1u : 0u); }
long _ticks200(void)                    { return (uint32_t)nv_long(nv_ptr(0x4ba)); }

long Vsync(void)
{
	struct timespec t = { 0, 16000000 };

	nv_flush();
	nanosleep(&t, NULL);
	return 0;
}

long Cconrs(char *b)
{
	uint8_t *to;
	int n = (unsigned char)*b;
	long r;
	uint8_t g[6];

	nv_begin(300);
	to = nv_room(260);
	*to = (uint8_t)n;
	nv_w(g, 10);
	nv_l(g + 2, nv_addr(to));
	r = nv_send(nv_add(1, g, 6));
	memcpy(b, to, (size_t)n + 2);
	nv_done();
	return r;
}

/* a call with the address of something that comes back or goes in: 32-bit numbers, highest byte first there */
static long with_longs(int fn, const char *fmt, long *v, int n, int a, int b)
{
	uint8_t g[16], *to;
	int i, k = 2;
	long r;

	nv_begin(4 * (size_t)n + 8);
	to = nv_room(4 * (size_t)n);
	for (i = 0; i < n; i++)
		nv_l(to + 4 * i, (uint32_t)v[i]);
	nv_w(g, fn);
	for (; *fmt; fmt++)
		if (*fmt == 'p')
			nv_l(g + k, nv_addr(to)), k += 4;
		else
			nv_w(g + k, *fmt == 'a' ? a : b), k += 2;
	r = nv_send(nv_add(1, g, k));
	for (i = 0; i < n; i++)
		v[i] = (int32_t)nv_gl(to + 4 * i);
	nv_done();
	return r;
}

long Dfree(long *v, int drive)          { return with_longs(0x36, "pa", v, 4, drive, 0); }

long Pwaitpid(int pid, int nohang, void *usage)
{
	long v[2] = { 0, 0 };

	(void)usage;
	return with_longs(0x13a, "abp", v, 2, pid, nohang);
}

long Fdatime(void *t, int h, int set)
{
	unsigned short *w = t;
	long v = (long)w[0] << 16 | w[1], r = with_longs(0x57, "pab", &v, 1, h, set);

	if (!set)
	{
		w[0] = (unsigned short)(v >> 16);
		w[1] = (unsigned short)v;
	}
	return r;
}

static long by_name(int fn, const char *s, int b)
{
	uint8_t g[8];

	nv_begin(strlen(s) + 8);
	nv_w(g, fn);
	nv_l(g + 2, nv_text(s));
	nv_w(g + 6, b);
	return nv_end(nv_add(1, g, 8));
}

long Dpathconf(const char *s, int what) { return by_name(0x124, s, what); }

/* struct XATTR as lib/dir.c has it, with this computer's longs */
typedef struct { unsigned short mode; short index[2], dev, res, links, uid, gid; long size, blksize, blocks; unsigned short mtime, mdate, atime, adate, ctime, cdate; short attr, more[7]; } XATTR_;

long Fxattr(int link, const char *s, void *to)
{
	XATTR_ *x = to;
	uint8_t g[12], *m;
	short w[26];
	long r;
	int i;

	nv_begin(strlen(s) + 100);
	m = nv_room(56);
	nv_w(g, 0x12c);
	nv_w(g + 2, link);
	nv_l(g + 4, nv_text(s));
	nv_l(g + 8, nv_addr(m));
	r = nv_send(nv_add(1, g, 12));
	for (i = 0; i < 26; i++)
		w[i] = nv_gw(m + 2 * i);
	nv_done();
	if (r < 0)
		return r;
	memcpy(x, w, 16);
	x->size = (int32_t)((uint32_t)(uint16_t)w[8] << 16 | (uint16_t)w[9]);
	x->blksize = (int32_t)((uint32_t)(uint16_t)w[10] << 16 | (uint16_t)w[11]);
	x->blocks = (int32_t)((uint32_t)(uint16_t)w[12] << 16 | (uint16_t)w[13]);
	memcpy(&x->mtime, w + 14, 24);
	return r;
}

/* ---- port.h's, for sources that were written for gemlib and MiNTLib --------------------------- */

long bios_drives(void)                  { return nv_call(13, "w", 10); }
long xbios_call(int number)             { (void)number; return 0; }

long Getcookie(long cookie, long *value)
{
	const uint8_t *p = nv_ptr(nv_gl(nv_ptr(0x5a0)));

	for (; p && nv_gl(p); p += 8)
		if (nv_gl(p) == (uint32_t)cookie)
		{
			if (value)
				*value = (int32_t)nv_gl(p + 4);
			return 0;
		}
	return -1;
}

/* ---- Fsfirst() and Fsnext() ---------------------------------------------------------------- */

static uint8_t *dta_there;              /* the machine's, for all: lib/dir.c and others take one after the other */
static DTA first_dta, *dta = &first_dta;

long Fsetdta(void *p)                   { dta = p ? p : &first_dta; return 0; }
void *Fgetdta(void)                     { return dta; }

static long found(long r)
{
	if (r < 0)
		return r;
	memcpy(dta->reserved, dta_there, 21);
	dta->d_attrib = (char)dta_there[21];
	dta->d_time = (unsigned short)nv_gw(dta_there + 22);
	dta->d_date = (unsigned short)nv_gw(dta_there + 24);
	dta->d_length = (int32_t)nv_gl(dta_there + 26);
	memcpy(dta->d_fname, dta_there + 30, 14);
	return 0;
}

long Fsfirst(const char *s, int attr)
{
	if (!dta_there && !(dta_there = Malloc(44)))
		return -39;
	nv_call(1, "wl", 0x1a, nv_addr(dta_there));
	return found(by_name(0x4e, s, attr));
}

long Fsnext(void)
{
	if (!dta_there)
		return -49;
	memcpy(dta_there, dta->reserved, 21);
	nv_call(1, "wl", 0x1a, nv_addr(dta_there));
	return found(nv_call(1, "w", 0x4f));
}

/* ---- any other call ------------------------------------------------------------------------- */

typedef struct { short pid, tgid, ppid; char state, cpu; unsigned long usr, sys, mem; char name[16]; short nice, res[3]; } LISTED;

/* SpriNT's list of processes and threads, GEMDOS 0x1fe */
static long list(int what, LISTED *to, int most)
{
	uint8_t g[10], *m;
	long r;
	int i, k;

	if (to && !what)                        /* the ticks of the processors, three numbers for each */
	{
		long *v = (long *)to;

		nv_begin(12 * (size_t)most + 8);
		m = nv_room(12 * (size_t)most);
		memset(m, 0, 12 * (size_t)most);
		nv_w(g, 0x1fe);
		nv_w(g + 2, 0);
		nv_l(g + 4, nv_addr(m));
		nv_w(g + 8, most);
		r = nv_send(nv_add(1, g, 10));
		for (i = 0; i < 3 * most && i < 3 * r; i++)
			v[i] = (int32_t)nv_gl(m + 4 * i);
		nv_done();
		return r;
	}
	if (!to || what != 1)
		return nv_call(1, "wwlw", 0x1fe, what, 0u, most);
	nv_begin(44 * (size_t)most + 8);
	m = nv_room(44 * (size_t)most);
	nv_w(g, 0x1fe);
	nv_w(g + 2, what);
	nv_l(g + 4, nv_addr(m));
	nv_w(g + 8, most);
	r = nv_send(nv_add(1, g, 10));
	for (i = 0; i < r && i < most; i++, to++, m += 44)
	{
		to->pid = nv_gw(m); to->tgid = nv_gw(m + 2); to->ppid = nv_gw(m + 4);
		to->state = (char)m[6]; to->cpu = (char)m[7];
		to->usr = nv_gl(m + 8); to->sys = nv_gl(m + 12); to->mem = nv_gl(m + 16);
		memcpy(to->name, m + 20, 16);
		to->nice = nv_gw(m + 36);
		for (k = 0; k < 3; k++)
			to->res[k] = nv_gw(m + 38 + 2 * k);
	}
	nv_done();
	return r;
}

long Fpipe(short h[2]);

/* structures of a terminal: n bytes, the first ones are no words */
static long terminal(long h, void *of, long cmd, int bytes, int n)
{
	uint8_t g[10], *m, *b = of;
	long r;
	int i;

	nv_begin(24);
	m = nv_room(16);
	memcpy(m, b, (size_t)n);
	for (i = bytes; i < n; i += 2)
		nv_w(m + i, *(short *)(b + i));
	nv_w(g, 0x104);
	nv_w(g + 2, (int)h);
	nv_l(g + 4, nv_addr(m));
	nv_w(g + 8, (int)cmd);
	r = nv_send(nv_add(1, g, 10));
	memcpy(b, m, (size_t)bytes);
	for (i = bytes; i < n; i += 2)
		*(short *)(b + i) = nv_gw(m + i);
	nv_done();
	return r;
}

static long fselect(int ms, long **v)
{
	uint8_t g[16], *m;
	long r;
	int i;

	nv_begin(16);
	m = nv_room(12);
	nv_w(g, 285);
	nv_w(g + 2, ms);
	for (i = 0; i < 3; i++)
	{
		if (v[i])
			nv_l(m + 4 * i, (uint32_t)*v[i]);
		nv_l(g + 4 + 4 * i, v[i] ? nv_addr(m + 4 * i) : 0);
	}
	r = nv_send(nv_add(1, g, 16));
	for (i = 0; i < 3; i++)
		if (v[i])
			*v[i] = (long)nv_gl(m + 4 * i);
	nv_done();
	return r;
}

/* While the 68030 waits in one call no other thread gets through: a long wait is many short ones */
static long wait_for_files(int ms, long **v)
{
	long had[3] = { 0, 0, 0 }, r;
	int i, done = 0, now;

	if (!_nv_threads)
		return fselect(ms, v);
	for (i = 0; i < 3; i++)
		had[i] = v[i] ? *v[i] : 0;
	for (;;)
	{
		now = ms && ms - done < 8 ? ms - done : 8;
		for (i = 0; i < 3; i++)
			if (v[i])
				*v[i] = had[i];
		r = fselect(now, v);
		done += now;
		if (r || (ms && done >= ms))
			return r;
		_nv_let_others();
	}
}

long gemdos_call(int number, const char *kinds, ...)
{
	uint8_t g[40];
	long a[16];
	int i, n = 2, k = 0;
	va_list ap;

	va_start(ap, kinds);
	for (i = 0; kinds[i] && i < 14; i++)
		a[k++] = kinds[i] == 'l' ? va_arg(ap, long) : va_arg(ap, int);
	va_end(ap);
	if (number == 0x104 && k == 3 && a[1] > 0xffffffffL)            /* Fcntl() with a long of ours */
	{
		if (nv_addr((void *)a[1]))
			a[1] = nv_addr((void *)a[1]);
		else if (a[2] == ('T' << 8 | 11) || a[2] == ('T' << 8 | 12))    /* the size of a terminal */
			return terminal(a[0], (void *)a[1], a[2], 0, 8);
		else if (a[2] >= 'T' << 8 && a[2] <= ('T' << 8 | 2))            /* its speed, two keys, how it is */
			return terminal(a[0], (void *)a[1], a[2], 4, 6);
		else
			return with_longs(0x104, "apb", (long *)a[1], 1, (int)a[0], (int)a[2]);
	}
	if (number == 285 && k == 4)
		return wait_for_files((int)a[0], (long **)&a[1]);
	if (number == 256 && k == 1)
		return Fpipe((short *)a[0]);
	if (number == 0x1fe && k == 3)
		return list((int)a[0], (LISTED *)a[1], (int)a[2]);
	nv_w(g, number);
	for (i = 0; i < k; i++)
		if (kinds[i] == 'l')
		{
			if (a[i] > 0xffffffffL && !nv_addr((void *)a[i]))
			{
				fprintf(stderr, "gemdos_call(0x%x): an address of this program\n", number);
				return -40;
			}
			nv_l(g + n, a[i] > 0xffffffffL ? nv_addr((void *)a[i]) : (uint32_t)a[i]), n += 4;
		}
		else
			nv_w(g + n, (int)a[i]), n += 2;
	nv_begin(0);
	return nv_end(nv_add(1, g, n));
}

/* ---- threads: the computer's own, with the names of sprthrd.h ------------------------------ */

enum { MOST = 64 };
static struct thread
{
	pthread_t id;
	long (*entry)(void *);
	void *arg;
	long value;
	int used, ended, detached;
} thread[MOST];
static pthread_mutex_t all = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static __thread int me;                 /* 0: the first one */
int _nv_threads;

static void ended(struct thread *t, long v)
{
	pthread_mutex_lock(&all);
	t->value = v;
	t->ended = 1;
	if (t->detached)
		t->used = 0;
	_nv_threads--;
	pthread_cond_broadcast(&changed);
	pthread_mutex_unlock(&all);
}

static void *begin(void *p)
{
	struct thread *t = p;

	me = (int)(t - thread) + 1;
	ended(t, t->entry(t->arg));
	return NULL;
}

long spr_thread(long (*entry)(void *), void *arg, void *stack, long size, long flags)
{
	pthread_attr_t a;
	struct thread *t;
	int i, r;

	(void)stack;
	pthread_mutex_lock(&all);
	for (i = 0; i < MOST && thread[i].used; i++)
		;
	if (i == MOST)
		return pthread_mutex_unlock(&all), THR_EAGAIN;
	t = &thread[i];
	memset(t, 0, sizeof(*t));
	t->used = 1;
	t->entry = entry;
	t->arg = arg;
	t->detached = (flags & THREAD_DETACHED) != 0;
	_nv_threads++;
	pthread_mutex_unlock(&all);
	pthread_attr_init(&a);
	pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
	pthread_attr_setstacksize(&a, size * 4 < 1 << 20 ? 1 << 20 : (size_t)size * 4);         /* twice as long words, and the system's own functions need some */
	r = pthread_create(&t->id, &a, begin, t);
	pthread_attr_destroy(&a);
	if (r)
	{
		ended(t, 0);
		t->used = 0;
		return THR_EAGAIN;
	}
	return 1000 + i;
}

void spr_thread_exit(long v)
{
	if (!me)
		exit((int)v);
	ended(&thread[me - 1], v);
	pthread_exit(NULL);
}

long spr_thread_self(void)              { return me ? 999 + me : Pgetpid(); }
void _thread_fpu(void)                  { }

static void until(struct timespec *t, long ms)
{
	clock_gettime(CLOCK_REALTIME, t);
	t->tv_sec += ms / 1000;
	t->tv_nsec += ms % 1000 * 1000000;
	if (t->tv_nsec >= 1000000000)
		t->tv_sec++, t->tv_nsec -= 1000000000;
}

/* with 'all' held.  false: the time is over */
static bool rest(const struct timespec *t, long ms)
{
	if (ms < 0)
		return !pthread_cond_wait(&changed, &all);
	return pthread_cond_timedwait(&changed, &all, t) != ETIMEDOUT;
}

long spr_thread_join(short tid, long *value, long ms)
{
	struct timespec t;
	struct thread *p = tid >= 1000 && tid < 1000 + MOST ? &thread[tid - 1000] : NULL;
	long r = 0;

	if (!p)
		return THR_ERANGE;
	until(&t, ms < 0 ? 0 : ms);
	pthread_mutex_lock(&all);
	while (p->used && !p->ended && !r)
		if (!ms)
			r = THR_EAGAIN;
		else if (!rest(&t, ms))
			r = p->ended ? 0 : THR_ETIMEDOUT;
	if (!p->used)
		r = THR_ERANGE;
	else if (!r)
	{
		if (value)
			*value = p->value;
		p->used = 0;
	}
	pthread_mutex_unlock(&all);
	return r;
}

long spr_wait(volatile long *addr, long expected, long ms)
{
	struct timespec t;
	long r = 0;

	until(&t, ms < 0 ? 0 : ms);
	pthread_mutex_lock(&all);
	if (__atomic_load_n(addr, __ATOMIC_SEQ_CST) != expected)
		r = THR_EAGAIN;
	else if (!rest(&t, ms))
		r = THR_ETIMEDOUT;
	pthread_mutex_unlock(&all);
	return r;
}

long spr_wakeup(volatile long *addr, long n)
{
	(void)addr;
	(void)n;
	pthread_mutex_lock(&all);               /* who waits for something else looks again, and waits again */
	pthread_cond_broadcast(&changed);
	pthread_mutex_unlock(&all);
	return 1;
}

long thr_swap(volatile long *p, long v) { return __atomic_exchange_n(p, v, __ATOMIC_SEQ_CST); }

/* messages between our own threads do not go through the AES: the first one waits in there */
static struct { short m[8]; } box[64];
static unsigned box_in, box_out;
short *_aes_array(void);

void thr_aes(void *pb)
{
	short **p = pb;
	const short *msg = *(const short **)p[4];

	pthread_mutex_lock(&all);
	while (box_in - box_out >= 64)
		rest(NULL, -1);
	memcpy(box[box_in++ & 63].m, msg, 16);
	pthread_mutex_unlock(&all);
	p[3][0] = 1;
}

/* a thread says that it is ready and ends at once: then nobody else is there, but the message is */
bool _nv_others(void)
{
	bool r;

	pthread_mutex_lock(&all);
	r = _nv_threads > 0 || box_in != box_out;
	pthread_mutex_unlock(&all);
	return r;
}

bool _nv_message(short *to)
{
	bool r;

	pthread_mutex_lock(&all);
	r = box_in != box_out;
	if (r)
	{
		memcpy(to, box[box_out++ & 63].m, 16);
		pthread_cond_broadcast(&changed);
	}
	pthread_mutex_unlock(&all);
	return r;
}

/* ---- what the library's start code has on an Atari ------------------------------------------ */

short _isacc;
int _heap_fixed;
short _debugged;
void (*_lib_lock)(int on);
void _desk_glue(void)                   { }

/* ---- the environment as lib/task.c looks for it: at the end of a base page -------------------- */

extern char **environ;
static char page[64];
char *_basepage = page;

__attribute__((constructor)) static void surroundings(void)
{
	size_t n = 2;
	char **e, *b, *to;

	for (e = environ; *e; e++)
		n += strlen(*e) + 1;
	if (!(b = to = calloc(1, n)))
		return;
	for (e = environ; *e; e++)
		to += strlen(strcpy(to, *e)) + 1;
	memcpy(page + 0x2c, &b, sizeof(b));
}

char *_argv[66];

void _sp_args(int argc, char **argv)
{
	int i;

	for (i = 0; i < argc && i < 65; i++)
		_argv[i] = argv[i];
}

/* ---- sound.h: SpriNTtoMac's U:\DEV\AUDIO ---------------------------------------------------- */
#include <sound.h>

enum { RATE = 0x4101, FORMAT, CHANNELS, LENGTH = 0x4106, WAITING = 0x4112, S16LE = 0x110 };
static const SOUND *now;
static long from_, to_, pos, sent;
static int again_, handle, twice, can = -1;

static long ask(int what, long v)
{
	return with_longs(0x104, "apb", &v, 1, handle, what) < 0 ? -1 : v;
}

int sound_can(void)
{
	if (can < 0)
	{
		long h = Fopen("U:\\DEV\\AUDIO", 0x101);

		can = h > 0 ? 2 : 0;
		if (h > 0)
			Fclose((short)h);
	}
	return can;
}

static void fill(void)
{
	short b[2048][2];
	long room = 8192 - ask(WAITING, 0);
	int i, k, n;

	while (room >= 2048 && (pos < to_ || again_))
	{
		for (n = 0; n + twice <= 2048; pos++)
		{
			if (pos >= to_ && !again_)
				break;
			pos = pos >= to_ ? from_ : pos;
			for (k = 0; k < twice; k++, n++)
				for (i = 0; i < 2; i++)
					b[n][i] = (short)sound_get(now, pos, now->channels == 2 ? i : 0);
		}
		if (Fwrite((short)handle, n * 4L, b) < n * 4L)
			break;
		sent += n;
		room -= n;
	}
}

int sound_play(const SOUND *s, long from, long to, int again)
{
	long h;

	sound_stop();
	if (!s || !sound_can() || from < 0 || to > s->frames || from >= to || (h = Fopen("U:\\DEV\\AUDIO", 0x101)) <= 0)
		return 0;
	handle = (int)h;
	for (twice = 1; s->rate * twice < 8000; twice++)
		;
	ask(RATE, s->rate * twice);
	ask(FORMAT, S16LE);
	ask(CHANNELS, 2);
	ask(LENGTH, 16384);
	now = s;
	from_ = pos = from;
	to_ = to;
	again_ = again;
	sent = 0;
	fill();
	return 1;
}

void sound_stop(void)
{
	if (now)
	{
		Fclose((short)handle);
		now = NULL;
	}
}

long sound_at(void)
{
	long f, waiting;

	if (!now)
		return -1;
	waiting = ask(WAITING, 0);
	if (!again_ && pos >= to_ && waiting <= 0)
	{
		sound_stop();
		return -1;
	}
	f = (sent - waiting) / twice;
	fill();
	if (again_)
		f %= to_ - from_;
	return from_ + f >= to_ ? to_ - 1 : from_ + f;
}

/* XBIOS calls with sound and the like: nothing that a native program should use */
long _xbios_call(const short *w, int n) { (void)w; (void)n; return -32; }
