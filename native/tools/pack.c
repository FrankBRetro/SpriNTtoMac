/*
 * pack.c - makes a program for SpriNT out of programs for this and other computers
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * pack STUB.PRG OUT.PRG image...    (what each image is for is seen in it: Mach-O or ELF, ARM or x86)
 * pack -f 68K.PRG STUB.PRG OUT.PRG image...    a whole program for the 68030 with the images behind it
 *                                   0x302:FILE: an image whose label cannot be seen in it
 * pack -s IN.PRG OUT.PRG            only the program for the 68030, for an Atari
 * pack -t FILE...                   says what is in them; the result is 1 if one has images
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef unsigned char uchar;

static uchar *load(const char *name, long *n)
{
	const char *colon = strchr(name, ':');
	FILE *f;
	uchar *b = NULL;

	if (!strncmp(name, "0x", 2) && colon)
		name = colon + 1;
	f = fopen(name, "rb");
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

/* what an image is for: as its name says, or as it looks */
static int machine(const char *name, const uchar *b, long n)
{
	if (!strncmp(name, "0x", 2) && strchr(name, ':'))
		return (int)strtol(name, NULL, 16);
	if (n > 64 && !memcmp(b, "\xcf\xfa\xed\xfe", 4))        /* Mach-O, 64 bits */
		return b[7] != 1 ? 0 : b[4] == 12 ? 0x101 : b[4] == 7 ? 0x102 : 0;
	if (n > 64 && !memcmp(b, "\177ELF\2\1", 6))
		return b[18] == 183 ? 0x201 : b[18] == 62 ? 0x202 : 0;
	return 0;
}

static long length_68k(const uchar *b, long n)
{
	long at, k;

	if (n < 28 || b[0] != 0x60 || b[1] != 0x1a)
		return -1;
	at = 28 + get(b + 2) + get(b + 6) + get(b + 14);
	if (at > n)
		return -1;
	if (b[26] || b[27])             /* not relocated */
		return at;
	if (at + 4 > n || !get(b + at))
		return at + 4 > n ? n : at + 4;
	for (k = at + 4; k < n && b[k]; k++)
		;
	return k < n ? k + 1 : n;
}

static const char *what(long m)
{
	return m == 0x101 ? "macOS ARM64" : m == 0x102 ? "macOS x86-64" : m == 0x201 ? "Linux ARM64" : m == 0x202 ? "Linux x86-64"
	       : m == 0x302 ? "DOS x86-64" : m == 0x303 ? "DOS x86-32" : "?";
}

/* images at the end of it? */
static long images_in(const uchar *b, long n)
{
	long k = n >= 44 && !memcmp(b + n - 8, "SPRINT64", 8) ? get(b + n - 16) : 0;

	return k > 0 && k <= 16 && 12 * k + 16 < n ? k : 0;
}

static void write_or_die(FILE *f, const void *b, long n, const char *name)
{
	if (n && fwrite(b, 1, (size_t)n, f) != (size_t)n)
		fprintf(stderr, "pack: cannot write %s\n", name), remove(name), exit(1);
}

static int fat(int argc, char **argv)
{
	uchar *b, dir[12 * 16], tail[16];
	static const uchar zero[4];
	const char *dot = strrchr(argv[4], '.');
	long n, at, k;
	FILE *f;
	int i, m, count = 0;

	b = load(argv[2], &n);
	at = length_68k(b, n);
	if (at < 0)
		return fprintf(stderr, "pack: %s is no program for the 68030\n", argv[2]), 1;
	if (argc - 5 > 15 || !(f = fopen(argv[4], "wb")))
		return fprintf(stderr, "pack: cannot write %s\n", argv[4]), 1;
	write_or_die(f, b, at, argv[4]);
	for (i = 3; i < argc; i++)
	{
		if (i == 4)
			continue;
		b = load(argv[i], &k);
		m = i == 3 ? 0 : machine(argv[i], b, k);
		if (i > 4 && !m)
			return fprintf(stderr, "pack: %s is no 64-bit program that I know\n", argv[i]), remove(argv[4]), 1;
		n = 4 - (at & 3);               /* at least one 0: the end of the relocation */
		write_or_die(f, zero, n, argv[4]);
		at += n;
		put(dir + 12 * count, m);
		put(dir + 12 * count + 4, at);
		put(dir + 12 * count++ + 8, k);
		write_or_die(f, b, k, argv[4]);
		at += k;
		free(b);
	}
	write_or_die(f, zero, -at & 3, argv[4]);
	put(tail, count);
	put(tail + 4, 2 | !(dot && (!strcasecmp(dot, ".tos") || !strcasecmp(dot, ".ttp"))));
	memcpy(tail + 8, "SPRINT64", 8);
	write_or_die(f, dir, 12 * count, argv[4]);
	write_or_die(f, tail, 16, argv[4]);
	return fclose(f) ? fprintf(stderr, "pack: cannot write %s\n", argv[4]), 1 : 0;
}

static int strip(char **argv)
{
	long n, k;
	uchar *b = load(argv[2], &n);
	FILE *f;

	if (images_in(b, n) && !(get(b + n - 12) & 2))
		return fprintf(stderr, "pack: %s has no version for the 68030\n", argv[2]), 1;
	k = images_in(b, n) ? length_68k(b, n) : n;
	if (k < 0 || !(f = fopen(argv[3], "wb")))
		return fprintf(stderr, "pack: cannot write %s\n", argv[3]), 1;
	write_or_die(f, b, k, argv[3]);
	return fclose(f) != 0;
}

static int tell(int argc, char **argv)
{
	int i, r = 0;
	long n, k;

	for (i = 2; i < argc; i++)
	{
		uchar *b = load(argv[i], &n);

		if ((k = images_in(b, n)) != 0)
		{
			const uchar *d = b + n - 16 - 12 * k;

			printf("%s:%s", argv[i], get(b + n - 12) & 2 ? " 68030" : "");
			for (; k--; d += 12)
				if (get(d))
					printf(", %s", what(get(d)));
			printf("%s\n", get(b + n - 12) & 0x100 ? " (the 68030's is started)" : "");
			r = 1;
		}
		free(b);
	}
	return r;
}

int main(int argc, char **argv)
{
	uchar *s, *b, dir[8 * 12], tail[16], w[4], zero[4] = { 0 };
	long n, k, text, data, at;
	const char *dot;
	FILE *f;
	int i, m, images = argc - 3;

	if (argc > 5 && !strcmp(argv[1], "-f"))
		return fat(argc, argv);
	if (argc == 4 && !strcmp(argv[1], "-s"))
		return strip(argv);
	if (argc > 2 && !strcmp(argv[1], "-t"))
		return tell(argc, argv);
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
		m = machine(argv[3 + i], b, k);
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
