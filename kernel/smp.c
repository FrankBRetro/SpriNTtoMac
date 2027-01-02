/*
 * SpriNT - Sprint is Not TOS
 * Copyright (C) 2026 Francis C Bullen
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

/*
 * smp.c - several processors, on SpriNTtoMac.
 *
 * The first processor runs this kernel and all that is supervisor mode: the TOS,
 * the VDI, an AES, drivers and interrupts.  The others can only run a program in
 * user mode.  A program that computes is sent to one of them (smp_away()).  When
 * it makes a system call or gets an exception, or when a signal is there for it,
 * it comes back, and the first processor goes on with it as if nothing had been.
 * So only one processor is ever in the kernel, and the rest of it does not know:
 * a program that is away sleeps, with ->away set.
 *
 * Two programs in user mode at the same time are nothing new for them: the clock
 * interrupt may switch between them after any instruction.  It is only new
 * for those that share memory (threads made with Pexec 4 and 104, Pvfork, Pfork,
 * U:\SHM): "addq.w #1,x" is no longer one step.  They all stay here.  Threads made with
 * spr_thread() may go if the program has said THREAD_PARALLEL: TAS and CAS are one
 * step on this machine for all processors, and a barrier (engine: sprint_tas()).
 *
 * On any other machine there is no such feature and smp_others stays 0.
 */

#include "sprint.h"
#include "shared.h"

#define NF_COUNT 64             /* the others; they stand still after this */
#define NF_RUN   65             /* (cpu, frame) go on with the program there */
#define NF_STOP  66             /* (cpu) it comes back at once */
#define NF_GET   67             /* (cpu, frame) take it back.  The exception, 0: none */
#define NF_STATE 68             /* (cpu) */
#define NF_SHARE 71             /* (table) shared.h: they do some calls themselves; 0: none */
#define NF_NEWS  72             /* a FIFO that has changed, +1: there is space.  Or 0 */
#define NF_DID   73             /* (cpu, 0) how much of an Fwrite is done, (cpu, 1) from where */
#define NF_AHEAD 74             /* (DTA, ahead) what comes next in this search */
#define NF_SLEEPS 75            /* (channel, process) the first from there on that sleeps on it */
#define NF_BACK  76             /* (ahead, n) this one and those that follow were not used */
#define NF_CODE  77             /* (address, length) code may have changed there: no others need look */
#define NF_CLEAR 78             /* (address, length) zeros.  1: done */
#define NF_FILES 79             /* (what, arguments) shared.h */
#define NF_SPAN  70             /* us that the one that was taken back last has been at work */
#define RUNNING  1
#define DONE     2

#define VEC_CPU  (*(void (**)(void))0x138)      /* GPIP6 of the MFP */
#define MFP(r)   (*(volatile uchar *)(0xfffffa00L + (r)))
#define BIT6     0x40

#define BURNS    2              /* ticks without a system call: it computes */
#define WORTH    30             /* us in user mode that pay for the way there and back */
#define TURN     20             /* ticks, if others are waiting for a processor */

#define NF_RUNNING 37
#define NF_GUARD  80             /* (table) mem_guard(): where the pieces of memory are.  1: somebody looks at them */
#define NF_WORKED 98            /* (0...) ticks that this processor has drawn for programs, on the Mac */
#define NF_ON    99             /* (bits) those that are on: only they draw */
#define NF_HIGH  49              /* (0 or 1) memory beyond 2 GB, that the ROM does not know: where, how much */
long nf_feature;                /* the native feature SPRINTTOMAC, or 0 */
short smp_others;               /* how many there are ... */
short smp_shares;               /* they do some system calls themselves */
short smp_use;                  /* ... and may be used */
static struct cpu {
    struct proc *p;             /* what runs there */
    struct proc *next;          /* who gets it next, until ... */
    ulong until;
    ulong since;
    ulong ticks;
    short off;                  /* the user has switched it off */
    ulong idle;                 /* smp_info() */
} cpu[SMP_MOST];
ulong cpu0_user, cpu0_sys;

extern void smp_entry(void);
long nf_ask(const char *name);

/* An illegal instruction on every real machine, so catch that.  Before any
 * vectors of ours are set. */
