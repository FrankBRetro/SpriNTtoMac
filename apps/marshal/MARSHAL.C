/*
 * MARSHAL.C - Marshal: all workspaces at a glance, with their programs and windows
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * As in a marshalling yard: windows are moved about, or shunted to another workspace, and
 * all programs of a workspace get another nice level, pause, or are asked to end.
 *
 * What it knows and does goes through one call of the AES, WSO_COMMAND: the commands are
 * those of its port for scripts, AES.1, but STREX is not needed. Times, states and nice
 * levels come from SpriNT's list of processes.
 */
#include "FORMS.H"
#include <draw.h>
#include <shapes.h>
#include <formlow.h>
#include <gem.h>
#include <tos.h>
#include <stdarg.h>
#include <table.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

long gemdos_call(int number, const char *kinds, ...);
int vsprintf(char *to, const char *format, va_list ap);

#define SHW_WORKSPACE   0x57
#define WSO_COMMAND     20
#define MAX_SPACES      16
#define MAX_WINS        200
#define MAX_APPS        120
#define MAX_PROCS       400
#define EVERY           500             /* milliseconds between two looks */

enum { SIG_KILL = 9, SIG_TERM = 15, SIG_STOP = 17, SIG_CONT = 19 };

typedef struct
{
    short num, front, w, h;
    char name[24];
    short x, y, sw, sh;                 /* where its picture is in the yard */
    short busy;                         /* per cent */
    short look;                         /* 0: as the others; n: theme n - 1 */
} SPACE;

typedef struct
{
    short space, handle, app, x, y, w, h, top;
    char name[40];
} WIN;

typedef struct
{
    short space, id, pid, menu, wins, can, nice, busy;
    char state, name[12];
} APP;

typedef struct                          /* gemdos(0x1fe, 1, ...): SpriNT's */
{
    short pid, tgid, ppid;
    char state, cpu;
    unsigned long usr, sys, mem;
    char name[16];
    short nice, res[3];
} PROC;

typedef struct
{
    short pid;
    unsigned long ticks;
} TIME;

static SPACE spaces[MAX_SPACES], old_spaces[MAX_SPACES];
static WIN wins[MAX_WINS], old_wins[MAX_WINS];
static APP apps[MAX_APPS];
static PROC procs[MAX_PROCS];
static TIME was[MAX_PROCS];
static short nspaces, nwins, napps, nprocs, nwas, old_nspaces, old_nwins;
static short chosen;                    /* the workspace that the buttons are for */
static long clock_was, hz_was;
static char answer[8000];
static struct { short handle, space, x, y, tries; } landing;    /* where a shunted window belongs */
static struct { short handle, x, y; } held;                     /* the window under the mouse, in the yard */

static const short levels[] = { -20, -5, 0, 20 };             /* the four classes of priority */

/* ---- the AES --------------------------------------------------------------- */

static int command(const char *format, ...)     /* returns 0, 5, 10 or 20 */
{
    char line[120];
    short in[3], out[1];
    void *addr[2];
    va_list ap;
    va_start(ap, format);
    vsprintf(line, format, ap);
    va_end(ap);
    *(long *)answer = sizeof answer;
    in[0] = SHW_WORKSPACE;
    in[1] = WSO_COMMAND;
    in[2] = 0;
    addr[0] = line;
    addr[1] = answer;
    out[0] = (short)aes_call(121, in, 3, addr, 2, out, 1);
    if ((out[0] & 0xff00) != 0x100)
    {
        answer[0] = 0;
        return 20;
    }
    return out[0] & 0xff;
}

static char *next_line(char **from)
{
    char *line = *from, *end;
    if (!line || !*line)
    {
        return NULL;
    }
    end = strchr(line, '\n');
    if (end)
    {
        *end++ = 0;
    }
    *from = end;
    return line;
}

static int num(char **p)
{
    int n = (int)strtol(*p, p, 10);
    if (**p == ' ')
    {
        (*p)++;
    }
    return n;
}

static void copy_name(char *to, const char *from, int room)
{
    strncpy(to, from, room - 1);
    to[room - 1] = 0;
}

static SPACE *space_of(int n)
{
    int i;
    for (i = 0; i < nspaces; i++)
    {
        if (spaces[i].num == n)
        {
            return &spaces[i];
        }
    }
    return NULL;
}

