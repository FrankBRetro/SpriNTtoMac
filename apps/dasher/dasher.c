/*
 * dasher.c - Dasher: everything that SpriNT does, at a glance, in a workspace of its own
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 *
 * Where the numbers come from: SpriNT's spr_list() (GEMDOS 0x1fe: processors, processes and
 * threads), U:\KERN, and the Mac's side of SpriNTtoMac, native features 104 (GPU) and 105 (files,
 * network, system calls).  Drawn with sprshape.h, with all pixels of the display.
 */
#include <gem.h>
#include <osbind.h>
#include <mintbind.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../sprshape/sprshape.h"

/* ---- colours: tested for people who see colours differently, on this background ---- */

#define C_PAGE      0x0c1016L
#define C_CARD      0x141a22L
#define C_EDGE      0x252d38L
#define C_GRID      0x232b36L
#define C_TRACK     0x1d2a3aL           /* what a meter still has room for */
#define C_BLUE      0x338cedL           /* the first of what is compared, always; then */
#define C_ORANGE    0xe76624L
#define C_AQUA      0x00a888L
#define C_WARN      0xfbb315L
#define C_BAD       0xdc3c3dL
#define C_CHOSEN    0x1c3350L

enum { P_TEXT = 20, P_SOFT, P_FAINT, P_WARN, P_DARK };

/* ---- the kernel and the Mac ---- */

#define CPUS    32
#define MOST    600
#define PAST    121                     /* measurements in a graph: two a second, one minute */
#define TICK    500

typedef struct { unsigned long user, sys, idle; } CPUTIME;
typedef struct
{
    short pid, tgid, ppid;
    char state, cpu;
    unsigned long user, sys, mem;
    char name[16];
    short nice;
    short reserved[3];
} PLIST;
typedef struct { unsigned long us[3], now, zero; char name[28]; } GPU;

typedef struct
{
    short pid, tgid, nice, threads, space, cpu;
    char state, name[16];
    unsigned long time, mem;            /* ms, bytes */
    short place;                        /* before the others, if that is not 0 */
    short busy;                         /* thousandths of one processor */
} ROW;

long nf_id(const char *name);
long nf_call(long what, ...);
__asm__(
    ".text\n"
    "       .globl  _nf_id, _nf_call\n"
    "_nf_id:\n"
    "       .word   0x7300\n"
    "       rts\n"
    "_nf_call:\n"
    "       .word   0x7301\n"
    "       rts\n"
);
static long nf;

static long find_nf(void)
{
    long *jar = *(long **)0x5a0L;

    for ( ; jar && jar[0]; jar += 2)
        if (jar[0] == 0x5f5f4e46L)      /* __NF */
            nf = nf_id("SPRINTTOMAC");

    return 0;
}


static long spr_list(short what, void *buf, short max)
{
    register long ret __asm__("d0");

    __asm__ volatile ("move.w %3,-(%%sp)\n\tmove.l %2,-(%%sp)\n\tmove.w %1,-(%%sp)\n\tmove.w #0x1fe,-(%%sp)\n\ttrap #1\n\tlea 10(%%sp),%%sp"
        : "=r"(ret) : "d"(what), "a"(buf), "d"(max) : "d1", "d2", "a0", "a1", "a2", "memory", "cc");

    return ret;
}


/* the past of one number: the newest is at 'at' */
typedef struct { long v[PAST]; } LINE;
static LINE user, kernel, gpu_all, net_in, net_out, disk_in, disk_out, calls, mem_used;
static short at, filled;

static PLIST list[MOST];
static ROW row[MOST], thread[MOST];
static struct { short pid; unsigned long time; } before[MOST];
static short rows, threads, befores, processes;
static short cpus, cpu_now[CPUS];
static short gpu_part[3];
static char gpu_name[28];
static long mem_total, mem_free;        /* KB */
static unsigned long usage[11], up_time;
static char load[3][8];
static short spaces;
static long space_of[MOST];             /* pid << 16 | workspace */
static short nspace;

static short aes_ws(short what, short n, void *p, void *q)
{
    return shel_write(0x57, what, n, p, q);
}


static short read_text(const char *name, char *to, short most)
{
    long h = Fopen(name, 0), n = 0;

    if (h >= 0)
    {
        n = Fread((short)h, most - 1, to);
        Fclose((short)h);
    }
    if (n < 0)
        n = 0;
    to[n] = '\0';

    return n;
}


static long after(const char *text, const char *word)
{
    const char *p = strstr(text, word);

    return p ? atol(p + strlen(word)) : 0;
}


/* in which workspace each program is: the AES knows it */
static void ask_spaces(void)
{
    static struct { long size; char text[4000]; } b;
    char cmd[24], *p;
    short n;

    nspace = 0;
    spaces = 0;
    for (n = 1; n <= 9; n++)
    {
        b.size = sizeof(b);
        sprintf(cmd, "IN %d PROGRAMS", n);
        if (aes_ws(20, 0, cmd, &b) != 0x100)
            continue;
        spaces++;
        for (p = (char *)&b; *p && (nspace < MOST); )
        {
            long id = strtol(p, &p, 10), pid = strtol(p, &p, 10);

            if (id >= 0)
                space_of[nspace++] = (pid << 16) | n;
            while (*p && (*p != '\n'))
                p++;
            while ((*p == '\n') || (*p == '\r'))
                p++;
        }
    }
}


static short by_use(const ROW *a, const ROW *b)
{
    if (a->place != b->place)
        return a->place > b->place;
    if (a->busy != b->busy)
        return a->busy < b->busy;
    if (a->time != b->time)
        return a->time < b->time;

    return a->pid > b->pid;
}


static void sort(ROW *r, short n)
{
    short gap, i, k;
    ROW t;

    for (gap = n / 2; gap > 0; gap /= 2)
        for (i = gap; i < n; i++)
        {
            t = r[i];
            for (k = i; (k >= gap) && by_use(&r[k - gap], &t); k -= gap)
                r[k] = r[k - gap];
            r[k] = t;
        }
}


static short order[MOST], ordered, keep_order;

