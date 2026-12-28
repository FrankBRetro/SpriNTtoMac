/*
 * stapley.c - Stapley: watches what is on top, and has a suggestion for it
 *
 * He knows the names of the programs, the titles of their windows, which processes there are,
 * how busy the machine is and where the mouse is.  With STREX he asks a program that has a
 * port, too: the scripts in STAPLEY.TXT say what for.  All of that stays in this machine, and
 * is forgotten.  A program that wants to tell him something finds him at STAPLEY.1.
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <gem.h>
#include <osbind.h>
#include <mintbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../demos/fpu.h"
#include "stapley.h"
#include "../taskman/rexxst.h"

#define PLACE       "C:\\STAPLEY\\"
#define STREX       "C:\\STREX\\"
#define WF_GLASS    0x5753              /* our AES: see its aesdefs.h */
/* + 16: also on top of a workspace with an ST's screen */
#define WF_TAB      0x5755
#define WF_TITLE    0x5756
#define FLOATS      8                   /* above the others, and never active */
#define WIDE        210                 /* his window */
#define HIGH        190
#define KEY_R       0xff                /* the colour that nobody sees */
#define KEY_GB      0x00ff
#define CALLED      0x5354              /* his own message: somebody wants help */
#define LINES       10
#define MARGIN      14
#define TAIL        22

enum { P_KEY = 16, P_YELLOW, P_EDGE, P_TEXT, P_BUTTON, P_DARK, P_RED };

static short vh, him = -1, bubble = -1, id;
static GRECT desk, at, bub;
static BODY b;
static long now, born;                  /* 1/200 seconds */

/* what he says */
static char text[TIP_TEXT];
static char *line[LINES];
static int lines, fh, buttons;
static int number;                      /* a large one in the bubble, in place of words */
static struct { const char *name; int what; GRECT r; } button[3];
enum { ANSWER_NOTHING, DO_IT, OTHER, GO_AWAY, OK_THEN };
static TIP *tip, *asking;             /* asking: a script finds out whether it fits */
static long asked;
static int quietly;                     /* asked between the suggestions */
static int tied;                        /* what he says is about the program on top */
static RxsPort *port;
static long said, next_tip, talks;      /* when it began; when there is something new; jaw until */
static int fuse;                        /* a script has lit it */
static int guide;                       /* he leads a tour: only says what he is told to */
static int walking, walk_x, walk_y;     /* on his way there */
static int refused, leaving, asleep, eager;  /* eager: somebody wants help */

/* what goes on */
static char app[12], title[80];
static long on_top;                     /* since when */
static long still;                      /* the mouse has not moved since then */
static int load, windows;               /* tenths */


#define max(a, b)   ((a) > (b) ? (a) : (b))
#define min(a, b)   ((a) < (b) ? (a) : (b))

static long hz200(void)
{
    return *(volatile long *)0x4ba;
}


static int any(int n)
{
    return (int)((unsigned)rand() % n);
}


/* ---- the bubble ---- */

static void colour(short pen, short r, short g, short bl)
{
    short rgb[3];

    rgb[0] = r * 1000L / 255;
    rgb[1] = g * 1000L / 255;
    rgb[2] = bl * 1000L / 255;
    vs_color(vh, pen, rgb);
}


/* an outline font without serifs, else a book face, else the system font */
static void fonts(void)
{
    char name[40];
    short d, i, n, font, best = 1, worth, most = 0;

    vst_alignment(vh, 0, 5, &d, &d);
    vswr_mode(vh, MD_TRANS);
    if (vq_gdos())
    {
        n = vst_load_fonts(vh, 0);
        for (i = 2; i <= n + 1; i++)
        {
            font = vqt_name(vh, i, name);
            if ((font <= 1) || strstr(name, "Bold") || strstr(name, "Italic") || strstr(name, "Black") || strstr(name, "Mono"))
                continue;
            worth = strstr(name, "Swiss") || strstr(name, "Sans") || strstr(name, "Humanist") ? 3
                  : strstr(name, "Charter") || strstr(name, "Dutch") ? 2 : 0;
            if (worth > most)
            {
                most = worth;
                best = font;
            }
        }
    }
    vst_font(vh, best);
    if (best > 1)
        vst_point(vh, 11, &d, &d, &d, &d);
    else
        vst_height(vh, 13, &d, &d, &d, &d);
    fh = d + 3;
}


static int wide(const char *s)
{
    short e[8];

    vqt_extent(vh, s, e);

    return e[2] - e[0];
}


static void round_box(int x, int y, int w, int h, short pen)
{
    short p[4];

    p[0] = x;
    p[1] = y;
    p[2] = x + w - 1;
    p[3] = y + h - 1;
    vsf_interior(vh, 1);
    vsf_perimeter(vh, 0);
    vsf_color(vh, pen);
    v_rfbox(vh, p);
}


static void tail(int inside, short pen)
{
    short p[8], x = bub.g_x + bub.g_w - 62, y = bub.g_y + bub.g_h - TAIL - 1;

    p[0] = x + inside;
    p[1] = y - inside;
    p[2] = x + 26 - inside;
    p[3] = y - inside;
    p[4] = x + 34 - inside;
    p[5] = y + TAIL - 1 - inside * 3;
    p[6] = p[0];
    p[7] = p[1];
    vsf_color(vh, pen);
    v_fillarea(vh, 3, p);
}


