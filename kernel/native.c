/*
 * SpriNT - Sprint is Not TOS
 * Copyright (C) 2027 Francis C Bullen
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
 * native.c - U:\DEV\NATIVE: programs for the computer's own processor
 *
 * The program that SpriNT knows is a small one for the 68030, the stub (native/stub.c).  It
 * opens this and gives us the image, which the computer starts as a process of its own; then
 * it asks with NATIVENEXT for the next letter with system calls, does them, and asks again.
 * While the other one works, the stub sleeps here.  Whatever ends the stub closes the handle, and
 * that ends the other one: so kill, Control-C and TaskMan need to know nothing about it.
 */

#include "sprint.h"

#define NF_NATIVE 120
#define NATIVES   32

#define NATIVETHERE  (('N' << 8) | 0)   /* system << 8 | processor */
#define NATIVESTART  (('N' << 8) | 1)   /* long image, length, mailbox, its length, arguments */
#define NATIVENEXT   (('N' << 8) | 2)   /* the last letter is done; 1: a new one, 2: it has ended */
#define NATIVEWAIT   (('N' << 8) | 3)   /* the same, but it is not done (after a signal) */
#define NATIVEFILE   (('N' << 8) | 5)   /* as NATIVESTART, but image: the name of a file, and last: where in it */
#define NATIVESTATUS (('N' << 8) | 4)   /* 0 to 255: its result, 256 and more: + the signal */

enum { NV_THERE, NV_OPEN, NV_START, NV_WAIT, NV_ANSWER, NV_CLOSE, NV_STATUS, NV_NEWS, NV_TIME, NV_MAY, NV_FILE, NV_USE };

long nf(short op, long a, long b);
extern long nf_feature;

static char chan[NATIVES];
static struct proc *owner[NATIVES];     /* the stub */
static ushort rest[NATIVES];            /* ms that are not a tick yet */
static ulong mem[NATIVES];              /* KB */
static ulong work[32];                  /* ticks, as if each of the processors had had its part */
extern short smp_others;

static long nv(long code, long h, long a, long b, long c, long d, long e)
{
    long o[7];

    o[0] = code; o[1] = h;
    o[2] = a; o[3] = b; o[4] = c; o[5] = d; o[6] = e;
    return nf(NF_NATIVE, (long)o, 0);
}

long nv_may(const char *path)
{
    return nf_feature ? nv(NV_MAY, 0, (long)path, 0, 0, 0, 0) : 0;
}

static ushort open_ones;

/*
 * The timer, 5 times a second: the time that the other one has worked is the stub's, so ps and
 * TaskMan show it; and it is stopped when the stub is, and has its priority.
 */
void nv_tick(void)
{
    struct proc *p;
    ulong ms, n;
    short i, k, cpu, had[32];

    if (!open_ones || ticks % 40)
        return;
    kmemset(had, 0, sizeof(had));
    for (i = 0; i < NATIVES; i++)
        if ((p = owner[i]) != NULL) {
            ms = nv(NV_TIME, i, p->nice, p->state == S_STOP, (long)&mem[i], 0, 0) + rest[i];
            rest[i] = ms % 5;
            ms /= 5;
            p->usrtime += ms;
            /* nobody tells which processors those were: one after the other, none more than it can */
            for (cpu = i % (smp_others ? smp_others : 1), k = 0; ms && k < smp_others; k++, cpu = (cpu + 1) % smp_others) {
                n = ms > 40 - had[cpu] ? 40 - had[cpu] : ms;
                had[cpu] += n;
                work[cpu + 1] += n;
                ms -= n;
            }
        }
}

/* the interrupt of smp.c: who has a letter, or has ended? */
void nv_news(void)
{
    ulong n;
    short i;

    if (!open_ones)
        return;
    for (n = nv(NV_NEWS, 0, 0, 0, 0, 0, 0), i = 0; n; n >>= 1, i++)
        if (n & 1) {
            wakeup(&chan[i]);
            select_wake(NULL);
        }
}

