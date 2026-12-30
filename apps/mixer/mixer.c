/*
 * mixer.c - who makes a sound at the moment, and how loud: for U:\DEV\AUDIO of SpriNT
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <gem.h>
#include <mint/osbind.h>
#include <mint/mintbind.h>
#include <stdio.h>
#include <string.h>
#include "spraudio.h"

#define KIND    (NAME | CLOSER | MOVER | SMALLER)
#define WIDE    50                      /* letters */
#define ROWS    9                       /* all together, and so many programs */
#define C_VOL   17                      /* where the volume begins ... */
#define L_VOL   16
#define C_METER 39                      /* ... and the meter */
#define METER   10
#define LOUDEST 11                      /* well, it is one louder, is it not? */

typedef struct
{
    long number;                        /* 0: nobody, -1: all together */
    short volume;                       /* 0 to 256 */
    short level;                        /* 0 to METER */
    short paused;
    char name[18];
} ROW;

static ROW row[ROWS], shown[ROWS];
static long audio;
static short vh, win, cw, chh, high, colours, iconic;
static short wx, wy, ww, wh;


static short level_of(short peak)
{
    short n = 0;

    /* 6 dB for two steps */
    while (peak > 700 && n < METER)
    {
        n++;
        peak -= peak * 3 / 10;
    }

    return n;
}


static void look(void)
{
    AUDIOINFO a;
    long v = -1;
    int n = 1, i, most = 0;

    memset(&a, 0, sizeof(a));
    while ((n < ROWS) && (Fcntl((short)audio, (long)&a, AUDIO_LIST) > 0))
    {
        ROW *r = &row[n];
        short l = level_of(a.peak);

        /* it is our own handle */
        if (a.pid == Pgetpid())
            continue;
        if (r->number != a.number)
            r->level = 0;
        r->number = a.number;
        r->volume = (a.left + a.right) / 2;
        r->level = l > r->level ? l : r->level ? r->level - 1 : 0;
        r->paused = a.state & 1;
        sprintf(r->name, "%.15s", a.name[0] ? a.name : "?");
        if (r->level > most)
            most = r->level;
        n++;
    }
    for (i = n; i < ROWS; i++)
        memset(&row[i], 0, sizeof(ROW));
    Fcntl((short)audio, (long)&v, AUDIO_MASTER);
    row[0].number = -1;
    row[0].volume = v;
    row[0].level = most * v / 256;
    strcpy(row[0].name, "All together");
}


static void box(int x, int y, int w, int h, int c)
{
    short p[4];

    p[0] = x;
    p[1] = y;
    p[2] = x + w - 1;
    p[3] = y + h - 1;
    vsf_color(vh, c);
    vr_recfl(vh, p);
}


static void draw_row(int n)
{
    ROW *r = &row[n];
    int y = wy + n * high + (n ? chh / 2 : 0) + chh / 4, i, x;
    char number[8];
    short p[4];

    box(wx, y, ww, high, 0);
    if (!r->number)
    {
        if (n == 1)
            v_gtext(vh, wx + cw, y, "Nobody plays anything.");
        return;
    }
    vst_effects(vh, n ? r->paused ? 2 : 0 : 1);
    v_gtext(vh, wx + cw, y, r->name);
    vst_effects(vh, 0);
    /* the volume: a groove and a knob */
    x = wx + C_VOL * cw;
    box(x, y + chh / 2 - 1, L_VOL * cw, 3, colours >= 16 ? 9 : 1);
    x += (long)(L_VOL * cw - cw) * r->volume / 256;
    box(x, y, cw, chh, 1);
    if (colours >= 16)
        box(x + 1, y + 1, cw - 2, chh - 2, 8);
    /* one louder than ten */
    i = (r->volume * 10L + 128) / 256 + 1;
    p[0] = (i > 9) ? 0 : cw / 2;
    vst_effects(vh, i == LOUDEST ? 1 : 0);
    if (i == LOUDEST && colours >= 16)
        vst_color(vh, 2);
    sprintf(number, "%d", i);
    v_gtext(vh, wx + (C_VOL + L_VOL + 1) * cw + p[0], y, number);
    vst_effects(vh, 0);
    vst_color(vh, 1);
    x = wx + C_METER * cw;
    for (i = 0; i < METER; i++)
    {
        int c = i < r->level ? colours < 16 ? 1 : i >= METER - 1 ? 2 : i >= METER - 3 ? 6 : 3 : colours < 16 ? 0 : 8;

        box(x + i * cw + 1, y + chh / 8, cw - 2, chh * 3 / 4, c);
    }
    if (!n)
    {
        p[0] = wx;
        p[2] = wx + ww - 1;
        p[1] = p[3] = y + high + chh / 8;
        v_pline(vh, 2, p);
    }
}


static int all = 1;

static void draw(void)
{
    int n;

    if (iconic)
    {
        box(wx, wy, ww, wh, 0);
        v_gtext(vh, wx + 4, wy + 4, "Mixer");
        return;
    }
    if (all)
        box(wx, wy, ww, wh, 0);
    for (n = 0; n < ROWS; n++)
        if (all || memcmp(&row[n], &shown[n], sizeof(ROW)))
            draw_row(n);
}


