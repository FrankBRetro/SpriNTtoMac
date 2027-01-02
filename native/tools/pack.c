/*
 * pack.c - makes a program for SpriNT out of programs for this and other computers
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * pack STUB.PRG OUT.PRG image...    (what each image is for is seen in it: Mach-O or ELF, ARM or x86)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef unsigned char uchar;

static uchar *load(const char *name, long *n)
{
	FILE *f = fopen(name, "rb");
	uchar *b = NULL;

	if (f && !fseek(f, 0, SEEK_END) && (*n = ftell(f)) > 0 && (b = calloc(1, (size_t)*n + 8)))
	{
		rewind(f);
		if (fread(b, 1, (size_t)*n, f) != (size_t)*n)
			b = NULL;
	}
	if (f)
		fclose(f);
	if (!b)
		fprintf(stderr, "pack: cannot read %s\n", name), exit(1);
	return b;
}

static long get(const uchar *p) { return (long)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void put(uchar *p, long v) { p[0] = (uchar)(v >> 24); p[1] = (uchar)(v >> 16); p[2] = (uchar)(v >> 8); p[3] = (uchar)v; }

static int machine(const uchar *b, long n)
{
	if (n > 64 && !memcmp(b, "\xcf\xfa\xed\xfe", 4))        /* Mach-O, 64 bits */
		return b[7] != 1 ? 0 : b[4] == 12 ? 0x101 : b[4] == 7 ? 0x102 : 0;
	if (n > 64 && !memcmp(b, "\177ELF\2\1", 6))
		return b[18] == 183 ? 0x201 : b[18] == 62 ? 0x202 : 0;
	return 0;
}

int main(int argc, char **argv)
{
	uchar *s, *b, dir[8 * 12], tail[16], w[4], zero[4] = { 0 };
	long n, k, text, data, at;
	const char *dot;
	FILE *f;
	int i, m, images = argc - 3;

	if (images < 1 || images > 8)
		return fprintf(stderr, "pack STUB.PRG OUT.PRG image...\n"), 1;
	s = load(argv[1], &n);
	text = get(s + 2);
	data = get(s + 6);
	if (n < 28 || s[0] != 0x60 || s[1] != 0x1a || get(s + 10) || 28 + text + data > n)
		return fprintf(stderr, "pack: %s is not the stub\n", argv[1]), 1;
	f = fopen(argv[2], "wb");
	if (!f)
		return fprintf(stderr, "pack: cannot write %s\n", argv[2]), 1;
	fwrite(s, 1, (size_t)(28 + text + data), f);
	for (at = data; at & 3; at++)
		fputc(0, f);
	for (i = 0; i < images; i++)
	{
		b = load(argv[3 + i], &k);
		m = machine(b, k);
		if (!m)
			return fprintf(stderr, "pack: %s is no 64-bit program that I know\n", argv[3 + i]), remove(argv[2]), 1;
		put(dir + 12 * i, m);
		put(dir + 12 * i + 4, at);
		put(dir + 12 * i + 8, k);
		fwrite(b, 1, (size_t)k, f);
		fwrite(zero, 1, (size_t)(-k & 3), f);
		at += (k + 3) & ~3L;
		free(b);
	}
	dot = strrchr(argv[2], '.');
	put(tail, images);
	put(tail + 4, dot && (!strcasecmp(dot, ".tos") || !strcasecmp(dot, ".ttp")) ? 0 : 1);
	memcpy(tail + 8, "SPRINT64", 8);
	fwrite(dir, 12, (size_t)images, f);
	fwrite(tail, 1, 16, f);
	at += 12 * images + 16;
	/* then what followed the data of the stub: where it must be relocated */
	fwrite(s + 28 + text + data, 1, (size_t)(n - 28 - text - data), f);
	put(w, at);
	fseek(f, 6, SEEK_SET);
	fwrite(w, 1, 4, f);
	if (fclose(f))
		return fprintf(stderr, "pack: cannot write %s\n", argv[2]), remove(argv[2]), 1;
	return 0;
}
