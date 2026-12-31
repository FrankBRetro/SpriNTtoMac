/*
 * files.c - files and folders that are cut, copied and pasted: between our desktop and the Mac
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What our desktop has cut or copied goes to the Mac's clipboard as files, for the Finder.  The other
 * way round the desktop does the copying itself, with its own dialog: while that lasts, the Mac's
 * files are in C:\CLIPBRD\FILES, as symbolic links.  Nobody can delete or change anything there
 * (gemdos.c, GemDOS_Guarded()), as that would be the Mac's file and not a copy.
 */
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <dirent.h>
#include <unistd.h>
#include "main.h"
#include "gemdos.h"
#include "stMemory.h"
#include "files.h"

enum { MV_FILES = 110 };        /* the first argument is one of these */
enum {
	F_BEGIN,                /* the desktop copies; 1: it cuts */
	F_ADD,                  /* address: "C:\\FOLDER\\NAME" */
	F_END,
	F_ASK,                  /* it wants to paste */
	F_READY,                /* 0: not yet, 1: no files, 2: to be copied, 3: to be moved, 4: drive C is in one of them */
	F_NAME,                 /* address of 300 bytes, number: "C:\\FOLDER\\NAME"; 0: no more */
	F_OVER                  /* 1: they were moved */
};
#define FOLDER "C:\\CLIPBRD\\FILES"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
typedef struct { char **s; int n, room; } LIST;
static LIST own, mac, now;      /* what the desktop has copied (its paths), what the Mac has (its own), what is pasted now */
static bool cut, fresh, wanted, linked;
static int ready;

static void clear(LIST *l)
{
	while (l->n)
		free(l->s[--l->n]);
}

static bool add(LIST *l, const char *s)
{
	if (l->n + 1 >= l->room)
	{
		char **p = realloc(l->s, (size_t)(l->room + 200) * sizeof(char *));

		if (!p)
			return false;
		l->s = p;
		l->room += 200;
	}
	l->s[l->n] = strdup(s);
	return l->s[l->n] && ++l->n;
}

/* the Mac's name of a file in a folder of the Mac */
static bool mac_name(const char *abs, char *to, int size)
{
	int drive = (abs[0] & 0xdf) - 'A';

	if (!abs[0] || abs[1] != ':' || !GemDOS_Folder(drive))
		return false;
	GemDOS_CreateHardDriveFileName(drive, abs, to, size);
	return true;
}

/* ---- the links ---- */

static void unlink_all(void)
{
	char dir[PATH_MAX], path[PATH_MAX + 300];
	struct dirent *e;
	struct stat st;
	DIR *d;

	linked = false;
	if (!mac_name(FOLDER, dir, sizeof(dir)) || lstat(dir, &st) || !S_ISDIR(st.st_mode) || !(d = opendir(dir)))
		return;
	while ((e = readdir(d)))
	{
		snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
		if (!lstat(path, &st) && S_ISLNK(st.st_mode))   /* nothing else, whatever it is */
			unlink(path);
	}
	closedir(d);
	rmdir(dir);
}

/* 1: is what 'path' names the folder of a drive, or is that inside it? */
static bool has_drive(const char *path)
{
	char real[PATH_MAX], drive[PATH_MAX];
	size_t n;
	int i;

	if (!realpath(path, real))
		return false;
	n = strlen(real);
	for (i = 2; i < 26; i++)
		if (GemDOS_Folder(i) && realpath(GemDOS_Folder(i), drive) && !strncmp(drive, real, n) && (!drive[n] || drive[n] == '/' || n == 1))
			return true;
	return false;
}

