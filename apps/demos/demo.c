/*
 * demo.c - see demo.h
 *
 * Each demo is a program of its own, so each has a processor for itself.  It draws into its
 * own memory; the window gets the finished picture, at most 60 times a second.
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
#include "demo.h"

#define KIND        (NAME | CLOSER | FULLER | MOVER | SIZER)
#define WF_GLASS    0x5753              /* our AES: one sees through the background */
#define PICTURE     16                  /* ms */

static short vh, win = -1, planes;
static VIEW view;
static GRECT work;
static short work_w, work_h;           /* of the screen */
static int glass, still, full;
static GRECT before;
static char title[100];

short demo_window, demo_vdi;
int demo_shown;
char demo_note[41];
void (*demo_over)(void);


static long hz200(void)
{
    return *(volatile long *)0x4ba;
}


static long ticks(void)
{
    return Supexec(hz200);
}


/* the buffers for the size of the window */
static int new_size(void)
{
    static long have;
    long need;

    wind_get(win, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    if ((work.g_w == view.w) && (work.g_h == view.h))
        return 1;
    view.w = work.g_w;
    view.h = work.g_h;
    view.line = (view.w + 15) & ~15;
    need = (long)view.line * view.h;
    if (need > have)
    {
        free(view.pix);
        free(view.z);
        view.z = NULL;
        have = 0;
        view.pix = malloc(need * sizeof(pixel));
        if (!view.pix)
            return 0;
        if (demo_depth && !(view.z = malloc(need * sizeof(float))))
            return 0;
        have = need;
    }
    memset(view.pix, 0, need * sizeof(pixel));

    return demo_size(&view);
}


static void show(void)
{
    MFDB src, dst;
    GRECT r;
    short pxy[8];

    memset(&src, 0, sizeof(src));
    memset(&dst, 0, sizeof(dst));
    src.fd_addr = view.pix;
    src.fd_w = view.line;
    src.fd_h = view.h;
    src.fd_wdwidth = view.line / 16;
    src.fd_nplanes = planes;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(win, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h)
    {
        if (rc_intersect(&work, &r))
        {
            pxy[0] = r.g_x - work.g_x;
            pxy[1] = r.g_y - work.g_y;
            pxy[2] = pxy[0] + r.g_w - 1;
            pxy[3] = pxy[1] + r.g_h - 1;
            pxy[4] = r.g_x;
            pxy[5] = r.g_y;
            pxy[6] = r.g_x + r.g_w - 1;
            pxy[7] = r.g_y + r.g_h - 1;
            vro_cpyfm(vh, S_ONLY, pxy, &src, &dst);
        }
        wind_get(win, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}


static void set_glass(void)
{
    if (demo_glass >= 0)
        wind_set(win, WF_GLASS, glass ? demo_glass % 1000 : 100, demo_glass >= 1000 ? 3 : 1, 0, 0);
}


/* the number of pictures a second, in the title */
static void count(long now)
{
    static long since;
    static int pictures;

    pictures++;
    if (now - since < 200)
        return;
    sprintf(title, "%s  %ld fps%s", demo_name, (pictures * 200L + (now - since) / 2) / (now - since), demo_note);
    wind_set_str(win, WF_NAME, title);
    since = now;
    pictures = 0;
}


static void help(void)
{
    char s[256];

    sprintf(s, "[0][%s|%s|G: glass   Space: stop   Q: quit|SpriNTtoMac, GNU GPL][ OK ]", demo_name, demo_help);
    form_alert(1, s);
}


/* ---- the menu bar ---- */

enum { T_NAME, T_FILE, T_DRAW, T_MORE, TITLES };
enum { DO_ABOUT = 1, DO_QUIT, DO_MAKER, DO_GLASS = DO_MAKER + MAKERS, DO_STILL, DO_KEY };
#define ACCS    6
#define MORE    8
#define OBJECTS (5 + TITLES * 2 + 2 + ACCS + 1 + MAKERS + 3 + MORE)

static OBJECT bar[OBJECTS];
static short objects, does[OBJECTS], barw, barh;
static char words[TITLES][24], lines[MORE][32];


static short object(short parent, int type, long spec, int x, int y, int w, int h)
{
    OBJECT *o = &bar[objects];

    memset(o, 0, sizeof(*o));
    o->ob_next = o->ob_head = o->ob_tail = -1;
    o->ob_type = type;
    o->ob_spec.index = spec;
    o->ob_x = x;
    o->ob_y = y;
    o->ob_width = w;
    o->ob_height = h;
    if (parent >= 0)
        objc_add(bar, parent, objects);

    return objects++;
}


/* a line in the box of a menu, which gets as wide as that needs */
static void line(short box, const char *text, int what)
{
    short n = bar[box].ob_height / barh, ob, w = strlen(text) * barw;

    ob = object(box, G_STRING, (long)text, 0, n * barh, w, barh);
    does[ob] = what;
    if (!what)
        bar[ob].ob_state = OS_DISABLED;
    bar[box].ob_height += barh;
    if (bar[box].ob_width < w)
        bar[box].ob_width = w;
}


static void menu_checks(void)
{
    int who = demo_maker(-1), i;

    for (i = 0; i < objects; i++)
    {
        if ((does[i] >= DO_MAKER) && (does[i] < DO_MAKER + MAKERS))
        {
            menu_icheck(bar, i, does[i] - DO_MAKER == who);
            menu_ienable(bar, i, (demo_makers >> (does[i] - DO_MAKER)) & 1);
        }
        if (does[i] == DO_GLASS)
        {
            menu_icheck(bar, i, glass);
            menu_ienable(bar, i, demo_glass >= 0);
        }
        if (does[i] == DO_STILL)
            menu_icheck(bar, i, still);
    }
}


static void menu_make(void)
{
    static const char *const title_of[TITLES] = { "", " File ", " Draw ", " Options " };
    static const char *const maker[MAKERS] = { "  Mac's GPU       ", "  Mac's processor ", "  68030           " };
    static const char dashes[] = "--------------------";
    short active, menus, box[TITLES], x, i, k, d;
    const char *p = demo_menu;

    graf_handle(&barw, &barh, &d, &d);
    objects = 0;
    object(-1, G_IBOX, 0, 0, 0, work_w, work_h);
    object(0, G_BOX, 0x1100L, 0, 0, work_w, barh + 2);
    active = object(1, G_IBOX, 0, 2 * barw, 0, 0, barh + 3);
    sprintf(words[0], " %s ", demo_name);
    for (i = 0, x = 0; i < TITLES; i++)
    {
        if (i)
            strcpy(words[i], title_of[i]);
        object(active, G_TITLE, (long)words[i], x, 0, strlen(words[i]) * barw, barh + 3);
        x += strlen(words[i]) * barw;
    }
    bar[active].ob_width = x;
    menus = object(0, G_IBOX, 0, 0, barh + 3, work_w, work_h - barh - 3);
    for (i = 0, x = 2 * barw; i < TITLES; i++)
    {
        box[i] = object(menus, G_BOX, 0x00ff1100L, x, 0, 0, 0);
        x += strlen(words[i]) * barw;
        switch (i)
        {
        case T_NAME:
            line(box[i], "  About this demo...", DO_ABOUT);
            line(box[i], dashes, 0);
            for (k = 0; k < ACCS; k++)      /* the AES puts the accessories here */
            {
                line(box[i], "", 0);
                bar[bar[box[i]].ob_tail].ob_state = OS_NORMAL;
            }
            break;
        case T_FILE:
            line(box[i], "  Quit      Q ", DO_QUIT);
            break;
        case T_DRAW:
            for (k = 0; k < MAKERS; k++)
                line(box[i], maker[k], DO_MAKER + k);
            break;
        case T_MORE:
            for (k = 0; (k < MORE) && *p; k++)      /* "C Other colours|F Facets" */
            {
                const char *end = strchr(p, '|');
                int n = end ? end - p : (int)strlen(p);

                sprintf(lines[k], "  %-17.*s%c ", n - 2, p + 2, *p);
                line(box[i], lines[k], DO_KEY + *p);
                p += n + (end != NULL);
            }
            if (k)
                line(box[i], dashes, 0);
            line(box[i], "  See-through      G ", DO_GLASS);
            line(box[i], "  Stand still  Space ", DO_STILL);
            break;
        }
        for (k = box[i] + 1; k < objects; k++)      /* all lines as wide as the box */
            bar[k].ob_width = bar[box[i]].ob_width;
    }
    bar[objects - 1].ob_flags |= OF_LASTOB;
    menu_checks();
    menu_bar(bar, 1);
}


static int key_down(int key);

/* 0: the end */
static int chosen(short item)
{
    short what = ((item >= 0) && (item < objects)) ? does[item] : 0;
    int go = 1;

    if (what == DO_ABOUT)
        help();
    else if (what == DO_QUIT)
        go = 0;
    else if ((what >= DO_MAKER) && (what < DO_MAKER + MAKERS))
        demo_maker(what - DO_MAKER);
    else if (what == DO_GLASS)
        go = key_down('g');
    else if (what == DO_STILL)
        go = key_down(' ');
    else if (what >= DO_KEY)
        go = key_down(what - DO_KEY);
    menu_checks();

    return go;
}


/* 0: the end */
static int message(short *msg)
{
    switch (msg[0])
    {
    case MN_SELECTED:
        menu_tnormal(bar, msg[3], 1);
        return chosen(msg[4]);
    case WM_CLOSED:
    case AP_TERM:
        return 0;
    case WM_REDRAW:
        if (!demo_shown)                /* else the next picture comes at once */
            show();
        break;
    case WM_TOPPED:
        wind_set(win, WF_TOP, 0, 0, 0, 0);
        break;
    case WM_FULLED:
        if (!full)
        {
            wind_get(win, WF_CURRXYWH, &before.g_x, &before.g_y, &before.g_w, &before.g_h);
            wind_get(win, WF_FULLXYWH, &msg[4], &msg[5], &msg[6], &msg[7]);
        }
        else
            memcpy(&msg[4], &before, sizeof(GRECT));
        full = !full;
        wind_set(win, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        return new_size();
    case WM_SIZED:
        msg[6] = msg[6] < 120 ? 120 : msg[6];
        msg[7] = msg[7] < 90 ? 90 : msg[7];
        full = 0;
        /* fall through */
    case WM_MOVED:
        wind_set(win, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        return new_size();
    }

    return 1;
}


/* 0: the end */
static int key_down(int key)
{
    int c = key & 0xff;

    if ((c == 'q') || (c == 'Q') || (c == 17) || (c == 27))
        return 0;
    if ((c == 'g') || (c == 'G'))
    {
        glass = !glass;
        set_glass();
    }
    else if (c == ' ')
        still = !still;
    else if ((c == 'h') || (c == 'H') || ((key >> 8) == 0x62))
        help();
    else
        demo_key(c);
    menu_checks();                      /* S has changed who draws */

    return 1;
}


int main(void)
{
    short work_in[11], work_out[57], msg[8], ev, mx, my, mb, ks, key, clicks, d, i;
    static int place;
    GRECT desk, r;
    long start, last, now, wait;
    int go = 1;

    if (appl_init() < 0)
        return 1;
    shel_write(9, 1, 0, NULL, NULL);    /* we end when the AES says so */
    vh = graf_handle(&d, &d, &d, &d);
    for (i = 0; i < 10; i++)
        work_in[i] = 1;
    work_in[10] = 2;
    v_opnvwk(work_in, &vh, work_out);
    demo_vdi = vh;
    work_w = work_out[0] + 1;
    work_h = work_out[1] + 1;
    vq_extnd(vh, 1, work_out);
    planes = work_out[4];
    if (!vh || (planes != 32))
    {
        form_alert(1, "[1][This demo is for SpriNTtoMac, in a|workspace with 16 million colours.][ OK ]");
        if (vh)
            v_clsvwk(vh);
        appl_exit();
        return 1;
    }

    /* each program somewhere else, so that several are seen together */
    place = Pgetpid() % 6;
    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    r.g_x = desk.g_x + 20 + (place % 3) * (desk.g_w / 3);
    r.g_y = desk.g_y + 40 + (place / 3) * (desk.g_h * 2 / 5);
    r.g_w = demo_w;
    r.g_h = demo_h;
    wind_calc(WC_BORDER, KIND, r.g_x, r.g_y, r.g_w, r.g_h, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    if (r.g_x + r.g_w > desk.g_x + desk.g_w)
        r.g_x = desk.g_x + desk.g_w - r.g_w;
    if (r.g_y + r.g_h > desk.g_y + desk.g_h)
        r.g_y = desk.g_y + desk.g_h - r.g_h;
    win = wind_create(KIND, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    demo_window = win;
    if (win > 0)
    {
        strcpy(title, demo_name);
        wind_set_str(win, WF_NAME, title);
        glass = demo_glass >= 0;
        set_glass();
        menu_make();                    /* before the window: that brings it to the screen */
        wind_open(win, r.g_x, r.g_y, r.g_w, r.g_h);
        go = new_size();
        if (go)
            menu_checks();              /* now it is known who draws */
    }
    graf_mouse(ARROW, NULL);

    start = last = ticks();
    while (go && (win > 0))
    {
        now = ticks();
        if (!still)
        {
            view.step = (now - last) / 200.0;
            view.time += view.step;
            demo_shown = 0;
            demo_draw(&view);
            if (!demo_shown)
                show();
        }
        last = now;
        count(now);
        wait = still ? 100 : PICTURE - (ticks() - now) * 5;
        ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                        msg, wait > 0 ? wait : 0, &mx, &my, &mb, &ks, &key, &clicks);
        view.mx = mx - work.g_x;
        view.my = my - work.g_y;
        if ((view.mx < 0) || (view.my < 0) || (view.mx >= view.w) || (view.my >= view.h))
            view.mx = view.my = -1;
        view.down = (mb & 1) && (view.mx >= 0);
        if (ev & MU_MESAG)
            go = message(msg);
        if (go && (ev & MU_KEYBD))
            go = key_down(key);
    }
    (void)start;
    if (objects)
        menu_bar(bar, 0);
    if (demo_over)
        demo_over();
    if (win > 0)
    {
        wind_close(win);
        wind_delete(win);
    }
    v_clsvwk(vh);
    appl_exit();

    return 0;
}