static APP *app_of(int id)
{
    int i;
    for (i = 0; i < napps; i++)
    {
        if (apps[i].id == id)
        {
            return &apps[i];
        }
    }
    return NULL;
}

/* ours to manage: not the dock, the meters and the like */
static int real(const APP *a)
{
    return a->can && (a->wins || a->menu);
}

static int is_me(const APP *a)
{
    return a->pid == (short)Pgetpid();
}

/* ---- what goes on ----------------------------------------------------------- */

static long hz200(void)
{
    return *(volatile long *)0x4ba;
}

static void look_processes(void)
{
    long now = Supexec(hz200), all = now - hz_was, idle[48];
    unsigned long used, clock = 0;
    int i, k, n;

    n = (int)gemdos_call(0x1fe, "wlw", 0, (long)idle, 16);      /* the ticks of all processors */
    for (i = 0; i < n * 3 && i < 48; i++)
    {
        clock += idle[i];
    }
    if (n > 0)
    {
        all = clock - clock_was;
        clock_was = clock;
    }
    hz_was = now;
    if (all < 1)
    {
        all = 1;
    }
    nprocs = (short)gemdos_call(0x1fe, "wlw", 1, (long)procs, MAX_PROCS);
    if (nprocs < 0)
    {
        nprocs = 0;
    }
    if (nprocs > MAX_PROCS)
    {
        nprocs = MAX_PROCS;
    }
    for (i = 0; i < nspaces; i++)
    {
        spaces[i].busy = 0;
    }
    for (i = 0; i < napps; i++)
    {
        apps[i].busy = 0;
    }
    for (i = 0; i < nprocs; i++)
    {
        PROC *p = &procs[i];
        SPACE *s;
        used = p->usr + p->sys;
        for (k = 0; k < nwas && was[k].pid != p->pid; k++)
        {
        }
        used = k < nwas && used > was[k].ticks ? used - was[k].ticks : 0;
        for (k = 0; k < napps; k++)
        {
            if (apps[k].pid == p->tgid)
            {
                if (p->pid == p->tgid)
                {
                    apps[k].nice = p->nice;
                    apps[k].state = p->state;
                }
                apps[k].busy += (short)((used * 1000 + all / 2) / all);
                s = space_of(apps[k].space);
                if (s)
                {
                    s->busy += (short)((used * 1000 + all / 2) / all);
                }
            }
        }
    }
    for (i = 0; i < nprocs; i++)
    {
        was[i].pid = procs[i].pid;
        was[i].ticks = procs[i].usr + procs[i].sys;
    }
    nwas = nprocs;
}

static int look(void)
{
    char *p, *line;
    int i;

    if (command("WORKSPACES"))
    {
        return 0;
    }
    nspaces = nwins = napps = 0;
    for (p = answer; nspaces < MAX_SPACES && (line = next_line(&p)) != NULL; nspaces++)
    {
        SPACE *s = &spaces[nspaces];
        memset(s, 0, sizeof *s);
        s->num = (short)num(&line);
        s->front = *line == 'A';
        line += 2;
        s->w = (short)num(&line);
        s->h = (short)num(&line);
        num(&line);
        if (*line)
        {
            copy_name(s->name, line, sizeof s->name);
        }
        else
        {
            sprintf(s->name, "Workspace %d", s->num);
        }
    }
    for (i = 0; i < nspaces; i++)
    {
        SPACE *s = &spaces[i];
        if (!command("IN %d LOOK", s->num))
        {
            s->look = answer[0] == '-' ? 0 : (short)(atoi(answer) + 1);
        }
        if (!command("IN %d PROGRAMS", s->num))
        {
            for (p = answer; napps < MAX_APPS && (line = next_line(&p)) != NULL; napps++)
            {
                APP *a = &apps[napps];
                memset(a, 0, sizeof *a);
                a->space = s->num;
                a->id = (short)num(&line);
                a->pid = (short)num(&line);
                a->menu = *line != 'N';
                line += 2;
                a->wins = (short)num(&line);
                a->can = (short)num(&line);
                copy_name(a->name, line, sizeof a->name);
            }
        }
        if (!command("IN %d WINDOWS", s->num))
        {
            for (p = answer; nwins < MAX_WINS && (line = next_line(&p)) != NULL; nwins++)
            {
                WIN *w = &wins[nwins];
                memset(w, 0, sizeof *w);
                w->space = s->num;
                w->handle = (short)num(&line);
                w->app = (short)num(&line);
                w->x = (short)num(&line);
                w->y = (short)num(&line);
                w->w = (short)num(&line);
                w->h = (short)num(&line);
                w->top = *line == 'A';
                copy_name(w->name, line + 2, sizeof w->name);
            }
        }
    }
    if (!space_of(chosen))
    {
        for (i = 0; i < nspaces; i++)
        {
            if (spaces[i].front)
            {
                chosen = spaces[i].num;
            }
        }
    }
    return 1;
}