static int link_all(void)
{
	char dir[PATH_MAX], path[PATH_MAX + 400], *names, *p;
	int i, k, n;

	clear(&now);
	unlink_all();
	for (i = 0; i < mac.n; i++)
		if (has_drive(mac.s[i]))
			return 4;
	if (!mac_name("C:\\CLIPBRD", dir, sizeof(dir)))
		return 1;
	mkdir(dir, 0777);
	if (!mac_name(FOLDER, dir, sizeof(dir)) || (mkdir(dir, 0777) && errno != EEXIST))
		return 1;
	linked = true;
	for (i = 0; i < mac.n; i++)
	{
		const char *name = strrchr(mac.s[i], '/');

		if (!name || !name[1])
			continue;
		snprintf(path, sizeof(path), "%s%s", dir, name);
		for (k = 2; symlink(mac.s[i], path) && errno == EEXIST && k < 100; k++)
			snprintf(path, sizeof(path), "%s/%d %s", dir, k, name + 1);
	}
	/* as the desktop sees them there */
	names = malloc(1 << 20);
	n = names ? GemDOS_Names(FOLDER, names, 1 << 20, false) : 0;
	for (p = names; n > 0; n--, p += strlen(p) + 1)
		if (p[0] != '.')
		{
			snprintf(path, sizeof(path), FOLDER "\\%s", p);
			add(&now, path);
		}
	free(names);
	if (now.n)
		return 2;
	unlink_all();
	return 1;
}

/* ---- the app's side ---- */

char **files_to_mac(void)
{
	char path[PATH_MAX], **list = NULL;
	int i, n = 0;

	pthread_mutex_lock(&lock);
	if (fresh)
		list = calloc((size_t)own.n + 1, sizeof(char *));
	for (i = 0; list && i < own.n; i++)
		if (mac_name(own.s[i], path, sizeof(path)) && !access(path, F_OK))
			list[n++] = strdup(path);
	if (list && !n)                         /* they are on a floppy disk: only the desktop can paste them */
	{
		free(list);
		list = NULL;
	}
	fresh = false;
	pthread_mutex_unlock(&lock);
	return list;
}

bool files_wanted(void)
{
	bool r;

	pthread_mutex_lock(&lock);
	r = wanted;
	pthread_mutex_unlock(&lock);
	return r;
}

void files_from_mac(char *const *path, int n)
{
	int i;

	pthread_mutex_lock(&lock);
	clear(&mac);
	for (i = 0; i < n; i++)
		add(&mac, path[i]);
	if (wanted)
	{
		wanted = false;
		ready = n ? 2 : 1;
	}
	pthread_mutex_unlock(&lock);
}

void files_still_ours(void)
{
	pthread_mutex_lock(&lock);
	if (wanted)
	{
		wanted = false;
		ready = own.n ? 3 : 1;
	}
	pthread_mutex_unlock(&lock);
}

/* ---- the machine's side ---- */

bool files_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t op, a, b;
	const char *s;
	int i;

	if (what != MV_FILES)
		return false;
	op = STMemory_ReadLong(stack);
	a = STMemory_ReadLong(stack + 4);
	b = STMemory_ReadLong(stack + 8);
	*ret = 0;
	pthread_mutex_lock(&lock);
	switch (op)
	{
	case F_BEGIN:
		clear(&own);
		cut = a != 0;
		fresh = false;
		break;
	case F_ADD:
		s = STMemory_GetStringPointer(a);
		*ret = s && *s && add(&own, s);
		break;
	case F_END:
		fresh = own.n > 0;
		*ret = own.n;
		break;
	case F_ASK:
		ready = 0;
		wanted = true;
		break;
	case F_READY:
		*ret = ready;
		if (ready == 2)                 /* the Mac's */
			*ret = ready = link_all();
		else if (ready == 3)            /* the desktop's */
		{
			clear(&now);
			for (i = 0; i < own.n; i++)
				add(&now, own.s[i]);
			*ret = cut ? 3 : 2;
		}
		break;
	case F_NAME:
		if ((int)b < 0 || (int)b >= now.n || strlen(now.s[b]) >= 300 || !STMemory_CheckAreaType(a, 300, ABFLAG_RAM))
			break;
		for (i = 0; ; i++)
		{
			STMemory_WriteByte(a + i, (uint8_t)now.s[b][i]);
			if (!now.s[b][i])
				break;
		}
		*ret = 1;
		break;
	case F_OVER:
		if (a)
		{
			clear(&own);
			cut = false;
		}
		clear(&now);
		wanted = false;
		ready = 0;
		if (linked)
			unlink_all();
		break;
	}
	pthread_mutex_unlock(&lock);
	return true;
}