static void ask_processes(unsigned long ms)
{
    static struct { short pid; unsigned long time; } next[MOST];
    long n = spr_list(1, list, MOST), i, k;

    n = n > MOST ? MOST : n;
    rows = threads = processes = 0;
    for (i = 0; i < n; i++)
    {
        const PLIST *p = &list[i];
        ROW r;

        memset(&r, 0, sizeof(r));
        r.pid = p->pid;
        r.tgid = p->tgid;
        r.nice = p->nice;
        r.cpu = p->cpu;
        r.state = p->state;
        memcpy(r.name, p->name, 15);
        r.time = p->user + p->sys;
        r.mem = p->mem;
        r.threads = 1;
        for (k = 0; (k < befores) && (before[k].pid != p->pid); k++)
            ;
        if ((k < befores) && (r.time >= before[k].time) && ms)
        {
            unsigned long d = (r.time - before[k].time) * 1000 / ms;

            r.busy = d > 1000 ? 1000 : d;
        }
        next[i].pid = p->pid;
        next[i].time = r.time;
        for (k = 0; k < nspace; k++)
            if ((short)(space_of[k] >> 16) == (p->tgid ? p->tgid : p->pid))
                r.space = (short)space_of[k];
        thread[threads++] = r;
        if (!p->tgid || (p->tgid == p->pid))
        {
            row[rows++] = r;
            processes++;
        }
    }
    /* a program with all its threads */
    for (i = 0; i < threads; i++)
        if (thread[i].tgid && (thread[i].tgid != thread[i].pid))
            for (k = 0; k < rows; k++)
                if (row[k].pid == thread[i].tgid)
                {
                    long sum = (long)row[k].busy + thread[i].busy;

                    row[k].threads++;
                    row[k].busy = sum > 9999 ? 9999 : sum;
                    row[k].time += thread[i].time;
                    if (thread[i].state == 'R')
                        row[k].state = 'R';
                    memcpy(thread[i].name, row[k].name, sizeof(thread[i].name));
                    break;
                }
    for (i = 0; i < n; i++)
    {
        before[i].pid = next[i].pid;
        before[i].time = next[i].time;
    }
    befores = n;
    /* the hand is on the list: then nothing moves away below it */
    if (keep_order)
    {
        for (i = 0; i < rows; i++)
        {
            for (k = 0; (k < ordered) && (order[k] != row[i].pid); k++)
                ;
            row[i].place = k;
        }
    }
    else
        for (i = 0; i < rows; i++)
            row[i].place = 0;
    sort(row, rows);
    for (ordered = 0; ordered < rows; ordered++)
        order[ordered] = row[ordered].pid;
    sort(thread, threads);
}


static unsigned long rate(unsigned long now, unsigned long was, unsigned long ms)
{
    return ms ? (now - was) * 1000 / ms : 0;
}


/* everything once more; twice a second */
static void measure(void)
{
    static CPUTIME old[CPUS];
    static GPU seen;
    static unsigned long was[11];
    static short round;
    CPUTIME now[CPUS];
    GPU g;
    char text[400], *p;
    unsigned long ms, u = 0, s = 0, all = 0;
    short i, k;

    nf_call(nf + 105, usage, 11L);
    ms = round ? usage[0] - was[0] : 0;
    at = (at + 1) % PAST;
    if (filled < PAST)
        filled++;

    cpus = spr_list(0, now, CPUS);
    if (cpus > CPUS)
        cpus = CPUS;
    for (i = 0; i < cpus; i++)
    {
        unsigned long du = now[i].user - old[i].user, ds = now[i].sys - old[i].sys, d = du + ds + now[i].idle - old[i].idle;

        cpu_now[i] = (round && d) ? (du + ds) * 1000 / d : 0;
        u += du;
        s += ds;
        all += d;
        old[i] = now[i];
    }
    user.v[at] = (round && all) ? u * 1000 / all : 0;
    kernel.v[at] = (round && all) ? s * 1000 / all : 0;

    memset(&g, 0, sizeof(g));
    if (nf_call(nf + 104, &g) == 1)
    {
        long d = g.now - seen.now, sum = 0;

        for (i = 0; i < 3; i++)
        {
            long v = (round && (d >= 1000)) ? (long)(g.us[i] - seen.us[i]) / (d / 1000) : 0;

            gpu_part[i] = v > 1000 ? 1000 : v < 0 ? 0 : v;
            sum += gpu_part[i];
        }
        gpu_all.v[at] = sum > 1000 ? 1000 : sum;
        memcpy(gpu_name, g.name, sizeof(gpu_name) - 1);
        seen = g;
    }

    net_in.v[at] = rate(usage[4], was[4], ms);
    net_out.v[at] = rate(usage[5], was[5], ms);
    disk_in.v[at] = rate(usage[1], was[1], ms);
    disk_out.v[at] = rate(usage[2], was[2], ms);
    calls.v[at] = rate(usage[8] + usage[9], was[8] + was[9], ms);
    memcpy(was, usage, sizeof(was));

    if (round % 4 == 0)
        ask_spaces();
    ask_processes(ms);

    read_text("U:\\KERN\\MEMINFO", text, sizeof(text));
    mem_total = after(text, "MemTotal:");
    mem_free = after(text, "MemFree:");
    mem_used.v[at] = mem_total - mem_free;
    read_text("U:\\KERN\\UPTIME", text, sizeof(text));
    up_time = atol(text);
    read_text("U:\\KERN\\LOADAVG", text, sizeof(text));
    for (p = text, i = 0; i < 3; i++)
    {
        while (*p == ' ')
            p++;
        for (k = 0; *p && (*p != ' ') && (k < 7); p++)
            load[i][k++] = *p;
        load[i][k] = '\0';
    }
    round = round == 32000 ? 4 : round + 1;
}

/* ---- text ---- */

static short vh, win = -1, face = 1;
static GRECT work;
static SHAPES s;

static void colour(short pen, long rgb)
{
    short c[3];

    c[0] = ((rgb >> 16) & 255) * 1000 / 255;
    c[1] = ((rgb >> 8) & 255) * 1000 / 255;
    c[2] = (rgb & 255) * 1000 / 255;
    vs_color(vh, pen, c);
}


static void fonts(void)
{
    char name[40];
    short i, n, font, worth, most = 0, d;

    vst_alignment(vh, 0, 5, &d, &d);
    vswr_mode(vh, MD_TRANS);
    if (!vq_gdos())
        return;
    n = vst_load_fonts(vh, 0);
    for (i = 2; i <= n + 1; i++)
    {
        font = vqt_name(vh, i, name);
        if ((font <= 1) || strstr(name, "Bold") || strstr(name, "Italic") || strstr(name, "Black") || strstr(name, "Mono"))
            continue;
        worth = strstr(name, "Swiss") || strstr(name, "Sans") || strstr(name, "Humanist") ? 3 : strstr(name, "Charter") ? 1 : 0;
        if (worth > most)
        {
            most = worth;
            face = font;
        }
    }
}


static short size_now = -1, bold_now = -1;

static void size(short points, short bold)
{
    short d;

    if (points != size_now)
    {
        vst_font(vh, face);
        if (face > 1)
            vst_point(vh, points, &d, &d, &d, &d);
        else
            vst_height(vh, points > 12 ? 26 : 13, &d, &d, &d, &d);
        size_now = points;
    }
    if (bold != bold_now)
    {
        vst_effects(vh, bold ? 1 : 0);
        bold_now = bold;
    }
}


static short wide(const char *t)
{
    short e[8];

    vqt_extent(vh, t, e);

    return e[2] - e[0];
}


/* a: 0 from x on, 1 up to x, 2 around x */
static void text_at(short x, short y, short a, short pen, const char *t)
{
    if (!*t)
        return;
    if (a)
        x -= a == 1 ? wide(t) : wide(t) / 2;
    vst_color(vh, pen);
    v_gtext(vh, x, y, t);
}


/* a text that changes: it is only drawn again if it is another one, on its background */
#define FIELDS  980
static struct { long ground; char pen, text[30]; } field[FIELDS];