/* ---- the yard --------------------------------------------------------------- */

#define LABEL 20                        /* below each picture */
#define GAP   14

static void lay_out(void)               /* as large as they can be, all in the same scale */
{
    GRECT r;
    int cols, rows, best = 1, i, big = 1;
    long scale, most = 0, sw = 1, sh = 1;

    ctl_rect(&main_yard, &r);
    for (i = 0; i < nspaces; i++)
    {
        if (spaces[i].w > sw)
        {
            sw = spaces[i].w;
        }
        if (spaces[i].h > sh)
        {
            sh = spaces[i].h;
        }
    }
    for (cols = 1; cols <= nspaces; cols++)
    {
        long a, b;
        rows = (nspaces + cols - 1) / cols;
        a = ((r.w - GAP) / cols - GAP) * 1000L / sw;
        b = ((r.h - GAP) / rows - GAP - LABEL) * 1000L / sh;
        scale = a < b ? a : b;
        if (scale > most)
        {
            most = scale;
            best = cols;
            big = rows;
        }
    }
    for (i = 0; i < nspaces; i++)
    {
        SPACE *s = &spaces[i];
        int cw = (r.w - GAP) / best, ch = (r.h - GAP) / big;
        s->sw = (short)(s->w * most / 1000);
        s->sh = (short)(s->h * most / 1000);
        s->x = (short)(GAP / 2 + cw * (i % best) + (cw - s->sw) / 2);
        s->y = (short)(GAP / 2 + ch * (i / best) + (ch - LABEL - s->sh) / 2);
    }
}

static void small(const SPACE *s, const WIN *w, int *x, int *y, int *wide, int *high)
{
    *x = s->x + (int)((long)w->x * s->sw / s->w);
    *y = s->y + (int)((long)w->y * s->sh / s->h);
    *wide = (int)((long)w->w * s->sw / s->w);
    *high = (int)((long)w->h * s->sh / s->h);
    if (*wide < 10)
    {
        *wide = 10;
    }
    if (*high < 8)
    {
        *high = 8;
    }
}

/* each program has its own colour, the same in all pictures */
static long colour_of(const char *name)
{
    static const long rgb[] = { 0xE8743B, 0x4C9BE8, 0x5DB85C, 0xC065D0, 0xE0B02C, 0x35B6B0, 0xE0607E, 0x8A84E2 };
    unsigned n = 0;
    while (*name)
    {
        n = n * 31 + (unsigned char)*name++;
    }
    return rgb[n % 8];
}

static void text_in(int x, int y, int wide, const char *t, int pen)
{
    int n = strlen(t);
    while (n > 0 && draw_textn_width(t, n) > wide)
    {
        n--;
    }
    draw_color(pen);
    draw_textn(x, y, t, n);
}

static int ox, oy;                      /* where the yard is on the screen */

static int flush(SHAPES *s)             /* a list is short: draw it, and begin the next */
{
    int ok = shp_draw(app_vdi, s);
    shp_begin(s, ox, oy);
    return ok;
}

