/*
 * thrsmp.c - threads of one program on several processors
 *
 * SpriNT. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * thrsmp [n [seconds]]: up to n threads at once, THREAD_PARALLEL.  Each result has to be right,
 * and it has to be faster than with one.  The results are also in THRSMP.LOG.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mint/osbind.h>
#include <mint/mintbind.h>
#include "sprthrd.h"

#define MOST 16
#define STACK 4096
#ifndef THREAD_PARALLEL
#define THREAD_PARALLEL 2
#endif

static FILE *log_file;
static int bad;

static void say(int ok, const char *fmt, ...)
{
    char s[200];
    va_list ap;

    va_start(ap, fmt);
    vsprintf(s, fmt, ap);
    va_end(ap);
    printf("%s %s\n", ok ? "ok  " : "FAIL", s);
    fflush(stdout);
    if (log_file)
    {
        fprintf(log_file, "%s %s\r\n", ok ? "ok  " : "FAIL", s);
        fflush(log_file);
    }
    bad += !ok;
}

static long hz200(void)
{
    return *(volatile long *)0x4ba;
}

static long now(void)
{
    return Supexec(hz200);
}

static volatile unsigned long sink;     /* else the compiler leaves all of it out */

static unsigned long __attribute__((noinline)) burn(unsigned long x, long n)
{
    __asm__ volatile ("" : : : "memory");       /* not before or after now() */
    while (n-- > 0)
        x = x * 1103515245UL + 12345;
    return x;
}

/* ---- */

static long rounds;
static unsigned long result[MOST];

static long worker(void *arg)
{
    result[(long)arg] = burn((long)arg, rounds);
    return 7;
}

static thr_mutex lock;
static volatile long pair[2], counter;
static volatile long atom;
static volatile short atom_w;

static long add_locked(void *arg)
{
    long i, wrong = 0;

    for (i = 0; i < (long)arg; i++)
    {
        thr_lock(&lock);
        if (pair[0] != pair[1])
            wrong++;
        pair[0]++;
        counter++;
        pair[1]++;
        thr_unlock(&lock);
        if (!(i & 31))
            sink = burn(i, 200);
    }
    return wrong;
}

static long add_cas(void *arg)
{
    long i;

    for (i = 0; i < (long)arg; i++)
    {
        long was, n;
        short w, m;
        char no;

        do
        {
            was = atom;
            n = was + 1;
            __asm__ volatile ("cas.l %1,%3,%2\n\tsne %0" : "=d"(no), "+d"(was), "+m"(atom) : "d"(n) : "cc");
        }
        while (no);
        do
        {
            w = atom_w;
            m = w + 1;
            __asm__ volatile ("cas.w %1,%3,%2\n\tsne %0" : "=d"(no), "+d"(w), "+m"(atom_w) : "d"(m) : "cc");
        }
        while (no);
    }
    return 0;
}

/* a queue: every number has to come out once */
static thr_sem items, room;
static thr_mutex qlock;
static volatile long queue[8], qin, qout;
static long each = 1500;

static long producer(void *arg)
{
    long i;

    for (i = 1; i <= each; i++)
    {
        thr_take(&room, THR_FOREVER);
        thr_lock(&qlock);
        queue[qin++ & 7] = i;
        thr_unlock(&qlock);
        thr_post(&items);
        sink = burn(i, 300);
    }
    return (long)arg;
}

static long consumer(void *arg)
{
    long i, sum = 0;

    (void)arg;
    for (i = 0; i < each; i++)
    {
        thr_take(&items, THR_FOREVER);
        thr_lock(&qlock);
        sum += queue[qout++ & 7];
        thr_unlock(&qlock);
        thr_post(&room);
        sink = burn(i, 300);
    }
    return sum;
}

/* starts n of them and waits; the sum of what they return */
static long all(long (*f)(void *), long arg, int numbered, int n)
{
    long t[MOST], v, sum = 0;
    int i;

    for (i = 0; i < n; i++)
        t[i] = spr_thread(f, (void *)(numbered ? i : arg), NULL, STACK, THREAD_PARALLEL);
    for (i = 0; i < n; i++)
    {
        if (t[i] < 0 || spr_thread_join((short)t[i], &v, THR_FOREVER))
            say(0, "thread %d: %ld", i, t[i]);
        sum += v;
    }
    return sum;
}

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 4, i, k, ok;
    long t, one = 0, locked = 20000, cas = 50000, end = argc > 2 ? atol(argv[2]) * 200 : 0, start, times = 0;

    if (argc < 2 && (log_file = fopen("THRSMP.ARG", "r")) != NULL)
    {
        fscanf(log_file, "%d %ld", &n, &end);       /* the same, for one that is started without */
        end *= 200;
        fclose(log_file);
    }
    log_file = fopen("THRSMP.LOG", "wb");
    if (n < 1 || n > MOST)
        n = 4;
    /* about half a second of work */
    for (rounds = 20000; ; rounds *= 2)
    {
        t = now();
        sink = burn(1, rounds);
        t = now() - t;
        if (t >= 60)
            break;
    }
    start = now();
    do
    {
        for (k = 1; k <= n; k *= 2)
        {
            memset(result, 0, sizeof(result));
            t = now();
            all(worker, 0, 1, k);
            t = now() - t;
            if (k == 1)
                one = t;
            for (ok = 1, i = 0; i < k; i++)
                ok &= result[i] == burn(i, rounds);
            say(ok, "%2d threads, each the same work: %4ld ms, %ld.%ld times as fast as one after the other", k, t * 5,
                k * one / t, k * one * 10 / t % 10);
        }
        pair[0] = pair[1] = counter = 0;
        t = now();
        i = all(add_locked, locked, 0, n);
        t = now() - t;
        say(!i && counter == locked * n && pair[0] == counter && pair[1] == counter,
            "a lock: %ld of %ld, %d times two in there, %ld ms", counter, locked * n, i, t * 5);
        if (t < 200)                        /* they have to meet: about a second */
            locked = t < 20 ? locked * 8 : locked * 2;
        atom = atom_w = 0;
        t = now();
        all(add_cas, cas, 0, n);
        t = now() - t;
        say(atom == cas * n && atom_w == (short)(cas * n), "CAS: %ld of %ld, %d of %d, %ld ms", atom, cas * n,
            atom_w, (short)(cas * n), t * 5);
        if (t < 200)
            cas = t < 20 ? cas * 8 : cas * 2;
        {
            long p[8], v, sum = 0;
            int m = n / 2 < 1 ? 1 : n / 2 > 4 ? 4 : n / 2;

            memset(&items, 0, sizeof(items));
            memset(&room, 0, sizeof(room));
            qin = qout = 0;
            for (i = 0; i < 8; i++)
                thr_post(&room);
            t = now();
            for (i = 0; i < m; i++)
            {
                p[2 * i] = spr_thread(producer, 0, NULL, STACK, THREAD_PARALLEL);
                p[2 * i + 1] = spr_thread(consumer, 0, NULL, STACK, THREAD_PARALLEL);
            }
            for (i = 0; i < 2 * m; i++)
            {
                v = 0;
                spr_thread_join((short)p[i], &v, THR_FOREVER);
                sum += v;
            }
            t = now() - t;
            say(sum == m * (each * (each + 1) / 2), "a queue, %d + %d: %ld of %ld, %ld ms", m, m, sum, m * (each * (each + 1) / 2), t * 5);
            if (t < 100 && each < 30000)
                each *= 2;
        }
        times++;
    }
    while (now() - start < end && !bad);
    say(!bad, "%ld times, %d wrong", times, bad);
    if (log_file)
        fclose(log_file);
    return bad;
}
