/*
 * filtest.c - files on the Mac's folders, from several processes at once: SpriNTtoMac's
 * processors read, write and seek without the kernel (host/smp.c, file_call()).
 * Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING
 *   FILTEST [processes] [rounds]
 */
#include <osbind.h>
#include <mintbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef PROCS
#define PROCS 6
#define ROUNDS 5
#endif
#define SIZE 70000L
static unsigned char a[SIZE], b[9000];

static unsigned long seed;
static unsigned long rnd(unsigned long n) { seed = seed * 1103515245UL + 12345; return (seed >> 8) % n; }
static unsigned char at(long i, int k) { return (unsigned char)(i * 7 + (i >> 8) * 13 + k * 31); }

static int one(int k, int rounds)
{
    char name[40];
    long i, l, n, pos, bad = 0;
    int h, r;

    seed = k * 77 + 5;
    sprintf(name, "C:\\FILT%d.TMP", k);
    for (r = 0; r < rounds; r++)
    {
        h = Fcreate(name, 0);
        if (h < 0) { printf("%d: Fcreate %d\r\n", k, h); return 1; }
        for (i = 0; i < SIZE; i += n)
        {
            n = 1 + rnd(4097);
            if (n > SIZE - i) n = SIZE - i;
            for (l = 0; l < n; l++) b[l] = at(i + l, k);
            if ((l = Fwrite(h, n, b)) != n) { printf("%d: Fwrite %ld of %ld\r\n", k, l, n); bad++; break; }
        }
        for (i = 0; i < 300; i++)
        {
            pos = rnd(SIZE);
            n = 1 + rnd(5000);
            switch (rnd(3))
            {
            case 0: l = Fseek(pos, h, 0); break;
            case 1: l = Fseek(0L, h, 1); l = Fseek(pos - l, h, 1); break;
            default: l = Fseek(pos - SIZE, h, 2);
            }
            if (l != pos) { printf("%d: Fseek %ld for %ld\r\n", k, l, pos); bad++; }
            l = Fread(h, n, b);
            if (l != (n > SIZE - pos ? SIZE - pos : n)) { printf("%d: Fread %ld at %ld\r\n", k, l, pos); bad++; }
            for (n = 0; n < l; n++)
                if (b[n] != at(pos + n, k)) { printf("%d: wrong at %ld\r\n", k, pos + n); bad++; break; }
            if (bad > 5) break;
        }
        if (Fseek(SIZE + 1, h, 0) >= 0) { printf("%d: Fseek beyond the end\r\n", k); bad++; }
        if (Fseek(0L, h, 2) != SIZE || Fread(h, 10L, b) != 0) { printf("%d: the end\r\n", k); bad++; }
        Fclose(h);
        h = Fopen(name, 0);
        if (Fread(h, SIZE + 100, a) != SIZE) bad++;     /* (over the end of a[]: there is less) */
        for (i = 0; i < SIZE; i++) if (a[i] != at(i, k)) { bad++; printf("%d: again, wrong at %ld\r\n", k, i); break; }
        if (Fwrite(h, 1L, a) >= 0) { printf("%d: wrote to one that is only for reading\r\n", k); bad++; }
        Fclose(h);
        if (bad) break;
    }
    Fdelete(name);
    return bad ? 1 : 0;
}

int main(int argc, char **argv)
{
    static char self[] = "C:\\FILTEST.TOS", tail[40];
    int n = argc > 1 ? atoi(argv[1]) : PROCS, rounds = argc > 2 ? atoi(argv[2]) : ROUNDS, i, h, bad = 0;
    long r, t, total = 0, blocks = 0;
    FILE *f;

    if (argc > 3 && !strcmp(argv[1], "one"))
        return one(atoi(argv[2]), atoi(argv[3]));
    if (argc > 2 && !strcmp(argv[1], "sum"))            /* the handle comes from the parent */
    {
        h = atoi(argv[2]);
        while ((r = Fread(h, 512L, b)) > 0)
        {
            for (i = 1; i < r; i++) if (b[i] != b[0]) return 255;       /* each block is one's own, and whole */
            blocks++;
        }
        sprintf(tail, "C:\\FILS%d.TMP", atoi(argv[3]));
        h = Fcreate(tail, 0); Fwrite(h, 4L, &blocks); Fclose(h);
        return 0;
    }
    t = Tgettime(); (void)t;
    t = clock();
    for (i = 1; i <= n; i++)
    {
        sprintf(tail + 1, "one %d %d", i, rounds); tail[0] = strlen(tail + 1);
        if ((r = Pexec(100, self, tail, 0L)) < 0) printf("Pexec %ld\r\n", r), bad++;
    }
    for (i = 1; i <= n; i++) { r = Pwaitpid(-1, 0, 0L); if (r & 0xffff) bad++; }
    printf("own files: %s, %ld ms\r\n", bad ? "FAILED" : "ok", (clock() - t) * 1000 / CLOCKS_PER_SEC);

    h = Fcreate("C:\\FILSUM.TMP", 0);
    for (r = 0; r < 20000; r++) { memset(b, r & 255, 512); if (Fwrite(h, 512L, b) != 512) bad++; }
    Fclose(h);
    h = Fopen("C:\\FILSUM.TMP", 0);
    t = clock();
    for (i = 1; i <= n; i++)
    {
        sprintf(tail + 1, "sum %d %d", h, i); tail[0] = strlen(tail + 1);
        Pexec(100, self, tail, 0L);
    }
    for (i = 1; i <= n; i++) { r = Pwaitpid(-1, 0, 0L); if (r & 0xffff) bad++, printf("a mixed block\r\n"); }
    t = clock() - t;
    Fclose(h);
    for (i = 1; i <= n; i++)
    {
        sprintf(tail, "C:\\FILS%d.TMP", i);
        blocks = 0; h = Fopen(tail, 0); if (h >= 0) { Fread(h, 4L, &blocks); Fclose(h); Fdelete(tail); }
        total += blocks;
        printf(" %ld", blocks);
    }
    if (total != 20000) bad++;
    printf("\r\none file for all: %ld blocks of 20000, %ld ms\r\n", total, t * 1000 / CLOCKS_PER_SEC);
    Fdelete("C:\\FILSUM.TMP");
    printf(bad ? "FILTEST: %d FAILED\r\n" : "FILTEST: DONE\r\n", bad);
    f = fopen("C:\\FILTEST.LOG", "a");
    if (f) { fprintf(f, "FILTEST bad=%d, own+shared blocks=%ld, shared %ld ms\n", bad, total, t * 1000 / CLOCKS_PER_SEC); fclose(f); }
    return bad;
}
