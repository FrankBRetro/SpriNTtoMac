/*
 * crew.c - see crew.h
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdio.h>
#include "crew.h"
#include "sprthrd.h"

#define MOST  32
#define STACK 16384
#ifndef THREAD_PARALLEL
#define THREAD_PARALLEL 2
#endif

static thr_mutex lock;
static volatile long job;               /* another number: there is work */
static volatile long left;              /* pieces that are not done yet */
static volatile int next, pieces;       /* under the lock, and what to do: */
static void (*volatile what)(int i, void *p);
static void *volatile with;
static int members, asked;


/* takes pieces until there are no more.  All that is under the lock belongs to one job: that is
 * not over before its last piece is done, so somebody who comes late finds nothing or a new one */
static void take(void)
{
    void (*f)(int i, void *p);
    void *p;
    int i;

    for (;;)
    {
        long was, n;
        char no;

        thr_lock(&lock);
        i = next < pieces ? next++ : -1;
        f = what;
        p = with;
        thr_unlock(&lock);
        if (i < 0)
            return;
        f(i, p);
        do
        {
            was = left;
            n = was - 1;
            __asm__ volatile ("cas.l %1,%3,%2\n\tsne %0" : "=d"(no), "+d"(was), "+m"(left) : "d"(n) : "cc", "memory");
        }
        while (no);
        if (n == 0)
            spr_wakeup(&left, 1);
    }
}


static long member(void *arg)
{
    long seen = 0;

    (void)arg;
    for (;;)
    {
        while (job == seen)
            spr_wait(&job, seen, THR_FOREVER);
        seen = job;
        take();
    }
    return 0;
}


/* one line for each processor in U:\KERN\CPUS; those that are off have a line, too: they do no harm */
static int processors(void)
{
    FILE *f = fopen("U:\\KERN\\cpus", "r");
    char s[120];
    int n = 0;

    while (f && fgets(s, sizeof(s), f))
        n += s[0] == 'c';                      /* cpu0 12 3 456 */
    if (f)
        fclose(f);

    return n < 1 ? 1 : n > MOST ? MOST : n;
}


int crew_size(void)
{
    int n;

    if (!asked)
    {
        asked = 1;
        n = thr_there() ? processors() : 1;
        for (members = 1; members < n; members++)
            if (spr_thread(member, 0, NULL, STACK, THREAD_PARALLEL | THREAD_DETACHED) < 0)
                break;
    }

    return members;
}


void crew_do(int n, void (*f)(int i, void *p), void *p)
{
    long l;
    int i;

    if (n <= 0)
        return;
    if (crew_size() < 2 || n < 2)
    {
        for (i = 0; i < n; i++)
            f(i, p);
        return;
    }
    thr_lock(&lock);
    what = f;
    with = p;
    left = n;
    next = 0;
    pieces = n;
    thr_unlock(&lock);
    job++;
    spr_wakeup(&job, n - 1 < members - 1 ? n - 1 : members - 1);
    take();
    while ((l = left) != 0)
        spr_wait(&left, l, THR_FOREVER);
}
