/*
 * smp.c - more than one 68030
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The first processor is the machine that everybody knows. The others only run
 * programs in user mode: the kernel (SpriNT, smp.c there) gives one of them the
 * registers of a program, and it runs until the program makes a system call, gets
 * an exception, or is stopped. Then the first processor gets an interrupt (MFP,
 * vector 0x138), takes the registers back, and the program makes its call there.
 * So only one of them is ever in supervisor mode: that is the kernel's big lock.
 *
 * Each of the others is a process of the Mac, this same program started again. The
 * engine has its state in global variables, and so has the JIT; a process has its
 * own. What they share is the 68k's memory, and behind it a struct SHARED.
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
#include <sys/mman.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <pthread/qos.h>
#endif
#include "main.h"
#include "configuration.h"
#include "m68000.h"
#include "stMemory.h"
#include "host.h"
#include "smp.h"

extern char **environ;

#define MOST 16                 /* processors */
#define ALL_4GB (((size_t)1 << 32) + 0x100000)
#define FD_MEMORY 20            /* in the other processes */
#define FD_WAKE   21
#define FD_DONE   22

enum { SMP_COUNT = 64, SMP_RUN, SMP_STOP, SMP_GET, SMP_STATE, SMP_TIME, SMP_SPAN };
enum { IDLE, RUNNING, DONE };

typedef struct
{
	_Alignas(128) atomic_int state;
	atomic_int asleep;              /* it needs a byte in its pipe */
	volatile int stop;
	atomic_ullong time;             /* ns, at work */
	atomic_ullong since;            /* when this work began, or 0 */
	uint64_t ended;                 /* ... and when it was over: for count() */
	struct sprint_user user;
} CPU;

typedef struct
{
	atomic_uint done;               /* counts the programs that came back */
	atomic_int first_waits;         /* the first processor needs a byte in its pipe */
	atomic_int hold;
	volatile int lock;              /* the engine's, for a CAS where the Mac has none */
	atomic_uint code;               /* counts the times that code may have changed */
	CPU cpu[MOST];
} SHARED;

static uint8_t *base;
static size_t ram;
static int memory_fd = -1;
static SHARED *shared;
static int others;              /* that are wanted, and then those there are */
static bool started;
static int wake[MOST], done_pipe[2];
static unsigned seen;
static char *setting[80];
static int settings;
static bool is_other;
static uint32_t last_us;        /* at work, the program that came back last */

static uint64_t now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (uint64_t)t.tv_sec * 1000000000u + t.tv_nsec;
}

static size_t shared_size(void)
{
	return (sizeof(SHARED) + 65535) & ~(size_t)65535;
}

/*
 * The 68k's 4 GB in one piece, for the JIT; and those with RAM and ROM as memory
 * that others can have, too. In another processor's process they are its own at
 * first: it sets up its machine there.
 */
uint8_t *SprintHost_Memory(void)
{
	int flags = MAP_PRIVATE | MAP_ANONYMOUS;
	char name[32];
	void *p;

	if (base)
		return base;
#ifdef MAP_NORESERVE
	flags |= MAP_NORESERVE;
#endif
	p = mmap(NULL, ALL_4GB, PROT_READ | PROT_WRITE, flags, -1, 0);
	if (p == MAP_FAILED)
		return NULL;
	base = p;
	ram = 0x1000000 + (size_t)ConfigureParams.Memory.TTRamSize_KB * 1024;
	if (is_other || others <= 0)
		return base;

	snprintf(name, sizeof(name), "/sprint%d", (int)getpid());
	memory_fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
	if (memory_fd >= 0)
		shm_unlink(name);
	if (memory_fd < 0 || ftruncate(memory_fd, (off_t)(ram + shared_size()))
	    || mmap(base, ram, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, memory_fd, 0) == MAP_FAILED)
	{
		fprintf(stderr, "one processor only: no shared memory (%s)\n", strerror(errno));
		others = 0;
		return base;
	}
	p = mmap(NULL, shared_size(), PROT_READ | PROT_WRITE, MAP_SHARED, memory_fd, (off_t)ram);
	if (p == MAP_FAILED)
		others = 0;
	else
		shared = p, SprintHost_Lock = &shared->lock;
	return base;
}

/* ---- the first processor's side ------------------------------------------ */