static void draw_window(SHAPES *s, const WIN *w, int x, int y, int wide, int high, int moving)
{
    APP *a = app_of(w->app);
    int ours = a && real(a), bar = high > 24 ? 9 : 4;
    long c = ours ? colour_of(a->name) : 0x9AA4AE;

    shp_alpha(s, moving ? 200 : ours ? 256 : 120);
    shp_shadow(s, SHP(x), SHP(y + 2), SHP(wide), SHP(high), SHP(3), SHP(moving ? 9 : 4));
    shp_rgb(s, 0xF6F8FA);
    shp_fill(s);
    shp_round(s, SHP(x), SHP(y), SHP(wide), SHP(high), SHP(3));
    shp_rgb(s, c);
    shp_fill(s);
    shp_corners(s, SHP(x), SHP(y), SHP(wide), SHP(bar), SHP(3), SHP(3), 0, 0);
    shp_rgb(s, w->top || moving ? 0x182430 : 0x6A7680);
    shp_stroke(s, SHP(w->top || moving ? 1.5 : 0.5), 0);
    shp_round(s, SHP(x), SHP(y), SHP(wide), SHP(high), SHP(3));
    shp_alpha(s, 256);
    shp_fill(s);
    if (s->n > SHP_MOST - 160)          /* as much as possible at once: one does not see it grow */
    {
        flush(s);
    }
}

static void name_window(const WIN *w, int x, int y, int wide, int high)
{
    APP *a = app_of(w->app);
    if (a && real(a) && wide > 40 && high > 26)
    {
        text_in(x + 5, y + 9 + (high - 9 - draw_text_height()) / 2, wide - 10, a->name, BLACK);
    }
}

void yard_draw(FORM *f, CONTROL *c)
{
    static SHAPES s;
    GRECT r;
    WIN *w, *mine = NULL;
    int x, y, wide, high, i, k;

    ctl_rect(c, &r);
    lay_out();
    draw_origin(&ox, &oy);
    shp_begin(&s, ox, oy);
    shp_linear(&s, 0, 0, 0, SHP(r.h));
    shp_stop(&s, 0, 256, 0x33414E);
    shp_stop(&s, 256, 256, 0x1C252E);
    shp_box(&s, 0, 0, SHP(r.w), SHP(r.h));
    for (i = 0; i < nspaces; i++)
    {
        SPACE *p = &spaces[i];
        if (p->num == chosen)
        {
            shp_rgb(&s, 0xFFC83D);
            shp_fill(&s);
            shp_round(&s, SHP(p->x - 4), SHP(p->y - 4), SHP(p->sw + 8), SHP(p->sh + 8), SHP(8));
        }
        shp_linear(&s, SHP(p->x), SHP(p->y), SHP(p->x), SHP(p->y + p->sh));
        shp_stop(&s, 0, 256, p->front ? 0x8CC4EE : 0x7F95A8);
        shp_stop(&s, 256, 256, p->front ? 0x4E7F9E : 0x4A5A68);
        shp_round(&s, SHP(p->x), SHP(p->y), SHP(p->sw), SHP(p->sh), SHP(5));
        shp_fill(&s);
        for (k = nwins - 1; k >= 0; k--)            /* the lowest first */
        {
            w = &wins[k];
            if (w->space != p->num)
            {
                continue;
            }
            if (w->handle == held.handle)
            {
                mine = w;
                continue;
            }
            small(p, w, &x, &y, &wide, &high);
            draw_window(&s, w, x, y, wide, high, 0);
        }
    }
    if (mine)                                       /* the one that the mouse has */
    {
        small(space_of(mine->space), mine, &x, &y, &wide, &high);
        draw_window(&s, mine, held.x, held.y, wide, high, 1);
    }
    flush(&s);
    for (i = 0; i < nspaces; i++)
    {
        SPACE *p = &spaces[i];
        text_in(p->x, p->y + p->sh + 5, p->sw, p->name, WHITE);
        for (k = 0; k < nwins; k++)                 /* names only where nothing is above them */
        {
            int m, hidden = 0;
            w = &wins[k];
            if (w->space != p->num || w->handle == held.handle)
            {
                continue;
            }
            small(p, w, &x, &y, &wide, &high);
            for (m = 0; m < k && !hidden; m++)
            {
                int x2, y2, w2, h2;
                if (wins[m].space != p->num)
                {
                    continue;
                }
                small(p, &wins[m], &x2, &y2, &w2, &h2);
                hidden = x2 < x + wide && x2 + w2 > x && y2 < y + high / 2 + 10 && y2 + h2 > y + high / 2 - 6;
            }
            if (!hidden)
            {
                name_window(w, x, y, wide, high);
            }
        }
    }
    if (mine)
    {
        small(space_of(mine->space), mine, &x, &y, &wide, &high);
        name_window(mine, held.x, held.y, wide, high);
    }
}

