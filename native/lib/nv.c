/*
 * nv.c - native programs: how they begin, and their letters to the stub.  See ../mail.h
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <unistd.h>
#include "nv.h"
#include "../mail.h"
#include "../include/mint/osbind.h"

static uint8_t *base, *box;             /* the machine's memory; the mailbox in it */
static uint64_t size;
static uint32_t box_size;
static struct native_mail *mail;
static pthread_mutex_t lock;
static uint32_t room, letter;           /* the next free byte of each, from the mailbox's beginning */
static int calls, depth;              /* waiting; nv_begin() in nv_begin() */
static atomic_int queue;                /* threads that want to get in */

void *nv_ptr(uint32_t a)                { return a ? base + a : NULL; }
int nv_word(const void *p)              { return nv_gw(p); }
int32_t nv_long(const void *p)          { return (int32_t)nv_gl(p); }
void nv_set_word(void *p, int v)        { nv_w(p, v); }
void nv_set_long(void *p, int32_t v)    { nv_l(p, (uint32_t)v); }
int nv_processors(void)                 { return (int)sysconf(_SC_NPROCESSORS_ONLN); }

uint32_t nv_addr(const void *p)
{
	const uint8_t *b = p;

	return b > base && b < base + size ? (uint32_t)(b - base) : 0;
}

/*
 * The program can read the whole memory of the machine, but only write into what is its own: the
 * mailbox, what Malloc() gives it, its resources, and the screen.  A wild pointer ends it, and nobody else.
 */
void nv_writable(const void *p, size_t n, int yes)
{
	uintptr_t from = (uintptr_t)p & ~(uintptr_t)(NV_PAGE - 1), to = ((uintptr_t)p + n + NV_PAGE - 1) & ~(uintptr_t)(NV_PAGE - 1);

	mprotect((void *)from, to - from, yes ? PROT_READ | PROT_WRITE : PROT_READ);
}

/* ---- letters --------------------------------------------------------------- */

static void send(void)
{
	unsigned n;
	char c;
	int i;

	if (!calls)
		return;
	nv_l(box + NATIVE_LETTER, (uint32_t)calls);
	n = atomic_fetch_add(&mail->asked, 1) + 1;
	(void)!write(NATIVE_FD_BELL, "", 1);
	for (i = 0; i < 2000 && atomic_load_explicit(&mail->answered, memory_order_acquire) != n; i++)
#if defined(__aarch64__)
		__asm__ volatile("yield");
#elif defined(__x86_64__)
		__asm__ volatile("pause");
#endif
	while (atomic_load(&mail->answered) != n)
	{
		atomic_store(&mail->sleeps, 1);
		if (atomic_load(&mail->answered) == n)
			break;
		i = (int)read(NATIVE_FD_WAKE, &c, 1);
		if (!i || (i < 0 && errno != EINTR))
			_exit(1);               /* the machine is gone */
	}
	atomic_store(&mail->sleeps, 0);
	calls = 0;
	letter = NATIVE_CALLS;
}

void nv_begin(size_t want)
{
	atomic_fetch_add(&queue, 1);
	pthread_mutex_lock(&lock);
	atomic_fetch_sub(&queue, 1);
	if (letter + 512 > NATIVE_ENV)
		send();
	if (depth++)                    /* what the outer one has in the mailbox stays */
		return;
	if (room + want + 16384 > box_size)
		send();
	if (!calls)
		room = NATIVE_ROOM;
}

/* between two calls of a thread that calls again and again: a mutex alone would not let the others in */
void _nv_let_others(void)
{
	int i;

	for (i = 0; i < 20 && atomic_load(&queue); i++)
		usleep(50);
}

void *nv_room(size_t n)
{
	uint8_t *p = box + room;

	if (room + n > box_size)
	{
		fprintf(stderr, "a call with more than %u bytes\n", box_size - NATIVE_ROOM);
		abort();
	}
	room += (uint32_t)(n + 3) & ~3u;
	return p;
}

uint32_t nv_text(const char *s)
{
	size_t n;
	char *to;

	if (!s)
		return 0;
	if (nv_addr(s))
		return nv_addr(s);
	n = strlen(s) + 1;
	to = nv_room(n);
	memcpy(to, s, n);
	return nv_addr(to);
}

