/*
 * clip.c - text from the Mac's clipboard to GEM's, and back
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM's clipboard is a folder with files: SCRAP.TXT is the one for text.  Our AES has
 * it as C:\CLIPBRD, which is a folder of the Mac.  So a program has to know nothing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <pthread.h>
#include <sys/stat.h>
#include "clip.h"

enum { MV_TYPED = 50, MOST = 4 << 20 };

/* the Atari's characters from 0x80 */
static const uint16_t upper[128] = {
	0x00c7, 0x00fc, 0x00e9, 0x00e2, 0x00e4, 0x00e0, 0x00e5, 0x00e7, 0x00ea, 0x00eb, 0x00e8, 0x00ef, 0x00ee, 0x00ec, 0x00c4, 0x00c5,
	0x00c9, 0x00e6, 0x00c6, 0x00f4, 0x00f6, 0x00f2, 0x00fb, 0x00f9, 0x00ff, 0x00d6, 0x00dc, 0x00a2, 0x00a3, 0x00a5, 0x00df, 0x0192,
	0x00e1, 0x00ed, 0x00f3, 0x00fa, 0x00f1, 0x00d1, 0x00aa, 0x00ba, 0x00bf, 0x2310, 0x00ac, 0x00bd, 0x00bc, 0x00a1, 0x00ab, 0x00bb,
	0x00e3, 0x00f5, 0x00d8, 0x00f8, 0x0153, 0x0152, 0x00c0, 0x00c3, 0x00d5, 0x00a8, 0x00b4, 0x2020, 0x00b6, 0x00a9, 0x00ae, 0x2122,
	0x0133, 0x0132, 0x05d0, 0x05d1, 0x05d2, 0x05d3, 0x05d4, 0x05d5, 0x05d6, 0x05d7, 0x05d8, 0x05d9, 0x05db, 0x05dc, 0x05de, 0x05e0,
	0x05e1, 0x05e2, 0x05e4, 0x05e6, 0x05e7, 0x05e8, 0x05e9, 0x05ea, 0x05df, 0x05da, 0x05dd, 0x05e3, 0x05e5, 0x00a7, 0x2227, 0x221e,
	0x03b1, 0x03b2, 0x0393, 0x03c0, 0x03a3, 0x03c3, 0x00b5, 0x03c4, 0x03a6, 0x0398, 0x03a9, 0x03b4, 0x222e, 0x03c6, 0x2208, 0x2229,
	0x2261, 0x00b1, 0x2265, 0x2264, 0x2320, 0x2321, 0x00f7, 0x2248, 0x00b0, 0x2219, 0x00b7, 0x221a, 0x207f, 0x00b2, 0x00b3, 0x00af,
};

/* the next character of UTF-8 */
static uint32_t next(const unsigned char **p)
{
	const unsigned char *s = *p;
	uint32_t c = *s++;
	int n = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;

	if (n)
		c &= 0x3f >> n;
	for ( ; n > 0 && (*s & 0xc0) == 0x80; n--)
		c = c << 6 | (*s++ & 0x3f);
	*p = s;
	return c;
}

/* as the Atari writes it; "": there is no such thing */
static const char *atari(uint32_t c, char one[2])
{
	static const struct { uint32_t c; const char *s; } like[] = {
		{ 0x2018, "'" }, { 0x2019, "'" }, { 0x201a, "," }, { 0x201c, "\"" }, { 0x201d, "\"" }, { 0x201e, "\"" },
		{ 0x2010, "-" }, { 0x2011, "-" }, { 0x2012, "-" }, { 0x2013, "-" }, { 0x2014, "--" }, { 0x2015, "--" },
		{ 0x2026, "..." }, { 0x2022, "\xfa" }, { 0x00a0, " " }, { 0x202f, " " }, { 0x2009, " " }, { 0x20ac, "EUR" },
		{ 0x03bc, "\xe6" }, { 0x2212, "-" }, { 0x00d7, "x" }, { 0x2028, "\n" }, { 0x2029, "\n" },
		{ 0xfeff, "" }, { 0x200b, "" }, { 0x200d, "" },
	};
	size_t i;

	one[1] = 0;
	one[0] = (char)c;
	if (c < 0x80)
		return one;
	for (i = 0; i < 128; i++)
		if (upper[i] == c)
		{
			one[0] = (char)(0x80 + i);
			return one;
		}
	for (i = 0; i < sizeof(like) / sizeof(like[0]); i++)
		if (like[i].c == c)
			return like[i].s;
	return "?";
}

/* with 'end' for the end of a line; free() it */
static char *to_atari(const char *text, const char *end, size_t *len)
{
	size_t n = strlen(text), at = 0;
	const unsigned char *p = (const unsigned char *)text;
	char *d = malloc(n * 3 + 1), one[2];

	while (d && *p)
	{
		uint32_t c = next(&p);
		const char *s;

		if (c == '\r')
		{
			if (*p == '\n')
				p++;
			c = '\n';
		}
		s = atari(c, one);
		if (*s == '\n')
			s = end;
		while (*s)
			d[at++] = *s++;
	}
	if (d)
		d[at] = 0;
	*len = at;
	return d;
}