static SPACE *space_at(int x, int y)
{
    int i;
    for (i = 0; i < nspaces; i++)
    {
        SPACE *s = &spaces[i];
        if (x >= s->x && y >= s->y && x < s->x + s->sw && y < s->y + s->sh + LABEL)
        {
            return s;
        }
    }
    return NULL;
}

/* ---- the list beside it --------------------------------------------------- */

static void list_apps(void)
{
    static short had[MAX_APPS];
    static int nhad;
    short have[MAX_APPS];
    char cell[20];
    int i, k, n = 0, down, by, row;

    for (i = 0; i < napps; i++)
    {
        if (apps[i].space == chosen && real(&apps[i]))
        {
            have[n++] = (short)i;
        }
    }
    for (k = 0, i = n == nhad; i && k < n; k++)
    {
        i = had[k] == apps[have[k]].id;
    }
    if (!i)                                         /* others than before */
    {
        long tag = ctl_value(&main_apps) >= 0 ? table_tag(&main_apps, (int)ctl_value(&main_apps)) : -1;
        by = table_sorted(&main_apps, &down);
        table_clear(&main_apps);
        for (k = 0; k < n; k++)
        {
            had[k] = apps[have[k]].id;
            table_add(&main_apps, apps[have[k]].name, BLACK, had[k]);
        }
        nhad = n;
        if (by >= 0)
        {
            table_sort(&main_apps, by, down);
        }
        for (row = 0; row < table_rows(&main_apps); row++)
        {
            if (table_tag(&main_apps, row) == tag)
            {
                table_pick(&main_apps, row, 1);
            }
        }
    }
    for (row = 0; row < table_rows(&main_apps); row++)
    {
        APP *a = app_of((int)table_tag(&main_apps, row));
        if (!a)
        {
            continue;
        }
        sprintf(cell, "%d.%d", a->busy / 10, a->busy % 10);
        table_set_cell(&main_apps, row, 1, cell);
        table_set_cell(&main_apps, row, 2, a->nice <= -20 ? "Real time" : a->nice < 0 ? "Display" : a->nice < 20 ? "Normal" : "Low");
        table_set_cell(&main_apps, row, 3, a->state == 'T' ? "paused" : a->state == 'R' ? "busy" : "waits");
    }
    if (i)
    {
        table_refresh(&main_apps);
    }
    else
    {
        ctl_redraw(&main_apps);
    }
}

static APP *app_picked(void)
{
    int row = (int)ctl_value(&main_apps);
    return row < 0 ? NULL : app_of((int)table_tag(&main_apps, row));
}

static int paused(void)                             /* are they, in the chosen workspace? */
{
    int i;
    for (i = 0; i < napps; i++)
    {
        if (apps[i].space == chosen && real(&apps[i]) && apps[i].state == 'T')
        {
            return 1;
        }
    }
    return 0;
}

static void show_chosen(void)
{
    SPACE *s = space_of(chosen);
    char line[60];
    if (!s)
    {
        return;
    }
    sprintf(line, "%s: %d%% busy", s->name, (s->busy + 5) / 10);
    if (strcmp(line, ctl_text(&main_which)))
    {
        ctl_set_text(&main_which, line);
    }
    if (ctl_value(&main_theme) != s->look)
    {
        ctl_set(&main_theme, s->look);
    }
    strcpy(line, paused() ? "Go on" : "Pause");
    if (strcmp(line, ctl_text(&main_pause)))
    {
        ctl_set_text(&main_pause, line);
    }
}

static void choose(int n)
{
    chosen = (short)n;
    ctl_set(&main_nice, -1);
    show_chosen();
    list_apps();
    ctl_redraw(&main_yard);
}