__asm__ (
    ".globl _nf_ask\n"
    "_nf_ask:\n\t"
    "move.l  4(sp),d1\n\t"
    "movem.l d2/a2,-(sp)\n\t"
    "move.l  0x10.w,a2\n\t"
    "move.w  sr,d2\n\t"
    "or.w    #0x0700,sr\n\t"
    "move.l  #1f,0x10.w\n\t"
    "move.l  sp,a1\n\t"
    "moveq   #0,d0\n\t"
    "move.l  d1,-(sp)\n\t"
    "clr.l   -(sp)\n\t"
    ".short  0x7300\n"
    "1:\tmove.l  a1,sp\n\t"
    "move.l  a2,0x10.w\n\t"
    "move.w  d2,sr\n\t"
    "movem.l (sp)+,d2/a2\n\t"
    "rts"
);

/* for programs, as ARAnyM has it: what the cookie __NF points to */
long nf_id(const char *name);
long nf_call(long id, ...);
__asm__ (
    ".globl _nf_id\n"
    "_nf_id:\n\t"
    ".short  0x7300\n\t"
    "rts\n"
    ".globl _nf_call\n"
    "_nf_call:\n\t"
    ".short  0x7301\n\t"
    "rts"
);
static struct {
    ulong magic;
    long (*id)(const char *name);
    long (*call)(long id, ...);
} natfeats = { 0x20021021UL, nf_id, nf_call };

long nf(short op, long a, long b)
{
    register long r __asm__("d0");

    __asm__ volatile (
        "move.l %3,-(%%sp)\n\t"
        "move.l %2,-(%%sp)\n\t"
        "move.l %1,-(%%sp)\n\t"
        "clr.l -(%%sp)\n\t"
        ".short 0x7301\n\t"
        "lea 16(%%sp),%%sp"
        : "=d"(r) : "r"(nf_feature + op), "r"(a), "r"(b) : "d1", "a0", "a1", "memory", "cc");
    return r;
}

void smp_init(void)
{
    ushort sr;

    nf_feature = nf_ask("SPRINTTOMAC");
    if (!nf_feature)
        return;
    cookie_set(0x5F5F4E46UL /* __NF */, (ulong)&natfeats);
    /* who is running? For the windows that are layers there (host/layer.c) */
    nf(NF_RUNNING, (long)&curproc, (long)&((struct proc *)0)->tgid);
    nf(NF_GUARD, (long)mem_guard(), 0);
    sysconf_maxproc = MACPROC;
    if (nf(NF_HIGH, 0, 0))
        m_addalt(nf(NF_HIGH, 0, 0), nf(NF_HIGH, 1, 0));
    smp_others = nf(NF_COUNT, 0, 0);
    if (smp_others > SMP_MOST)
        smp_others = SMP_MOST;
    smp_use = smp_others;
    if (!smp_others)
        return;
    sr = spl7();
    VEC_CPU = smp_entry;
    MFP(0x07) |= BIT6;                  /* IERA */
    MFP(0x13) |= BIT6;                  /* IMRA */
    spl(sr);
    nf(NF_ON, smp_set(-1, 0), 0);
    smp_share(1);
}

#define AT(s, m)  ((long)&((struct s *)0)->m)
/* May they do system calls themselves?  0: all calls come here, under the one lock */
void smp_share(short on)
{
    static long t[SH_MOST];

    if (!smp_others)
        return;
    t[SH_CURPROC] = (long)&curproc;
    t[SH_DEBUG] = (long)&debug_level;
    t[SH_TK] = AT(proc, tk);
    t[SH_TGID] = AT(proc, tgid);
    t[SH_LEADER] = AT(proc, leader);
    t[SH_PPID] = AT(proc, ppid);
    t[SH_PGRP] = AT(proc, pgrp);
    t[SH_UID] = AT(proc, uid);
    t[SH_GID] = AT(proc, gid);
    t[SH_EUID] = AT(proc, euid);
    t[SH_EGID] = AT(proc, egid);
    t[SH_SIGMASK] = AT(proc, sigmask);
    t[SH_USERS] = AT(task, users);
    t[SH_FD] = AT(task, fd);
    t[SH_FDFLAGS] = AT(task, fdflags);
    t[SH_BASE] = AT(task, base);
    t[SH_CURDRV] = AT(task, curdrv);
    t[SH_UMASK] = AT(task, umask);
    t[SH_IO] = AT(task, io);
    t[SH_CWD] = AT(task, cwd);
    t[SH_NDRIVES] = NDRIVES;
    t[SH_PLAIN] = (long)&plain_drives;
    t[SH_PATHMAX] = PATH_MAX;
    t[SH_NAME] = AT(fdesc, name);
    t[SH_FIRST_FD] = MIN_HANDLE;
    t[SH_LAST_FD] = MAX_OPEN - 1;
    t[SH_OPS] = AT(fdesc, ops);
    t[SH_DATA] = AT(fdesc, data);
    t[SH_ROM] = AT(fdesc, rom);
    t[SH_FLAGS] = AT(fdesc, flags);
    t[SH_AHEAD] = AT(proc, ahead);
    t[SH_GNEXT] = AT(proc, gnext);
    t[SH_WCHAN] = AT(proc, wchan);
    t[SH_STATE] = AT(proc, state);
    t[SH_PNAME] = AT(proc, name);
    t[SH_NICE] = AT(proc, nice);
    t[SH_HOG] = AT(proc, hog);
    t[SH_AWAY] = AT(proc, away);
    t[SH_SIGPENDING] = AT(proc, sigpending);
    t[SH_LIST] = (long)&proclist;
    pipe_share(t);
    dir_share(t);
    smp_shares = nf(NF_SHARE, on ? (long)t : 0, SH_MOST);
}

