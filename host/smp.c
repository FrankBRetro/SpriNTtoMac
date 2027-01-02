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
#include <ctype.h>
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
#include <sys/socket.h>
#include <sys/stat.h>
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
#include "usage.h"
#include "gemdos.h"
#include "native.h"
#include "../kernel/shared.h"

extern char **environ;
void SprintHost_File(long bytes, int written);  /* usage.c */

#define MOST 31                 /* processors beside the first: SMP_MOST in the kernel's sprint.h */
#define ALL_4GB (((size_t)1 << 32) + 0x100000)
#define FD_MEMORY 20            /* in the other processes */
#define FD_WAKE   21
#define FD_DONE   22
#define FD_FILES  23

enum { SMP_COUNT = 64, SMP_RUN, SMP_STOP, SMP_GET, SMP_STATE, SMP_TIME, SMP_SPAN, SMP_SHARE, SMP_NEWS, SMP_DID, SMP_AHEAD, SMP_SLEEPS, SMP_BACK, SMP_CODE, SMP_CLEAR, SMP_FILES };
enum { IDLE, RUNNING, DONE };

typedef struct
{
	_Alignas(128) atomic_int state;
	atomic_int asleep;              /* it needs a byte in its pipe */
	volatile int stop;
	atomic_ullong time;             /* ns, at work */
	atomic_ullong since;            /* when this work began, or 0 */
	uint64_t ended;                 /* ... and when it was over: for count() */
	uint32_t proc;                  /* the kernel's structure of the program */
	uint32_t did, didbuf;           /* bytes of an Fwrite that is not at its end, and from where */
	atomic_uint calls, back;        /* that it has done itself; that it has seen, but left */
	struct sprint_user user;
} CPU;

#define NEWS 1024
#define FILES 64
#define PARTS 256

typedef struct
{
	atomic_uint done;               /* counts the programs that came back */
	atomic_int first_waits;         /* the first processor needs a byte in its pipe */
	atomic_int hold;
	volatile int lock;              /* the engine's, for a CAS where the Mac has none */
	atomic_uint code;               /* counts the times that code may have changed ... */
	struct { uint32_t at, n; } part[PARTS];         /* ... and where.  n is 0: anywhere */
	atomic_int share;               /* they may do system calls: this is true */
	uint32_t trap1;                 /* the kernel's own; if a program has put itself before it, it wants to see all calls */
	uint32_t at[SH_MOST];
	atomic_uint searches;
	atomic_uint put, got;           /* FIFOs of the kernel that have changed */
	atomic_uint news[NEWS];
	char drive[32][1024];           /* the Mac's folder for each */
	CPU cpu[MOST];
	USAGE usage;
	struct
	{
		atomic_uint gen;        /* counts, and odd: it is open */
		atomic_uint want;       /* a bit for each processor that would like to have it */
	} file[FILES];                  /* the engine's (gemdos.c) */
	struct folder
	{
		atomic_uint of;         /* the kernel's struct task that has opened it, or 0 */
		int plain;              /* names only, no numbers of files */
		unsigned search;        /* its number, if it belongs to a DTA */
		int n, i, at;
		char name[1 << 17];     /* memory is only taken as it is used */
	} folder[FOLDERS];
} SHARED;

static uint8_t *base;
static size_t ram;
static int memory_fd = -1;
static SHARED *shared;
static int others;              /* that are wanted, and then those there are */
static bool started;
static int wake[MOST], done_pipe[2];
static int files_to[MOST];      /* for file_of() */
static int me;                  /* another processor: its number */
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
		shared = p, SprintHost_Lock = &shared->lock, usage = &shared->usage;
	return base;
}

int SprintHost_MemoryFile(uint64_t *size)
{
	*size = ram;
	return shared ? memory_fd : -1;
}

/* ---- the first processor's side ------------------------------------------ */

int smp_cpus(void) { return others < 0 ? 1 : others + 1; }

void smp_calls(uint64_t *did, uint64_t *sent)
{
	int i;

	*did = *sent = 0;
	for (i = 0; shared && i < others; i++)
	{
		*did += atomic_load(&shared->cpu[i].calls);
		*sent += atomic_load(&shared->cpu[i].back);
	}
}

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
	int p[2], s[2], r, i, a = 0;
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
	if (socketpair(AF_UNIX, SOCK_STREAM, 0, s))
	{
		close(p[0]);
		close(p[1]);
		return false;
	}
	s[0] = out_of_the_way(s[0]);
	s[1] = out_of_the_way(s[1]);
	fcntl(s[1], F_SETFL, O_NONBLOCK);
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
	posix_spawn_file_actions_adddup2(&files, s[0], FD_FILES);
	r = posix_spawn(&pid, path, &files, NULL, (char **)arg, environ);
	posix_spawn_file_actions_destroy(&files);
	close(p[0]);
	close(s[0]);
	wake[n] = p[1];
	files_to[n] = s[1];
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

static bool others_busy(void)
{
	int i;

	for (i = 0; started && i < others; i++)
		if (atomic_load_explicit(&shared->cpu[i].state, memory_order_relaxed) == RUNNING)
			return true;
	return false;
}

static bool busy(void)
{
	return others_busy() || native_busy();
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
	if (native_changed())
	{
		native_quiet();
		seen = d;
		return true;
	}
	if (d == seen && wait && busy())
	{
		atomic_store(&shared->first_waits, 1);
		if (atomic_load(&shared->done) == seen)
		{
			if (!others_busy())     /* a native program rings when it wants something */
				t.tv_usec = 1000;
			FD_ZERO(&f);
			FD_SET(done_pipe[0], &f);
			if (native_bell() >= 0)
				FD_SET(native_bell(), &f);
			select((done_pipe[0] > native_bell() ? done_pipe[0] : native_bell()) + 1, &f, NULL, NULL, &t);
		}
		atomic_store(&shared->first_waits, 0);
		while (read(done_pipe[0], c, sizeof(c)) > 0)
			;
		d = atomic_load(&shared->done);
		if (native_changed())
		{
			native_quiet();
			seen = d;
			return true;
		}
	}
	if (d == seen)
		return false;
	seen = d;
	return true;
}