uint8_t *nv_add(int trap, const void *args, int bytes)
{
	uint8_t *p = box + letter;

	nv_w(p, trap);
	nv_w(p + 2, bytes);
	nv_l(p + 4, 0);
	memcpy(p + 8, args, (size_t)bytes);
	letter += 8 + (uint32_t)bytes;
	calls++;
	return p + 4;
}

int32_t nv_send(const uint8_t *result)
{
	send();
	return (int32_t)nv_gl(result);
}

void nv_done(void)
{
	depth--;
	pthread_mutex_unlock(&lock);
}

int32_t nv_end(const uint8_t *result)
{
	int32_t r = nv_send(result);

	nv_done();
	return r;
}

void nv_flush(void)
{
	pthread_mutex_lock(&lock);
	send();
	pthread_mutex_unlock(&lock);
}

static int arguments(uint8_t *b, const char *fmt, va_list ap)
{
	int n = 0;

	for (; *fmt; fmt++)
		if (*fmt == 'l')
			nv_l(b + n, va_arg(ap, uint32_t)), n += 4;
		else
			nv_w(b + n, va_arg(ap, int)), n += 2;
	return n;
}

int32_t nv_call(int trap, const char *fmt, ...)
{
	uint8_t b[64];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = arguments(b, fmt, ap);
	va_end(ap);
	nv_begin(0);
	return nv_end(nv_add(trap, b, n));
}

int nv_key(void)
{
	static unsigned seen;
	static int begun;
	unsigned n = atomic_load(&mail->keys);

	if (!begun || n - seen > 256)
		begun = 1, seen = n;
	return seen == n ? -1 : mail->key[seen++ & 255];
}

int nv_mouse(int front, int *dx, int *dy)
{
	static unsigned x, y;
	unsigned nx = (unsigned)atomic_load(&mail->dx), ny = (unsigned)atomic_load(&mail->dy);

	atomic_store(&mail->wants_mouse, front != 0);
	*dx = (int)(nx - x);
	*dy = (int)(ny - y);
	x = nx;
	y = ny;
	return front && atomic_load(&mail->captured);
}

int nv_stick(void)
{
	int32_t r = nv_call(1, "w", 0x1f7);

	return r < 0 || r > 255 ? 0 : r;
}

/* ---- the files of the C library -------------------------------------------- */

static long in(void *h, char *b, size_t n)          { long r = Fread((short)(intptr_t)h, (long)n, b); return r < 0 ? errno = EIO, -1 : r; }
static long out(void *h, const char *b, size_t n)
{
	size_t done = 0, i, k;
	long r;

	/* a terminal and a text file want CR and LF: the others get what was written */
	if ((intptr_t)h <= 2)
		for (i = 0; i < n; i = k)
		{
			for (k = i; k < n && b[k] != '\n'; k++)
				;
			if (k > i && Fwrite((short)(intptr_t)h, (long)(k - i), b + i) < 0)
				return -1;
			if (k < n && Fwrite((short)(intptr_t)h, 2, "\r\n") < 0)
				return -1;
			k += k < n;
		}
	else
		for (; done < n; done += (size_t)r)
			if ((r = Fwrite((short)(intptr_t)h, (long)(n - done), b + done)) <= 0)
				return errno = r ? EIO : ENOSPC, done ? (long)done : -1;
	return (long)n;
}
static int64_t seek(void *h, int64_t at, int how)   { int64_t r = Fseek((long)at, (short)(intptr_t)h, (short)how); return r < 0 ? errno = ESPIPE, -1 : r; }
static int done(void *h)                            { return (intptr_t)h > 5 && Fclose((short)(intptr_t)h) < 0 ? -1 : 0; }

#ifdef __APPLE__
static int in_(void *h, char *b, int n)             { return (int)in(h, b, (size_t)n); }
static int out_(void *h, const char *b, int n)      { return (int)out(h, b, (size_t)n); }
static fpos_t seek_(void *h, fpos_t at, int how)    { return seek(h, at, how); }
static FILE *stream(long h, const char *mode)
{
	return funopen((void *)(intptr_t)h, strpbrk(mode, "r+") ? in_ : NULL, strpbrk(mode, "wa+") ? out_ : NULL,
	               h > 5 ? seek_ : NULL, done);
}
#else
static ssize_t out_(void *h, const char *b, size_t n) { long r = out(h, b, n); return r < 0 ? 0 : r; }
static int seek_(void *h, off64_t *at, int how)     { int64_t r = seek(h, *at, how); return r < 0 ? -1 : (*at = r, 0); }
static FILE *stream(long h, const char *mode)
{
	cookie_io_functions_t f = { in, out_, h > 5 ? seek_ : NULL, done };

	return fopencookie((void *)(intptr_t)h, mode, f);
}
#endif