ulong nv_work(short cpu)
{
    return cpu > 0 && cpu < 32 ? work[cpu] : 0;
}

static short nv_of(struct proc *p)
{
    short i;

    for (i = 0; open_ones && i < NATIVES; i++)
        if (owner[i] && owner[i]->tk == p->tk)
            return i;
    return -1;
}

ulong nv_mem(struct proc *p)
{
    short i = nv_of(p);

    return i < 0 ? 0 : mem[i];
}

short nv_use(struct proc *p, struct natuse *u)
{
    short i = nv_of(p);

    if (i < 0 || nv(NV_USE, i, (long)u, 0, 0, 0, 0))
        return 0;
    return (short)nv(NV_THERE, 0, 0, 0, 0, 0, 0);
}

short nv_chan_is(void *c)
{
    return (char *)c >= chan && (char *)c < chan + NATIVES;
}

static long next(long h)
{
    long r;

    for (;;) {
        ushort sr = spl7();             /* nothing can come before we sleep */

        r = nv(NV_WAIT, h, 0, 0, 0, 0, 0);
        if (!r)
            r = sleep(&chan[h], S_WAIT);
        else {
            spl(sr);
            return r;
        }
        spl(sr);
        if (r == EINTR)
            return EINTR;
    }
}

static long nv_ioctl(struct fdesc *f, short cmd, void *arg)
{
    long h = (long)f->data, *l = arg, r;

    switch (cmd) {
    case NATIVETHERE:
        return nv(NV_THERE, 0, 0, 0, 0, 0, 0);
    case NATIVESTART:
        r = nv(NV_START, h, l[0], l[1], l[2], l[3], l[4]);
        if (!r)
            owner[h] = curproc, rest[h] = 0, mem[h] = 0;
        return r;
    case NATIVEFILE:
        r = nv(NV_FILE, h, (long)l, 0, 0, 0, 0);
        if (!r)
            owner[h] = curproc, rest[h] = 0, mem[h] = 0;
        return r;
    case NATIVENEXT:
        nv(NV_ANSWER, h, 0, 0, 0, 0, 0);
        return next(h);
    case NATIVEWAIT:
        return next(h);
    case NATIVESTATUS:
        return nv(NV_STATUS, h, 0, 0, 0, 0, 0);
    }
    return EINVFN;
}

static long nv_none(struct fdesc *f, char *buf, long n)          { return EACCDN; }
static long nv_nowhere(struct fdesc *f, const char *buf, long n) { return EACCDN; }
static long nv_lseek(struct fdesc *f, long where, short how)     { return EACCDN; }

static long nv_close(struct fdesc *f, short pid)
{
    struct proc *p = owner[(long)f->data];

    if (p && (f->links <= 0 || p->pid == pid))
        owner[(long)f->data] = NULL;
    if (f->links <= 0) {
        nv(NV_CLOSE, (long)f->data, 0, 0, 0, 0, 0);
        open_ones--;
    }
    return E_OK;
}

static long nv_select(struct fdesc *f, short mode)
{
    return !mode && nv(NV_WAIT, (long)f->data, 0, 0, 0, 0, 0) > 0;
}

static struct devops nv_ops = {
    "native", nv_none, nv_nowhere, nv_lseek, nv_ioctl, nv_close, nv_select, NULL, 0
};

long nv_dev_open(struct fdesc **out)
{
    struct fdesc *f;
    long h;

    if (!nf_feature || nv(NV_THERE, 0, 0, 0, 0, 0, 0) <= 0)
        return EFILNF;
    h = nv(NV_OPEN, 0, 0, 0, 0, 0, 0);
    if (h < 0)
        return h;
    f = fdesc_new(&nv_ops, O_RDWR);
    if (!f) {
        nv(NV_CLOSE, h, 0, 0, 0, 0, 0);
        return ENSMEM;
    }
    f->data = (void *)h;
    open_ones++;
    *out = f;
    return E_OK;
}