/* Is all that p has its own? */
static short alone(struct proc *p)
{
    short i;

    if (p->tk->users > 1 && !p->tk->parallel)
        return 0;
    for (i = 0; i < p->tk->nmem; i++)
        if (p->tk->mem[i].reg->links > 1 || (p->tk->mem[i].reg->flags & M_FORKED))
            return 0;
    return 1;
}

/* a processor for p, or -1.  At spl7. */
static short find(struct proc *p)
{
    short i, r = -1;

    for (i = 0; i < smp_use; i++) {
        if (cpu[i].p || cpu[i].off)
            continue;
        if (cpu[i].next == p)
            return i;
        if (r < 0 && (!cpu[i].next || (long)(ticks - cpu[i].until) >= 0))
            r = i;
    }
    return r;
}

static short may_go(struct proc *p, struct tframe *tf)
{
    return smp_use && !(tf->sr & (SR_SUPER | SR_TRACE)) && p->pid && !p->tosvs &&
           !p->vfork_parent && !p->vfork_child && !p->sigpending;
}

/*
 * On the way back to user mode, with nothing left to do: go on elsewhere.
 * Returns 1 if it was away and stopped, so there may be something to do now.
 */
static short go(struct proc *p, struct tframe *tf)
{
    struct cpu *c;
    ushort sr = spl7();
    short n = find(p), vec;
    long r = 0;

    if (n < 0 || !alone(p)) {
        spl(sr);
        return 0;
    }
    c = &cpu[n];
    if (!nf(NF_RUN, n, (long)tf)) {
        smp_use = 0;                    /* something is wrong with them */
        spl(sr);
        return 0;
    }
    c->p = p;
    c->next = NULL;
    c->since = ticks;
    p->tk->switches++;
    p->away = n + 1;
    p->recall = 0;
    while (!r && !p->recall && nf(NF_STATE, n, 0) == RUNNING)
        r = sleep(c, S_WAIT);
    if (!nf(NF_STOP, n, 0))
        smp_use = 0;
    vec = nf(NF_GET, n, (long)tf);
    r = nf(NF_DID, n, 0);
    if (r) {
        p->did = r;
        p->didbuf = nf(NF_DID, n, 1);
    }
    p->away = 0;
    c->p = NULL;
    /* worth it?  Then again after this call */
    p->burns = (ticks - c->since) ? BURNS : 0;
    spl(sr);
    switch (vec) {
    case 0:                             /* stopped */
        if (p->recall)
            p->burns = 0;               /* its turn is over */
        return 1;
    case 2: case 3: case 5: case 6: case 7:
        exception_signal(vec, tf);
        return 1;
    }
    return 0;                           /* it does it again, here */
}

/*
 * Is it worth the way?  Most programs that have work make many calls, too: after one of
 * them comes a long computation, after another only the next call.  So each process
 * has a small table: how long was it in user mode, after a call from this place in the program?
 * A place that nobody knows is tried.  At spl7.
 */
static short *span_of(struct proc *p, ulong pc)
{
    p->where = (short)((pc >> 1) ^ (pc >> 5)) & 15;
    return &p->spans[p->where];
}