static void draw_bubble(void)
{
    short p[4];
    int i, h = bub.g_h - TAIL;

    if (bubble <= 0)
        return;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    p[0] = bub.g_x;
    p[1] = bub.g_y;
    p[2] = bub.g_x + bub.g_w - 1;
    p[3] = bub.g_y + bub.g_h - 1;
    vs_clip(vh, 1, p);
    vsf_interior(vh, 1);
    vsf_color(vh, P_KEY);
    p[0]++;                             /* the rim of the window is never seen */
    p[1]++;
    p[2]--;
    p[3]--;
    vr_recfl(vh, p);
    round_box(bub.g_x, bub.g_y, bub.g_w, h, P_EDGE);
    tail(0, P_EDGE);
    round_box(bub.g_x + 1, bub.g_y + 1, bub.g_w - 2, h - 2, P_YELLOW);
    tail(1, P_YELLOW);
    vst_color(vh, P_TEXT);
    if (number)
    {
        short d;
        char s[4];

        s[0] = number / 10 + '0';
        s[1] = number % 10 + '0';
        s[2] = '\0';
        vst_point(vh, 40, &d, &d, &d, &d);
        vst_color(vh, P_RED);
        v_gtext(vh, bub.g_x + (bub.g_w - wide(s + (number < 10))) / 2, bub.g_y + 16, s + (number < 10));
        vst_point(vh, 11, &d, &d, &d, &d);
        vst_color(vh, P_TEXT);
    }
    for (i = 0; i < lines; i++)
        v_gtext(vh, bub.g_x + MARGIN, bub.g_y + MARGIN - 3 + i * fh, line[i]);
    for (i = 0; i < buttons; i++)
    {
        GRECT *r = &button[i].r;

        round_box(r->g_x, r->g_y, r->g_w, r->g_h, P_EDGE);
        round_box(r->g_x + 1, r->g_y + 1, r->g_w - 2, r->g_h - 2, P_BUTTON);
        v_gtext(vh, r->g_x + (r->g_w - wide(button[i].name)) / 2, r->g_y + 4, button[i].name);
    }
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}


static void hush(void)
{
    if (bubble > 0)
    {
        wind_close(bubble);
        wind_delete(bubble);
    }
    bubble = -1;
    buttons = 0;
    talks = 0;
    next_tip = now + 200L * (45 + any(50));
}


static void place_bubble(void)
{
    int i, x, y;

    bub.g_x = at.g_x + at.g_w / 2 - bub.g_w + 40;
    bub.g_y = at.g_y - bub.g_h + 22;
    if (bub.g_x < desk.g_x)
        bub.g_x = desk.g_x;
    if (bub.g_x + bub.g_w > desk.g_x + desk.g_w)
        bub.g_x = desk.g_x + desk.g_w - bub.g_w;
    if (bub.g_y < desk.g_y)
        bub.g_y = desk.g_y;
    x = bub.g_x + MARGIN;
    y = bub.g_y + MARGIN + lines * fh + 4;
    for (i = 0; i < buttons; i++)
    {
        button[i].r.g_x = x;
        button[i].r.g_y = y;
        x += button[i].r.g_w + 8;
    }
}


static void add_button(const char *name, int what)
{
    button[buttons].name = name;
    button[buttons].what = what;
    button[buttons].r.g_w = wide(name) + 22;
    button[buttons++].r.g_h = fh + 7;
}


static void say(const char *what, const char *yes)
{
    char *p;
    int i, w, all;

    if (bubble > 0)
        hush();
    strncpy(text, what, sizeof(text) - 1);
    for (p = text, lines = 0; p && (lines < LINES); lines++)
    {
        line[lines] = p;
        p = strchr(p, '|');
        if (p)
            *p++ = '\0';
    }
    buttons = 0;
    if (guide)
        ;                               /* nobody has to press anything */
    else if (yes)
    {
        add_button(yes, DO_IT);
        add_button("Something else", OTHER);
        add_button("No!", GO_AWAY);
    }
    else
        add_button(any(2) ? "OK" : "Thanks, I suppose", OK_THEN);
    for (i = 0, w = 120; i < lines; i++)
        w = max(w, wide(line[i]));
    for (i = 0, all = -8; i < buttons; i++)
        all += button[i].r.g_w + 8;
    bub.g_w = max(w, all) + 2 * MARGIN;
    bub.g_h = lines * fh + (buttons ? 4 + fh + 7 : 0) + 2 * MARGIN + TAIL;
    place_bubble();
    bubble = wind_create(0, bub.g_x, bub.g_y, bub.g_w, bub.g_h);
    if (bubble <= 0)
        return;
    wind_set(bubble, WF_TAB, FLOATS | 16, 0, 0, 0);
    wind_set(bubble, WF_GLASS, 0, 0, KEY_R, KEY_GB);
    wind_open(bubble, bub.g_x, bub.g_y, bub.g_w, bub.g_h);
    draw_bubble();
    said = now;
    tied = 0;
    talks = now + 60 + strlen(what) * 5L;
}


/* ---- what the others do ---- */

static void name_of(short who, char *d)
{
    char name[20];
    short type, pid, more;
    int i;

    strcpy(d, "");
    for (more = appl_search(0, name, &type, &pid); more; more = appl_search(1, name, &type, &pid))
        if (pid == who)
        {
            for (i = 0; (i < 8) && name[i] && (name[i] != ' '); i++)
                d[i] = name[i];
            d[i] = '\0';
        }
}


