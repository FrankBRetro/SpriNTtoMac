/*
 * native.c - programs for the computer's own processor, as processes of SpriNT
 *
 * SpriNTtoMac. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Such a program is a .PRG like all others: a few KB for the 68030, native/stub.c, and behind
 * them the program for each processor that it is made for.  The stub is the process that
 * SpriNT knows.  It gives us the right image, which we start as a process of this computer,
 * and then does for it what it wants from SpriNT: GEMDOS, BIOS, AES and VDI, one call or many
 * at a time.  The two talk by a block of the machine's memory, the mailbox.  The program sees
 * all of that memory, as every program in the machine does, but has its own beside it, with
 * 64 bits.  If it crashes, only the stub hears of it.
 *
 * It is a program of the user's on this computer, with all that the user may do: the machine's walls
 * are not around it.  So they only run if the user has allowed it: native=1, or the menu.
 *
 * At the beginning of the mailbox is a struct native_mail (native/mail.h).  ->asked counts the letters
 * of the program, ->answered ours.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <libproc.h>
#include <mach/mach_time.h>
#endif
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "gemdos.h"
#include "host.h"
#include "native.h"
#include "../native/mail.h"

#define MOST 32                         /* programs: one bit for each in NV_NEWS */
#define PAGE 16384                      /* the largest that our computers have */

enum { NV_THERE, NV_OPEN, NV_START, NV_WAIT, NV_ANSWER, NV_CLOSE, NV_STATUS, NV_NEWS, NV_TIME, NV_MAY, NV_FILE, NV_USE };

enum { M_ENHNDL = -35, M_EACCDN = -36, M_EIHNDL = -37, M_ENSMEM = -39, M_ERANGE = -64, M_EPLFMT = -66 };

static struct program
{
	bool used;
	pid_t pid;                      /* 0: not started yet */
	struct native_mail *mail;
	unsigned seen;                  /* what the stub has had of ->asked */
	unsigned told;                  /* the kernel knows of this one */
	int wake;                       /* a pipe to it */
	atomic_int ended;               /* 1, and then 2 when the kernel knows */
	atomic_int alone;               /* nobody wants to know how it ended */
	int status;
	uint32_t ms;                    /* of work, when it was asked the last time */
	int nice;
	bool stopped;
} program[MOST];