void smp_init(char *const *list, int n, int count)
{
	long cores = getenv("SPRINT_CORES") ? atol(getenv("SPRINT_CORES")) : sysconf(_SC_NPROCESSORS_ONLN);  /* the first is for tests */
	int i;

	if (is_other)
		return;
	if (count > cores)
		count = (int)cores;
	others = count - 1 > MOST ? MOST : count - 1;
	for (i = 0; i < n && settings < 79; i++)
		if (strncmp(list[i], "drive=", 6) && strncmp(list[i], "cpus=", 5))
			setting[settings++] = list[i];
}

/* a new number, above those that the others get, and not left open there */
static int out_of_the_way(int fd)
{
	int r = fcntl(fd, F_DUPFD_CLOEXEC, 64);

	close(fd);
	return r;
}

static bool start(int n)
{
	posix_spawn_file_actions_t files;
	const char *arg[96];
	char path[4096], number[12];
	int p[2], r, i, a = 0;
	pid_t pid;

#ifdef __APPLE__
	uint32_t size = sizeof(path);

	if (_NSGetExecutablePath(path, &size))
		return false;
#else
	ssize_t l = readlink("/proc/self/exe", path, sizeof(path) - 1);

	if (l <= 0)
		return false;
	path[l] = 0;
#endif
	if (pipe(p))
		return false;
	p[0] = out_of_the_way(p[0]);
	p[1] = out_of_the_way(p[1]);
	snprintf(number, sizeof(number), "%d", n);
	arg[a++] = "SpriNTtoMac 68030";
	arg[a++] = "-68030";
	arg[a++] = number;
	for (i = 0; i < settings; i++)
		arg[a++] = setting[i];
	arg[a] = NULL;
	posix_spawn_file_actions_init(&files);
	posix_spawn_file_actions_adddup2(&files, memory_fd, FD_MEMORY);
	posix_spawn_file_actions_adddup2(&files, p[0], FD_WAKE);
	posix_spawn_file_actions_adddup2(&files, done_pipe[1], FD_DONE);
	r = posix_spawn(&pid, path, &files, NULL, (char **)arg, environ);
	posix_spawn_file_actions_destroy(&files);
	close(p[0]);
	wake[n] = p[1];
	if (r)
	{
		fprintf(stderr, "processor %d: %s\n", n + 2, strerror(r));
		close(p[1]);
	}
	return r == 0;
}

/* when the kernel asks for the first time */
static void start_all(void)
{
	int i;

	if (started || !shared)
		return;
	started = true;
	if (pipe(done_pipe))
	{
		others = 0;
		return;
	}
	done_pipe[0] = out_of_the_way(done_pipe[0]);
	done_pipe[1] = out_of_the_way(done_pipe[1]);
	fcntl(done_pipe[0], F_SETFL, O_NONBLOCK);
	memory_fd = out_of_the_way(memory_fd);
	/* a processor that has gone must not take the machine with it */
	signal(SIGPIPE, SIG_IGN);
	for (i = 0; i < others; i++)
		if (!start(i))
			break;
	others = i;
	close(done_pipe[1]);
}

static bool busy(void)
{
	int i;

	for (i = 0; started && i < others; i++)
		if (atomic_load_explicit(&shared->cpu[i].state, memory_order_relaxed) == RUNNING)
			return true;
	return false;
}

/* has a program come back since the last time? wait: up to 0.1 ms for one */
bool SprintHost_Poll(bool wait)
{
	struct timeval t = { 0, 100 };
	unsigned d;
	fd_set f;
	char c[64];

	if (!started || !others)
		return false;
	d = atomic_load_explicit(&shared->done, memory_order_acquire);
	if (d == seen && wait && busy())
	{
		atomic_store(&shared->first_waits, 1);
		if (atomic_load(&shared->done) == seen)
		{
			FD_ZERO(&f);
			FD_SET(done_pipe[0], &f);
			select(done_pipe[0] + 1, &f, NULL, NULL, &t);
		}
		atomic_store(&shared->first_waits, 0);
		while (read(done_pipe[0], c, sizeof(c)) > 0)
			;
		d = atomic_load(&shared->done);
	}
	if (d == seen)
		return false;
	seen = d;
	return true;
}

void SprintHost_CodeChanged(void)
{
	if (shared)
		atomic_fetch_add(&shared->code, 1);
}