static void clip(const GRECT *r)
{
    short p[4];

    if (r)
    {
        p[0] = r->g_x;
        p[1] = r->g_y;
        p[2] = r->g_x + r->g_w - 1;
        p[3] = r->g_y + r->g_h - 1;
    }
    vs_clip(vh, r != NULL, p);
}


static void say(short n, short x, short y, short w, short h, short a, short points, short bold, short pen, long ground, const char *t)
{
    char is[30];
    GRECT r;

    strncpy(is, t, sizeof(is) - 1);
    is[sizeof(is) - 1] = '\0';
    if ((n >= FIELDS) || (!strcmp(field[n].text, is) && (field[n].ground == ground) && (field[n].pen == pen)))
        return;
    strcpy(field[n].text, is);
    field[n].ground = ground;
    field[n].pen = pen;
    r.g_x = x;
    r.g_y = y;
    r.g_w = w;
    r.g_h = h;
    clip(&r);
    shp_begin(&s, x, y);
    shp_rgb(&s, ground);
    shp_box(&s, 0, 0, SHP(w), SHP(h));
    shp_draw(vh, &s);
    size(points, bold);
    while (is[0] && (wide(is) > w))
        is[strlen(is) - 1] = '\0';
    text_at(a == 1 ? x + w : a == 2 ? x + w / 2 : x, y, a, pen, is);
    clip(NULL);
}


static void forget(void)
{
    short i;

    for (i = 0; i < FIELDS; i++)
        field[i].pen = 0;
}

/* ---- numbers as text ---- */

static char *bytes(char *t, long v)
{
    if (v < 1000)
        sprintf(t, "%ld B", v);
    else if (v < 1000000L)
        sprintf(t, "%ld.%ld KB", v / 1000, v / 100 % 10);
    else
        sprintf(t, "%ld.%ld MB", v / 1000000L, v / 100000L % 10);

    return t;
}


static char *kbytes(char *t, long v)
{
    if (v < 1000)
        sprintf(t, "%ld KB", v);
    else if (v < 1000000L)
        sprintf(t, "%ld.%ld MB", v / 1000, v / 100 % 10);
    else
        sprintf(t, "%ld.%02ld GB", v / 1000000L, v / 10000L % 100);

    return t;
}


static char *plain(char *t, long v)
{
    if (v < 1000)
        sprintf(t, "%ld", v);
    else if (v < 1000000L)
        sprintf(t, "%ld,%03ld", v / 1000, v % 1000);
    else
        sprintf(t, "%ld.%ldM", v / 1000000L, v / 100000L % 10);

    return t;
}


static char *percent(char *t, long v)      /* thousandths */
{
    if ((v < 100) && (v > 0))
        sprintf(t, "%ld.%ld%%", v / 10, v % 10);
    else
        sprintf(t, "%ld%%", (v + 5) / 10);

    return t;
}


/* the end of an axis: 1, 2 or 5 and noughts */
static long round_up(long v)
{
    long n = 1;

    while (n < v)
    {
        if (n * 2 >= v)
            return n * 2;
        if (n * 5 >= v)
            return n * 5;
        n *= 10;
    }

    return n;
}

/* ---- cards ---- */

enum { K_CPU, K_GPU, K_MEM, K_NET, K_DISK, K_CALLS, K_LIST, K_THREADS, CARDS };
static GRECT card[CARDS];
static const char *const title[CARDS] =
    { "Processors", "Graphics processor", "Memory", "Network", "Files", "System calls", "Programs", "Busiest threads" };

#define GAP     12
#define INSIDE  14
#define HEAD    64

static void lay_out(void)
{
    short x = work.g_x + GAP, y = work.g_y + HEAD, w = work.g_w - 2 * GAP, h = work.g_h - HEAD - GAP, h1, h2, h3, i, q;

    h1 = h * 34 / 100;
    h2 = h * 22 / 100;
    h3 = h - h1 - h2 - 2 * GAP;
    card[K_CPU].g_x = x;
    card[K_CPU].g_y = y;
    card[K_CPU].g_w = (w - GAP) * 60 / 100;
    card[K_CPU].g_h = h1;
    card[K_GPU] = card[K_CPU];
    card[K_GPU].g_x += card[K_CPU].g_w + GAP;
    card[K_GPU].g_w = w - GAP - card[K_CPU].g_w;
    q = (w - 3 * GAP) / 4;
    for (i = 0; i < 4; i++)
    {
        GRECT *r = &card[K_MEM + i];

        r->g_x = x + i * (q + GAP);
        r->g_y = y + h1 + GAP;
        r->g_w = i == 3 ? x + w - r->g_x : q;
        r->g_h = h2;
    }
    card[K_LIST].g_x = x;
    card[K_LIST].g_y = y + h1 + h2 + 2 * GAP;
    card[K_LIST].g_w = card[K_CPU].g_w + (w - GAP) * 5 / 100;
    card[K_LIST].g_h = h3;
    card[K_THREADS] = card[K_LIST];
    card[K_THREADS].g_x += card[K_LIST].g_w + GAP;
    card[K_THREADS].g_w = w - GAP - card[K_LIST].g_w;
}


static void draw_card(short k)
{
    const GRECT *r = &card[k];

    shp_begin(&s, r->g_x, r->g_y);
    shp_rgb(&s, C_CARD);
    shp_round(&s, 0, 0, SHP(r->g_w), SHP(r->g_h), SHP(9));
    shp_stroke(&s, SHP(1), SHP_ROUND);
    shp_rgb(&s, C_EDGE);
    shp_round(&s, SHP(0.5), SHP(0.5), SHP(r->g_w - 1), SHP(r->g_h - 1), SHP(9));
    shp_fill(&s);
    shp_draw(vh, &s);
    size(11, 1);
    text_at(r->g_x + INSIDE, r->g_y + 9, 0, P_TEXT, title[k]);
}


/* a small mark of its colour beside a name */
static short key(short x, short y, long rgb, const char *name)
{
    shp_begin(&s, x, y);
    shp_rgb(&s, rgb);
    shp_round(&s, 0, SHP(4), SHP(9), SHP(9), SHP(2.5));
    shp_draw(vh, &s);
    size(9, 0);
    text_at(x + 13, y + 1, 0, P_SOFT, name);

    return x + 13 + wide(name) + 14;
}

/* ---- graphs ---- */

typedef struct
{
    GRECT r;                            /* of the plot */
    const LINE *a, *b;                  /* b: a second one or NULL; stacked on the first one if 'sum' */
    long top;                           /* 0: by itself */
    short sum;
    char kind;                          /* of the numbers: '%', 'b'ytes, 'k'bytes, 'n' */
    long scale;                         /* what the axis shows now */
} GRAPH;

enum { G_CPU, G_GPU, G_MEM, G_NET, G_DISK, G_CALLS, GRAPHS };
static GRAPH graph[GRAPHS];
static short mouse_x = -1, mouse_y = -1;

static char *number(char *t, char kind, long v)
{
    return kind == '%' ? percent(t, v) : kind == 'b' ? bytes(t, v) : kind == 'k' ? kbytes(t, v) : plain(t, v);
}