/* the title of another program's window, and whose it is; -1: this AES cannot tell */
static short title_of(short window)
{
    static long addr[2];
    static short control[5] = { 104, 4, 5, 0, 0 };      /* wind_get() with an address */
    short in[4], out[6];
    AESPB p;

    in[0] = window;
    in[1] = WF_TITLE;
    in[2] = (short)((long)title >> 16);
    in[3] = (short)(long)title;
    title[0] = '\0';
    p.control = control;
    p.global = aes_global;
    p.intin = in;
    p.intout = out;
    p.addrin = addr;
    p.addrout = addr;
    aes(&p);

    return out[0] ? out[1] : -1;
}


/* tenths of a processor that is busy, all of them together */
static int busy(void)
{
    char s[40];
    long h = Fopen("U:\\KERN\\loadavg", 0), n;
    int whole = 0, i;

    if (h < 0)
        return 0;
    n = Fread((short)h, sizeof(s) - 1, s);
    Fclose((short)h);
    s[n > 0 ? n : 0] = '\0';
    for (i = 0; s[i] >= '0' && s[i] <= '9'; i++)
        whole = whole * 10 + s[i] - '0';

    return whole * 10 + (s[i] == '.' ? s[i + 1] - '0' : 0);
}


static void watch(void)
{
    static short mx, my;
    short top, owner, d, x, y, k, i;
    char name[12];

    graf_mkstate(&x, &y, &d, &k);
    if ((x != mx) || (y != my) || d)
        still = now;
    mx = x;
    my = y;

    wind_get(0, WF_TOP, &top, &owner, &d, &d);
    if (top > 0)
    {
        d = title_of(top);
        if (d >= 0)
            owner = d;
        name_of(owner, name);
    }
    else
    {
        title[0] = '\0';
        strcpy(name, "EMUDESK");
    }
    if (strcmp(name, app))
    {
        strcpy(app, name);
        on_top = now;
    }
    load = busy();
    for (i = 1, windows = 0; i < 40; i++)
    {
        wind_get(i, WF_CURRXYWH, &x, &y, &d, &k);
        windows += (d > 0) && (k > 0);
    }
}


static int is_for(const TIP *t)
{
    const char *p = t->app;
    int n;

    for (;;)
    {
        n = strcspn(p, ",");
        if (n && !strncmp(app, p, n))
            return 1;
        if (!p[n])
            return 0;
        p += n + 1;
    }
}


/* does it fit now? */
static int fits(const TIP *t)
{
    long secs = (now - on_top) / 200;

    if (strcmp(t->app, "*") && !is_for(t))
        return 0;
    if (t->title[0] && !strstr(title, t->title))
        return 0;
    if (t->used && (now - t->used < 200L * t->again))
        return 0;
    switch (t->when)
    {
    case 'T':
        return eager || (secs >= t->n);
    case 'B':
        return load >= t->n;
    case 'W':
        return windows - 2 >= t->n;
    case 'F':
        return (Malloc(-1L) >> 20) + (Mxalloc(-1L, 1) >> 20) < t->n;
    case 'I':
        return (now - still) / 200 >= t->n;
    case 'R':
    case 'D':
        return t->seen;
    }

    return 0;
}


/* which commands are running?  They are quick, so this is asked often */
static void commands(void)
{
    static struct
    {
        short pid, tgid, ppid;
        char state, cpu;
        unsigned long user, sys, mem;
        char name[16];
        short nice, reserved[3];
    } list[100];
    static int first = 1;
    long n = trap_1_wwlw((short)0x1fe, (short)1, (long)list, (short)100);
    int i, k;

    for (i = 0; i < tip_count; i++)
    {
        TIP *t = &tips[i];

        if ((t->when != 'R') || t->seen)
            continue;
        for (k = 0; k < min(n, 100); k++)
            if (!strcasecmp(list[k].name, t->run))
            {
                t->seen = 1;
                if (!first && (bubble <= 0) && fits(t) && (now - said > 200L * 25))
                    next_tip = now + 100;       /* that is worth a word */
            }
    }
    first = 0;
}


static int script(const TIP *t, int check);
static void called(void);


static void suggest(void)
{
    TIP *best = NULL;
    int i, n = 0;

    for (i = 0; i < tip_count; i++)     /* what is for this program comes first */
        if (strcmp(tips[i].app, "*") && fits(&tips[i]) && !any(++n))
            best = &tips[i];
    if (!best || !any(4))
        for (i = n = 0; i < tip_count; i++)
            if (!strcmp(tips[i].app, "*") && (tips[i].when != 'R') && (tips[i].when != 'D') && fits(&tips[i]) && !any(++n))
                best = &tips[i];
    for (i = 0; i < tip_count; i++)     /* what has just happened is the best of all */
        if (((tips[i].when == 'R') || (tips[i].when == 'D')) && fits(&tips[i]))
        {
            best = &tips[i];
            tips[i].seen = 0;
        }
    if (!best)
    {
        next_tip = now + 200L * 4;
        return;
    }
    best->used = now;
    if (best->check)                    /* first he finds out */
    {
        if (script(best, 1))
        {
            asking = best;
            asked = now;
            quietly = 0;
        }
        else
            next_tip = now + 60;
        return;
    }
    eager = 0;
    tip = best;
    say(tip->say, tip->button[0] ? tip->button : NULL);
    tied = strcmp(tip->app, "*") != 0;
}