/* not RUNNING any more after this; false: it has gone */
static bool stop(CPU *c)
{
	uint64_t end = 0;

	c->stop = 1;
	while (atomic_load(&c->state) == RUNNING)
	{
		if (!end)
			end = now() + 2000000000u;
		else if (now() > end)
		{
			fprintf(stderr, "a processor does not answer\n");
			return false;
		}
	}
	return true;
}

void smp_stop(void)
{
	int i;

	for (i = 0; started && i < others; i++)
	{
		stop(&shared->cpu[i]);
		atomic_store(&shared->cpu[i].state, IDLE);
	}
}

void SprintHost_OthersStop(void)
{
	smp_stop();
}

void smp_hold(bool hold)
{
	if (shared)
		atomic_store(&shared->hold, hold);
}

/* The registers are in the machine's memory: d0 to d7, a0 to a6, sr, pc */
static void get_registers(struct sprint_user *u, uint32_t a)
{
	int i;

	for (i = 0; i < 15; i++)
		u->reg[i] = STMemory_ReadLong(a + 4 * i);
	u->reg[15] = SprintHost_Usp();
	u->sr = STMemory_ReadWord(a + 60);
	u->pc = STMemory_ReadLong(a + 62);
	SprintHost_GetFpu(u);
}

static void put_registers(const struct sprint_user *u, uint32_t a)
{
	int i;

	for (i = 0; i < 15; i++)
		STMemory_WriteLong(a + 4 * i, u->reg[i]);
	SprintHost_SetUsp(u->reg[15]);
	STMemory_WriteWord(a + 60, (STMemory_ReadWord(a + 60) & 0xff00) | (u->sr & 0x1f));
	STMemory_WriteLong(a + 62, u->pc);
	SprintHost_PutFpu(u);
}

/*
 * SPRINT_COUNT=1 in the environment: what do programs come back for, how long were
 * they at work before, and how long did they wait until the first processor took them?
 * That is the price of the one big lock.  A table at the end.
 */
#define KINDS 256
static struct kind
{
	uint32_t what;                  /* exception << 16 | number of the call */
	uint32_t n;
	uint64_t work, wait;
} kinds[KINDS];
static int counting = -1;

static int more_wait(const void *a, const void *b)
{
	uint64_t x = ((const struct kind *)a)->wait, y = ((const struct kind *)b)->wait;

	return x < y ? 1 : x > y ? -1 : 0;
}

static void count_print(void)
{
	int i;

	qsort(kinds, KINDS, sizeof(kinds[0]), more_wait);
	fprintf(stderr, "COUNT exception call  times  us of work before  us waited\n");
	for (i = 0; i < KINDS && i < 40; i++)
		if (kinds[i].n)
			fprintf(stderr, "COUNT %3d %4x %8u %8.1f %8.1f   %8.1f ms waited\n", kinds[i].what >> 16, kinds[i].what & 0xffff,
			        kinds[i].n, kinds[i].work / 1e3 / kinds[i].n, kinds[i].wait / 1e3 / kinds[i].n, kinds[i].wait / 1e6);
}

static void count(const CPU *c)
{
	const struct sprint_user *u = &c->user;
	uint32_t what = (uint32_t)u->exception << 16;
	int i;

	if (counting < 0)
	{
		counting = getenv("SPRINT_COUNT") != NULL;
		if (counting)
			atexit(count_print);
	}
	if (!counting)
		return;
	if (u->exception == 33 || u->exception >= 45)
		what |= STMemory_ReadWord(u->reg[15]);
	else if (u->exception == 34)
		what |= (u->reg[0] & 0xffff) == 0x73 ? 0x1000 | STMemory_ReadWord(STMemory_ReadLong(u->reg[1]))
		                                     : STMemory_ReadWord(STMemory_ReadLong(u->reg[1]));
	for (i = 0; i < KINDS - 1 && kinds[i].n && kinds[i].what != what; i++)
		;
	kinds[i].what = what;
	kinds[i].n++;
	kinds[i].work += c->ended - atomic_load(&c->since);
	kinds[i].wait += now() - c->ended;
}