static void look_again(FORM *f, CONTROL *c)
{
    int i, same;

    if (held.handle || !look())
    {
        return;
    }
    look_processes();
    if (landing.handle)                             /* it has arrived: to where it was dropped */
    {
        for (i = 0; i < nwins; i++)
        {
            if (wins[i].handle == landing.handle && wins[i].space == landing.space)
            {
                command("IN %d WINDOW %d MOVE %d %d", landing.space, landing.handle, landing.x, landing.y);
                landing.handle = 0;
                break;
            }
        }
        if (landing.handle && --landing.tries <= 0)
        {
            landing.handle = 0;
        }
    }
    same = nspaces == old_nspaces && nwins == old_nwins && !memcmp(wins, old_wins, nwins * sizeof *wins);
    for (i = 0; same && i < nspaces; i++)
    {
        same = spaces[i].num == old_spaces[i].num && spaces[i].front == old_spaces[i].front && !strcmp(spaces[i].name, old_spaces[i].name);
    }
    if (!same)
    {
        memcpy(old_wins, wins, sizeof wins);
        memcpy(old_spaces, spaces, sizeof spaces);
        old_nwins = nwins;
        old_nspaces = nspaces;
        ctl_redraw(&main_yard);
    }
    show_chosen();
    list_apps();
}

static void soon(void)                              /* something was done: look at once */
{
    look_again(NULL, NULL);
}

/* ---- what the user does -------------------------------------------------------- */

void main_open(FORM *f, CONTROL *c)
{
    if (!look())
    {
        app_say("Marshal is for SpriNTtoMac.");
        app_quit();
        return;
    }
    look_processes();
    ctl_set(&main_nice, -1);
    choose(chosen);
    app_every(EVERY, look_again);
}

void main_resize(FORM *f, CONTROL *c)
{
    lay_out();
}

void yard_click(FORM *f, CONTROL *c)
{
    SPACE *s = space_at(f->x, f->y), *to;
    WIN *w = NULL;
    APP *a;
    int i, x = 0, y = 0, wide, high, dx, dy, moved = 0;

    if (!s)
    {
        return;
    }
    for (i = 0; i < nwins && !w; i++)               /* from the top */
    {
        if (wins[i].space == s->num && (a = app_of(wins[i].app)) != NULL && real(a))
        {
            small(s, &wins[i], &x, &y, &wide, &high);
            if (f->x >= x && f->y >= y && f->x < x + wide && f->y < y + high)
            {
                w = &wins[i];
            }
        }
    }
    if (f->clicks > 1)                              /* go there */
    {
        command("WORKSPACE %d", s->num);
        if (w)
        {
            command("WINDOW %d FRONT", w->handle);
        }
        return;
    }
    if (s->num != chosen)
    {
        choose(s->num);
    }
    if (!w)
    {
        return;
    }
    dx = f->x - x;
    dy = f->y - y;
    while (form_drag(f))
    {
        if (!moved && abs(f->x - dx - x) + abs(f->y - dy - y) < 4)
        {
            continue;
        }
        moved = 1;
        held.handle = w->handle;
        held.x = (short)(f->x - dx);
        held.y = (short)(f->y - dy);
        ctl_redraw(&main_yard);
    }
    if (!moved)
    {
        return;
    }
    x = held.x;
    y = held.y;
    held.handle = 0;
    to = space_at(f->x, f->y);
    if (to)
    {
        int wx = (int)((long)(x - to->x) * to->w / to->sw), wy = (int)((long)(y - to->y) * to->h / to->sh);
        a = app_of(w->app);
        if (to->num == w->space)
        {
            command("IN %d WINDOW %d MOVE %d %d", to->num, w->handle, wx, wy);
        }
        else if (!a || command("APP %d GOTO %d", a->id, to->num))
        {
            app_say("This program cannot go there: the workspaces must have the same colours and letters, and windows as layers.");
        }
        else
        {
            landing.handle = w->handle;
            landing.space = to->num;
            landing.x = (short)wx;
            landing.y = (short)wy;
            landing.tries = 10;
            chosen = to->num;
        }
    }
    evnt_timer(60);
    old_nwins = -1;
    soon();
}

static void signal_all(int sig)
{
    int i;
    for (i = 0; i < napps; i++)
    {
        if (apps[i].space == chosen && real(&apps[i]) && !is_me(&apps[i]))
        {
            gemdos_call(0x111, "ww", apps[i].pid, sig);
        }
    }
    soon();
}

void space_new(FORM *f, CONTROL *c)
{
    command("WORKSPACE NEW");
}

void space_show(FORM *f, CONTROL *c)
{
    command("WORKSPACE %d", chosen);
}