static char *from_atari(const unsigned char *s, size_t n)
{
	char *d = malloc(n * 3 + 1);
	size_t i, at = 0;

	for (i = 0; d && i < n; i++)
	{
		uint32_t c = s[i];

		if (c == 0x1a || !c)            /* some end a file with Control-Z */
			break;
		if (c == '\r')
		{
			if (i + 1 < n && s[i + 1] == '\n')
				i++;
			c = '\n';
		}
		if (c >= 0x80)
			c = upper[c - 0x80];
		if (c < 0x80)
		{
			d[at++] = (char)c;
		}
		else if (c < 0x800)
		{
			d[at++] = (char)(0xc0 | c >> 6);
			d[at++] = (char)(0x80 | (c & 0x3f));
		}
		else
		{
			d[at++] = (char)(0xe0 | c >> 12);
			d[at++] = (char)(0x80 | (c >> 6 & 0x3f));
			d[at++] = (char)(0x80 | (c & 0x3f));
		}
	}
	if (d)
		d[at] = 0;
	return d;
}

char *clip_text(const unsigned char *s, size_t n) { return from_atari(s, n); }

/* ---- the folder ---- */

/* the name as it is written there, or as we would write it */
static void find(const char *folder, const char *name, char *path, size_t size)
{
	DIR *d = opendir(folder);
	struct dirent *e;

	snprintf(path, size, "%s/%s", folder, name);
	while (d && (e = readdir(d)))
		if (!strcasecmp(e->d_name, name))
			snprintf(path, size, "%s/%s", folder, e->d_name);
	if (d)
		closedir(d);
}

static struct { time_t time; off_t size; ino_t file; } seen, before;

static bool look(const char *path)
{
	struct stat st;

	if (stat(path, &st) || !S_ISREG(st.st_mode))
		return false;
	before.time = st.st_mtime;
	before.size = st.st_size;
	before.file = st.st_ino;
	return true;
}

bool clip_put(const char *drive, const char *text)
{
	char folder[1024], path[1300];
	struct dirent *e;
	size_t n;
	char *s;
	FILE *f;
	DIR *d;
	bool ok = false;

	find(drive, "CLIPBRD", folder, sizeof(folder));
	mkdir(folder, 0777);
	/* what was there in other formats is not this text: GEM's rule is that it goes */
	d = opendir(folder);
	while (d && (e = readdir(d)))
		if (!strncasecmp(e->d_name, "SCRAP.", 6))
		{
			snprintf(path, sizeof(path), "%s/%s", folder, e->d_name);
			remove(path);
		}
	if (d)
		closedir(d);
	snprintf(path, sizeof(path), "%s/SCRAP.TXT", folder);
	s = to_atari(text, "\r\n", &n);
	f = s ? fopen(path, "wb") : NULL;
	if (f)
	{
		ok = fwrite(s, 1, n, f) == n;
		if (fclose(f))
			ok = false;
		if (look(path))
			seen.time = before.time, seen.size = before.size, seen.file = before.file;
	}
	free(s);
	return ok;
}

char *clip_changed(const char *drive)
{
	static bool begun;
	char folder[1024], path[1300], *r = NULL;
	time_t time = before.time;
	off_t size = before.size;
	ino_t file = before.file;
	unsigned char *s;
	FILE *f;

	find(drive, "CLIPBRD", folder, sizeof(folder));
	find(folder, "SCRAP.TXT", path, sizeof(path));
	if (!look(path))
	{
		begun = true;
		return NULL;
	}
	if (!begun)                             /* it is from another day */
	{
		begun = true;
		seen.time = before.time, seen.size = before.size, seen.file = before.file;
	}
	if (before.time == seen.time && before.size == seen.size && before.file == seen.file)
		return NULL;
	if (before.time != time || before.size != size || before.file != file)
		return NULL;                    /* the program may still be writing */
	seen.time = before.time, seen.size = before.size, seen.file = before.file;
	if (before.size <= 0 || before.size > MOST)
		return NULL;
	s = malloc((size_t)before.size);
	f = s ? fopen(path, "rb") : NULL;
	if (f)
	{
		r = from_atari(s, fread(s, 1, (size_t)before.size, f));
		fclose(f);
	}
	free(s);
	return r;
}

/* ---- a program wants to paste ---- */

static void (*ask)(void);

void clip_ask(void (*want)(void))
{
	ask = want;
}

void SprintHost_Opens(const char *name)
{
	size_t n = strlen(name);

	if (ask && n > 18 && !strcasecmp(name + n - 18, "/CLIPBRD/SCRAP.TXT"))
		ask();
}

bool clip_waiting(const char *drive)
{
	char folder[1024], path[1300];
	struct stat st;

	find(drive, "CLIPBRD", folder, sizeof(folder));
	find(folder, "SCRAP.TXT", path, sizeof(path));
	return !stat(path, &st) && (st.st_mtime != seen.time || st.st_size != seen.size || st.st_ino != seen.file);
}

/* ---- as keys ---- */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static char *keys;
static size_t keys_n, keys_at;

void clip_type(const char *text)
{
	size_t n;
	char *s = to_atari(text, "\r", &n);

	pthread_mutex_lock(&lock);
	free(keys);
	keys = s;
	keys_n = s ? n : 0;
	keys_at = 0;
	pthread_mutex_unlock(&lock);
}

/* the ROM asks 50 times a second as long as there is room: character 'number', or 0 */
bool clip_native(uint32_t what, uint32_t number, uint32_t *ret)
{
	static uint32_t last, was;

	if (what != MV_TYPED)
		return false;
	/* a call can come twice, so it says which one it wants */
	if (number != last || !was)
	{
		pthread_mutex_lock(&lock);
		was = keys_at < keys_n ? (uint8_t)keys[keys_at++] : 0;
		pthread_mutex_unlock(&lock);
		last = number;
	}
	*ret = was;
	return true;
}