/* number i of what is seen, 0 is the oldest; -1: not measured yet */
static long value(const LINE *l, short i)
{
    if (i < PAST - filled)
        return -1;

    return l->v[(at + 1 + i) % PAST];
}


static short to_y(const GRAPH *g, long v)
{
    long h = g->r.g_h * 16L;

    if (v > g->scale)
        v = g->scale;
    if (v < 0)
        v = 0;
    /* no overflow: both by the same */
    {
        long top = g->scale;

        while (top > 60000L)
        {
            top >>= 1;
            v >>= 1;
        }
        return (short)(h - h * v / (top ? top : 1));
    }
}


/* a line, or what is below it */
static void trace(const GRAPH *g, const LINE *l, const LINE *on, long rgb, short area)
{
    short i, first = 1, x = 0, start = 0;

    shp_begin(&s, g->r.g_x, g->r.g_y);
    if (area)
    {
        shp_rgb(&s, rgb);
        shp_alpha(&s, 36);
    }
    else
    {
        shp_stroke(&s, SHP(2), SHP_ROUND);
        shp_rgb(&s, rgb);
    }
    shp_path(&s);
    for (i = 0; i < PAST; i++)
    {
        long v = value(l, i);

        if (v < 0)
            continue;
        if (on)
            v += value(on, i);
        x = (short)((long)g->r.g_w * 16 * i / (PAST - 1));
        if (first)
        {
            start = x;
            if (area)
            {
                shp_to(&s, x, SHP(g->r.g_h));
                shp_line(&s, x, to_y(g, v));
            }
            else
                shp_to(&s, x, to_y(g, v));
        }
        else
            shp_line(&s, x, to_y(g, v));
        first = 0;
    }
    if (area)
    {
        shp_line(&s, x, SHP(g->r.g_h));
        shp_line(&s, start, SHP(g->r.g_h));
        shp_close(&s);
    }
    shp_done(&s);
    shp_fill(&s);
    if (!first)
        shp_draw(vh, &s);
}


static void draw_graph(short n)
{
    GRAPH *g = &graph[n];
    long top = 0, v;
    short i;
    char t[24];
    GRECT c;

    for (i = 0; !g->top && (i < PAST); i++)
    {
        v = value(g->a, i);
        if (v > top)
            top = v;
        if (g->b && ((v = value(g->b, i)) > top))
            top = v;
    }
    g->scale = g->top ? g->top : round_up(top < (g->kind == 'n' ? 100 : g->kind == 'k' ? 100 : 1000) ? (g->kind == 'n' ? 100 : g->kind == 'k' ? 100 : 1000) : top);

    c = g->r;
    c.g_x -= 2;
    c.g_y -= 2;
    c.g_w += 6;
    c.g_h += 3;
    clip(&c);
    shp_begin(&s, c.g_x, c.g_y);
    shp_rgb(&s, C_CARD);
    shp_box(&s, 0, 0, SHP(c.g_w), SHP(c.g_h));
    shp_rgb(&s, C_GRID);
    for (i = 0; i <= 4; i++)
        shp_box(&s, SHP(2), SHP(2) + (short)((long)g->r.g_h * 16 * i / 4) - (i ? 16 : 0), SHP(g->r.g_w), SHP(1));
    shp_draw(vh, &s);
    if (g->sum)
    {
        trace(g, g->b, g->a, C_ORANGE, 1);
        trace(g, g->a, NULL, C_BLUE, 1);
        trace(g, g->b, g->a, C_ORANGE, 0);
        trace(g, g->a, NULL, C_BLUE, 0);
    }
    else
    {
        trace(g, g->a, NULL, C_BLUE, 1);
        if (g->b)
            trace(g, g->b, NULL, C_ORANGE, 0);
        trace(g, g->a, NULL, C_BLUE, 0);
    }
    /* the hand: what was it there? */
    if ((mouse_x >= g->r.g_x) && (mouse_x < g->r.g_x + g->r.g_w) && (mouse_y >= g->r.g_y) && (mouse_y < g->r.g_y + g->r.g_h))
    {
        long va, vb;
        short w, x;
        char one[24], two[24], ago[16];

        i = (short)(((long)(mouse_x - g->r.g_x) * (PAST - 1) + g->r.g_w / 2) / g->r.g_w);
        va = value(g->a, i);
        vb = g->b ? value(g->b, i) : 0;
        if (va >= 0)
        {
            x = (short)((long)g->r.g_w * i / (PAST - 1));
            number(one, g->kind, va);
            number(two, g->kind, vb);
            sprintf(ago, "%d s ago", (PAST - 1 - i) / 2);
            size(9, 0);
            w = wide(one) + (g->b ? wide(two) + 26 : 0) + wide(ago) + 44;
            shp_begin(&s, g->r.g_x, g->r.g_y);
            shp_rgb(&s, 0x9c9c9cL);
            shp_box(&s, SHP(x), 0, SHP(1), SHP(g->r.g_h));
            x = x + 8 + w > g->r.g_w ? x - 8 - w : x + 8;
            shp_rgb(&s, 0x2a3441L);
            shp_round(&s, SHP(x), SHP(4), SHP(w), SHP(20), SHP(5));
            shp_rgb(&s, C_BLUE);
            shp_round(&s, SHP(x + 8), SHP(10), SHP(8), SHP(8), SHP(2));
            if (g->b)
            {
                shp_rgb(&s, C_ORANGE);
                shp_round(&s, SHP(x + 20 + wide(one) + 10), SHP(10), SHP(8), SHP(8), SHP(2));
            }
            shp_draw(vh, &s);
            x += g->r.g_x;
            text_at(x + 20, g->r.g_y + 7, 0, P_TEXT, one);
            if (g->b)
                text_at(x + 20 + wide(one) + 22, g->r.g_y + 7, 0, P_TEXT, two);
            text_at(x + w - 8, g->r.g_y + 7, 1, P_SOFT, ago);
        }
    }
    clip(NULL);
    /* the axis: only its two ends */
    say(20 + n * 2, g->r.g_x + g->r.g_w + 6, g->r.g_y - 3, 52, 13, 0, 8, 0, P_FAINT, C_CARD, number(t, g->kind, g->scale));
    say(21 + n * 2, g->r.g_x + g->r.g_w + 6, g->r.g_y + g->r.g_h - 9, 52, 13, 0, 8, 0, P_FAINT, C_CARD, "0");
}


/* how full: the colour says when it becomes too much */
static void meter(short x, short y, short w, short h, long v, short warn)
{
    long rgb = !warn || (v < 850) ? C_BLUE : v < 950 ? C_WARN : C_BAD;
    short in = (short)((long)w * 16 * (v > 1000 ? 1000 : v) / 1000);

    shp_begin(&s, x, y);
    shp_rgb(&s, C_CARD);
    shp_box(&s, 0, 0, SHP(w), SHP(h));
    shp_rgb(&s, C_TRACK);
    shp_round(&s, 0, 0, SHP(w), SHP(h), SHP(h) / 2);
    if (in > 0)
    {
        shp_rgb(&s, rgb);
        shp_round(&s, 0, 0, in < SHP(h) ? SHP(h) : in, SHP(h), SHP(h) / 2);
    }
    shp_draw(vh, &s);
}