/* ---- what he does ---- */

static int run(const char *program, const char *arg)
{
    static char tail_line[128];

    tail_line[0] = strlen(arg);
    strcpy(tail_line + 1, arg);

    return shel_write(1, 1, 100, (char *)program, tail_line);
}


static int script(const TIP *t, int check)
{
    const char *name = check ? PLACE "ASK.REX" : PLACE "NOW.REX";
    char tail[60];
    int i;

    if ((Fattrib(STREX "RX.PRG", 0, 0) < 0) || !tips_script(t, check, name))
        return 0;
    if (appl_find("REXXD   ") < 0)
    {
        run(STREX "REXXD.PRG", "");
        for (i = 0; (i < 50) && (appl_find("REXXD   ") < 0); i++)
            evnt_timer(100L);
        evnt_timer(500L);
    }
    strcpy(tail, "-m 0 -q ");
    strcat(tail, name);
    run(Fattrib(STREX "RX030.PRG", 0, 0) < 0 ? STREX "RX.PRG" : STREX "RX030.PRG", tail);

    return 1;
}


static void do_it(void)
{
    if (!script(tip, 0))
        say("I would love to, but I cannot find|STREX in C:\\STREX.", NULL);
}


/* the answer of a script that finds out whether a tip fits */
static void checked(void)
{
    static char s[TIP_TEXT + 60], what[40];
    char *words, *yes;
    TIP *t = asking;
    long h, n;

    if (!t)
        return;
    if (Frename(0, PLACE "YES.NEW", PLACE "YES.TXT") < 0)
    {
        if (now - asked > 200L * 12)            /* it hangs, or was ended */
            asking = NULL;
        return;
    }
    evnt_timer(30L);
    h = Fopen(PLACE "YES.TXT", 0);
    n = h >= 0 ? Fread((short)h, sizeof(s) - 1, s) : 0;
    if (h >= 0)
        Fclose((short)h);
    Fdelete(PLACE "YES.TXT");
    asking = NULL;
    s[max(n, 0)] = '\0';
    if (strncmp(s, "YES", 3) || (bubble > 0) || leaving
     || (strcmp(t->app, "*") && !is_for(t)))    /* another program is on top by now */
    {
        t->used = now - 200L * max(0, t->again - 20);       /* he asks again in a while */
        if (!quietly)
            next_tip = now + 60;
        return;
    }
    s[strcspn(s, "\r\n")] = '\0';
    words = s + strlen(s) + 1;
    words += strspn(words, "\r\n");
    yes = words + strcspn(words, "\r\n");
    if (*yes)
        *yes++ = '\0';
    yes += strspn(yes, "\r\n");
    yes[strcspn(yes, "\r\n")] = '\0';
    strncpy(what, *yes ? yes : t->button, sizeof(what) - 1);
    t->used = now;
    eager = 0;
    tip = t;
    say(*words ? words : t->say, what[0] && strcmp(what, "-") ? what : NULL);
    tied = strcmp(t->app, "*") != 0;
}


/* has a script something to say? */
static void told(void)
{
    static char s[TIP_TEXT];
    long h, n;

    if (Frename(0, PLACE "TOLD.NEW", PLACE "TOLD.TXT") < 0)
        return;
    evnt_timer(50L);                    /* it may still be writing */
    h = Fopen(PLACE "TOLD.TXT", 0);
    n = h >= 0 ? Fread((short)h, sizeof(s) - 1, s) : 0;
    if (h >= 0)
        Fclose((short)h);
    Fdelete(PLACE "TOLD.TXT");
    if (n <= 0)
        return;
    s[n] = '\0';
    s[strcspn(s, "\r\n")] = '\0';
    say(s, NULL);
}


static void spit(void)
{
    int i;

    for (i = 0; i < STAPLES; i++)
        if (!b.staple[i].on)
        {
            STAPLE *s = &b.staple[i];

            s->on = 1;
            s->x = -1.7f;
            s->y = 0.3f;
            s->z = 0;
            s->vx = -1.3f - any(100) * 0.012f;
            s->vy = 3.4f + any(100) * 0.018f;
            s->vz = (any(100) - 50) * 0.016f;
            s->turn = any(360);
            break;
        }
}


static void answer(int what)
{
    static const char *const hurt[] =
    {
        "Fine.|I will be over here.|Holding things together. As always.",
        "You did not even read it.",
        "One day you will have two sheets|of paper, and then you will be sorry."
    };

    hush();
    switch (what)
    {
    case DO_IT:
        refused = 0;
        b.jaw = 26;
        do_it();
        break;
    case OTHER:
        next_tip = now + 60;
        break;
    case GO_AWAY:
        if (++refused >= 4)
        {
            say("Four times no. I can take a hint.|You know where the stationery is.", NULL);
            leaving = 1;
            break;
        }
        say(hurt[refused - 1], NULL);
        break;
    case OK_THEN:
        if (leaving)
            leaving = 2;
        else if (eager)
            next_tip = now + 40;
        break;
    }
}


/* ---- how he moves ---- */

static float toward(float a, float to, float part)
{
    return a + (to - a) * part;
}


