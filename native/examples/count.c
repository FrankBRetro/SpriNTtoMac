/*
 * count.c - whole numbers only: primes, a checksum and a sort.  To compare processors
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 *     sh ncc.sh COUNT.TTP examples/count.c
 *     m68k-atari-mint-gcc -O3 -m68030 -o COUNT68.TTP examples/count.c
 */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static unsigned char none[2000000];
static unsigned int v[200000];

static int up(const void *a, const void *b)
{
	unsigned int x = *(const unsigned int *)a, y = *(const unsigned int *)b;

	return x < y ? -1 : x > y;
}

int main(void)
{
	unsigned int i, k, n = 0, s = 0xffffffffu, r = 1, round;
	clock_t t = clock();

	for (round = 0; round < 5; round++)
	{
		for (i = 2; i < sizeof(none); i++)
			none[i] = 0;
		for (n = 0, i = 2; i < sizeof(none); i++)
			if (!none[i])
				for (n++, k = 2 * i; k < sizeof(none); k += i)
					none[k] = 1;
		for (i = 0; i < sizeof(none); i++)
			for (s ^= none[i], k = 0; k < 8; k++)
				s = s >> 1 ^ (0xedb88320u & -(s & 1));
		for (i = 0; i < 200000; i++)
			v[i] = r = r * 1103515245u + 12345u;
		qsort(v, 200000, sizeof(v[0]), up);
	}
	printf("%u primes, checksum %08x, in the middle %08x: %ld ms\n", n, s, v[100000], (long)((clock() - t) * 1000.0 / CLOCKS_PER_SEC));
	return 0;
}