/* ---- the four classes of priority ---- */

static const char *const class_name[4] = { "Real time", "Display", "Normal", "Low" };
static const short class_nice[4] = { -20, -5, 0, 20 };

static short class_of(short nice)
{
    return nice <= -20 ? 0 : nice < 0 ? 1 : nice < 20 ? 2 : 3;
}


/* ---- the page ---- */

static short chosen = -1, top_row, lines, row_h = 17, list_y;
static struct { short x, w; const char *name; short a; } col[8] =
{
    { 0, 0, "Program", 0 }, { 0, 0, "PID", 1 }, { 0, 0, "Workspace", 1 }, { 0, 0, "Threads", 1 },
    { 0, 0, "Priority", 1 }, { 0, 0, "Memory", 1 }, { 0, 0, "Time", 1 }, { 0, 0, "Processor", 0 }
};
enum { B_UP, B_DOWN, B_STOP, B_END, BUTTONS };
static const char *const word[BUTTONS] = { "More priority", "Less priority", "Stop / go on", "End" };
static GRECT button[BUTTONS], close_box;

static void plot(short n, short k, short y, const LINE *a, const LINE *b, long top, short sum, char kind)
{
    GRAPH *g = &graph[n];

    g->r.g_x = card[k].g_x + INSIDE;
    g->r.g_y = card[k].g_y + y;
    g->r.g_w = card[k].g_w - 2 * INSIDE - 50;
    g->r.g_h = card[k].g_h - y - 14;
    g->a = a;
    g->b = b;
    g->top = top;
    g->sum = sum;
    g->kind = kind;
}


/* what never changes */
static void draw_page(void)
{
    static const short part[8] = { 20, 7, 11, 9, 9, 13, 11, 20 };
    short k, x, i;
    GRECT *r;

    shp_begin(&s, work.g_x, work.g_y);
    shp_rgb(&s, C_PAGE);
    shp_box(&s, 0, 0, SHP(work.g_w), SHP(work.g_h));
    shp_draw(vh, &s);
    size(24, 1);
    text_at(work.g_x + GAP + 2, work.g_y + 10, 0, P_TEXT, "Dasher");
    size(10, 0);
    text_at(work.g_x + GAP + 3, work.g_y + 42, 0, P_SOFT, "SpriNTtoMac 1.0 Tyndrum");
    for (k = 0; k < CARDS; k++)
        draw_card(k);

    r = &card[K_CPU];
    x = key(r->g_x + 130, r->g_y + 10, C_BLUE, "Programs");
    key(x, r->g_y + 10, C_ORANGE, "Kernel");
    plot(G_CPU, K_CPU, 62, &user, &kernel, 1000, 1, '%');
    graph[G_CPU].r.g_w = r->g_w * 60 / 100 - INSIDE - 50;

    plot(G_GPU, K_GPU, 62, &gpu_all, NULL, 1000, 0, '%');
    graph[G_GPU].r.g_w = card[K_GPU].g_w * 58 / 100 - INSIDE - 50;

    plot(G_MEM, K_MEM, 74, &mem_used, NULL, mem_total ? mem_total : 1, 0, 'k');
    r = &card[K_NET];
    x = key(r->g_x + 90, r->g_y + 10, C_BLUE, "In");
    key(x, r->g_y + 10, C_ORANGE, "Out");
    plot(G_NET, K_NET, 58, &net_in, &net_out, 0, 0, 'b');
    r = &card[K_DISK];
    x = key(r->g_x + 90, r->g_y + 10, C_BLUE, "Read");
    key(x, r->g_y + 10, C_ORANGE, "Written");
    plot(G_DISK, K_DISK, 58, &disk_in, &disk_out, 0, 0, 'k');
    plot(G_CALLS, K_CALLS, 58, &calls, NULL, 0, 0, 'n');

    r = &card[K_LIST];
    x = r->g_x + INSIDE;
    for (i = 0; i < 8; i++)
    {
        col[i].x = x;
        col[i].w = (short)((long)(r->g_w - 2 * INSIDE) * part[i] / 100) - 12;
        x += col[i].w + 12;
        size(9, 0);
        text_at(col[i].a ? col[i].x + col[i].w : col[i].x, r->g_y + 34, col[i].a, P_FAINT, col[i].name);
    }
    list_y = r->g_y + 50;
    lines = (r->g_h - 58) / row_h;
    x = r->g_x + r->g_w - INSIDE;
    for (i = BUTTONS - 1; i >= 0; i--)
    {
        size(9, 0);
        button[i].g_w = wide(word[i]) + 18;
        x -= button[i].g_w;
        button[i].g_x = x;
        button[i].g_y = r->g_y + 7;
        button[i].g_h = 19;
        x -= 6;
    }
    close_box.g_w = 26;
    close_box.g_h = 26;
    close_box.g_x = work.g_x + work.g_w - GAP - 26;
    close_box.g_y = work.g_y + 16;
    shp_begin(&s, close_box.g_x, close_box.g_y);
    shp_rgb(&s, C_CARD);
    shp_round(&s, 0, 0, SHP(26), SHP(26), SHP(7));
    shp_stroke(&s, SHP(1.75), SHP_ROUND);
    shp_rgb(&s, 0xc0c8d2L);
    shp_path(&s);
    shp_to(&s, SHP(9), SHP(9));
    shp_line(&s, SHP(17), SHP(17));
    shp_to(&s, SHP(17), SHP(9));
    shp_line(&s, SHP(9), SHP(17));
    shp_done(&s);
    shp_fill(&s);
    shp_draw(vh, &s);
    forget();
}


static void draw_buttons(void)
{
    static short was = -1;
    short i, on = chosen >= 0;

    if ((was == on) && field[899].pen)
        return;
    was = on;
    field[899].pen = 1;
    for (i = 0; i < BUTTONS; i++)
    {
        const GRECT *r = &button[i];

        shp_begin(&s, r->g_x, r->g_y);
        shp_rgb(&s, C_CARD);
        shp_box(&s, 0, 0, SHP(r->g_w), SHP(r->g_h));
        shp_rgb(&s, on ? 0x2a3645L : 0x1a212bL);
        shp_round(&s, 0, 0, SHP(r->g_w), SHP(r->g_h), SHP(6));
        shp_draw(vh, &s);
        size(9, 0);
        text_at(r->g_x + r->g_w / 2, r->g_y + 4, 2, on ? P_TEXT : P_FAINT, word[i]);
    }
}


/* one of the numbers at the top */
static void tile(short n, short x, const char *name, const char *t)
{
    if (!field[n].pen)
    {
        size(9, 0);
        text_at(x, work.g_y + 12, 0, P_SOFT, name);
    }
    say(n, x, work.g_y + 28, 112, 24, 0, 15, 1, P_TEXT, C_PAGE, t);
}


