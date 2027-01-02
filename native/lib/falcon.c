/*
 * falcon.c - native programs: the Falcon's sound, and the cookies
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#include "nv.h"
#include "../include/mint/cookie.h"
#include "../include/mint/falcon.h"

int Getcookie(long cookie, long *value)
{
	const uint8_t *p = nv_ptr(nv_gl(nv_ptr(0x5a0)));

	for (; p && nv_gl(p); p += 8)
		if (nv_gl(p) == (uint32_t)cookie)
		{
			if (value)
				*value = (long)nv_gl(p + 4);
			return C_FOUND;
		}
	return C_NOTFOUND;
}

long Locksnd(void)                      { return nv_call(14, "w", 128); }
long Unlocksnd(void)                    { return nv_call(14, "w", 129); }
long Soundcmd(short m, short d)         { return nv_call(14, "www", 130, m, d); }
long Setbuffer(short r, void *a, void *e) { return nv_call(14, "wwll", 131, r, nv_addr(a), nv_addr(a) + (uint32_t)((char *)e - (char *)a)); }
long Setmode(short m)                   { return nv_call(14, "ww", 132, m); }
long Settracks(short p, short r)        { return nv_call(14, "www", 133, p, r); }
long Setmontracks(short t)              { return nv_call(14, "ww", 134, t); }
long Buffoper(short m)                  { return nv_call(14, "ww", 136, m); }
long Devconnect(short f, short t, short c, short p, short x) { return nv_call(14, "wwwwww", 139, f, t, c, p, x); }
long Sndstatus(short r)                 { return nv_call(14, "ww", 140, r); }

long Buffptr(SndBufPtr *to)
{
	uint8_t g[6], *p;
	long r;

	nv_begin(32);
	p = nv_room(16);
	nv_l(p, 0);
	nv_l(p + 4, 0);
	nv_w(g, 141);
	nv_l(g + 2, nv_addr(p));
	r = nv_send(nv_add(14, g, 6));
	to->play = nv_ptr(nv_gl(p));
	to->record = nv_ptr(nv_gl(p + 4));
	to->reserved1 = to->reserved2 = 0;
	nv_done();
	return r;
}