static void seen(const GRECT *only)
{
    GRECT r;
    short p[4];

    wind_get(win, WF_WORKXYWH, &wx, &wy, &ww, &wh);
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, 0L);
    wind_get(win, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    while (r.g_w && r.g_h)
    {
        if (!only || rc_intersect(only, &r))
        {
            p[0] = r.g_x;
            p[1] = r.g_y;
            p[2] = r.g_x + r.g_w - 1;
            p[3] = r.g_y + r.g_h - 1;
            vs_clip(vh, 1, p);
            draw();
        }
        wind_get(win, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    }
    vs_clip(vh, 0, p);
    graf_mouse(M_ON, 0L);
    wind_update(END_UPDATE);
    if (!only)
        memcpy(shown, row, sizeof(row));
}


static void set(int n, int x)
{
    long v = (long)(x - wx - C_VOL * cw - cw / 2) * 256 / (L_VOL * cw - cw), to[2];

    v = v < 0 ? 0 : v > 256 ? 256 : v;
    if (!n)
        Fcntl((short)audio, (long)&v, AUDIO_MASTER);
    else
    {
        to[0] = row[n].number;
        to[1] = v << 16 | v;
        Fcntl((short)audio, (long)to, AUDIO_VOLUME_OF);
    }
}


/* as long as the button is down */
static void press(int x, int y)
{
    int n = (y - wy - chh / 4) / high;
    short b = 1, mx = x, my, ks;

    if (n > 0)
        n = (y - wy - chh / 4 - chh / 2) / high;
    if (iconic || (n < 0) || (n >= ROWS) || !row[n].number || (x < wx + (C_VOL - 1) * cw) ||
        (x > wx + (C_VOL + L_VOL + 1) * cw))
        return;
    wind_update(BEG_MCTRL);
    while (b & 1)
    {
        set(n, mx);
        look();
        all = 0;
        seen(NULL);
        evnt_timer(20);
        graf_mkstate(&mx, &my, &b, &ks);
    }
    wind_update(END_MCTRL);
}


int main(void)
{
    short work_in[11], work_out[57], m[8], d, i, ev, mx, my, mb, ks, key, clicks;
    GRECT desk, r;
    int go = 1;

    if (appl_init() < 0)
        return 1;
    shel_write(9, 1, 0, NULL, NULL);
    audio = Fopen("U:\\DEV\\AUDIO", 1);
    if (audio < 0)
    {
        form_alert(1, "[1][The mixer needs U:\\DEV\\AUDIO:|it is for SpriNT on SpriNTtoMac.][ OK ]");
        appl_exit();
        return 1;
    }
    vh = graf_handle(&cw, &chh, &d, &d);
    for (i = 0; i < 10; i++)
        work_in[i] = 1;
    work_in[10] = 2;
    v_opnvwk(work_in, &vh, work_out);
    colours = work_out[13];
    vst_alignment(vh, 0, 5, &d, &d);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_TRANS);
    high = chh * 3 / 2;
    look();
    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    wind_calc(WC_BORDER, KIND, 0, 0, WIDE * cw, ROWS * high + chh, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    r.g_x = desk.g_x + (desk.g_w - r.g_w) / 2;
    r.g_y = desk.g_y + (desk.g_h - r.g_h) / 2;
    win = wind_create(KIND, r.g_x, r.g_y, r.g_w, r.g_h);
    if (win < 0)
        return 1;
    wind_set_str(win, WF_NAME, " Mixer ");
    graf_mouse(ARROW, 0L);
    wind_open(win, r.g_x, r.g_y, r.g_w, r.g_h);
    while (go)
    {
        ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                        m, 60, &mx, &my, &mb, &ks, &key, &clicks);
        look();
        all = 0;
        if (memcmp(row, shown, sizeof(row)))
            seen(NULL);
        all = 1;
        if (ev & MU_BUTTON)
        {
            if (wind_find(mx, my) == win && mx >= wx && my >= wy && mx < wx + ww && my < wy + wh)
                press(mx, my);
            all = 1;
        }
        if (ev & MU_KEYBD)
            go = (key & 0xff) != 17 && (key & 0xff) != 'q' && (key & 0xff) != 'Q';
        if (!(ev & MU_MESAG))
            continue;
        switch (m[0])
        {
        case WM_REDRAW:
            r.g_x = m[4];
            r.g_y = m[5];
            r.g_w = m[6];
            r.g_h = m[7];
            seen(&r);
            break;
        case 0x4711:                    /* VA_START: a click on the loudspeaker in the menu bar */
        case WM_TOPPED:
            wind_set(win, WF_TOP, 0, 0, 0, 0);
            break;
        case WM_MOVED:
            wind_set(win, WF_CURRXYWH, m[4], m[5], m[6], m[7]);
            break;
        case WM_ICONIFY:
            wind_set(win, WF_ICONIFY, m[4], m[5], m[6], m[7]);
            iconic = 1;
            break;
        case WM_UNICONIFY:
            wind_set(win, WF_UNICONIFY, m[4], m[5], m[6], m[7]);
            iconic = 0;
            break;
        case WM_CLOSED:
        case AP_TERM:
            go = 0;
        }
    }
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    Fclose((short)audio);
    appl_exit();

    return 0;
}