/* one open file from a process to another, with two numbers */
static bool pass(int s, unsigned i, unsigned gen, int fd)
{
	union { struct cmsghdr h; char room[CMSG_SPACE(sizeof(int))]; } c;
	unsigned m[2] = { i, gen };
	struct iovec v = { m, sizeof(m) };
	struct msghdr h = { 0 };

	memset(&c, 0, sizeof(c));
	h.msg_iov = &v;
	h.msg_iovlen = 1;
	h.msg_control = c.room;
	h.msg_controllen = sizeof(c.room);
	c.h.cmsg_level = SOL_SOCKET;
	c.h.cmsg_type = SCM_RIGHTS;
	c.h.cmsg_len = CMSG_LEN(sizeof(int));
	memcpy(CMSG_DATA(&c.h), &fd, sizeof(fd));
	return sendmsg(s, &h, 0) == sizeof(m);
}

static bool receive(unsigned *m, int *fd)
{
	union { struct cmsghdr h; char room[CMSG_SPACE(sizeof(int))]; } c;
	struct iovec v = { m, 2 * sizeof(*m) };
	struct msghdr h = { 0 };

	memset(&c, 0, sizeof(c));
	h.msg_iov = &v;
	h.msg_iovlen = 1;
	h.msg_control = c.room;
	h.msg_controllen = sizeof(c.room);
	if (recvmsg(FD_FILES, &h, MSG_DONTWAIT) != 2 * sizeof(*m) || c.h.cmsg_type != SCM_RIGHTS)
		return false;
	memcpy(fd, CMSG_DATA(&c.h), sizeof(*fd));
	return true;
}

void SprintHost_FileIs(int i, int fd)
{
	unsigned gen;

	if (!shared || i >= FILES || is_other)
		return;
	gen = atomic_load(&shared->file[i].gen);
	atomic_store(&shared->file[i].want, 0);
	atomic_store(&shared->file[i].gen, fd >= 0 ? (gen + 1) | 1 : (gen | 1) + 1);
}

void SprintHost_FileUsed(int i, int fd)
{
	unsigned want, n;

	if (!shared || i >= FILES || is_other || !atomic_load_explicit(&shared->file[i].want, memory_order_relaxed))
		return;
	want = atomic_exchange(&shared->file[i].want, 0);
	for (n = 0; n < (unsigned)others; n++)
		if (want >> n & 1)
			pass(files_to[n], i, atomic_load(&shared->file[i].gen), fd);
}

static void code_at(uint32_t a, uint32_t n)
{
	unsigned i;

	if (!shared)
		return;
	i = atomic_load(&shared->code);
	shared->part[i % PARTS].at = a;
	shared->part[i % PARTS].n = n;
	atomic_store(&shared->code, i + 1);
}