bool smp_native(uint32_t what, uint32_t arg, uint32_t arg2, uint32_t *ret)
{
	CPU *c;
	uint64_t t;

	if (what < SMP_COUNT || what > SMP_SPAN)
		return false;
	*ret = 0;
	if (what == SMP_COUNT)
	{
		start_all();
		smp_stop();
		SprintHost_OthersBusy = started && others > 0 ? busy : NULL;
		*ret = started ? others : 0;
		return true;
	}
	if (what == SMP_SPAN)
	{
		*ret = last_us;
		return true;
	}
	if (!started || arg >= (uint32_t)others)
		return true;
	c = &shared->cpu[arg];
	switch (what)
	{
	case SMP_RUN:
		if (atomic_load(&c->state) != IDLE)
			break;
		get_registers(&c->user, arg2);
		c->stop = 0;
		atomic_store(&c->since, now());
		atomic_store(&c->state, RUNNING);
		if (atomic_exchange(&c->asleep, 0))
			(void)!write(wake[arg], "", 1);
		*ret = 1;
		break;
	case SMP_STOP:
		*ret = stop(c);
		break;
	case SMP_GET:                   /* the exception, or 0: it was stopped */
		if (atomic_load(&c->state) != DONE)
		{
			*ret = (uint32_t)-1;
			break;
		}
		last_us = (uint32_t)((c->ended - atomic_load(&c->since)) / 1000);
		put_registers(&c->user, arg2);
		*ret = c->user.exception;
		count(c);
		atomic_store(&c->state, IDLE);
		break;
	case SMP_STATE:
		*ret = atomic_load(&c->state);
		break;
	case SMP_TIME:                  /* ms at work */
		t = atomic_load(&c->since);
		t = atomic_load(&c->state) == RUNNING && t ? now() - t : 0;
		*ret = (uint32_t)((atomic_load(&c->time) + t) / 1000000);
		break;
	}
	return true;
}

/* ---- the other processors' side ------------------------------------------ */

static void work(CPU *c)
{
	unsigned code = 0, d;
	uint64_t t;
	char b;
	int i;

	for (;;)
	{
		/* the next program may be there at once */
		for (i = 0; i < 60000 && atomic_load_explicit(&c->state, memory_order_acquire) != RUNNING; i++)
#if defined(__aarch64__)
			__asm__ volatile ("yield");
#else
			;
#endif
		if (atomic_load(&c->state) != RUNNING)
		{
			atomic_store(&c->asleep, 1);
			if (atomic_load(&c->state) != RUNNING)
			{
				if (read(FD_WAKE, &b, 1) == 0)
					_exit(0);       /* the first processor has gone */
				continue;
			}
			atomic_store(&c->asleep, 0);
		}
		while (atomic_load(&shared->hold) && !c->stop)
			usleep(10000);
		d = atomic_load(&shared->code);
		if (d != code)
		{
			code = d;
			SprintHost_NewCode();
		}
		SprintHost_RunUser(&c->user, &c->stop);
		t = atomic_load(&c->since);
		c->ended = now();
		atomic_fetch_add(&c->time, c->ended - t);
		atomic_store_explicit(&c->state, DONE, memory_order_release);
		atomic_fetch_add(&shared->done, 1);
		if (atomic_load(&shared->first_waits))
			(void)!write(FD_DONE, "", 1);
	}
}

/* the Mac's window may be closed, or this may have been killed */
static void *watch(void *arg)
{
	pid_t parent = getppid();

	(void)arg;
	while (getppid() == parent && parent != 1)
		sleep(1);
	_exit(0);
}

void smp_main(int argc, const char *const *argv)
{
	pthread_t t;
	void *p;
	int n;

	if (argc < 3 || strcmp(argv[1], "-68030"))
		return;
	is_other = true;
	n = atoi(argv[2]);
	signal(SIGPIPE, SIG_IGN);
	fcntl(FD_MEMORY, F_SETFD, FD_CLOEXEC);
	pthread_create(&t, NULL, watch, NULL);
#ifdef __APPLE__
	pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
#endif
	if (n < 0 || n >= MOST || !host_init(argv + 3))
		_exit(1);
	host_frame();                   /* the same machine, one picture old */
	if (mmap(base, ram, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, FD_MEMORY, 0) == MAP_FAILED)
		_exit(1);
	p = mmap(NULL, shared_size(), PROT_READ | PROT_WRITE, MAP_SHARED, FD_MEMORY, (off_t)ram);
	if (p == MAP_FAILED)
		_exit(1);
	shared = p;
	SprintHost_Lock = &shared->lock;
	SprintHost_WorkerInit();
	work(&shared->cpu[n]);
}
