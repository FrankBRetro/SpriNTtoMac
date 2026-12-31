/*
 * drive.c - brings a drive C up to date, and leaves alone what is the user's
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING
 *
 * The program and its drive C are two things.  The drive is an ordinary folder of the user's, and a
 * new program does not touch it.  What came with SpriNTtoMac is listed in C:\SPRINT\FILES.TXT, with
 * a check sum for each file (mac/files.py writes it).  An update compares three things: the file as
 * it came, as it is now, and as it is in the new version.
 *
 *   not there, and new                  copied
 *   not there, but it came with us      the user has deleted it: it stays away
 *   as it came                          replaced; or removed, if the new version does not have it
 *   a program, in a drive from before there was such a list     replaced
 *   changed by the user                 kept, and the new one goes to C:\SPRINT\NEW
 *   not in any list                     the user's own: never touched
 *
 * The kernel, the AES and the desktop are replaced in any case: they belong to the program.
 * EMUDESK.INF, where the user's settings are, gets lines for programs that are new.
 * FILES.TXT is written last, so an update that was interrupted is simply done again.
 */
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include "drive.h"

#define LIST "SPRINT/FILES.TXT"
#define LONGEST 1024

typedef unsigned long long SUM;
typedef struct
{
	SUM sum;
	char *name;                     /* with /, as the Mac has it */
} ENTRY;
typedef struct
{
	ENTRY *e;
	int n;
	char *text;
} FILES;

/* FNV-1a, 64 bits; 0: it cannot be read */
static SUM sum_of(const char *path)
{
	static unsigned char b[65536];
	SUM h = 14695981039346656037ULL;
	FILE *f = fopen(path, "rb");
	size_t n, i;

	if (!f)
		return 0;
	while ((n = fread(b, 1, sizeof(b), f)) > 0)
		for (i = 0; i < n; i++)
			h = (h ^ b[i]) * 1099511628211ULL;
	if (ferror(f))
		h = 0;
	fclose(f);
	return h;
}

static char *read_all(const char *path)
{
	FILE *f = fopen(path, "rb");
	char *b = NULL;
	long n;

	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	rewind(f);
	if (n >= 0 && (b = malloc((size_t)n + 1)))
		b[fread(b, 1, (size_t)n, f)] = 0;
	fclose(f);
	return b;
}

static int by_name(const void *a, const void *b)
{
	return strcasecmp(((const ENTRY *)a)->name, ((const ENTRY *)b)->name);
}

static const ENTRY *find(const FILES *l, const char *name)
{
	ENTRY key = { 0, (char *)name };

	return l->n ? bsearch(&key, l->e, (size_t)l->n, sizeof(ENTRY), by_name) : NULL;
}

/* a name that stays inside the folder */
static int is_good(const char *s)
{
	return *s && *s != '/' && !strstr(s, "..") && strlen(s) < 400;
}

static int read_list(const char *folder, FILES *l)
{
	char p[LONGEST], *s, *e;
	int most = 0;

	memset(l, 0, sizeof(*l));
	snprintf(p, sizeof(p), "%s/" LIST, folder);
	l->text = read_all(p);
	if (!l->text || strncmp(l->text, "SpriNTtoMac drive C", 19))
		return 0;
	for (s = strchr(l->text, '\n'); s && *++s; s = e)
	{
		SUM v = strtoull(s, &s, 16);

		if ((e = strchr(s, '\n')))
			*e = 0;
		if (strlen(s) && s[strlen(s) - 1] == '\r')
			s[strlen(s) - 1] = 0;
		if (*s == ' ' && is_good(s + 1))
		{
			if (l->n == most)
				l->e = realloc(l->e, (size_t)(most += 500) * sizeof(ENTRY));
			if (!l->e)
				return 0;
			l->e[l->n].sum = v;
			l->e[l->n++].name = s + 1;
		}
	}
	if (l->n)
		qsort(l->e, (size_t)l->n, sizeof(ENTRY), by_name);
	return 1;
}

static void free_list(FILES *l)
{
	free(l->e);
	free(l->text);
}

static void make_folders(char *path, size_t from)
{
	char *p;

	for (p = path + from; (p = strchr(p, '/')); p++)
	{
		*p = 0;
		mkdir(path, 0777);
		*p = '/';
	}
}