void space_close(FORM *f, CONTROL *c)
{
    if (app_yes("Close this workspace? Its programs are asked to end."))
    {
        if (command("WORKSPACE CLOSE %d", chosen))
        {
            app_say("This one stays: it is the first, or a program does not want to end.");
        }
        soon();
    }
}

void space_tile(FORM *f, CONTROL *c)
{
    SPACE *s = space_of(chosen);
    int list[MAX_WINS], n = 0, i, cols, rows, cw, ch;
    APP *a;

    for (i = 0; i < nwins; i++)
    {
        if (wins[i].space == chosen && (a = app_of(wins[i].app)) != NULL && real(a) && a->state != 'T')
        {
            list[n++] = i;
        }
    }
    if (!s || !n)
    {
        return;
    }
    for (cols = 1; cols * cols < n; cols++)
    {
    }
    rows = (n + cols - 1) / cols;
    cw = (s->w - 110) / cols;                       /* the dock keeps its place */
    ch = (s->h - 30) / rows;
    for (i = 0; i < n; i++)
    {
        command("IN %d WINDOW %d SIZE %d %d", chosen, wins[list[i]].handle, cw - 8, ch - 8);
        evnt_timer(30);
        command("IN %d WINDOW %d MOVE %d %d", chosen, wins[list[i]].handle, 4 + cw * (i % cols), 24 + ch * (i / cols));
    }
    evnt_timer(100);
    soon();
}

void space_cascade(FORM *f, CONTROL *c)
{
    int i, n = 0;
    APP *a;
    for (i = nwins - 1; i >= 0; i--)
    {
        if (wins[i].space == chosen && (a = app_of(wins[i].app)) != NULL && real(a) && a->state != 'T')
        {
            command("IN %d WINDOW %d MOVE %d %d", chosen, wins[i].handle, 16 + 28 * n, 30 + 26 * n);
            n++;
        }
    }
    evnt_timer(100);
    soon();
}

void space_pause(FORM *f, CONTROL *c)
{
    signal_all(paused() ? SIG_CONT : SIG_STOP);
}

void space_go(FORM *f, CONTROL *c)
{
    signal_all(SIG_CONT);
}

void space_quit(FORM *f, CONTROL *c)
{
    int i;
    if (!app_yes("Ask all programs of this workspace to end?"))
    {
        return;
    }
    for (i = 0; i < napps; i++)
    {
        if (apps[i].space == chosen && real(&apps[i]) && !is_me(&apps[i]))
        {
            command("QUIT %d", apps[i].id);
        }
    }
    soon();
}

void theme_changed(FORM *f, CONTROL *c)
{
    int n = (int)ctl_value(&main_theme);
    if (n > 0)
    {
        command("IN %d LOOK %d", chosen, n - 1);
    }
    else
    {
        command("IN %d LOOK -", chosen);
    }
    soon();
}

/* the nice level of every program of the workspace, with all its threads */
void nice_changed(FORM *f, CONTROL *c)
{
    int n = (int)ctl_value(&main_nice), i, k;
    if (n < 0 || n > 3)
    {
        return;
    }
    for (i = 0; i < napps; i++)
    {
        if (apps[i].space != chosen || !real(&apps[i]))
        {
            continue;
        }
        for (k = 0; k < nprocs; k++)
        {
            if (procs[k].tgid == apps[i].pid)
            {
                gemdos_call(0x127, "ww", procs[k].pid, levels[n] - procs[k].nice);
            }
        }
    }
    soon();
}

void apps_changed(FORM *f, CONTROL *c)
{
}

void app_show(FORM *f, CONTROL *c)
{
    APP *a = app_picked();
    if (a)
    {
        command("WORKSPACE %d", a->space);
        command("APP %d", a->id);
    }
}

void app_pause(FORM *f, CONTROL *c)
{
    APP *a = app_picked();
    if (a && !is_me(a))
    {
        gemdos_call(0x111, "ww", a->pid, a->state == 'T' ? SIG_CONT : SIG_STOP);
        soon();
    }
}

void app_end(FORM *f, CONTROL *c)
{
    APP *a = app_picked();
    if (a)
    {
        command("QUIT %d", a->id);
        soon();
    }
}