static void live(float dt)
{
    static long blink, trick, look;
    static float vy, want_turn, look_x, look_y;
    static int kind;
    short mx, my, d;
    float jaw = 4, lid = 0, dx, dy, r;
    int i;

    if (!born)
    {
        born = now;
        b.up = 4.2f;                    /* he drops in */
        vy = -1;
        blink = now + 300;
        trick = now + 1400;
    }
    graf_mkstate(&mx, &my, &d, &d);

    /* where he looks: at the mouse, now and then at you */
    if (now > look)
    {
        look = now + 200 + any(500);
        kind = any(4);
    }
    dx = mx - (at.g_x + at.g_w * 0.4f);
    dy = (at.g_y + at.g_h * 0.4f) - my;
    r = sqrtf(dx * dx + dy * dy) + 60;
    look_x = kind ? dx / r * 1.3f : 0;
    look_y = kind ? dy / r * 1.1f : 0.1f;
    b.look_x = toward(b.look_x, look_x, dt * 9);
    b.look_y = toward(b.look_y, look_y, dt * 9);

    /* he is bored after a while, and asleep if nobody is there */
    asleep = (now - still > 200L * 90) && (bubble <= 0) && !guide;
    if (now > blink)
    {
        lid = 1;
        if (now > blink + 24)
            blink = now + 300 + any(900);
    }
    if (asleep)
    {
        lid = 1;
        jaw = 3 + 2.5f * (float)sin(now * 0.008);
    }
    b.lid = toward(b.lid, lid, dt * 22);

    if (talks > now)                    /* the jaw goes, in words */
        jaw = 6 + fabsf((float)sin(now * 0.085)) * 15 * (0.35f + 0.65f * fabsf((float)sin(now * 0.021)));
    else if ((now > trick) && !asleep)
    {
        trick = now + 900 + any(2200);
        switch (any(5))
        {
        case 0:
            vy = 3.6f;                  /* a hop */
            break;
        case 1:
            b.jaw = 34;                 /* a snap, and something falls out */
            spit();
            break;
        case 2:
            want_turn = any(2) ? 34 : -30;
            break;
        case 3:
            b.jaw = 30;
            for (i = 0; i < 3; i++)
                spit();
            break;
        default:
            want_turn = 0;
            b.lean = 9;
            break;
        }
    }
    if (bubble > 0)
        want_turn = 0;
    b.turn = toward(b.turn, want_turn, dt * 5);
    b.lean = toward(b.lean, 0, dt * 4);
    b.jaw = toward(b.jaw, jaw, dt * (jaw > b.jaw ? 26 : 16));

    /* gravity, and he gives a little */
    if (leaving == 2)
    {
        vy += dt * 26;
        b.up += vy * dt;
    }
    else if ((b.up > 0) || (vy > 0))
    {
        vy -= dt * 13;
        b.up += vy * dt;
        if (b.up <= 0)
        {
            b.up = 0;
            b.squash = fminf(0.34f, -vy * 0.055f);
            b.jaw += -vy * 4;
            vy = vy < -2.5f ? -vy * 0.36f : 0;
        }
    }
    b.squash = toward(b.squash, 0, dt * 9);
    for (i = 0; i < STAPLES; i++)
    {
        STAPLE *s = &b.staple[i];

        if (!s->on)
            continue;
        s->vy -= dt * 11;
        s->x += s->vx * dt;
        s->y += s->vy * dt;
        s->z += s->vz * dt;
        s->turn += dt * 420;
        if (s->y < -0.1f && s->vy < 0)
        {
            s->vy *= -0.4f;
            s->vx *= 0.6f;
            if (++s->on > 3)
                s->on = 0;
        }
    }
}


/* the button went down on him: he is moved, or it was a click */
static void grabbed(void)
{
    short x, y, x0, y0, k, d, moved = 0;

    graf_mkstate(&x0, &y0, &k, &d);
    for (;;)
    {
        graf_mkstate(&x, &y, &k, &d);
        if (!(k & 1))
            break;
        if (moved || (abs(x - x0) > 4) || (abs(y - y0) > 4))
        {
            moved = 1;
            at.g_x += x - x0;
            at.g_y += y - y0;
            x0 = x;
            y0 = y;
            wind_set(him, WF_CURRXYWH, at.g_x, at.g_y, at.g_w, at.g_h);
            if (bubble > 0)
            {
                place_bubble();
                wind_set(bubble, WF_CURRXYWH, bub.g_x, bub.g_y, bub.g_w, bub.g_h);
                draw_bubble();
            }
            b.look_y = 1;
            b.up = 0.25f;
            body_draw(&b, him, WIDE, HIGH);
        }
        evnt_timer(10L);
    }
    if (!moved)
    {
        still = now;
        if (bubble > 0)
            hush();
        else
            suggest();
    }
}


static void click_bubble(void)
{
    short x, y, k, d;
    int i;

    graf_mkstate(&x, &y, &k, &d);
    for (i = 0; i < buttons; i++)
        if ((x >= button[i].r.g_x) && (x < button[i].r.g_x + button[i].r.g_w)
         && (y >= button[i].r.g_y) && (y < button[i].r.g_y + button[i].r.g_h))
            break;
    while (k & 1)
    {
        evnt_timer(10L);
        graf_mkstate(&x, &y, &k, &d);
    }
    if (i < buttons)
        answer(button[i].what);
}


/*
 * What is really of use does not wait for his next idea: a tip with a check that may come
 * again soon is looked at every few seconds, while its program is on top.
 */