static void draw_top(void)
{
    char t[40];
    short x = work.g_x + work.g_w - GAP - 26 - 6 * 122 - 10, day;
    unsigned long u = up_time;

    if (x < work.g_x + 200)
        x = work.g_x + 200;
    day = u / 86400;
    u %= 86400;
    if (day)
        sprintf(t, "%d d %ld:%02ld", day, u / 3600, u / 60 % 60);
    else
        sprintf(t, "%ld:%02ld:%02ld", u / 3600, u / 60 % 60, u % 60);
    tile(0, x, "Up", t);
    tile(1, x + 122, "Load, 1 minute", load[0]);
    sprintf(t, "%s  %s", load[1], load[2]);
    tile(2, x + 244, "5 and 15 minutes", t);
    sprintf(t, "%d", processes);
    tile(3, x + 366, "Processes", t);
    sprintf(t, "%d", threads);
    tile(4, x + 488, "Threads", t);
    sprintf(t, "%d", spaces);
    tile(5, x + 610, "Workspaces", t);
}


static void draw_cpu(void)
{
    const GRECT *r = &card[K_CPU];
    short i, x, y, w, h, n = cpus < 1 ? 1 : cpus, per = n > 8 ? 2 : 1, half = (n + per - 1) / per, busy = 0;
    char t[40];

    for (i = 0; i < cpus; i++)
        busy += cpu_now[i] >= 10;
    say(6, r->g_x + INSIDE, r->g_y + 26, 110, 32, 0, 22, 1, P_TEXT, C_CARD, percent(t, user.v[at] + kernel.v[at]));
    sprintf(t, "%d of %d at work", busy, cpus);
    say(7, r->g_x + INSIDE + 112, r->g_y + 39, 160, 15, 0, 10, 0, P_SOFT, C_CARD, t);
    draw_graph(G_CPU);
    x = r->g_x + r->g_w * 60 / 100 + 16;
    w = r->g_x + r->g_w - INSIDE - x;
    h = (r->g_h - 40) / half;
    if (h > 26)
        h = 26;
    y = r->g_y + 32 + (r->g_h - 46 - half * h) / 2;
    w = (w - (per - 1) * 16) / per;
    for (i = 0; i < n; i++)
    {
        short px = x + (i / half) * (w + 16), py = y + (i % half) * h;

        sprintf(t, "%d", i + 1);
        say(910 + i, px, py + h / 2 - 7, 18, 14, 1, 9, 0, P_SOFT, C_CARD, t);
        meter(px + 26, py + h / 2 - 4, w - 26 - 42, 8, cpu_now[i], 0);
        say(945 + i, px + w - 38, py + h / 2 - 7, 38, 14, 1, 9, 0, P_TEXT, C_CARD, percent(t, cpu_now[i]));
    }
}


static void draw_gpu(void)
{
    static const char *const name[3] = { "Windows", "3D", "Live picture" };
    const GRECT *r = &card[K_GPU];
    short i, x, y, w;
    char t[24];

    say(8, r->g_x + INSIDE, r->g_y + 26, 110, 32, 0, 22, 1, P_TEXT, C_CARD, percent(t, gpu_all.v[at]));
    say(9, r->g_x + r->g_w - INSIDE - 170, r->g_y + 10, 170, 14, 1, 9, 0, P_SOFT, C_CARD, gpu_name);
    draw_graph(G_GPU);
    x = r->g_x + r->g_w * 58 / 100 + 14;
    w = r->g_x + r->g_w - INSIDE - x;
    y = r->g_y + 44 + (r->g_h - 58 - 3 * 38) / 2;
    for (i = 0; i < 3; i++, y += 38)
    {
        if (!field[80 + i].pen)
        {
            size(9, 0);
            text_at(x, y, 0, P_SOFT, name[i]);
        }
        say(80 + i, x + w - 50, y, 50, 14, 1, 9, 0, P_TEXT, C_CARD, percent(t, gpu_part[i]));
        meter(x, y + 17, w, 8, gpu_part[i], 0);
    }
}


static void draw_small(void)
{
    const GRECT *r = &card[K_MEM];
    static long total;
    char t[40], a[20];
    long v = mem_total ? (mem_total - mem_free) / (mem_total / 1000 ? mem_total / 1000 : 1) : 0;

    if (total != mem_total)
    {
        total = mem_total;
        graph[G_MEM].top = total ? total : 1;
    }
    say(10, r->g_x + INSIDE, r->g_y + 26, 120, 22, 0, 15, 1, P_TEXT, C_CARD, kbytes(t, mem_total - mem_free));
    sprintf(t, "of %s, %s", kbytes(a, mem_total), v >= 950 ? "nearly full" : v >= 850 ? "getting full" : "used");
    say(11, r->g_x + INSIDE + 122, r->g_y + 32, r->g_w - 2 * INSIDE - 122, 14, 0, 9, 0, v >= 850 ? P_WARN : P_SOFT, C_CARD, t);
    meter(r->g_x + INSIDE, r->g_y + 54, r->g_w - 2 * INSIDE, 8, v, 1);
    draw_graph(G_MEM);

    r = &card[K_NET];
    sprintf(t, "%s/s", bytes(a, net_in.v[at]));
    say(12, r->g_x + INSIDE, r->g_y + 28, 100, 20, 0, 13, 1, P_TEXT, C_CARD, t);
    sprintf(t, "%s/s out, %ld open", bytes(a, net_out.v[at]), usage[6]);
    say(13, r->g_x + INSIDE + 104, r->g_y + 33, r->g_w - 2 * INSIDE - 104, 14, 0, 9, 0, P_SOFT, C_CARD, t);
    draw_graph(G_NET);

    r = &card[K_DISK];
    sprintf(t, "%s/s", kbytes(a, disk_in.v[at]));
    say(14, r->g_x + INSIDE, r->g_y + 28, 100, 20, 0, 13, 1, P_TEXT, C_CARD, t);
    sprintf(t, "%s/s written", kbytes(a, disk_out.v[at]));
    say(15, r->g_x + INSIDE + 104, r->g_y + 33, r->g_w - 2 * INSIDE - 104, 14, 0, 9, 0, P_SOFT, C_CARD, t);
    draw_graph(G_DISK);

    r = &card[K_CALLS];
    sprintf(t, "%s/s", plain(a, calls.v[at]));
    say(16, r->g_x + INSIDE, r->g_y + 28, 100, 20, 0, 13, 1, P_TEXT, C_CARD, t);
    v = usage[8] + usage[9];
    sprintf(t, "%ld%% on their processor", v ? (long)(usage[8] / ((v + 99) / 100)) : 0L);
    say(17, r->g_x + INSIDE + 104, r->g_y + 33, r->g_w - 2 * INSIDE - 104, 14, 0, 9, 0, P_SOFT, C_CARD, t);
    draw_graph(G_CALLS);
}


static char *seconds(char *t, unsigned long ms)
{
    unsigned long n = ms / 1000;

    if (n < 60)
        sprintf(t, "%ld.%02ld s", n, ms / 10 % 100);
    else if (n < 3600)
        sprintf(t, "%ld:%02ld", n / 60, n % 60);
    else
        sprintf(t, "%ld:%02ld:%02ld", n / 3600, n / 60 % 60, n % 60);

    return t;
}