static void learn(struct proc *p, ulong us)
{
    short *s = &p->spans[p->where];

    *s = (*s + (us > 4000 ? 4000 : us < 1 ? 1 : (short)us) + 1) >> 1;     /* never 0 again */
}

static ulong clock192(void)
{
    ulong t = ticks * 192 + tick_gone();

    return t ? t : 1;
}

/* A system call begins, of whatever kind */
void smp_in(void)
{
    struct proc *p = curproc;
    ushort sr = spl7();

    if (p->out) {
        learn(p, (clock192() - p->out) * 26);
        p->out = 0;
    }
    spl(sr);
}

/* from kernel_exit() */
short smp_away(struct tframe *tf)
{
    struct proc *p = curproc;
    ushort sr;
    short r, way;

    if (tf->sr & SR_SUPER)
        return 0;
    if (p->out)                         /* Supexec() does not come through smp_in() */
        smp_in();
    sr = spl7();
    if (!may_go(p, tf)) {
        p->out = 0;
        spl(sr);
        return 0;
    }
    way = *span_of(p, tf->pc);
    way = (!way || way >= WORTH) && sched_waiting();
    if (p->burns < BURNS && !way) {
        p->burns = 0;
        p->out = clock192();
        spl(sr);
        return 0;
    }
    spl(sr);
    r = go(p, tf);
    if (!r)
        learn(p, nf(NF_SPAN, 0, 0));
    p->out = 0;
    return r;
}

/* From the clock interrupt, in a program in user mode: it has not made a system
 * call for a while. */
short smp_tick(struct tframe *tf)
{
    struct proc *p = curproc;

    if (++p->burns < BURNS || !may_go(p, tf))
        return 0;
    p->burns = BURNS;
    return find(p) >= 0;
}

/* The clock interrupt, always: who runs elsewhere?  And if there are more
 * programs that compute than processors, they take turns. */
void smp_clock(void)
{
    struct cpu *c, *old = NULL, *low = NULL;
    static ulong gave_way;
    struct proc *p;
    short i, r, least = 0;

    for (i = 0; i < smp_others; i++) {
        c = &cpu[i];
        if (!c->p) {
            if (i < smp_use && !c->off && !c->next)
                return;                 /* one is free */
            continue;
        }
        c->p->usrtime++;
        c->ticks++;
        if (!old || (long)(c->since - old->since) < 0)
            old = c;
        r = sched_rank(c->p);
        if (!low || r < least) {
            low = c;
            least = r;
        }
    }
    /* Somebody more urgent wants to compute, and all processors are taken: the least
     * urgent one comes back, and waits here until nobody else is there */
    if (low && !low->p->recall && ticks - gave_way >= 2) {
        for (p = proclist; p; p = p->gnext)
            if (p->state == S_READY && p != curproc && ticks - p->ready_at >= 2 && sched_rank(p) > least &&
                (p->burns >= BURNS || p->spans[p->where & 15] >= WORTH)) {
                gave_way = ticks;
                smp_recall(low->p);
                return;
            }
    }
    if (!old || ticks - old->since < TURN || old->next)
        return;
    for (p = proclist; p; p = p->gnext)
        if (p->state == S_READY && p->burns >= BURNS && ticks - p->ready_at >= TURN / 2)
            break;
    if (!p)
        return;
    old->next = p;
    old->until = ticks + 2 * TURN;
    smp_recall(old->p);
}

/* Processor n (from 0) gets no programs any more, or gets some again; the one that
 * it has comes back.  Returns those that are on, bit 0: the first one, ours. */
long smp_set(short n, short on)
{
    long r = 1;
    short i;
    ushort sr = spl7();

    if (n >= 0 && n < smp_others) {
        cpu[n].off = !on;
        if (!on) {
            cpu[n].next = NULL;
            if (cpu[n].p)
                smp_recall(cpu[n].p);
        }
    }
    for (i = 0; i < smp_use; i++)
        if (!cpu[i].off)
            r |= 2L << i;
    if (nf_feature && n >= 0)
        nf(NF_ON, r, 0);
    spl(sr);
    return r;
}

short smp_count(void)
{
    ulong on = smp_set(-1, 0);
    short n = 0;

    for (; on; on >>= 1)
        n += on & 1;
    return n;
}