/* beside its place first, so that there is always a whole one */
static int copy(const char *from, const char *root, const char *name)
{
	static char b[65536];
	char to[LONGEST], t[LONGEST + 8];
	FILE *f, *o;
	size_t n;
	int ok = 0;

	snprintf(to, sizeof(to), "%s/%s", root, name);
	make_folders(to, strlen(root) + 1);
	snprintf(t, sizeof(t), "%s.$$$", to);
	f = fopen(from, "rb");
	o = f ? fopen(t, "wb") : NULL;
	if (o)
	{
		ok = 1;
		while ((n = fread(b, 1, sizeof(b), f)) > 0)
			if (fwrite(b, 1, n, o) != n)
				ok = 0;
		if (ferror(f))
			ok = 0;
		if (fclose(o))
			ok = 0;
		if (ok && rename(t, to))
			ok = 0;
		if (!ok)
			unlink(t);
	}
	if (f)
		fclose(f);
	return ok;
}

static int is_system(const char *name)
{
	static const char *const ours[] = { "AUTO/SPRINT.PRG", "GEM/GEMAES.SYS", "EMUDESK.PRG" };
	size_t i;

	for (i = 0; i < sizeof(ours) / sizeof(ours[0]); i++)
		if (!strcasecmp(name, ours[i]))
			return 1;
	return 0;
}

/* for a drive without a list: what nobody changes by hand */
static int is_program(const char *name)
{
	static const char *const ends[] = { ".PRG", ".APP", ".ACC", ".TTP", ".TOS", ".SYS", ".CPX", ".XFS", ".LIB", ".SVG", ".ICN", ".PDF" };
	const char *e = strrchr(name, '.');
	size_t i;

	for (i = 0; e && i < sizeof(ends) / sizeof(ends[0]); i++)
		if (!strcasecmp(e, ends[i]))
			return 1;
	return 0;
}

/* EMUDESK.INF: the line of each program that this update has brought, behind the last one of its kind */
static int more_programs(const char *from, const char *to, const FILES *old, const FILES *new)
{
	char p[LONGEST], *a, *b, *s, *e, *at, *out;
	FILE *f;
	int n = 0;

	snprintf(p, sizeof(p), "%s/EMUDESK.INF", from);
	a = read_all(p);
	snprintf(p, sizeof(p), "%s/EMUDESK.INF", to);
	b = read_all(p);
	out = a && b ? malloc(strlen(a) + strlen(b) + 3) : NULL;
	if (out)
	{
		for (at = b, s = b; (e = strchr(s, '\n')); s = e + 1)
			if (*s == '#' && strchr("GPFY", s[1]))
				at = e + 1;
		memcpy(out, b, (size_t)(at - b));
		out[at - b] = 0;
		for (s = a; (e = strchr(s, '\n')); s = e + 1)
		{
			char line[400], file[400], *c, *z;

			snprintf(line, sizeof(line), "%.*s", (int)(e - s + 1), s);
			c = strstr(line, " C:\\");
			if (*s != '#' || !strchr("GPFY", s[1]) || !c || !(z = strchr(c, '@')))
				continue;
			snprintf(file, sizeof(file), "%.*s", (int)(z - c - 4), c + 4);
			for (z = file; *z; z++)
				if (*z == '\\')
					*z = '/';
			if (!find(new, file) || find(old, file))
				continue;
			*strchr(c, '@') = 0;
			if (strcasestr(b, c + 1))
				continue;
			*strchr(line, 0) = '@';
			strcat(out, line);
			n++;
		}
		strcat(out, at);
		if (n)
		{
			char t[LONGEST + 8];
			int ok;

			snprintf(t, sizeof(t), "%s.$$$", p);
			f = fopen(t, "wb");
			ok = f && fputs(out, f) >= 0;
			if (f && fclose(f))
				ok = 0;
			if (!ok || rename(t, p))
				unlink(t);
		}
	}
	free(out);
	free(a);
	free(b);
	return n;
}

int drive_version(const char *folder, char *text, int size)
{
	char p[LONGEST], b[200];
	FILE *f;
	int ok;

	snprintf(p, sizeof(p), "%s/" LIST, folder);
	f = fopen(p, "rb");
	ok = f && fgets(b, sizeof(b), f) && !strncmp(b, "SpriNTtoMac drive C", 19);
	if (f)
		fclose(f);
	if (ok)
	{
		b[strcspn(b, "\r\n")] = 0;
		snprintf(text, (size_t)size, "%s", b);
	}
	return ok;
}

long long drive_stamp(const char *folder)
{
	char b[200], *p;

	return drive_version(folder, b, sizeof(b)) && (p = strrchr(b, ' ')) ? strtoll(p + 1, NULL, 10) : 0;
}

