/*
 * dos.c - native programs: GEMDOS, BIOS and XBIOS
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include "nv.h"
#include "../include/mint/osbind.h"

#define PART 262144L                    /* of a file at once */

static int32_t name_call(const char *fmt, int fn, const char *name, int a, int b)
{
	uint8_t g[16];
	int n = 0;

	nv_begin(strlen(name) + 8);
	for (; *fmt; fmt++)
	{
		if (*fmt == 'n')
			nv_l(g + n, nv_text(name)), n += 4;
		else
			nv_w(g + n, *fmt == 'f' ? fn : *fmt == 'a' ? a : b), n += 2;
	}
	return nv_end(nv_add(1, g, n));
}

/*
 * Blocks have pages of their own, so that the program can only write into them (nv_writable()).  So they are
 * for a few large ones: many small ones belong into malloc().
 */
static struct block { void *at; uint32_t real; size_t n; struct block *next; } *blocks;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void *Mxalloc(long n, short mode)
{
	struct block *b;
	uint32_t a;
	size_t all;

	if (n == -1)
		return (void *)(intptr_t)nv_call(1, "wlw", 0x44, 0xffffffffu, mode);
	if (n <= 0 || n > 0x7fff0000L || !(b = malloc(sizeof(*b))))
		return NULL;
	all = ((size_t)n + NV_PAGE - 1) & ~(size_t)(NV_PAGE - 1);
	a = (uint32_t)nv_call(1, "wlw", 0x44, (uint32_t)(all + NV_PAGE), mode);
	if (!a || a > 0xfffff000u)
		return free(b), NULL;
	b->real = a;
	b->at = nv_ptr((a + NV_PAGE - 1) & ~(uint32_t)(NV_PAGE - 1));
	b->n = all;
	nv_writable(b->at, all, 1);
	pthread_mutex_lock(&lock);
	b->next = blocks;
	blocks = b;
	pthread_mutex_unlock(&lock);
	return b->at;
}

void *Malloc(long n)                    { return Mxalloc(n, 3); }

long Mfree(void *p)
{
	struct block **b, *is;
	long r;

	pthread_mutex_lock(&lock);
	for (b = &blocks; *b && (*b)->at != p; b = &(*b)->next)
		;
	if ((is = *b) != NULL)
		*b = is->next;
	pthread_mutex_unlock(&lock);
	if (!is)
		return -40;
	nv_writable(is->at, is->n, 0);
	r = nv_call(1, "wl", 0x49, is->real);
	free(is);
	return r;
}

long Cconin(void)                       { return nv_call(1, "w", 1); }
long Cconout(short c)                   { return nv_call(1, "ww", 2, c); }
long Cconws(const char *s)              { return name_call("fn", 9, s, 0, 0); }
long Cconis(void)                       { return nv_call(1, "w", 11); }
long Crawcin(void)                      { return nv_call(1, "w", 7); }
long Cnecin(void)                       { return nv_call(1, "w", 8); }

long Fcreate(const char *s, short a)    { return name_call("fna", 0x3c, s, a, 0); }
long Fopen(const char *s, short m)      { return name_call("fna", 0x3d, s, m, 0); }
long Fclose(short h)                    { return nv_call(1, "ww", 0x3e, h); }
long Fseek(long at, short h, short how) { return nv_call(1, "wlww", 0x42, (uint32_t)at, h, how); }
long Fdelete(const char *s)             { return name_call("fn", 0x41, s, 0, 0); }
long Dcreate(const char *s)             { return name_call("fn", 0x39, s, 0, 0); }
long Ddelete(const char *s)             { return name_call("fn", 0x3a, s, 0, 0); }
long Dsetpath(const char *s)            { return name_call("fn", 0x3b, s, 0, 0); }
long Fattrib(const char *s, short set, short a) { return name_call("fnab", 0x43, s, set, a); }
short Dgetdrv(void)                     { return (short)nv_call(1, "w", 0x19); }
long Dsetdrv(short d)                   { return nv_call(1, "ww", 0x0e, d); }

long Frename(short zero, const char *from, const char *to)
{
	uint8_t g[12];

	(void)zero;
	nv_begin(strlen(from) + strlen(to) + 16);
	nv_w(g, 0x56);
	nv_w(g + 2, 0);
	nv_l(g + 4, nv_text(from));
	nv_l(g + 8, nv_text(to));
	return nv_end(nv_add(1, g, 12));
}

/* fn 0x3f or 0x40: what is in the machine's memory goes without a copy */
static long transfer(int fn, short h, long n, char *b)
{
	long all = 0, k, r;
	uint8_t g[12], *to = NULL;

	do
	{
		k = n - all > PART && !nv_addr(b) ? PART : n - all;
		if (k > 0x7ffffff0L)
			k = 0x7ffffff0L;
		nv_begin(nv_addr(b) ? 0 : (size_t)k + 8);
		if (!nv_addr(b))
		{
			to = nv_room((size_t)k + 1);
			if (fn == 0x40)
				memcpy(to, b + all, (size_t)k);
		}
		nv_w(g, fn);
		nv_w(g + 2, h);
		nv_l(g + 4, (uint32_t)k);
		nv_l(g + 8, to ? nv_addr(to) : nv_addr(b + all));
		r = nv_send(nv_add(1, g, 12));
		if (fn == 0x3f && to && r > 0)
			memcpy(b + all, to, (size_t)r);
		nv_done();
		if (r < 0)
			return all ? all : r;
		all += r;
	} while (all < n && r == k);
	return all;
}