static int bell[2] = { -1, -1 };
static char folder[64];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static uint8_t *memory(uint32_t addr, uint32_t len)
{
	uint64_t st = (uint64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	uint64_t tt = (uint64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (addr >= 0x01000000 ? addr - 0x01000000ull + len > tt : (uint64_t)addr + len > st)
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static void ring(void)
{
	(void)!write(bell[1], "", 1);
}

static atomic_int may = -1;

void host_native(bool on)
{
	atomic_store(&may, on);
}

static bool allowed(void)
{
	const char *s = host_setting("native");

	return atomic_load(&may) < 0 ? s && atoi(s) : atomic_load(&may);
}

/* the numbers of MiNT */
static int signal_there(int s)
{
	return s == SIGBUS ? 10 : s == SIGSEGV || s == SIGILL || s == SIGFPE || s == SIGABRT || s == SIGTRAP
	       || s == SIGKILL || s == SIGTERM || s == SIGINT ? s : SIGKILL;
}

/* one of these waits for each program */
static void *wait_for(void *arg)
{
	struct program *p = arg;
	pid_t pid = p->pid, r;
	int s = 0;

	while ((r = waitpid(pid, &s, 0)) < 0 && errno == EINTR)
		;
	kill(-pid, SIGKILL);            /* processes that it has left behind */
	pthread_mutex_lock(&lock);
	p->status = r < 0 ? -1 : WIFEXITED(s) ? WEXITSTATUS(s) : 0x100 | signal_there(WTERMSIG(s));
	if (atomic_load(&p->alone))
		p->used = false;
	else
		atomic_store(&p->ended, 1);
	pthread_mutex_unlock(&lock);
	ring();
	return NULL;
}

static bool ready(void)
{
	int i;

	if (bell[0] >= 0)
		return true;
	if (pipe(bell))
		return false;
	for (i = 0; i < 2; i++)
	{
		int f = bell[i];                /* above those that a program gets */

		bell[i] = fcntl(f, F_DUPFD_CLOEXEC, 64);
		close(f);
		fcntl(bell[i], F_SETFL, O_NONBLOCK);
	}
	return true;
}

static bool need_folder(void)
{
	if (!*folder)
	{
		snprintf(folder, sizeof(folder), "%s", "/tmp/sprintXXXXXX");
		if (!mkdtemp(folder))
			*folder = 0;
	}
	return *folder != 0;
}

/*
 * The image as a file, in a folder that only we can look into and that is new each time: what
 * is there already is the same, so a program that starts often is written only once.
 */
static bool image_file(const uint8_t *b, uint32_t n, char *path, size_t size)
{
	uint64_t h = 1469598103934665603ull;
	uint32_t i;
	size_t at;
	ssize_t w;
	int f;

	if (!need_folder())
		return false;
	for (i = 0; i < n; i++)
		h = (h ^ b[i]) * 1099511628211ull;
	snprintf(path, size, "%s/%016llx-%u", folder, (unsigned long long)h, n);
	f = open(path, O_WRONLY | O_CREAT | O_EXCL, 0700);
	if (f < 0)
		return errno == EEXIST;
	for (at = 0; at < n; at += w)
		if ((w = write(f, b + at, n - at)) <= 0)
			break;
	if (close(f) || at < n)
	{
		unlink(path);
		return false;
	}
	return true;
}

/* an image that is a part of a file on this computer.  The copy is made again only if that file has changed */
static bool part_file(const char *file, uint32_t at, uint32_t n, char *path, size_t size)
{
	struct stat s;
	char b[65536], begun[160];
	ssize_t k, w;
	int f, t;

	if (!need_folder() || (f = open(file, O_RDONLY | O_CLOEXEC)) < 0)
		return false;
	if (fstat(f, &s) || (uint64_t)at + n > (uint64_t)s.st_size || lseek(f, at, SEEK_SET) < 0)
		return close(f), false;
	snprintf(path, size, "%s/%llx-%llx-%llx-%x", folder, (unsigned long long)s.st_dev, (unsigned long long)s.st_ino,
	         (unsigned long long)s.st_mtime, at ^ n);
	if (!access(path, X_OK))
		return close(f), true;
	snprintf(begun, sizeof(begun), "%s/new", folder);
	t = open(begun, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0700);
	while (t >= 0 && n && (k = read(f, b, n < sizeof(b) ? n : sizeof(b))) > 0)
	{
		if ((w = write(t, b, (size_t)k)) != k)
			break;
		n -= (uint32_t)k;
	}
	close(f);
	if (t < 0 || close(t) || n || rename(begun, path))
		return unlink(begun), false;
	return true;
}

static bool name_of(uint32_t a, char *name, int size)
{
	const char *s = (const char *)memory(a, 128);

	return s && memchr(s, 0, 128) && GemDOS_HostName(s, name, size);
}

/* file: the image begins there at image.  NULL: it is in the machine's memory */
static uint32_t start(struct program *p, const char *file, uint32_t image, uint32_t len, uint32_t at, uint32_t size, uint32_t args)
{
	static const int std[] = { O_RDONLY, O_WRONLY, O_WRONLY };
	posix_spawn_file_actions_t files;
	posix_spawnattr_t attr;
	sigset_t set;
	char path[128], where[64], *env[32];
	char *arg[NATIVE_ARGS + 1];
	uint8_t *img = file ? NULL : memory(image, len), *mail = memory(at, size);
	char *a = (char *)memory(args, NATIVE_ARGBYTES);
	uint64_t all;
	int w[2], i, n, r, f = SprintHost_MemoryFile(&all);
	pthread_t t;
	pid_t pid;

	if (!allowed())
		return M_EACCDN;
	if (p->pid || (!file && !img) || !mail || !a || (at & (PAGE - 1)) || (size & (PAGE - 1)) || size < 4 * PAGE)
		return M_ERANGE;
	if (f < 0 || (uint64_t)at + size > all)
		return M_ENSMEM;
	if (len < 64 || !(file ? part_file(file, image, len, path, sizeof(path)) : image_file(img, len, path, sizeof(path))))
		return M_EPLFMT;
	if (pipe(w))
		return M_ENHNDL;
	w[0] = fcntl(r = w[0], F_DUPFD_CLOEXEC, 64); close(r);
	w[1] = fcntl(r = w[1], F_DUPFD_CLOEXEC, 64); close(r);
	for (n = 0; n < NATIVE_ARGS && a < (char *)memory(args, NATIVE_ARGBYTES) + NATIVE_ARGBYTES - 1 && *a; a += strlen(a) + 1)
		arg[n++] = a;
	arg[n] = NULL;
	p->mail = (struct native_mail *)mail;
	memset(mail, 0, PAGE);
	p->mail->version = NATIVE_VERSION;
	p->seen = p->told = 0;
	snprintf(where, sizeof(where), "SPRINT_NATIVE=%u,%u,%llu", at, size, (unsigned long long)all);
	env[n = 0] = where;             /* the rest it gets from SpriNT; and where its drives are */
	for (i = 0; i < 26; i++)
		if (GemDOS_Folder(i) && asprintf(&env[n + 1], "SPRINT_DRIVE_%c=%s", 'A' + i, GemDOS_Folder(i)) > 0)
			n++;
	env[n + 1] = NULL;

	posix_spawn_file_actions_init(&files);
	for (i = 0; i < 2; i++)         /* (errors of the C library go where ours do) */
		posix_spawn_file_actions_addopen(&files, i, "/dev/null", std[i], 0);
	posix_spawn_file_actions_adddup2(&files, f, NATIVE_FD_MAIL);
	posix_spawn_file_actions_adddup2(&files, w[0], NATIVE_FD_WAKE);
	posix_spawn_file_actions_adddup2(&files, bell[1], NATIVE_FD_BELL);
	posix_spawnattr_init(&attr);
	sigemptyset(&set);
	posix_spawnattr_setsigmask(&attr, &set);
	sigaddset(&set, SIGPIPE);
	posix_spawnattr_setsigdefault(&attr, &set);
	r = 0;
#ifdef POSIX_SPAWN_CLOEXEC_DEFAULT
	r = POSIX_SPAWN_CLOEXEC_DEFAULT;        /* (Mac) nothing else of ours is open in it */
	posix_spawn_file_actions_addinherit_np(&files, 2);
#endif
	posix_spawnattr_setflags(&attr, (short)(r | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP));
	r = posix_spawn(&pid, path, &files, &attr, arg, env);
	posix_spawnattr_destroy(&attr);
	while (n > 0)
		free(env[n--]);
	posix_spawn_file_actions_destroy(&files);
	close(w[0]);
	if (r)
	{
		close(w[1]);
		fprintf(stderr, "native program: %s\n", strerror(r));
		return M_EPLFMT;
	}
	p->pid = pid;
	p->wake = w[1];
	if (pthread_create(&t, NULL, wait_for, p))
	{
		kill(pid, SIGKILL);
		waitpid(pid, &p->status, 0);
		atomic_store(&p->ended, 1);
	}
	else
		pthread_detach(t);
	return 0;
}

static void wake(struct program *p)
{
	if (atomic_exchange(&p->mail->sleeps, 0))
		(void)!write(p->wake, "", 1);
}

static uint64_t ns(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000000u + t.tv_nsec;
}

/* 1: there is a letter; 2: it has ended; 0: neither.  Often the next letter comes at once */
static uint32_t look(struct program *p, uint32_t us)
{
	uint64_t until = us ? ns() + us * 1000ull : 0;

	for (;;)
	{
		if (atomic_load_explicit(&p->mail->asked, memory_order_acquire) != p->seen)
			return 1;
		if (atomic_load(&p->ended))
			return 2;
		if (!until || ns() >= until)
			return 0;
	}
}

/* what it has used.  As far as the computer tells: for files that is what went to and from the disk */
struct use { uint32_t ms, mem, rd, wr, threads; };     /* KB, KB, KB */

static struct use used_by(pid_t pid, bool all)
{
	struct use u = { 0, 0, 0, 0, 0 };
#ifdef __APPLE__
	static mach_timebase_info_data_t base;
	struct rusage_info_v2 r;
	struct proc_taskinfo t;

	if (!base.denom)
		mach_timebase_info(&base);
	if (proc_pid_rusage(pid, RUSAGE_INFO_V2, (rusage_info_t *)&r))
		return u;
	u.ms = (uint32_t)((r.ri_user_time + r.ri_system_time) * base.numer / base.denom / 1000000);
	u.mem = (uint32_t)(r.ri_phys_footprint / 1024);
	u.rd = (uint32_t)(r.ri_diskio_bytesread / 1024);
	u.wr = (uint32_t)(r.ri_diskio_byteswritten / 1024);
	if (all && proc_pidinfo(pid, PROC_PIDTASKINFO, 0, &t, sizeof(t)) == sizeof(t))
		u.threads = (uint32_t)t.pti_threadnum;
#else
	struct timespec t;
	clockid_t c;
	char name[64], line[128];
	unsigned long long v;
	FILE *f;

	if (clock_getcpuclockid(pid, &c) || clock_gettime(c, &t))
		return u;
	u.ms = (uint32_t)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
	snprintf(name, sizeof(name), "/proc/%d/status", (int)pid);
	if ((f = fopen(name, "r")) != NULL)
	{
		while (fgets(line, sizeof(line), f))
		{
			if (sscanf(line, "RssAnon: %llu", &v) == 1)
				u.mem = (uint32_t)v;
			if (sscanf(line, "Threads: %llu", &v) == 1)
				u.threads = (uint32_t)v;
		}
		fclose(f);
	}
	snprintf(name, sizeof(name), "/proc/%d/io", (int)pid);
	if (all && (f = fopen(name, "r")) != NULL)
	{
		while (fgets(line, sizeof(line), f))
		{
			if (sscanf(line, "read_bytes: %llu", &v) == 1)
				u.rd = (uint32_t)(v / 1024);
			if (sscanf(line, "write_bytes: %llu", &v) == 1)
				u.wr = (uint32_t)(v / 1024);
		}
		fclose(f);
	}
#endif
	if (u.threads > 1)
		u.threads--;            /* one is the library's own: nv.c, watch() */
	return u;
}

/* with the processes that it has made itself: they are of its group */
static struct use used(const struct program *p, bool all)
{
	struct use u = used_by(p->pid, all), v;
	pid_t others[32];
	int i, n = 0;
#ifdef __APPLE__
	n = proc_listpids(PROC_PGRP_ONLY, (uint32_t)p->pid, others, sizeof(others)) / (int)sizeof(pid_t);
#else
	char name[64];
	FILE *f;

	snprintf(name, sizeof(name), "/proc/%d/task/%d/children", (int)p->pid, (int)p->pid);
	if ((f = fopen(name, "r")) != NULL)
	{
		while (n < 32 && fscanf(f, "%d", &others[n]) == 1)
			n++;
		fclose(f);
	}
#endif
	for (i = 0; i < n; i++)
	{
		if (others[i] <= 0 || others[i] == p->pid)
			continue;
		v = used_by(others[i], all);
		u.ms += v.ms;
		u.mem += v.mem;
		u.rd += v.rd;
		u.wr += v.wr;
		u.threads += v.threads;
	}
	return u.ms ? u : (struct use){ p->ms, 0, 0, 0, 0 };
}

/* what the kernel tells from time to time: the priority of the process, and whether it is stopped */
static uint32_t often(struct program *p, int nice, bool stop, uint32_t mem)
{
	struct use u;
	uint32_t ms;

	if (!p->pid || atomic_load(&p->ended))
		return 0;
	nice = nice < 0 ? 0 : nice > 19 ? 19 : nice;
	if (nice > p->nice)             /* (back down only the system's administrator may) */
		setpriority(PRIO_PGRP, (id_t)p->pid, p->nice = nice);
	if (stop != p->stopped)
		kill(-p->pid, (p->stopped = stop) ? SIGSTOP : SIGCONT);
	u = used(p, false);
	ms = u.ms;
	if (mem)
		STMemory_WriteLong(mem, u.mem);
	nice = (int)(ms - p->ms);
	p->ms = ms;
	return nice > 0 ? (uint32_t)nice : 0;
}

static void close_it(struct program *p)
{
	pthread_mutex_lock(&lock);
	if (p->pid)
		close(p->wake);         /* that alone would end it, too */
	if (p->pid && !atomic_load(&p->ended))
	{
		atomic_store(&p->alone, 1);     /* wait_for() gives the place back */
		kill(-p->pid, SIGKILL);
	}
	else
		p->used = false;
	p->mail = NULL;
	pthread_mutex_unlock(&lock);
}

uint32_t native_call(uint32_t op)
{
	uint32_t o[7], r, i;
	struct program *p;
	uint64_t all;
	struct use u;
	char name[4096];

	for (i = 0; i < 7; i++)
		o[i] = STMemory_ReadLong(op + 4 * i);
	if (o[0] == NV_THERE)
		return SprintHost_MemoryFile(&all) >= 0 && ready() ? NATIVE_MACHINE : 0;
	if (o[0] == NV_MAY)
		return allowed() && SprintHost_MemoryFile(&all) >= 0 && ready() && name_of(o[2], name, sizeof(name)) ? NATIVE_MACHINE : 0;
	if (o[0] == NV_NEWS)
	{
		for (r = i = 0; i < MOST; i++)
		{
			p = &program[i];
			if (!p->used || !p->mail)
				continue;
			if (atomic_load(&p->mail->asked) != p->told)
				p->told = atomic_load(&p->mail->asked), r |= 1u << i;
			if (atomic_load(&p->ended) == 1)
				atomic_store(&p->ended, 2), r |= 1u << i;
		}
		return r;
	}
	if (o[0] == NV_OPEN)
	{
		for (i = 0; i < MOST && program[i].used; i++)
			;
		if (i == MOST || !ready())
			return M_ENHNDL;
		memset(&program[i], 0, sizeof(program[i]));
		program[i].used = true;
		return i;
	}
	if (o[1] >= MOST || !program[o[1]].used)
		return M_EIHNDL;
	p = &program[o[1]];
	switch (o[0])
	{
	case NV_START:
		return start(p, NULL, o[2], o[3], o[4], o[5], o[6]);
	case NV_FILE:                   /* name, length, mailbox, its length, arguments, where */
		for (r = o[2], i = 0; i < 6; i++)
			o[i] = STMemory_ReadLong(r + 4 * i);
		return name_of(o[0], name, sizeof(name)) ? start(p, name, o[5], o[1], o[2], o[3], o[4]) : (uint32_t)M_EPLFMT;
	case NV_WAIT:
		return p->pid ? look(p, o[2] > 200 ? 200 : o[2]) : (uint32_t)M_EIHNDL;
	case NV_ANSWER:                 /* the stub has done what was in the letter */
		if (!p->pid)
			return M_EIHNDL;
		p->seen = atomic_load(&p->mail->asked);
		atomic_store_explicit(&p->mail->answered, p->seen, memory_order_seq_cst);
		wake(p);
		return 0;
	case NV_CLOSE:
		close_it(p);
		return 0;
	case NV_TIME:
		return often(p, (int32_t)o[2], o[3] != 0, o[4]);
	case NV_USE:
		if (!p->pid || atomic_load(&p->ended))
			return (uint32_t)M_EIHNDL;
		u = used(p, true);
		STMemory_WriteLong(o[2], u.mem);
		STMemory_WriteLong(o[2] + 4, u.rd);
		STMemory_WriteLong(o[2] + 8, u.wr);
		STMemory_WriteLong(o[2] + 12, u.threads);
		return 0;
	case NV_STATUS:
		return p->pid && atomic_load(&p->ended) ? (uint32_t)p->status : (uint32_t)-1;
	}
	return M_ERANGE;
}

/* GEM only tells which keys were pressed.  Games and emulators want to know when they are let go, too */
void native_key(int code, bool down)
{
	int i;
	unsigned n;

	pthread_mutex_lock(&lock);
	for (i = 0; i < MOST; i++)
		if (program[i].used && program[i].pid && program[i].mail)
		{
			n = atomic_load(&program[i].mail->keys);
			program[i].mail->key[n & 255] = (unsigned char)((code & 127) | (down ? 0 : 128));
			atomic_store(&program[i].mail->keys, n + 1);
		}
	pthread_mutex_unlock(&lock);
}

bool native_move(int dx, int dy)
{
	bool taken = false;
	int i;

	pthread_mutex_lock(&lock);
	for (i = 0; i < MOST; i++)
		if (program[i].used && program[i].pid && program[i].mail && !atomic_load(&program[i].ended)
		    && atomic_load(&program[i].mail->wants_mouse))
		{
			atomic_store(&program[i].mail->captured, 1);
			atomic_fetch_add(&program[i].mail->dx, dx);
			atomic_fetch_add(&program[i].mail->dy, dy);
			taken = true;
		}
	pthread_mutex_unlock(&lock);
	return taken;
}

void native_mouse_free(void)
{
	int i;

	pthread_mutex_lock(&lock);
	for (i = 0; i < MOST; i++)
		if (program[i].used && program[i].mail && atomic_load(&program[i].mail->captured))
			atomic_store(&program[i].mail->captured, 0);
	pthread_mutex_unlock(&lock);
}

bool native_changed(void)
{
	int i;

	if (bell[0] < 0)
		return false;
	for (i = 0; i < MOST; i++)
		if (program[i].used && program[i].mail
		    && (atomic_load_explicit(&program[i].mail->asked, memory_order_relaxed) != program[i].told
		        || atomic_load_explicit(&program[i].ended, memory_order_relaxed) == 1))
			return true;
	return false;
}

bool native_busy(void)
{
	int i;

	for (i = 0; bell[0] >= 0 && i < MOST; i++)
		if (program[i].used && program[i].pid && program[i].mail && atomic_load(&program[i].ended) != 2
		    && program[i].seen == atomic_load_explicit(&program[i].mail->asked, memory_order_relaxed))
			return true;
	return false;
}

int native_bell(void)
{
	return bell[0];
}

void native_quiet(void)
{
	char c[64];

	while (bell[0] >= 0 && read(bell[0], c, sizeof(c)) > 0)
		;
}

/* the machine begins again: nobody knows them any more */
void native_forget(void)
{
	int i;

	for (i = 0; i < MOST; i++)
		if (program[i].used && program[i].mail)
			close_it(&program[i]);
}

void native_end(void)
{
	char c[128];

	native_forget();
	if (*folder)                    /* only what image_file() has put there */
	{
		snprintf(c, sizeof(c), "rm -rf '%s'", folder);
		if (!strncmp(folder, "/tmp/sprint", 11) && strlen(folder) == 17)
			(void)!system(c);
		*folder = 0;
	}
}