int drive_update(const char *from, const char *to, DRIVE_NEWS *news)
{
	FILES old, new;
	char a[LONGEST], b[LONGEST], c[LONGEST];
	int i, known;

	memset(news, 0, sizeof(*news));
	if (!read_list(from, &new) || !new.n)
	{
		free_list(&new);
		return 0;
	}
	known = read_list(to, &old);
	for (i = 0; i < new.n; i++)
	{
		const char *n = new.e[i].name;
		const ENTRY *was = find(&old, n);
		SUM now;

		snprintf(a, sizeof(a), "%s/%s", from, n);
		snprintf(b, sizeof(b), "%s/%s", to, n);
		if (access(b, F_OK))
		{
			if (was && !is_system(n))
				continue;                       /* the user did not want it */
			if (copy(a, to, n))
				news->added++;
			else
				news->failed++;
			continue;
		}
		now = sum_of(b);
		if (now == new.e[i].sum)
			continue;
		if (is_system(n) || (was && was->sum == now) || (!known && is_program(n)))
		{
			if (copy(a, to, n))
				news->replaced++;
			else
				news->failed++;
		}
		else if (strcasecmp(n, "EMUDESK.INF"))
		{
			if (was && was->sum == new.e[i].sum)
				continue;                       /* there is nothing new about it */
			snprintf(c, sizeof(c), "SPRINT/NEW/%s", n);
			if (copy(a, to, c))
				news->kept++;
			else
				news->failed++;
		}
	}
	for (i = 0; known && i < old.n; i++)
		if (!find(&new, old.e[i].name))
		{
			snprintf(b, sizeof(b), "%s/%s", to, old.e[i].name);
			if (!access(b, F_OK) && sum_of(b) == old.e[i].sum && !unlink(b))
			{
				news->removed++;
				while (strlen(b) > strlen(to) + 1)      /* and its folder, if that is empty now */
				{
					*strrchr(b, '/') = 0;
					if (strlen(b) <= strlen(to) || rmdir(b))
						break;
				}
			}
		}
	if (known)
		more_programs(from, to, &old, &new);
	snprintf(a, sizeof(a), "%s/" LIST, from);
	if (!news->failed && !copy(a, to, LIST))
		news->failed++;
	free_list(&old);
	free_list(&new);
	return 1;
}

/* ---- where somebody may have put it ---- */

static int has(const char *folder, const char *name)
{
	char p[PATH_MAX];
	struct stat st;

	return snprintf(p, sizeof(p), "%s/%s", folder, name) < (int)sizeof(p) && !stat(p, &st);
}

static int whole(const char *folder)
{
	char text[200];

	return drive_version(folder, text, sizeof(text)) && has(folder, "AUTO/SPRINT.PRG") && has(folder, "GEM/GEMAES.SYS") && has(folder, "EMUDESK.PRG");
}

static int is_zip(const char *name)
{
	size_t n = strlen(name);

	return n > 4 && !strcasecmp(name + n - 4, ".zip") && strcasestr(name, "sprint") && strcasestr(name, "drive");
}

/* the best one: with our name, then the one that comes first */
static int look(const char *folder, int zip, int deep, char *path, int size)
{
	DIR *d = opendir(folder);
	struct dirent *e;
	char p[PATH_MAX];
	struct stat st;
	int found = 0;

	if (!d)
		return 0;
	while ((e = readdir(d)))
	{
		const char *n = e->d_name;
		size_t l = strlen(n);

		if (*n == '.' || (l > 4 && !strcasecmp(n + l - 4, ".app")) || snprintf(p, sizeof(p), "%s/%s", folder, n) >= (int)sizeof(p) || stat(p, &st))
			continue;
		if (zip ? S_ISREG(st.st_mode) && is_zip(n) : S_ISDIR(st.st_mode) && whole(p))
		{
			int ours = !strncasecmp(n, DRIVE_NAME, strlen(DRIVE_NAME)) && (!n[strlen(DRIVE_NAME)] || n[strlen(DRIVE_NAME)] == '.');

			if ((!found || ours || strcmp(p, path) < 0) && (int)strlen(p) < size)
			{
				strcpy(path, p);
				found = 1;
			}
			if (ours)
				break;
		}
	}
	if (!found && deep)
	{
		rewinddir(d);
		while (!found && (e = readdir(d)))
		{
			const char *n = e->d_name;
			size_t l = strlen(n);

			if (*n == '.' || !strcasestr(n, "sprint") || (l > 4 && !strcasecmp(n + l - 4, ".app")) || snprintf(p, sizeof(p), "%s/%s", folder, n) >= (int)sizeof(p)
			    || stat(p, &st) || !S_ISDIR(st.st_mode))
				continue;
			found = look(p, zip, deep - 1, path, size);
		}
	}
	closedir(d);
	return found;
}

int drive_find(const char *folder, char *path, int size)
{
	return look(folder, 0, 2, path, size);
}

int drive_zip(const char *folder, char *path, int size)
{
	return look(folder, 1, 2, path, size);
}