long Fread(short h, long n, void *b)          { return transfer(0x3f, h, n, b); }
long Fwrite(short h, long n, const void *b)   { return transfer(0x40, h, n, (char *)b); }

/* ---- MiNT -------------------------------------------------------------------- */

long Dgetpath(char *b, short drive)
{
	uint8_t g[8], *to;
	long r;

	nv_begin(1024);
	to = nv_room(1024);
	*to = 0;
	nv_w(g, 0x47);
	nv_l(g + 2, nv_addr(to));
	nv_w(g + 6, drive);
	r = nv_send(nv_add(1, g, 8));
	to[255] = 0;
	strcpy(b, (char *)to);          /* not more: many have less room */
	nv_done();
	return r;
}

short Pgetpid(void)                     { return (short)nv_call(1, "w", 0x10b); }
short Pgetppid(void)                    { return (short)nv_call(1, "w", 0x10c); }
long Pkill(short pid, short sig)        { return nv_call(1, "www", 0x111, pid, sig); }
long Pnice(short by)                    { return nv_call(1, "ww", 0x10d, by); }
long Psetpriority(short which, short who, short pri) { return nv_call(1, "wwww", 0x14d, which, who, pri); }
long Fcntl(short h, long arg, short cmd) { return nv_call(1, "wwlw", 0x104, h, (uint32_t)arg, cmd); }
long Syield(void)                       { return nv_call(1, "w", 0xff); }
long Dclosedir(long dir)                { return nv_call(1, "wl", 0x12b, (uint32_t)dir); }
long Dopendir(const char *s, short f)   { return name_call("fna", 0x128, s, f, 0); }

long Dreaddir(short len, long dir, char *b)
{
	uint8_t g[12], *to;
	long r;

	if (len < 6)
		return -64;
	nv_begin((size_t)len + 8);
	to = nv_room((size_t)len);
	nv_w(g, 0x129);
	nv_w(g + 2, len);
	nv_l(g + 4, (uint32_t)dir);
	nv_l(g + 8, nv_addr(to));
	r = nv_send(nv_add(1, g, 12));
	if (!r)
		memcpy(b, to, (size_t)len);
	nv_done();
	return r;
}

long Fselect(unsigned short ms, long *r, long *w, long *x)
{
	long *set[3] = { r, w, x }, n;
	uint8_t g[16], *to;
	int i;

	nv_begin(16);
	to = nv_room(12);
	nv_w(g, 0x11d);
	nv_w(g + 2, ms);
	for (i = 0; i < 3; i++)
	{
		nv_l(to + 4 * i, set[i] ? (uint32_t)*set[i] : 0);
		nv_l(g + 4 + 4 * i, set[i] ? nv_addr(to + 4 * i) : 0);
	}
	n = nv_send(nv_add(1, g, 16));
	for (i = 0; i < 3; i++)
		if (set[i])
			*set[i] = (long)nv_gl(to + 4 * i);
	nv_done();
	return n;
}

long Fpipe(short h[2])
{
	uint8_t g[6], *to;
	long r;

	nv_begin(8);
	to = nv_room(4);
	nv_w(g, 0x100);
	nv_l(g + 2, nv_addr(to));
	r = nv_send(nv_add(1, g, 6));
	h[0] = nv_gw(to);
	h[1] = nv_gw(to + 2);
	nv_done();
	return r;
}

int32_t nv_feature(int what, const int32_t *args, int n)
{
	static int32_t base;
	uint8_t g[64];
	int i;

	if (!base)
	{
		nv_begin(40);
		nv_l(g, nv_text("SPRINTTOMAC"));
		base = nv_end(nv_add(4, g, 4));
	}
	if (!base)
		return 0;
	n = n > 15 ? 15 : n;
	nv_l(g, (uint32_t)(base + what));
	for (i = 0; i < n; i++)
		nv_l(g + 4 + 4 * i, (uint32_t)args[i]);
	nv_begin(0);
	return nv_end(nv_add(3, g, 4 + 4 * n));
}

void *Logbase(void)                     { return nv_ptr((uint32_t)nv_call(14, "w", 3)); }        /* to read, and for native features */
long Bconstat(short d)                  { return nv_call(13, "ww", 1, d); }
long Bconin(short d)                    { return nv_call(13, "ww", 2, d); }
long Bconout(short d, short c)          { return nv_call(13, "www", 3, d, c); }

long Pexec(short mode, const char *name, const char *tail, const char *env)
{
	uint8_t g[16];
	size_t n = 1;

	if (mode != 0 && mode != 100)
		return -32;
	if (env)
		for (n = 0; env[n]; n += strlen(env + n) + 1)
			;
	nv_begin(strlen(name) + strlen(tail) + n + 32);
	nv_w(g, 0x4b);
	nv_w(g + 2, mode);
	nv_l(g + 4, nv_text(name));
	nv_l(g + 8, nv_text(tail));
	nv_l(g + 12, env ? nv_addr(memcpy(nv_room(n + 1), env, n + 1)) : 0);
	return nv_end(nv_add(1, g, 16));
}

/* ---- BIOS and XBIOS ------------------------------------------------------------ */

short Sversion(void)                    { return (short)nv_call(1, "w", 0x30); }
long Kbshift(short v)                   { return nv_call(13, "ww", 11, v); }
long Random(void)                       { return nv_call(14, "w", 17); }
__attribute__((weak)) unsigned long hz200(void)               { return (uint32_t)nv_long(nv_ptr(0x4ba)); }
