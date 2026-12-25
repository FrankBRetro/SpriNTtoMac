/*
 * jitcmp.c - runs the random functions of gen.py and writes a checksum of each
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Start it with jit=1 and with jit=0: JITCMP.TXT has to be the same.
 */
#include <mint/osbind.h>
#include <string.h>
#include <stdio.h>

typedef void (*FUNC)(void);
extern FUNC functions[] __asm__("functions");
extern long nfunctions __asm__("nfunctions");
extern unsigned char buf[] __asm__("buf");
extern unsigned long state[] __asm__("state");

static unsigned long seed;

static unsigned long rnd(void)
{
	seed = seed * 1103515245UL + 12345;
	return (seed >> 16) | (seed << 16);
}

int main(void)
{
	static char out[200000];
	long f, i, k, n = 0, h;
	unsigned long sum;

	for (f = 0; f < nfunctions; f++)
	{
		seed = 4711 + f;
		sum = 0;
		for (i = 0; i < 4096; i += 4)
			*(unsigned long *)(buf + i) = rnd();
		for (k = 0; k < 24; k++)
		{
			for (i = 0; i < 8; i++)
			{
				unsigned long v = rnd();

				state[i] = k & 1 ? v : (v & 7) == 0 ? 0 : (v & 7) == 1 ? 0xffffffffUL
					: (v & 7) == 2 ? 0x80000000UL : (v & 7) == 3 ? v & 0xff : (v & 7) == 4 ? v & 0xffff8000UL : v;
			}
			*(short *)&state[8] = rnd() & 31;
			functions[f]();
			for (i = 0; i < 13; i++)
				sum = ((sum << 5) | (sum >> 27)) ^ (i == 8 ? state[8] >> 16 : state[i]);
			if (k == 0 || k == 23)
				for (i = 0; i < 4096; i += 4)
					sum = ((sum << 3) | (sum >> 29)) + *(unsigned long *)(buf + i);
			if (k == 0 || k == 11)
				n += sprintf(out + n, "%08lx ", sum);
		}
		n += sprintf(out + n, "%08lx f%ld\r\n", sum, f);
		if (n > 190000)
			break;
	}
	h = Fcreate("C:\\JITCMP.TXT", 0);
	Fwrite((short)h, n, out);
	Fclose((short)h);
	return 0;
}