static void draw_list(void)
{
    static long ground_was[80];
    const GRECT *r = &card[K_LIST];
    short i, k, n;
    char t[24];

    draw_buttons();
    if (top_row > rows - lines)
        top_row = rows - lines;
    if (top_row < 0)
        top_row = 0;
    for (i = 0; (i < lines) && (i < 80); i++)
    {
        const ROW *p = top_row + i < rows ? &row[top_row + i] : NULL;
        short y = list_y + i * row_h, f = 100 + i * 9;
        long ground = p && (p->pid == chosen) ? C_CHOSEN : C_CARD;

        if ((ground != ground_was[i]) || !field[f].pen)
        {
            shp_begin(&s, r->g_x + INSIDE - 6, y - 1);
            shp_rgb(&s, C_CARD);
            shp_box(&s, 0, 0, SHP(r->g_w - 2 * INSIDE + 12), SHP(row_h));
            shp_rgb(&s, ground);
            shp_round(&s, 0, 0, SHP(r->g_w - 2 * INSIDE + 12), SHP(row_h), SHP(4));
            shp_draw(vh, &s);
            for (k = 0; k < 9; k++)
                field[f + k].pen = 0;
            ground_was[i] = ground;
        }
        for (k = 0; k < 7; k++)
        {
            t[0] = '\0';
            if (p)
                switch (k)
                {
                case 0: strcpy(t, p->name); break;
                case 1: sprintf(t, "%d", p->pid); break;
                case 2: if (p->space) sprintf(t, "%d", p->space); break;
                case 3: sprintf(t, "%d", p->threads); break;
                case 4: strcpy(t, class_name[class_of(p->nice)]); break;
                case 5: kbytes(t, p->mem >> 10); break;
                case 6: seconds(t, p->time); break;
                }
            say(f + k, col[k].x, y, col[k].w, row_h - 2, col[k].a, 10, 0, (k == 0) ? P_TEXT : P_SOFT, ground, t);
        }
        t[0] = '\0';
        if (p)
        {
            if (p->state == 'T')
                strcpy(t, "stopped");
            else
                percent(t, p->busy);
        }
        n = col[7].w - 48;
        shp_begin(&s, col[7].x, y);
        shp_rgb(&s, ground);
        shp_box(&s, 0, 0, SHP(n), SHP(row_h - 2));
        if (p && (p->busy >= 5))
        {
            long w = (long)n * 16 * (p->busy > 1000 ? 1000 : p->busy) / 1000;

            shp_rgb(&s, C_BLUE);
            shp_corners(&s, 0, SHP(3), w < 32 ? 32 : (short)w, SHP(8), 0, SHP(w < 80 ? 1 : 4), SHP(w < 80 ? 1 : 4), 0);
        }
        shp_draw(vh, &s);
        say(f + 7, col[7].x + col[7].w - 46, y, 46, row_h - 2, 1, 10, 0, P_TEXT, ground, t);
    }
}


static void draw_threads(void)
{
    const GRECT *r = &card[K_THREADS];
    short i, x = r->g_x + INSIDE, w = r->g_w - 2 * INSIDE, n = (r->g_h - 58) / row_h, bar = w * 34 / 100;
    char t[24];

    if (!field[898].pen)
    {
        size(9, 0);
        text_at(x, r->g_y + 34, 0, P_FAINT, "Thread of");
        text_at(x + w * 42 / 100, r->g_y + 34, 1, P_FAINT, "ID");
        text_at(x + w * 60 / 100, r->g_y + 34, 1, P_FAINT, "on");
        text_at(x + w - bar, r->g_y + 34, 0, P_FAINT, "Processor time");
        field[898].pen = 1;
    }
    for (i = 0; (i < n) && (i < 30); i++)
    {
        const ROW *p = (i < threads) && thread[i].busy ? &thread[i] : NULL;
        short y = list_y + i * row_h, f = 760 + i * 4;

        say(f, x, y, w * 32 / 100, row_h - 2, 0, 10, 0, P_TEXT, C_CARD, p ? p->name : "");
        t[0] = '\0';
        if (p)
            sprintf(t, "%d", p->pid);
        say(f + 1, x + w * 32 / 100, y, w * 10 / 100, row_h - 2, 1, 10, 0, P_SOFT, C_CARD, t);
        t[0] = '\0';
        if (p && (p->cpu >= 0))
            sprintf(t, "%d", p->cpu + 1);
        say(f + 2, x + w * 46 / 100, y, w * 14 / 100, row_h - 2, 1, 10, 0, P_SOFT, C_CARD, t);
        shp_begin(&s, x + w - bar, y);
        shp_rgb(&s, C_CARD);
        shp_box(&s, 0, 0, SHP(bar - 46), SHP(row_h - 2));
        if (p)
        {
            long v = (long)(bar - 46) * 16 * p->busy / 1000;

            shp_rgb(&s, C_BLUE);
            shp_corners(&s, 0, SHP(3), v < 32 ? 32 : (short)v, SHP(8), 0, SHP(v < 80 ? 1 : 4), SHP(v < 80 ? 1 : 4), 0);
        }
        shp_draw(vh, &s);
        say(f + 3, x + w - 44, y, 44, row_h - 2, 1, 10, 0, P_TEXT, C_CARD, p ? percent(t, p->busy) : "");
    }
}