static void look(void)
{
    static long next;
    int i;

    if ((now < next) || (bubble > 0) || asking || leaving || (now - said < 200L * 6))
        return;
    next = now + 200L * 3;
    for (i = 0; i < tip_count; i++)
        if (tips[i].check && (tips[i].again <= 60) && strcmp(tips[i].app, "*") && fits(&tips[i]))
        {
            if (!script(&tips[i], 1))
                return;
            asking = &tips[i];
            asked = tips[i].used = now;
            quietly = 1;
            return;
        }
}


/* ---- the end of him ---- */

/* the sound chip has it all: a short tone, higher each time, and then noise that dies away */
static unsigned char tone[] =
    { 0, 0, 1, 0, 7, 0xfe, 8, 13, 0xff, 4, 8, 0, 7, 0xff, 0xff, 0 };
static const unsigned char bang[] =
    { 6, 31, 7, 0xc7, 11, 0, 12, 70, 8, 16, 9, 16, 10, 16, 0, 0, 1, 15, 13, 0, 0xff, 30, 6, 26, 0xff, 40, 6, 31,
      0xff, 60, 7, 0xff, 8, 0, 9, 0, 10, 0, 0xff, 0 };

/* what goes on in between: nobody waits for us */
static void meanwhile(void)
{
    short msg[8], d;

    if (evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 12, &d, &d, &d, &d, &d, &d) & MU_MESAG)
        if (!rxs_message(port, msg) && (msg[0] == WM_REDRAW) && (msg[3] == bubble))
            draw_bubble();
}


static void shake(float much)
{
    now = Supexec(hz200);
    b.look_x = toward(b.look_x, 0, 0.2f);
    b.look_y = toward(b.look_y, 0.1f, 0.2f);
    b.lid = 0;
    b.lean = much * 3 * (float)sin(now * 0.9);
    b.turn = much * 5 * (float)sin(now * 0.7);
    b.jaw = 4 + much * 10 * fabsf((float)sin(now * 0.4));
    b.squash = 0.05f * much * (float)sin(now * 0.55);
    b.hot = much * (0.55f + 0.45f * (float)sin(now * (0.05 + 0.12 * much)));
    body_draw(&b, him, WIDE, HIGH);
    meanwhile();
}


static void count_bubble(void)
{
    place_bubble();
    bubble = wind_create(0, bub.g_x, bub.g_y, bub.g_w, bub.g_h);
    if (bubble > 0)
    {
        wind_set(bubble, WF_TAB, FLOATS | 16, 0, 0, 0);
        wind_set(bubble, WF_GLASS, 0, 0, KEY_R, KEY_GB);
        wind_open(bubble, bub.g_x, bub.g_y, bub.g_w, bub.g_h);
    }
    draw_bubble();
}


static void detonate(void)
{
    long until, last;
    int i;
    short window;
    GRECT all;

    hush();
    for (i = 0; i < STAPLES; i++)
        b.staple[i].on = 0;
    b.up = 0;
    lines = buttons = 0;
    bub.g_w = 104;
    bub.g_h = 84 + TAIL;
    number = 1;
    count_bubble();
    for (number = 1; number <= 10; number++)            /* faster and faster */
    {
        draw_bubble();
        i = 125000L / (500 + number * 70);
        tone[1] = i & 0xff;
        tone[3] = i >> 8;
        Dosound(tone);
        until = Supexec(hz200) + 74 - number * 5;
        while (Supexec(hz200) < until)
            shake(number * 0.1f);
    }
    number = 0;
    if (bubble > 0)                     /* the same one, smaller */
    {
        wind_close(bubble);
        wind_delete(bubble);
    }
    line[0] = "Oh no";
    lines = 1;
    bub.g_w = max(wide(line[0]), 60) + 2 * MARGIN;
    bub.g_h = fh + 2 * MARGIN + TAIL;
    count_bubble();
    until = Supexec(hz200) + 200;
    while (Supexec(hz200) < until)
    {
        b.hot = 0.3f;
        b.lean = b.turn = b.squash = 0;
        b.jaw = 24;
        b.look_x = b.look_y = 0;
        body_draw(&b, him, WIDE, HIGH);
        meanwhile();
    }

    all.g_x = max(desk.g_x, at.g_x - 520);              /* room for all of it */
    all.g_y = max(desk.g_y, at.g_y - 480);
    all.g_w = min(desk.g_x + desk.g_w, at.g_x + at.g_w + 520) - all.g_x;
    all.g_h = min(desk.g_y + desk.g_h, at.g_y + at.g_h + 200) - all.g_y;
    boom_begin(&b);
    window = wind_create(0, all.g_x, all.g_y, all.g_w, all.g_h);
    if (window > 0)
    {
        wind_set(window, WF_TAB, FLOATS | 16, 0, 0, 0);
        wind_set(window, WF_GLASS, 0, 0, 0, 0);
        wind_open(window, all.g_x, all.g_y, all.g_w, all.g_h);
        Dosound(bang);
        last = Supexec(hz200);
        for (i = 0;; i++)
        {
            now = Supexec(hz200);
            if (!boom_draw(window, all.g_w, all.g_h, at.g_x - all.g_x, at.g_y - all.g_y, WIDE, HIGH,
                           fminf((now - last) / 200.0f, 0.05f)))
                break;
            last = now;
            if (i == 1)                 /* now there is nobody any more */
            {
                hush();
                wind_close(him);
                wind_delete(him);
                him = -1;
            }
            meanwhile();
        }
        wind_close(window);
        wind_delete(window);
    }
    i = (int)Fcreate(PLACE "BOOM.TXT", 0);              /* he will remember it */
    if (i >= 0)
        Fclose(i);
    rxs_close(port);
    v_clsvwk(vh);
    appl_exit();
    Pkill(Pgetpid(), 9);                /* properly */
    exit(0);
}