FILE *nv_fopen(const char *name, const char *mode)
{
	int plus = strchr(mode, '+') != NULL;
	long h = *mode == 'w' ? Fcreate(name, 0) : Fopen(name, plus ? 2 : *mode == 'r' ? 0 : 1);
	FILE *f;

	if (*mode == 'a' && h == -33)
		h = Fcreate(name, 0);
	if (h < 0)
	{
		errno = h == -33 || h == -34 ? ENOENT : h == -36 ? EACCES : EIO;
		return NULL;
	}
	if (*mode == 'a')
		Fseek(0, (short)h, 2);
	f = stream(h, mode);
	if (f)
		setvbuf(f, NULL, _IOFBF, 32768);
	return f;
}

/* ---- the beginning ----------------------------------------------------------- */

/* the machine has gone, or the stub: nobody is there any more to work for */
static void *watch(void *arg)
{
	struct pollfd p = { NATIVE_FD_WAKE, 0, 0 };

	(void)arg;
	while (poll(&p, 1, -1) < 0 || !(p.revents & (POLLHUP | POLLERR | POLLNVAL)))
		;
	_exit(1);
}

__attribute__((constructor)) static void begin(void)
{
	const char *s = getenv("SPRINT_NATIVE");
	pthread_mutexattr_t a;
	unsigned at, len;
	unsigned long long all;
	pthread_t t;
	void *p;
	char *e;

	if (!s || sscanf(s, "%u,%u,%llu", &at, &len, &all) != 3)
	{
		fputs("this is a program for SpriNT, in SpriNTtoMac\n", stderr);
		_exit(1);
	}
	p = mmap(NULL, (size_t)all, PROT_READ | PROT_WRITE, MAP_SHARED, NATIVE_FD_MAIL, 0);
	if (p == MAP_FAILED)
	{
		perror("the machine's memory");
		_exit(1);
	}
	close(NATIVE_FD_MAIL);
	base = p;
	size = all;
	box = base + at;
	mprotect(base, (size_t)all, PROT_READ);
	nv_writable(box, len, 1);
	box_size = len;
	mail = (struct native_mail *)box;
	if (mail->version != NATIVE_VERSION)
	{
		fputs("this program was made for another version of SpriNTtoMac\n", stderr);
		_exit(1);
	}
	fcntl(NATIVE_FD_WAKE, F_SETFD, FD_CLOEXEC);
	fcntl(NATIVE_FD_BELL, F_SETFD, FD_CLOEXEC);
	letter = NATIVE_CALLS;
	room = NATIVE_ROOM;
	pthread_mutexattr_init(&a);
	pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&lock, &a);
	if (!pthread_create(&t, NULL, watch, NULL))
		pthread_detach(t);
	nv_folders();                   /* where the drives are on this computer, and the current one */
	/* the environment is that of SpriNT */
	unsetenv("SPRINT_NATIVE");
	for (e = (char *)box + NATIVE_ENV; *e; e += strlen(e) + 1)
	{
		char *c = strchr(e, '='), name[128];

		if (!c || c == e || c - e > 127 || !strncmp(e, "DYLD_", 5) || !strncmp(e, "LD_", 3))
			continue;
		memcpy(name, e, (size_t)(c - e));
		name[c - e] = 0;
		setenv(name, c + 1, 1);
	}
	stdin = stream(0, "r");
	stdout = stream(1, "w");
	stderr = stream(2, "w");
	setvbuf(stdout, NULL, _IOLBF, 4096);
	setvbuf(stderr, NULL, _IONBF, 0);
}

/* (the C library of Linux does not know at the end that there is another stdout) */
__attribute__((destructor)) static void finish(void)
{
	fflush(stdout);
	nv_flush();
}