void smp_recall(struct proc *p)
{
    if (!p->away)
        return;
    p->recall = 1;
    wakeup_proc(p);
}

/* somebody else gets a part of memory that a program has which is away */
void smp_shared(struct mregion *r)
{
    short i, k;
    struct proc *p;

    for (i = 0; i < smp_others; i++) {
        p = cpu[i].p;
        for (k = 0; p && k < p->tk->nmem; k++)
            if (p->tk->mem[k].reg == r) {
                nf(NF_STOP, i, 0);
                smp_recall(p);
                break;
            }
    }
}

/* Code may have changed, but only there */
void code_changed(ulong a, ulong n)
{
    if (!nf_feature)
        icache_flush();
    else if (n)
        nf(NF_CODE, a, n);
}

/* Files and folders of the Mac, without the TOS.  0: it does not know, go the old way */
long files(short what, long a, long b, long c)
{
    long arg[3];

    if (!smp_shares)
        return 0;
    arg[0] = a;
    arg[1] = b;
    arg[2] = c;
    return nf(NF_FILES, what, (long)arg);
}

/* The Mac's own memset() */
short smp_clear(void *p, ulong n)
{
    return (ulong)p >= 0x1000000UL && nf_feature && nf(NF_CLEAR, (long)p, n);
}

void smp_ahead(uchar *dta, struct ahead *a)
{
    a->at = a->have = 0;
    if (smp_shares)
        a->have = nf(NF_AHEAD, (long)dta, (long)a);
}

/* another search begins; this one may go on later */
void smp_giveback(struct ahead *a)
{
    if (a->at < (a->have & 255))
        nf(NF_BACK, (long)a, a->at);
    a->at = a->have = 0;
}

struct proc *smp_sleeps(void *chan, struct proc *p)
{
    return (struct proc *)nf(NF_SLEEPS, (long)chan, (long)p);
}

/* the interrupt: a program has come back */
void smp_done(struct tframe *tf)
{
    ulong news;
    short i;

    MFP(0x0f) = (uchar)~BIT6;           /* ISRA */
    nv_news();
    while ((news = nf(NF_NEWS, 0, 0)) != 0)
        pipe_changed(news & ~1UL, news & 1);
    for (i = 0; i < smp_others; i++)
        if (cpu[i].p && nf(NF_STATE, i, 0) == DONE)
            wakeup_proc(cpu[i].p);
    preempt_check(tf);
}

/* U:\KERN\cpus: for each what a program, the system and nobody had, in ticks */
short smp_info(short i, ulong *user, ulong *sys, ulong *idle)
{
    extern ulong idle_ticks;

    if (i > smp_others)
        return 0;
    *user = i ? cpu[i - 1].ticks : cpu0_user;
    *sys = i ? 0 : cpu0_sys;
    *idle = i ? ticks - cpu[i - 1].ticks : idle_ticks;
    if (i) {                            /* SprGL draws with all of them, too */
        ulong drawn = nf(NF_WORKED, i, 0) + nv_work(i);

        *user += drawn;
        *idle = *user < ticks ? ticks - *user : 0;
        if (*idle < cpu[i - 1].idle)    /* it did both at once: time does not go back */
            *idle = cpu[i - 1].idle;
        cpu[i - 1].idle = *idle;
    }
    return 1;
}

/*
 * Shutdown(), as MiNT has it: 0: off, 1: start again, 2: that, and cold.  Only an
 * emulator can do that (native feature NF_SHUTDOWN).  A file system that keeps
 * changes for a while writes them when nothing has changed for two seconds, and
 * marks itself clean then (ext2/README.md): nobody must be there to go on.
 */
long s_hutdown(long how)
{
    static short chan;
    struct proc *p;
    long id = nf_ask("NF_SHUTDOWN");

    if (id <= 0)
        return EINVFN;
    if (how < 0 || how > 2)
        return ERANGE;
    if (curproc->euid)
        return EACCDN;
    for (p = proclist; p; p = p->gnext)
        if (p->pid > 0 && p != curproc && p->state != S_ZOMBIE)
            post_sig(p, SIGTERM);
    sleep_timeout(&chan, 100);
    if (xfs_any())
        sleep_timeout(&chan, 700);
    nf_call(id + how);
    for (;;)                            /* it takes the emulator a moment */
        sleep_timeout(&chan, 200);
}