/* the right button */
static void choose(short x, short y)
{
    static char *const line[] = { "  Can you help me?", "  Show me around", "  Please go away",
                                  "-------------------", "  Detonate" };
    static OBJECT tree[6];
    MENU menu, chosen;
    short i, cw, ch, d, k;

    graf_handle(&cw, &ch, &d, &d);
    do
    {
        evnt_timer(10L);
        graf_mkstate(&d, &d, &k, &d);
    } while (k & 3);
    memset(tree, 0, sizeof(tree));
    for (i = 0; i < 6; i++)
    {
        tree[i].ob_next = i ? (i < 5 ? i + 1 : 0) : -1;
        tree[i].ob_head = i ? -1 : 1;
        tree[i].ob_tail = i ? -1 : 5;
        tree[i].ob_type = i ? G_STRING : G_BOX;
        tree[i].ob_width = 20 * cw;
        tree[i].ob_height = i ? ch : 5 * ch;
        tree[i].ob_y = i ? (i - 1) * ch : 0;
        if (i)
            tree[i].ob_spec.free_string = line[i - 1];
        else
            tree[i].ob_spec.index = 0x00ff1100L;
    }
    tree[4].ob_state = OS_DISABLED;
    tree[5].ob_flags = OF_LASTOB;
    menu.mn_tree = tree;
    menu.mn_menu = 0;
    menu.mn_item = 1;
    menu.mn_scroll = 0;
    menu.mn_keystate = 0;
    if (!menu_popup(&menu, x, y, &chosen))
        return;
    switch (chosen.mn_item)
    {
    case 1:
        called();
        break;
    case 2:
        if (run("C:\\TOUR\\TOUR.PRG", "") <= 0)
            say("I seem to have lost my tour.|It was in C:\\TOUR.", NULL);
        break;
    case 3:
        say("As you wish.|I will be in the drawer.", NULL);
        leaving = 1;
        break;
    case 5:
        detonate();
        break;
    }
}


/* somebody wants help */
/* a guide goes ahead: in hops, and what he said stays with him */
static void walk(float dt)
{
    static float x, y, hop;
    float dx, dy, far, step;

    if (walking == 1)                   /* he sets off */
    {
        x = at.g_x;
        y = at.g_y;
        hop = 0;
        walking = 2;
    }
    dx = walk_x - x;
    dy = walk_y - y;
    far = sqrtf(dx * dx + dy * dy);
    step = fminf(far, dt * (260 + far * 1.6f));
    if (far < 2)
    {
        x = walk_x;
        y = walk_y;
        walking = 0;
        b.up = 0;
        b.squash = 0.2f;
        b.lean = 0;
    }
    else
    {
        x += dx / far * step;
        y += dy / far * step;
        hop += dt * 9;
        b.up = 0.55f * fabsf((float)sin(hop));
        b.lean = dx > 0 ? -9 : 9;
    }
    at.g_x = (short)x;
    at.g_y = (short)y;
    wind_set(him, WF_CURRXYWH, at.g_x, at.g_y, at.g_w, at.g_h);
    if (bubble > 0)
    {
        place_bubble();
        wind_set(bubble, WF_CURRXYWH, bub.g_x, bub.g_y, bub.g_w, bub.g_h);
    }
}


static void called(void)
{
    static const char *const hello[] =
    {
        "You called!|Nobody ever calls.|What is it? Is it paper?",
        "I was already here.|I have always been here.",
        "Help is my middle name.|My first name is Stapley."
    };
    static int n;

    asleep = leaving = refused = 0;
    eager = 1;
    b.up = 0.4f;
    said = 0;
    say(hello[n++ % 3], NULL);
    next_tip = now + 200L * 4;
}


/* his port, STAPLEY.1: what programs and scripts can tell him */
static long command(void *user, char *line, RxsResult *res)
{
    char *p = line, *cmd;
    int i, n = 0;

    while (*p == ' ')
        p++;
    cmd = p;
    while (*p && (*p != ' '))
        p++;
    if (*p)
        *p++ = '\0';
    while (*p == ' ')
        p++;
    if (!strcasecmp(cmd, "VERSION"))
        rxs_set_result(res, "Stapley 1.0", -1);
    else if (!strcasecmp(cmd, "SAY") && *p)     /* | is a new line */
        say(p, NULL);
    else if (!strcasecmp(cmd, "DOING") && *p)   /* the user does that: WHEN DOING ... in STAPLEY.TXT */
    {
        for (i = 0; i < tip_count; i++)
            if ((tips[i].when == 'D') && !strcasecmp(tips[i].run, p))
            {
                tips[i].seen = 1;
                n++;
            }
        if (!n)
            return RXS_RC_WARN;
        if ((bubble <= 0) && (now - said > 200L * 20))
            next_tip = now + 100;
    }
    else if (!strcasecmp(cmd, "GUIDE") && *p)   /* ON: he leads a tour, and has no ideas of his own */
    {
        guide = !strcasecmp(p, "ON");
        if (bubble > 0)
            hush();
        asleep = 0;
        next_tip = now + 200L * 20;
    }
    else if (!strcasecmp(cmd, "HUSH"))
    {
        if (bubble > 0)
            hush();
    }
    else if (!strcasecmp(cmd, "WALK") && *p)    /* x y: he goes there, the middle of his feet */
    {
        walk_x = atoi(p) - WIDE / 2;
        p = strchr(p, ' ');
        walk_y = (p ? atoi(p) : desk.g_y + desk.g_h) - HIGH;
        walk_x = max(desk.g_x, min(walk_x, desk.g_x + desk.g_w - WIDE));
        walk_y = max(desk.g_y, min(walk_y, desk.g_y + desk.g_h - HIGH));
        walking = 1;
    }
    else if (!strcasecmp(cmd, "HELP"))
        called();
    else if (!strcasecmp(cmd, "DETONATE"))
        fuse = 1;
    else if (!strcasecmp(cmd, "QUIT"))
        leaving = 2;
    else
        return 20;

    return 0;
}


