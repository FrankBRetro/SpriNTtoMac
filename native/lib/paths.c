/*
 * paths.c - native programs: SpriNT's names for the C library
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * A drive of SpriNT is a folder of this computer.  So fopen("C:\\TEXTS\\A.TXT") can go straight to the file, and
 * need not ask the 68030.  The functions here stand before those of the C library with the same names, for what is
 * linked into the program: they turn the name round and call the real ones.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "nv.h"
#include "../include/mint/osbind.h"

static char *drive[26];

#define REAL(type, name, args) static type (*real) args; if (!real) *(void **)&real = dlsym(RTLD_NEXT, name)

static int there(const char *name)
{
	struct stat s;
	REAL(int, "lstat", (const char *, struct stat *));

	return !real(name, &s);
}

/* capitals and small letters are the same for SpriNT, but not on every computer */
static void as_it_is(char *p, size_t size)
{
	char *from = p, *end, was, first[PATH_MAX];
	struct dirent *e;
	size_t n;
	DIR *d;
	REAL(DIR *, "opendir", (const char *));

	if (there(p))
		return;
	while (*from)
	{
		while (*from == '/')
			from++;
		for (end = from; *end && *end != '/'; end++)
			;
		if (end == from)
			break;
		was = *end;
		*end = 0;
		if (!there(p))
		{
			n = (size_t)(from - p);
			if (n >= sizeof(first))
				return;
			memcpy(first, p, n);
			first[n] = 0;
			d = real(n ? first : ".");
			while (d && (e = readdir(d)) != NULL)
				if (!strcasecmp(e->d_name, from) && strlen(e->d_name) == (size_t)(end - from) && (size_t)(end - p) < size)
				{
					memcpy(from, e->d_name, (size_t)(end - from));
					break;
				}
			if (d)
				closedir(d);
		}
		*end = was;
		from = end;
	}
}

char *nv_path(const char *name, char *to, size_t size)
{
	const char *dir = NULL, *rest = name;
	char *c;
	int n;

	if (!strncmp(name, "/dev/", 5) && isalpha((unsigned char)name[5]) && (!name[6] || name[6] == '/') && drive[toupper((unsigned char)name[5]) - 'A'])
		rest = name += 4;               /* MiNT-Lib's way to write a drive */
	if (!strncasecmp(name, "U:\\", 3) || !strncasecmp(name, "U:/", 3))
	{
		rest = name + 3;
		if (!isalpha((unsigned char)*rest) || (rest[1] && rest[1] != '\\' && rest[1] != '/'))
			return NULL;
		dir = drive[toupper((unsigned char)*rest++) - 'A'];
		if (!dir)
			return NULL;
	}
	else if (isalpha((unsigned char)name[0]) && name[1] == ':')
	{
		dir = drive[toupper((unsigned char)*name) - 'A'];
		rest = name + 2;
		if (!dir)
			return NULL;
	}
	else if (name[0] == '/' && isalpha((unsigned char)name[1]) && (!name[2] || name[2] == '/') && drive[toupper((unsigned char)name[1]) - 'A'])
	{
		dir = drive[toupper((unsigned char)name[1]) - 'A'];
		rest = name + 2;
	}
	n = snprintf(to, size, "%s%s%s", dir ? dir : "", dir && *rest && *rest != '\\' && *rest != '/' ? "/" : "", rest);
	if (n < 0 || (size_t)n >= size)
		return NULL;
	for (c = to + (dir ? strlen(dir) : 0); *c; c++)
		if (*c == '\\')
			*c = '/';
	if (dir || *to != '/')
		as_it_is(to, size);
	return to;
}

void nv_folders(void)
{
	char name[32], path[300], full[PATH_MAX];
	const char *s;
	int i;

	for (i = 0; i < 26; i++)
	{
		snprintf(name, sizeof(name), "SPRINT_DRIVE_%c", 'A' + i);
		if ((s = getenv(name)) != NULL)
			drive[i] = strdup(s);
		unsetenv(name);
	}
	i = Dgetdrv();
	path[0] = (char)('A' + i);
	path[1] = ':';
	if (i >= 0 && i < 26 && Dgetpath(path + 2, 0) == 0 && nv_path(path, full, sizeof(full)))
		(void)!chdir(full);
}

#define NAME(n) char n##_[PATH_MAX]; if (!(n = nv_path(n, n##_, sizeof(n##_)))) return errno = ENOENT, FAIL

#define FAIL NULL
FILE *fopen(const char *n, const char *m)               { REAL(FILE *, "fopen", (const char *, const char *)); NAME(n); return real(n, m); }
FILE *freopen(const char *n, const char *m, FILE *f)
{
	REAL(FILE *, "freopen", (const char *, const char *, FILE *));
	if (!n)
		return real(n, m, f);
	NAME(n);
	return real(n, m, f);
}
DIR *opendir(const char *n)                             { REAL(DIR *, "opendir", (const char *)); NAME(n); return real(n); }
#ifdef __linux__
FILE *fopen64(const char *n, const char *m)             { REAL(FILE *, "fopen64", (const char *, const char *)); NAME(n); return real(n, m); }
#endif
#undef FAIL
#define FAIL -1
int stat(const char *n, struct stat *s)                 { REAL(int, "stat", (const char *, struct stat *)); NAME(n); return real(n, s); }
int lstat(const char *n, struct stat *s)                { REAL(int, "lstat", (const char *, struct stat *)); NAME(n); return real(n, s); }
#ifdef __linux__
int stat64(const char *n, struct stat64 *s)             { REAL(int, "stat64", (const char *, struct stat64 *)); NAME(n); return real(n, s); }
int lstat64(const char *n, struct stat64 *s)            { REAL(int, "lstat64", (const char *, struct stat64 *)); NAME(n); return real(n, s); }
#endif
int access(const char *n, int m)                        { REAL(int, "access", (const char *, int)); NAME(n); return real(n, m); }
int chdir(const char *n)                                { REAL(int, "chdir", (const char *)); NAME(n); return real(n); }
int mkdir(const char *n, mode_t m)                      { REAL(int, "mkdir", (const char *, mode_t)); NAME(n); return real(n, m); }
int rmdir(const char *n)                                { REAL(int, "rmdir", (const char *)); NAME(n); return real(n); }
int unlink(const char *n)                               { REAL(int, "unlink", (const char *)); NAME(n); return real(n); }
int remove(const char *n)                               { REAL(int, "remove", (const char *)); NAME(n); return real(n); }
int truncate(const char *n, off_t at)                   { REAL(int, "truncate", (const char *, off_t)); NAME(n); return real(n, at); }
int rename(const char *n, const char *t)                { REAL(int, "rename", (const char *, const char *)); NAME(n); NAME(t); return real(n, t); }

int open(const char *n, int flags, ...)
{
	int mode;
	va_list a;
	REAL(int, "open", (const char *, int, ...));
	NAME(n);

	va_start(a, flags);
	mode = flags & O_CREAT ? va_arg(a, int) : 0;
	va_end(a);
	return real(n, flags, mode);
}
#ifdef __linux__
int open64(const char *n, int flags, ...)
{
	int mode;
	va_list a;
	REAL(int, "open64", (const char *, int, ...));
	NAME(n);

	va_start(a, flags);
	mode = flags & O_CREAT ? va_arg(a, int) : 0;
	va_end(a);
	return real(n, flags, mode);
}
#endif