static void draw_all(short fresh)
{
    GRECT r;

    nf_call(nf + 106, (long)win, 1L);           /* until all of it is there one sees the old picture */
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(win, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    if (r.g_w && r.g_h)                 /* (there are no other windows here, and else each is a layer) */
    {
        clip(NULL);
        if (fresh)
            draw_page();
        draw_top();
        draw_cpu();
        draw_gpu();
        draw_small();
        draw_list();
        draw_threads();
    }
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
    nf_call(nf + 106, (long)win, 0L);
}

/* ---- what one can do ---- */

static short inside(const GRECT *r, short x, short y)
{
    return (x >= r->g_x) && (y >= r->g_y) && (x < r->g_x + r->g_w) && (y < r->g_y + r->g_h);
}


/* all threads of it */
static void renice(short pid, short by)
{
    short i, to = 2;

    for (i = 0; i < threads; i++)
        if (thread[i].pid == pid)
            to = class_of(thread[i].nice) + by;
    if ((to < 0) || (to > 3))
        return;
    for (i = 0; i < threads; i++)
        if ((thread[i].pid == pid) || (thread[i].tgid == pid))
            Prenice(thread[i].pid, class_nice[to] - thread[i].nice);
}


/* what nobody could work without */
static short ours(const char *name)
{
    return !strcmp(name, "SPRINT") || !strcmp(name, "gemaes") || !strcmp(name, "SCRENMGR");
}


static void act(short b)
{
    char t[200];
    short i;

    for (i = 0; (i < rows) && (row[i].pid != chosen); i++)
        ;
    if ((chosen < 0) || (i == rows))
        return;
    switch (b)
    {
    case B_UP:
        renice(chosen, -1);
        break;
    case B_DOWN:
        renice(chosen, 1);
        break;
    case B_STOP:
        if (!ours(row[i].name) && (chosen != Pgetpid()))
            Pkill(chosen, row[i].state == 'T' ? SIGCONT : SIGSTOP);
        break;
    case B_END:
        if (ours(row[i].name))
        {
            form_alert(1, "[1][The kernel and the AES are|better left alone.][ OK ]");
            break;
        }
        sprintf(t, "[2][End %s (%d)?|What it has not saved is lost.][ End | Cancel ]", row[i].name, chosen);
        if (form_alert(2, t) == 1)
            Pkill(chosen, SIGTERM);
        break;
    }
}


static short alone(short n);

/* in a workspace of its own, which is called like us: is it there already? */
static short elsewhere(const char *self)
{
    static char name[] = "Dasher";
    short n = aes_ws(10, 0, name, NULL);        /* WSO_FIND */

    if ((n > 0) && !alone(n))
        return aes_ws(1, n, NULL, NULL);        /* WSO_SHOW */
    n = aes_ws(0, 0, (char *)self, "\5-here");
    if (n > 0)
        aes_ws(9, n, name, NULL);               /* WSO_NAME */

    return n;
}


/* no other program with a window in workspace n?  (ask_spaces() has just told; the launcher and we do not count) */
static short alone(short n)
{
    short i, k;

    ask_spaces();
    ask_processes(0);
    for (i = 0; i < nspace; i++)
        if ((short)space_of[i] == n)
            for (k = 0; k < rows; k++)
                if ((row[k].pid == (short)(space_of[i] >> 16)) && (row[k].pid != Pgetpid()) && strcmp(row[k].name, "LAUNCH"))
                    return 0;

    return 1;
}


int main(int argc, char **argv)
{
    short in[16], out[57], msg[8] = { 0 }, i, ev, key, d, b, k, clicks, again = 0;
    char self[140];
    unsigned long next;
    GRECT desk;

    appl_init();
    shel_write(9, 1, 0, NULL, NULL);            /* SHW_INFRECGN: we understand AP_TERM */
    graf_mouse(ARROW, NULL);
    Supexec(find_nf);
    if (!nf || (nf_call(nf + 105, 0L, 0L) < 11))
    {
        form_alert(1, "[1][Dasher needs SpriNTtoMac,|and this one is too old.][ OK ]");
        appl_exit();
        return 1;
    }
    if (argc < 2)
    {
        self[0] = 'A' + Dgetdrv();
        self[1] = ':';
        Dgetpath(self + 2, 0);
        strcat(self, "\\DASHER.APP");
        if (Fattrib(self, 0, 0) < 0)
            strcpy(self, "C:\\APPS\\DASHER\\DASHER.APP");
        if (elsewhere(self) > 0)
        {
            appl_exit();
            return 0;
        }                               /* no more workspaces: here, then */
    }
    for (i = 0; i < 10; i++)
        in[i] = 1;
    in[10] = 2;
    vh = graf_handle(&d, &d, &d, &d);
    v_opnvwk(in, &vh, out);
    if (!vh || !shp_there(vh))
    {
        form_alert(1, "[1][Dasher needs a workspace with|16 million colours and windows|as layers.][ OK ]");
        appl_exit();
        return 1;
    }
    colour(P_TEXT, 0xefefefL);
    colour(P_SOFT, 0x9ca6b2L);
    colour(P_FAINT, 0x75808eL);
    colour(P_WARN, C_WARN);
    colour(P_DARK, C_PAGE);
    fonts();
    measure();

    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    win = wind_create(0, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    if (win > 0)
    {
        wind_set(win, 0x5755 /* WF_TAB */, 32, 0, 0, 0);        /* also over the dock */
        wind_open(win, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    }
    work = desk;
    lay_out();
    draw_all(1);
    next = usage[0] + TICK;
    while (win > 0)
    {
        long wait;

        nf_call(nf + 105, usage, 1L);
        wait = (long)(next - usage[0]);
        ev = evnt_multi(MU_MESAG | MU_TIMER | MU_KEYBD | MU_BUTTON, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg,
                        wait < 10 ? 10 : wait > TICK ? TICK : wait, &mouse_x, &mouse_y, &b, &k, &key, &clicks);
        if (ev & MU_MESAG)
        {
            if ((msg[0] == AP_TERM) || (msg[0] == WM_CLOSED))
                break;
            if (msg[0] == WM_REDRAW)
                draw_all(1);
            if (msg[0] == WM_TOPPED)
                wind_set(win, WF_TOP, win, 0, 0, 0);
        }
        if (ev & MU_KEYBD)
        {
            short c = key & 0xff;

            if ((c == 27) || (c == 'q') || (c == 'Q') || (c == 17))
                break;
            for (i = 0; (i < rows) && (row[i].pid != chosen); i++)
                ;
            if ((key >> 8) == 0x48)
                chosen = row[i > 0 && i < rows ? i - 1 : 0].pid;
            if (((key >> 8) == 0x50) && rows)
                chosen = row[i + 1 < rows ? i + 1 : i < rows ? i : 0].pid;
            if ((c == '+') || (c == '='))
                act(B_UP);
            if (c == '-')
                act(B_DOWN);
            if (c == ' ')
                act(B_STOP);
            if (c == 127)
                act(B_END);
            again = 1;
        }
        if (ev & MU_BUTTON)
        {
            if (inside(&close_box, mouse_x, mouse_y))
                break;
            for (i = 0; i < BUTTONS; i++)
                if (inside(&button[i], mouse_x, mouse_y))
                    act(i);
            if (inside(&card[K_LIST], mouse_x, mouse_y) && (mouse_y >= list_y))
            {
                i = top_row + (mouse_y - list_y) / row_h;
                chosen = (i < rows) && (row[i].pid != chosen) ? row[i].pid : -1;
            }
            do
                graf_mkstate(&d, &d, &b, &d);
            while (b & 1);
            again = 1;
        }
        nf_call(nf + 105, usage, 1L);
        if ((long)(usage[0] - next) >= 0)
        {
            keep_order = inside(&card[K_LIST], mouse_x, mouse_y);
            measure();
            next = usage[0] + TICK;
            again = 1;
        }
        if (again)
            draw_all(0);
        again = 0;
    }
    if (win > 0)
    {
        wind_close(win);
        wind_delete(win);
    }
    v_clsvwk(vh);
    /* our workspace goes with us, unless there is something else in it: it would only be empty.
     * The launcher is asked to leave it, and so are we, and then the AES does the rest */
    i = argc > 1 ? aes_ws(10, 0, "Dasher", NULL) : 0;
    if ((i > 0) && alone(i) && (msg[0] != AP_TERM))
    {
        aes_ws(2, i, NULL, NULL);               /* WSO_CLOSE */
        for (k = 0; k < 20; k++)
            if ((evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 100, &d, &d, &d, &d, &d, &d) & MU_MESAG)
                && (msg[0] == AP_TERM))
                break;
    }
    appl_exit();

    return 0;
}