int main(void)
{
    short in[11], out[57], msg[8], ev, d, key, i, x, y;
    long last, second = 0, quick = 0;

    id = appl_init();
    if (id < 0)
        return 1;
    shel_write(9, 1, 0, NULL, NULL);    /* we end when the AES says so */
    menu_register(id, "  Stapley");
    d = appl_find("STAPLEY ");
    if ((d >= 0) && (d != id))          /* he is there: he comes to help, now */
    {
        msg[0] = CALLED;
        msg[1] = id;
        msg[2] = 0;
        appl_write(d, 16, msg);
        appl_exit();
        return 0;
    }
    vh = graf_handle(&d, &d, &d, &d);
    for (i = 0; i < 10; i++)
        in[i] = 1;
    in[10] = 2;
    v_opnvwk(in, &vh, out);
    vq_extnd(vh, 1, out);
    if (!vh || (out[4] != 32) || !body_begin())
    {
        form_alert(1, "[1][Stapley needs SpriNTtoMac, and a|workspace with 16 million colours.|He is quite particular.][ OK ]");
        appl_exit();
        return 1;
    }
    tips_read(PLACE "STAPLEY.TXT");
    colour(P_KEY, 255, 0, 255);
    colour(P_YELLOW, 255, 246, 178);
    colour(P_EDGE, 96, 82, 28);
    colour(P_TEXT, 24, 20, 8);
    colour(P_BUTTON, 255, 226, 110);
    colour(P_RED, 214, 30, 20);
    fonts();
    srand((unsigned)Supexec(hz200));

    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    at.g_w = WIDE;
    at.g_h = HIGH;
    at.g_x = desk.g_x + desk.g_w - WIDE - 20;
    at.g_y = desk.g_y + desk.g_h - HIGH - 6;
    him = wind_create(0, at.g_x, at.g_y, at.g_w, at.g_h);
    if (him > 0)
    {
        wind_set(him, WF_TAB, FLOATS | 16, 0, 0, 0);
        wind_set(him, WF_GLASS, 0, 0, 0, 0);
        wind_open(him, at.g_x, at.g_y, at.g_w, at.g_h);
    }
    graf_mouse(ARROW, NULL);
    port = rxs_open("STAPLEY", id, command, NULL);
    last = now = still = Supexec(hz200);
    next_tip = now + 200L * 9;
    if (Fdelete(PLACE "BOOM.TXT") == 0)
        say("I am back.|I have found nearly all of the pieces.|We do not have to talk about it.", NULL);

    while ((him > 0) && !((leaving == 2) && (b.up > 5)))
    {
        now = Supexec(hz200);
        if (now - second >= 100)
        {
            second = now;
            watch();
            told();
            checked();
        }
        if (now - quick >= 10)
        {
            quick = now;
            commands();
        }
        live(fminf((now - last) / 200.0f, 0.05f));
        if (walking)
            walk(fminf((now - last) / 200.0f, 0.05f));
        last = now;
        body_draw(&b, him, WIDE, HIGH);
        if ((now > next_tip) && (bubble <= 0) && !asking && !leaving && !asleep && !guide)
            suggest();
        look();
        graf_mkstate(&x, &y, &key, &d);
        if ((key & 2) && !leaving && (x >= at.g_x) && (x < at.g_x + at.g_w) && (y >= at.g_y) && (y < at.g_y + at.g_h))
            choose(x, y);
        if (fuse)
            detonate();
        if ((bubble > 0) && !guide && ((now - said > 200L * 40) || (tied && (now - said > 200L * 3) && !is_for(tip))))
            hush();
        ev = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                        msg, 12, &d, &d, &d, &d, &key, &d);
        rxs_idle(port);
        if (!(ev & MU_MESAG) || rxs_message(port, msg))
            continue;
        if (msg[0] == CALLED)
            called();
        if (msg[0] == AP_TERM)
            break;
        if ((msg[0] == WM_REDRAW) && (msg[3] == bubble))
            draw_bubble();
        if (msg[0] == WM_TOPPED)
        {
            if (msg[3] == him)
                grabbed();
            else if (msg[3] == bubble)
                click_bubble();
        }
    }
    if (bubble > 0)
        hush();
    if (him > 0)
    {
        wind_close(him);
        wind_delete(him);
    }
    rxs_close(port);
    v_clsvwk(vh);
    appl_exit();

    return 0;
}