void SprintHost_CodeChanged(void)
{
	code_at(0, 0);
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
	for (i = 0; i < others; i++)
		fprintf(stderr, "COUNT processor %d did %u calls itself, left %u\n", i + 2, atomic_load(&shared->cpu[i].calls),
		        atomic_load(&shared->cpu[i].back));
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
	if (what == (33 << 16 | 0x104))
		what = 33 << 16 | STMemory_ReadWord(u->reg[15] + 8);    /* Fcntl: which one? */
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

#define AT(x) (shared->at[SH_##x])

static bool in_ram(uint32_t a, uint32_t n)
{
	uint32_t st = (uint32_t)ConfigureParams.Memory.STRamSize_KB * 1024;

	if (a < 0x1000000)
		return a >= 0x800 && n <= st && a <= st - n;
	return a < ram && n <= ram - a;
}

static uint32_t get4(uint32_t a)
{
	uint32_t v;

	if (a > ram - 4)
		return 0;
	memcpy(&v, base + a, 4);
	return __builtin_bswap32(v);
}

static int get2(uint32_t a)
{
	uint16_t v;

	if (a > ram - 2)
		return 0;
	memcpy(&v, base + a, 2);
	return (int16_t)__builtin_bswap16(v);
}

static void put4(uint32_t a, uint32_t v)
{
	v = __builtin_bswap32(v);
	memcpy(base + a, &v, 4);
}

static void put2(uint32_t a, uint32_t v)
{
	uint16_t w = __builtin_bswap16((uint16_t)v);

	memcpy(base + a, &w, 2);
}

/* the number of a file: as file.c has it */
static uint32_t name_hash(const uint8_t *s)
{
	uint32_t h = 5381;

	while (*s)
	{
		h = h * 33 + (*s >= 'a' && *s <= 'z' ? *s - 32 : *s);
		s++;
	}
	return h & 0x7fffffff;
}

/* text of a program or of the kernel */
static const char *text(uint32_t a, uint32_t most)
{
	return in_ram(a, 1) && memchr(base + a, 0, in_ram(a, most) ? most : 1) ? (char *)base + a : NULL;
}

/* ---- files and folders: for the kernel, and for the calls below ---- */

static struct folder *folder_of(uint32_t h)
{
	return IS_FOLDER((int32_t)h) ? &shared->folder[(h - FOLDER_1) / 2] : NULL;
}

/* a free one, or -1 */
static int folder_take(uint32_t task)
{
	static int next;
	unsigned none;
	int i;

	for (i = 0; i < FOLDERS; i++)
	{
		next = (next + 1) % FOLDERS;
		none = 0;
		if (!atomic_load_explicit(&shared->folder[next].of, memory_order_relaxed)
		    && atomic_compare_exchange_strong(&shared->folder[next].of, &none, task))
		{
			shared->folder[next].search = 0;
			return next;
		}
	}
	return -1;
}

/* 0: not one of ours */
static uint32_t folder_open(const char *abs, bool plain, uint32_t task)
{
	int k = folder_take(task);
	struct folder *f = &shared->folder[k];

	if (k < 0)
		return 0;
	f->plain = plain;
	f->i = f->at = 0;
	f->n = GemDOS_Names(abs, f->name, sizeof(f->name), plain);
	if (f->n >= 0)
		return FOLDER_1 + 2 * k;
	atomic_store(&f->of, 0);
	return 0;
}

/*
 * Fsnext: the DTA itself says where it is, so it may be copied, as with the TOS:
 * 0 the folder's number, 2 SEARCH_MAGIC, 6 the number of the search, 10 where the next name is,
 * 14 how many are left, 20 the attributes
 */
static uint32_t search_next(uint32_t dta)
{
	uint8_t d[44];
	struct folder *f;
	uint32_t at, left;

	if (!in_ram(dta, 44))
		return (uint32_t)-49;
	f = &shared->folder[get2(dta) & (FOLDERS - 1)];
	if (!atomic_load(&f->of) || f->search != get4(dta + 6))
		return (uint32_t)-49;                   /* it is over */
	at = get4(dta + 10);
	left = get4(dta + 14);
	memcpy(d, base + dta, 44);
	while (left && at < sizeof(f->name))
	{
		const char *file = f->name + at;

		at += (uint32_t)strlen(file) + 1;
		left--;
		if (!GemDOS_Found(f->name, file, d[20], d))
			continue;
		memcpy(base + dta + 20, d + 20, 24);
		put4(dta + 10, at);
		put4(dta + 14, left);
		return 0;
	}
	f->search = 0;
	atomic_store(&f->of, 0);
	return (uint32_t)-49;
}

/* Fsfirst: 1: found, 0: ask the kernel, or an error */
static uint32_t search_first(const char *abs, int attr, uint32_t dta, uint32_t task)
{
	struct folder *f;
	uint8_t d[44];
	int k;

	if (!abs[3] || !in_ram(dta, 44) || (attr & 0x3f) == 8)
		return 0;
	if (!strpbrk(abs, "*?"))
	{
		if (!GemDOS_Look(abs, d) || (d[21] && !((attr | 0x21) & d[21])))
			return 0;
		memcpy(base + dta, d, 44);
		return 1;
	}
	/* another search with the same DTA: nobody goes on with that one */
	k = get2(dta) & (FOLDERS - 1);
	f = &shared->folder[k];
	if (get4(dta + 2) != SEARCH_MAGIC || atomic_load(&f->of) != task || !f->search || f->search != get4(dta + 6))
	{
		k = folder_take(task);
		if (k < 0)
			return 0;
		f = &shared->folder[k];
	}
	f->search = 0;
	f->n = GemDOS_Search(abs, f->name, sizeof(f->name));
	if (f->n <= 0)
	{
		atomic_store(&f->of, 0);
		return f->n < 0 ? 0 : (uint32_t)-33;    /* EFILNF */
	}
	while (!(f->search = atomic_fetch_add(&shared->searches, 1)))
		;
	put2(dta, k);
	put4(dta + 2, SEARCH_MAGIC);
	put4(dta + 6, f->search);
	put4(dta + 10, (uint32_t)strlen(f->name) + 1);
	put4(dta + 14, f->n);
	base[dta + 20] = (uint8_t)attr;
	return search_next(dta) ? (uint32_t)-33 : 1;
}

static uint32_t folder_read(uint32_t h, int size, uint32_t buf)
{
	struct folder *f = folder_of(h);
	int l;

	if (!f || !atomic_load(&f->of))
		return (uint32_t)-37;           /* EIHNDL */
	if (f->i >= f->n)
		return (uint32_t)-49;           /* ENMFIL */
	l = (int)strlen(f->name + f->at) + 1;
	if (l + (f->plain ? 0 : 4) > size || !in_ram(buf, size))
		return (uint32_t)-64;           /* ERANGE */
	if (!f->plain)
	{
		put4(buf, name_hash((uint8_t *)f->name + f->at));
		buf += 4;
	}
	memcpy(base + buf, f->name + f->at, l);
	f->at += l;
	f->i++;
	return 0;
}

static uint32_t files(uint32_t what, uint32_t a, uint32_t b, uint32_t c)
{
	struct folder *f;
	uint8_t dta[44];
	int i;

	switch (what)
	{
	case FILES_LOOK:
		if (!text(a, AT(PATHMAX)) || !in_ram(b, 44) || !GemDOS_Look(text(a, AT(PATHMAX)), dta))
			return 0;
		memcpy(base + b, dta, 44);
		return 1;
	case FILES_OPEN:
		return text(a, AT(PATHMAX)) ? folder_open(text(a, AT(PATHMAX)), b != 0, c) : 0;
	case FILES_READ:
		return folder_read(b, (int)a, c);
	case FILES_REWIND:
	case FILES_CLOSE:
		f = folder_of(a);
		if (!f || !atomic_load(&f->of))
			return (uint32_t)-37;
		f->i = f->at = 0;
		if (what == FILES_CLOSE)
			atomic_store(&f->of, 0);
		return 0;
	case FILES_FIRST:
		return text(a, AT(PATHMAX)) ? search_first(text(a, AT(PATHMAX)), (int)b, c, get4(get4(AT(CURPROC)) + AT(TK))) : 0;
	case FILES_NEXT:
		return search_next(a);
	case FILES_LONG:
		return GemDOS_LongNames && a < 32 && shared->drive[a][0];
	case FILES_END:                         /* a program ends */
		for (i = 0; i < FOLDERS; i++)
			if (atomic_load_explicit(&shared->folder[i].of, memory_order_relaxed) == a)
				atomic_store(&shared->folder[i].of, 0);
		return 0;
	}
	return 0;
}

/*
 * SPRINT_PROFILE=file: where is the first processor?  1,000 times a second: the 68k's pc,
 * and on Linux this program's own, from prof_tick() on.
 */
#include <dlfcn.h>
#include <sys/time.h>
#ifdef __linux__
#include <ucontext.h>
#endif
static unsigned prof[1 << 24];
static intptr_t prof_host[1 << 17], prof_from[1 << 17];
static int prof_n;

static void prof_tick(int n, siginfo_t *info, void *c)
{
	(void)n, (void)info, (void)c;
	prof[(uint32_t)m68k_getpc() >> 1 & 0xffffff]++;
#if defined(__linux__) && defined(__aarch64__)
	if (prof_n < 1 << 17)
	{
		prof_host[prof_n] = (intptr_t)((ucontext_t *)c)->uc_mcontext.pc - (intptr_t)prof_tick;
		prof_from[prof_n++] = (intptr_t)((ucontext_t *)c)->uc_mcontext.regs[30] - (intptr_t)prof_tick;
	}
#endif
}

static void prof_end(void)
{
	FILE *f = fopen(getenv("SPRINT_PROFILE"), "w");
	int i;

	for (i = 0; f && i < 1 << 24; i++)
		if (prof[i])
			fprintf(f, "%x %u\n", i * 2, prof[i]);
	for (i = 0; f && i < prof_n; i++)
	{
		Dl_info d = { 0 };
		void *pc = (void *)(prof_host[i] + (intptr_t)prof_tick);

		dladdr(pc, &d);
		fprintf(f, "host %lld %lld %s\n", (long long)prof_host[i], (long long)prof_from[i], !d.dli_fname ? "jit" : d.dli_sname ? d.dli_sname : "?");
	}
	if (f)
		fclose(f);
}

static void prof_begin(void)
{
	struct itimerval t = { { 0, 1000 }, { 0, 1000 } };
	struct sigaction a = { 0 };

	a.sa_sigaction = prof_tick;
	a.sa_flags = SA_SIGINFO | SA_RESTART;
	sigaction(SIGPROF, &a, NULL);
	setitimer(ITIMER_PROF, &t, NULL);
	atexit(prof_end);
}

/* For looking into a machine that hangs: kill -USR1 (test/headless.c, step P).  All processes */
void smp_list(FILE *out)
{
	uint32_t p;

	if (!shared || !AT(LIST))
		return;
	fprintf(out, "  pid ppid state nice hog away  sleeps on   signals name, now: %d\n", get2(get4(AT(CURPROC)) + AT(TGID)));
	for (p = get4(AT(LIST)); p; p = get4(p + AT(GNEXT)))
		fprintf(out, "%5d %4d %5d %4d %3d %4d %10x %9x %.16s\n", get2(p + AT(TGID)), get2(p + AT(PPID)), get2(p + AT(STATE)),
		        get2(p + AT(NICE)), get2(p + AT(HOG)), get2(p + AT(AWAY)), get4(p + AT(WCHAN)), get4(p + AT(SIGPENDING)),
		        (char *)base + p + AT(PNAME));
}

bool smp_native(uint32_t what, uint32_t arg, uint32_t arg2, uint32_t *ret)
{
	CPU *c;
	uint64_t t;
	int i;

	if (what < SMP_COUNT || what > SMP_FILES)
		return false;
	*ret = 0;
	if (what == SMP_COUNT)
	{
		native_forget();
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
	if (what == SMP_SHARE)
	{
		if (!shared)
			return true;
		smp_stop();
		*ret = arg && arg2 == SH_MOST && !getenv("SPRINT_ONE_LOCK");
		for (i = 0; i < 32; i++)
		{
			const char *p = GemDOS_Folder(i);

			snprintf(shared->drive[i], sizeof(shared->drive[i]), "%s", p && strlen(p) < 1000 ? p : "");
		}
		for (i = 0; *ret && i < SH_MOST; i++)
			shared->at[i] = STMemory_ReadLong(arg + 4 * i);
		shared->trap1 = STMemory_ReadLong(0x84);
		atomic_store(&shared->share, *ret);
		if (getenv("SPRINT_PROFILE"))
			prof_begin(), fprintf(stderr, "PROFILE curproc is at %x\n", STMemory_ReadLong(arg));
		return true;
	}
	if (what == SMP_AHEAD)
	{
		*ret = GemDOS_NextOnes(arg, arg2 + 4, 24);
		return true;
	}
	if (what == SMP_BACK)
	{
		GemDOS_GiveBack(arg + 4, 24, arg2);
		return true;
	}
	if (what == SMP_CODE)
	{
		SprintHost_CodePart(arg, arg2);
		code_at(arg, arg2);
		return true;
	}
	if (what == SMP_CLEAR)
	{
		if (arg < ram && arg2 <= ram - arg)
		{
			memset(base + arg, 0, arg2);
			*ret = 1;
		}
		return true;
	}
	if (what == SMP_FILES)
	{
		if (shared && atomic_load(&shared->share))
			*ret = files(arg, get4(arg2), get4(arg2 + 4), get4(arg2 + 8));
		return true;
	}
	if (what == SMP_SLEEPS)
	{
		for (*ret = arg2; *ret; *ret = STMemory_ReadLong(*ret + shared->at[SH_GNEXT]))
			if (STMemory_ReadLong(*ret + shared->at[SH_WCHAN]) == arg)
				break;
		return true;
	}
	if (what == SMP_NEWS)
	{
		if (shared)
		{
			t = atomic_load_explicit(&shared->got, memory_order_relaxed);
			*ret = atomic_exchange(&shared->news[t % NEWS], 0);
			if (*ret)
				atomic_store(&shared->got, t + 1);
		}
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
		c->did = 0;
		c->proc = shared->at[SH_CURPROC] ? STMemory_ReadLong(shared->at[SH_CURPROC]) : 0;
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
	case SMP_DID:
		*ret = arg2 ? c->didbuf : c->did;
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

/*
 * System calls that need nobody else are done here, by the processor that has the
 * program: what a program asks about itself, and pipes.  They read and change the
 * kernel's own structures (kernel/shared.h says where all is; pipe.c has the other side
 * of the FIFOs).  Whatever is not quite simple is left alone: do_call() says false, the
 * program goes back to the first processor and makes the call again, there.
 *
 * The program is ->away for the kernel, so its files stay open: only the kernel could
 * close them for it, and that waits until this processor has stopped.
 */

/* count is read by the others without the lock: always in one piece */
static uint32_t count_of(uint32_t fifo)
{
	return __builtin_bswap32(__atomic_load_n((uint32_t *)(base + fifo + AT(COUNT)), __ATOMIC_SEQ_CST));
}

static void count_is(uint32_t fifo, uint32_t n)
{
	__atomic_store_n((uint32_t *)(base + fifo + AT(COUNT)), __builtin_bswap32(n), __ATOMIC_SEQ_CST);
}

static void relax(void)
{
#if defined(__aarch64__)
	__asm__ volatile ("isb");
#elif defined(__x86_64__)
	__builtin_ia32_pause();
#endif
}

/* the kernel may have been interrupted with it, so only for a while */
static bool hold(uint32_t fifo)
{
	uint8_t *p = base + fifo + AT(HOLD);
	int i;

	for (i = 0; i < 2000; i++)
	{
		if (!__atomic_load_n(p, __ATOMIC_RELAXED) && !__atomic_fetch_or(p, 0x80, __ATOMIC_SEQ_CST))
			return true;
		relax();
	}
	return false;
}

static void unhold(uint32_t fifo)
{
	__atomic_store_n(base + fifo + AT(HOLD), 0, __ATOMIC_SEQ_CST);
}

/* does the kernel want to know that there is something, or space? */
static void tell(uint32_t fifo, int space)
{
	bool sel, sleeper;
	unsigned n, none;

	__atomic_thread_fence(__ATOMIC_SEQ_CST);
	sel = __atomic_load_n(base + fifo + AT(SEL), __ATOMIC_SEQ_CST)
	      && __atomic_exchange_n(base + fifo + AT(SEL), 0, __ATOMIC_SEQ_CST);
	sleeper = __atomic_load_n(base + fifo + (space ? AT(WWAIT) : AT(RWAIT)), __ATOMIC_SEQ_CST)
	          && __atomic_exchange_n(base + fifo + (space ? AT(WWAIT) : AT(RWAIT)), 0, __ATOMIC_SEQ_CST);
	if (!sel && !sleeper)
		return;
	n = atomic_fetch_add(&shared->put, 1) % NEWS;
	for (none = 0; !atomic_compare_exchange_weak(&shared->news[n], &none, fifo | space); none = 0)
		usleep(50);
	atomic_fetch_add(&shared->done, 1);
	if (atomic_load(&shared->first_waits))
		(void)!write(FD_DONE, "", 1);
}

/* wait a moment for another processor: the way to the first one takes longer */
static bool changes(const CPU *c, uint32_t fifo, uint32_t n)
{
	uint64_t end = now() + 20000;

	while (count_of(fifo) == n)
	{
		if (c->stop || now() > end)
			return false;
		relax();
	}
	return true;
}

/* bytes, 0: the end, -1: leave it to the kernel */
static int fifo_read(const CPU *c, uint32_t fifo, uint32_t buf, uint32_t n, bool nowait)
{
	uint32_t size = AT(PIPESIZ), have, tail, some, did = 0;

	while (!count_of(fifo))
	{
		if (get2(fifo + AT(WRITERS)) <= 0 && !get2(fifo + AT(UNOPENED)))
			return count_of(fifo) ? -1 : 0;
		if (nowait)
			return 0;
		if (!changes(c, fifo, 0))
			return -1;
	}
	if (!hold(fifo))
		return -1;
	have = count_of(fifo);
	tail = get4(fifo + AT(TAIL));
	while (did < n && have && tail < size)
	{
		some = size - tail;
		if (some > have)
			some = have;
		if (some > n - did)
			some = n - did;
		memcpy(base + buf + did, base + fifo + AT(BUF) + tail, some);
		tail = (tail + some) % size;
		have -= some;
		did += some;
	}
	put4(fifo + AT(TAIL), tail);
	count_is(fifo, have);
	unhold(fifo);
	if (!did)
		return -1;
	tell(fifo, 1);
	return did;
}

/* What goes in now.  cr: a terminal, a line feed gets its return.  -1: nothing can be said */
static int fifo_write(uint32_t fifo, const uint8_t *buf, uint32_t n, bool cr, uint8_t last)
{
	uint32_t size = AT(PIPESIZ), have, head, some, did = 0;
	uint8_t *to = base + fifo + AT(BUF);

	if (!hold(fifo))
		return -1;
	have = count_of(fifo);
	head = get4(fifo + AT(HEAD));
	if (cr)
		for (; did < n && have + 2 <= size && head < size; last = buf[did++])
		{
			if (buf[did] == '\n' && last != '\r')
				to[head] = '\r', head = (head + 1) % size, have++;
			to[head] = buf[did], head = (head + 1) % size, have++;
		}
	else
		while (did < n && have < size && head < size)
		{
			some = size - head;
			if (some > size - have)
				some = size - have;
			if (some > n - did)
				some = n - did;
			memcpy(to + head, buf + did, some);
			head = (head + some) % size;
			have += some;
			did += some;
		}
	put4(fifo + AT(HEAD), head);
	count_is(fifo, have);
	unhold(fifo);
	if (did)
		tell(fifo, 0);
	return did;
}

static bool pipe_call(CPU *c, int call, uint32_t f, uint32_t n, uint32_t buf, uint32_t *ret)
{
	uint32_t e = get4(f + AT(DATA)), p = get4(e + AT(PIPE)), in, out, size = AT(PIPESIZ), had;
	int client = get2(e + AT(CLIENT)), oneway = get2(p + AT(ONEWAY)), tty = get2(p + AT(TTY));
	int flags = get2(f + AT(FLAGS)), mode = get2(p + AT(SG) + 4), r;
	bool nowait = flags & 0x100, cr;

	in = p + (oneway || client ? AT(FIFO_A) : AT(FIFO_B));
	out = p + (oneway || !client ? AT(FIFO_A) : AT(FIFO_B));
	if (!e || !p || (p & 3) || !in_ram(p, 2 * size))
		return false;
	switch (call)
	{
	case 0x3f:
		if ((flags & 3) == 1 || (tty && (client || get2(p + AT(STOPPED)))))
			return false;
		r = fifo_read(c, in, buf, n, nowait);
		*ret = r;
		return r >= 0;
	case 0x40:
		if (tty && (!client || (mode & 0x100)))         /* T_TOSTOP */
			return false;
		cr = tty && !(mode & 0x10) && (mode & 1);       /* T_RAW, T_CRMODE */
		for (;;)
		{
			if (get2(out + AT(READERS)) <= 0)
				break;
			had = count_of(out);
			r = had < size ? fifo_write(out, base + buf + c->did, n - c->did, cr, c->did ? base[buf + c->did - 1] : 0) : 0;
			if (r < 0)
				break;
			c->did += r;
			if (c->did == n || nowait)
			{
				*ret = c->did;
				c->did = 0;
				return true;
			}
			had = count_of(out);
			if (had + 2 > size && !changes(c, out, had))
				break;
		}
		c->didbuf = buf;
		return false;                   /* the kernel does the rest: file.c, f_write() */
	case 0x105:
		if (tty && !client && get2(p + AT(STOPPED)))
			*ret = 0;
		else
			*ret = count_of(in) + (tty && client ? get2(p + AT(READYLEN)) - get2(p + AT(READYPOS)) : 0);
		return true;
	case 0x106:
		*ret = size - count_of(out);
		return true;
	case 0x5400:                            /* TIOCGETP */
		if (!tty && (!get2(p + AT(NAMED)) || oneway || !client))
		{
			*ret = (uint32_t)-32;           /* EINVFN: only a terminal has that */
			return true;
		}
		if (!tty || !in_ram(buf, 6))
			return false;
		memcpy(base + buf, base + p + AT(SG), 6);
		*ret = 0;
		return true;
	case 0x5406:                            /* TIOCGPGRP */
		if (!tty || !in_ram(buf, 4))
			return false;
		put4(buf, get2(p + AT(TPGRP)));
		*ret = 0;
		return true;
	}
	return false;
}

/* A search in a folder goes on: struct ahead of the kernel.  The next DTA, or ret: there is none */
static bool next_one(uint32_t a, uint32_t dta, uint32_t *next, uint32_t *ret)
{
	int have = get2(a), at = get2(a + 2);

	*next = a + 4 + 44 * (at < (have & 255) ? at : 0);
	if (!have || at > 24 || (dta && memcmp(base + dta, base + *next, 21)))
		return false;
	if (at < (have & 255))
		put2(a + 2, at + 1);
	else if (have < 256)
		return false;
	else
		*ret = (uint32_t)-49;           /* ENMFIL */
	return true;
}

/*
 * "D:\\FOLDER\\NAME", as file.c, make_abs() has it, for a drive that is a folder of the Mac and
 * nothing else.  0: leave it to the kernel
 */
static bool full_name(uint32_t tk, uint32_t in, char *out)
{
	const char *s = text(in, 2 * AT(PATHMAX)), *cwd;
	char all[600], *part, *next, *p, *o;
	int drive, n, most;
	uint32_t a;

	if (!s || strlen(s) >= 256)
		return false;
	if (*s && s[1] == ':')
		drive = (*s & 0xdf) - 'A', s += 2;
	else
		drive = get2(tk + AT(CURDRV));
	if (drive < 0 || drive >= (int)AT(NDRIVES))
		return false;
	all[0] = 0;
	if (*s != '\\' && *s != '/')
	{
		a = get4(tk + AT(CWD) + 4 * drive);
		cwd = a ? text(a, AT(PATHMAX)) : "";
		if (!cwd)
			return false;
		snprintf(all, sizeof(all), "%.200s\\", cwd);
	}
	strcat(all, s);
	for (p = all; *p; p++)
		if (*p == '/')
			*p = '\\';
	/* U:\C\... is drive C */
	part = all + strspn(all, "\\");
	if (drive == 'U' - 'A')
	{
		if (!*part || (part[1] && part[1] != '\\') || !isalpha((unsigned char)*part) || strstr(part, ".."))
			return false;
		drive = (*part & 0xdf) - 'A';
		part++;
	}
	if (drive == 'U' - 'A' || drive >= (int)AT(NDRIVES) || !(get4(AT(PLAIN)) >> drive & 1)
	    || get4(AT(ALIAS) + 4 * drive) || !shared->drive[drive][0])
		return false;
	if (!GemDOS_Folder(drive))
		GemDOS_AddDrive(drive, shared->drive[drive]);
	out[0] = 'A' + drive;
	out[1] = ':';
	o = out + 2;
	*o = 0;
	for (; *part; part = next)
	{
		part += strspn(part, "\\");
		n = (int)strcspn(part, "\\");
		next = part + n;
		if (!n || (n == 1 && *part == '.'))
			continue;
		if (n == 2 && part[0] == '.' && part[1] == '.')
		{
			if ((p = strrchr(out + 2, '\\')))
				*p = 0, o = p;
			continue;
		}
		if (o - out + n + 2 >= (int)AT(PATHMAX))
			return false;
		*o++ = '\\';
		for (most = 8, n = 0; part < next; part++)      /* 8.3 */
			if (GemDOS_LongNames)
				*o++ = *part;
			else if (*part == '.' && most == 8)
				*o++ = '.', n = 0, most = 3;
			else if (*part == '.')
				most = 0;
			else if (n++ < most)
				*o++ = *part;
		*o = 0;
	}
	if (!out[2])
		strcpy(out + 2, "\\");
	return true;
}

/* Fxattr: as file.c, fill_xattr() */
static void put_xattr(uint32_t x, const uint8_t *dta, const char *abs)
{
	uint32_t size, i;
	int attr = dta[21];

	memcpy(&size, dta + 26, 4);
	size = __builtin_bswap32(size);
	memset(base + x, 0, 52);
	put2(x, attr & 0x10 ? 0040777 : attr & 1 ? 0100555 : 0100777);
	put4(x + 2, name_hash((const uint8_t *)abs));
	put2(x + 6, abs[0] - 'A');
	put2(x + 10, 1);
	put4(x + 16, size);
	put4(x + 20, 1024);
	put4(x + 24, (uint32_t)((int32_t)(size + 1023) / 1024));
	for (i = 28; i < 40; i += 4)
		memcpy(base + x + i, dta + 22, 4);
	put2(x + 40, attr);
}

/* calls with the name of a file or folder */
static bool name_call(uint32_t tk, int call, uint32_t a, uint32_t *ret)
{
	static const int32_t conf[] = { 6, 0x7fffffff, 1, 0, 12, 512, 2, 1 };
	uint32_t x = 0, name = get4(a + (call == 0x12c ? 4 : 2));
	char abs[300];
	uint8_t d[44];
	int n;

	if (!full_name(tk, name, abs))
		return false;
	switch (call)
	{
	case 0x124:                             /* Dpathconf */
		n = get2(a + 6);
		if (n < -1 || n > 6)
			return false;
		*ret = n == 2 ? AT(PATHMAX) : (uint32_t)conf[n + 1];
		if (GemDOS_LongNames && (n == 3 || n > 4))      /* as file.c, d_pathconf() */
			*ret = n == 3 ? 124 : n == 5 ? 0 : 2;
		return true;
	case 0x128:                             /* Dopendir */
		*ret = folder_open(abs, get2(a + 6) != 0, tk);
		return *ret != 0;
	case 0x12c:                             /* Fxattr */
		x = get4(a + 8);
		if (!abs[3] || !in_ram(x, 52) || (x & 1) || !GemDOS_Look(abs, d))
			return false;
		put_xattr(x, d, abs);
		return true;
	case 0x4e:                              /* Fsfirst */
		x = search_first(abs, get2(a + 6), get4(get4(tk + AT(BASE)) + 32), tk);
		*ret = x == 1 ? 0 : x;
		return x != 0;
	}
	return false;
}

/*
 * Files in the Mac's folders.  Each is open once, in the first processor's process.  Another one that
 * wants to read or write asks for it with a bit, and leaves that call to the kernel; then it is
 * given the same open file (SCM_RIGHTS), with one position for all of them, and can go on by itself
 */
static int file_of(int i)
{
	static struct { int fd; unsigned gen; } mine[FILES];
	unsigned gen, m[2];
	int fd, k;

	if (i < 0 || i >= FILES)
		return -1;
	gen = atomic_load(&shared->file[i].gen);
	if (!(gen & 1))
		return -1;                      /* closed */
	if (mine[i].gen == gen)
		return mine[i].fd;
	while (receive(m, &fd))
	{
		for (k = 0; k < FILES; k++)     /* those that have been closed since */
			if (mine[k].gen && mine[k].gen != atomic_load(&shared->file[k].gen))
				close(mine[k].fd), mine[k].gen = 0;
		if (m[0] >= FILES || m[1] != atomic_load(&shared->file[m[0]].gen) || mine[m[0]].gen)
			close(fd);
		else
			mine[m[0]].fd = fd, mine[m[0]].gen = m[1];
	}
	if (mine[i].gen == gen)
		return mine[i].fd;
	atomic_fetch_or(&shared->file[i].want, 1u << me);
	return -1;
}

static bool file_call(int call, uint32_t f, uint32_t a, uint32_t *ret)
{
	uint32_t n, buf;
	int flags = get2(f + AT(FLAGS)), fd;
	struct stat st;
	off_t at;
	ssize_t l;

	if (get4(f + AT(DATA)))                 /* several have it, each with a position of its own */
		return false;
	if (call == 0x42)
	{
		fd = file_of(get2(f + AT(ROM)) - 64);
		if (fd < 0 || (at = lseek(fd, 0, SEEK_CUR)) < 0 || fstat(fd, &st))
			return false;
		switch (get2(a + 8))
		{
		case 0: at = (int32_t)get4(a + 2); break;
		case 1: at += (int32_t)get4(a + 2); break;
		case 2: at = st.st_size + (int32_t)get4(a + 2); break;
		default: return false;
		}
		if (at < 0 || at > st.st_size || lseek(fd, at, SEEK_SET) != at)
			return false;
		*ret = (uint32_t)at;
		return true;
	}
	n = get4(a + 4);
	buf = get4(a + 8);
	if (!n || n > 0x7fffffff || !in_ram(buf, n) || (flags & 3) == (call == 0x3f ? 1 : 0) || (call == 0x40 && flags & 8))
		return false;                   /* not for that; O_APPEND */
	fd = file_of(get2(f + AT(ROM)) - 64);
	if (fd < 0)
		return false;
	l = call == 0x3f ? read(fd, base + buf, n) : write(fd, base + buf, n);
	if (l < 0 || (call == 0x40 && l == 0))
		return false;                   /* the kernel finds out why */
	SprintHost_File(l, call == 0x40);
	*ret = (uint32_t)l;
	return true;
}

static bool do_call(CPU *c)
{
	struct sprint_user *u = &c->user;
	uint32_t a = u->reg[15], p, tk, f = 0, ret = 0, n, old;
	int call, h, what;
	bool ok = true;

	if (!atomic_load(&shared->share) || get4(0x84) != shared->trap1 || !in_ram(a, 16) || (int16_t)get2(AT(DEBUG)) >= 3)
		return false;
	call = get2(a) & 0xffff;
	p = c->proc;
	tk = get4(p + AT(TK));
	if (!p || !tk)
		return false;
	switch (call)
	{
	case 0x19:  ret = get2(tk + AT(CURDRV)); break;                 /* Dgetdrv */
	case 0x1a:                                                      /* Fsetdta */
		f = get4(tk + AT(BASE));
		if ((ok = in_ram(f, 256)))
			put4(f + 32, get4(a + 2));
		break;
	case 0x4f:                                                      /* Fsnext */
		f = get4(get4(tk + AT(BASE)) + 32);
		if (in_ram(f, 44) && get4(f + 2) == SEARCH_MAGIC)
		{
			ret = search_next(f);
			break;
		}
		ok = in_ram(f, 44) && get2(tk + AT(USERS)) == 1 && next_one(p + AT(AHEAD), f, &old, &ret);
		if (ok && !ret)
			memcpy(base + f, base + old, 44);
		break;
	case 0x4e: case 0x124: case 0x128: case 0x12c:
		ok = name_call(tk, call, a, &ret);
		break;
	case 0x12a: case 0x12b:                                         /* Drewinddir, Dclosedir */
		ok = folder_of(get4(a + 2)) != NULL;
		if (ok)
			ret = files(call == 0x12a ? FILES_REWIND : FILES_CLOSE, get4(a + 2), 0, 0);
		break;
	case 0x129:                                                     /* Dreaddir */
		f = get4(a + 4);
		if (folder_of(f))
		{
			ret = folder_read(f, get2(a + 2), get4(a + 8));
			break;
		}
		ok = false;
		if ((f & 1) || !in_ram(f, 2048) || get4(f) != AT(DIR_MAGIC) || get2(tk + AT(USERS)) != 1)
			break;
		if (!next_one(f + AT(DIR_AHEAD), 0, &old, &ret))
			break;
		ok = true;
		if (ret)
			break;
		old += 30;                                              /* the name */
		what = (int)strnlen((char *)base + old, 13) + 1;
		n = get4(a + 8);
		if (!in_ram(n, 32) || what + (get2(f + AT(DIR_FLAG)) ? 0 : 4) > get2(a + 2))
		{
			put2(f + AT(DIR_AHEAD) + 2, get2(f + AT(DIR_AHEAD) + 2) - 1);
			ok = false;                                     /* not read then */
			break;
		}
		if (!get2(f + AT(DIR_FLAG)))
		{
			put4(n, name_hash(base + old));
			n += 4;
		}
		memcpy(base + n, base + old, what);
		break;
	case 0x2f:  ret = get4(get4(tk + AT(BASE)) + 32); break;        /* Fgetdta */
	case 0x10b: ret = get2(p + AT(TGID)); break;                    /* Pgetpid ... */
	case 0x10c:
		f = get4(p + AT(LEADER));
		ret = get2((f ? f : p) + AT(PPID));
		break;
	case 0x10d: ret = get2(p + AT(PGRP)); break;
	case 0x10f: ret = get2(p + AT(UID)); break;
	case 0x114: ret = get2(p + AT(GID)); break;
	case 0x138: ret = get2(p + AT(EUID)); break;
	case 0x139: ret = get2(p + AT(EGID)); break;
	case 0x133:                                                     /* Pumask */
		ret = get2(tk + AT(UMASK));
		put2(tk + AT(UMASK), get2(a + 2) & 0777);
		break;
	case 0x116:                                                     /* Psigblock */
		old = get4(p + AT(SIGMASK));
		put4(p + AT(SIGMASK), old | (get4(a + 2) & ~(1u << 9 | 1u << 17 | 1u << 19)));
		ret = old;
		break;
	case 0x3f: case 0x40: case 0x42: case 0x104: case 0x105: case 0x106:
		h = get2(a + (call == 0x42 ? 6 : 2));
		if (h < (int32_t)AT(FIRST_FD) || h > (int32_t)AT(LAST_FD)
		    || !(f = get4(tk + AT(FD) + 4 * (h - (int32_t)AT(FIRST_FD)))))
		{
			ok = false;
			break;
		}
		what = call == 0x104 ? get2(a + 8) & 0xffff : call;
		if (what == 3)                                          /* F_GETFL */
		{
			ret = get2(f + AT(FLAGS));
			break;
		}
		if (what == 1)                                          /* F_GETFD */
		{
			ret = base[tk + AT(FDFLAGS) + h - (int32_t)AT(FIRST_FD)];
			break;
		}
		if (what == 0x4600 && get4(f + AT(OPS)) == AT(TOS_OPS) && get2(tk + AT(USERS)) == 1)
		{                                                       /* FSTAT */
			const char *s = text(get4(f + AT(NAME)), AT(PATHMAX));
			uint8_t d[44];

			n = get4(a + 4);
			ok = s && s[0] >= 'A' && s[1] == ':' && s[3] && shared->drive[(s[0] - 'A') & 31][0] && in_ram(n, 52);
			if (ok && !GemDOS_Folder(s[0] - 'A'))
				GemDOS_AddDrive(s[0] - 'A', shared->drive[s[0] - 'A']);
			ok = ok && GemDOS_Look(s, d);
			if (ok)
				put_xattr(n, d, s);
			break;
		}
		if (call == 0x104 && get4(f + AT(OPS)) == AT(TOS_OPS)
		    && (what == 0x5400 || what == 0x5406))
		{
			ret = (uint32_t)-32;                            /* EINVFN: isatty() asks; a file is none */
			break;
		}
		if ((call == 0x3f || call == 0x40) && get4(f + AT(OPS)) == AT(NULL_OPS))
		{
			ret = call == 0x40 ? get4(a + 4) : 0;
			ok = (int32_t)get4(a + 4) >= 0;
			break;
		}
		if (call <= 0x42 && get4(f + AT(OPS)) == AT(TOS_OPS))
		{
			ok = get2(tk + AT(USERS)) == 1 && file_call(call, f, a, &ret);
			break;
		}
		/* threads could close it meanwhile */
		if (call == 0x42 || get4(f + AT(OPS)) != AT(PIPE_OPS) || get2(tk + AT(USERS)) != 1)
		{
			ok = false;
			break;
		}
		n = get4(a + 4);
		if (call == 0x104)
			ok = pipe_call(c, what, f, 0, n, &ret);
		else if (call > 0x40)
			ok = pipe_call(c, what, f, 0, 0, &ret);
		else
			ok = n && in_ram(get4(a + 8), n) && pipe_call(c, call, f, n, get4(a + 8), &ret);
		break;
	default:
		ok = false;
	}
	atomic_fetch_add_explicit(ok ? &c->calls : &c->back, 1, memory_order_relaxed);
	if (!ok)
		return false;
	if ((call == 0x3f || call == 0x40) && (int32_t)ret > 0)
	{                                                               /* struct iocount in the kernel's sprint.h */
		f = tk + AT(IO) + (call == 0x40 ? 8 : 0);
		old = get4(f + 4);
		put4(f + 4, old + ret);
		if (old + ret < old)
			put4(f, get4(f) + 1);
		f = tk + AT(IO) + (call == 0x40 ? 36 : 32);
		put4(f, get4(f) + 1);
	}
	u->reg[0] = ret;
	u->pc += 2;
	u->exception = 0;
	return true;
}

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
			for (i = d - code; i > 0 && i < PARTS / 2 && shared->part[(d - i) % PARTS].n; i--)
				SprintHost_CodePart(shared->part[(d - i) % PARTS].at, shared->part[(d - i) % PARTS].n);
			if (i)
				SprintHost_NewCode();
			code = d;
		}
		do
			SprintHost_RunUser(&c->user, &c->stop);
		while (c->user.exception == 33 && do_call(c));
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
	me = n;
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

/* for the test bench: where the first processor is now, more or less, and the code there */
uint32_t smp_where(uint8_t code[16])
{
	uint32_t pc = M68000_GetPC();
	const uint8_t *p = pc >= 0x01000000 && pc < 0x01000000 + ConfigureParams.Memory.TTRamSize_KB * 1024u - 16 ? STMemory_STAddrToPointer(pc) : NULL;

	memset(code, 0, 16);
	if (p)
		memcpy(code, p, 16);
	return pc;
}
