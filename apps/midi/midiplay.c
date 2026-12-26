/*
 * midiplay.c - plays MIDI files, through the MIDI port of the Atari
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 *
 * In SpriNTtoMac the Mac plays what comes there, with the instruments of General MIDI.  On an
 * Atari it is what is on the cable.  Each channel can have another instrument than the file
 * says, and be silent.
 */
#include <gem.h>
#include <mint/osbind.h>
#include <mint/mintbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "midifile.h"

#define KIND    (NAME | CLOSER | MOVER | SMALLER)
#define WIDE    56                      /* letters */
#define ROWS    21
#define FIRST   4                       /* the row of channel 1 */
#define C_NAME  5
#define C_METER 34
#define METER   14
#define C_ON    50

static const char *const family[16] =
{
    "Piano", "Bells", "Organ", "Guitar", "Bass", "Strings", "Ensemble", "Brass",
    "Reed", "Pipe", "Synth lead", "Synth pad", "Synth effects", "Ethnic", "Percussive", "Sounds"
};
static const char *const instrument[128] =
{
    "Grand Piano", "Bright Piano", "Electric Grand", "Honky-tonk Piano", "Electric Piano 1", "Electric Piano 2",
    "Harpsichord", "Clavinet", "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone",
    "Tubular Bells", "Dulcimer", "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ",
    "Accordion", "Harmonica", "Tango Accordion", "Nylon Guitar", "Steel Guitar", "Jazz Guitar", "Clean Guitar",
    "Muted Guitar", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics", "Acoustic Bass", "Fingered Bass",
    "Picked Bass", "Fretless Bass", "Slap Bass 1", "Slap Bass 2", "Synth Bass 1", "Synth Bass 2", "Violin", "Viola",
    "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings", "Harp", "Timpani", "Strings 1", "Strings 2",
    "Synth Strings 1", "Synth Strings 2", "Choir Aahs", "Voice Oohs", "Synth Voice", "Orchestra Hit", "Trumpet",
    "Trombone", "Tuba", "Muted Trumpet", "French Horn", "Brass Section", "Synth Brass 1", "Synth Brass 2",
    "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe", "English Horn", "Bassoon", "Clarinet", "Piccolo",
    "Flute", "Recorder", "Pan Flute", "Blown Bottle", "Shakuhachi", "Whistle", "Ocarina", "Square Lead",
    "Sawtooth Lead", "Calliope Lead", "Chiff Lead", "Charang Lead", "Voice Lead", "Fifths Lead", "Bass and Lead",
    "New Age Pad", "Warm Pad", "Polysynth Pad", "Choir Pad", "Bowed Pad", "Metallic Pad", "Halo Pad", "Sweep Pad",
    "Rain", "Soundtrack", "Crystal", "Atmosphere", "Brightness", "Goblins", "Echoes", "Sci-fi", "Sitar", "Banjo",
    "Shamisen", "Koto", "Kalimba", "Bagpipe", "Fiddle", "Shanai", "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock",
    "Taiko Drum", "Melodic Tom", "Synth Drum", "Reverse Cymbal", "Fret Noise", "Breath Noise", "Seashore",
    "Bird Tweet", "Telephone", "Helicopter", "Applause", "Gunshot"
};

typedef struct
{
    short program;                      /* what the file said last */
    short mine;                         /* what the user wants, or -1 */
    short silent;
    short level, shown;                 /* of the meter, 0 to METER */
    unsigned long low[4];               /* a bit for each note that sounds */
} CHANNEL;

static SONG song;
static CHANNEL ch[16];
static long at;                         /* the next one that is to be sent */
static int playing;
static unsigned long since;             /* ms of the machine when the song began */
static unsigned long place;             /* ms in the song, while it does not play */
static char path[256] = "", name[64];

static short vh, win = -1, cw, chh, colours, iconic;
static short wx, wy, ww, wh;            /* the inside of the window */
static char title[90];

static unsigned char out[1024];
static int outs;


static long ticks(void)
{
    return *(volatile long *)0x4baL;
}


static unsigned long now(void)
{
    return (unsigned long)Supexec(ticks) * 5;
}


/* ---- to the port ---- */

static void flush_out(void)
{
    if (outs)
        Midiws(outs - 1, out);
    outs = 0;
}


static void put(const unsigned char *p, unsigned long n)
{
    while (n)
    {
        int k = sizeof(out) - outs;

        if (n < k)
            k = n;
        memcpy(out + outs, p, k);
        outs += k;
        p += k;
        n -= k;
        if (outs == sizeof(out))
            flush_out();
    }
}


static void put3(int a, int b, int c)
{
    unsigned char m[3];

    m[0] = a;
    m[1] = b;
    m[2] = c;
    put(m, ((a & 0xe0) == 0xc0) ? 2 : 3);
}


static void notes_off(int c)
{
    int i;

    for (i = 0; i < 128; i++)
        if (ch[c].low[i >> 5] & (1UL << (i & 31)))
            put3(0x80 | c, i, 0);
    memset(ch[c].low, 0, sizeof(ch[c].low));
    put3(0xb0 | c, 64, 0);              /* no pedal */
}


static void all_off(void)
{
    int c;

    for (c = 0; c < 16; c++)
    {
        notes_off(c);
        put3(0xb0 | c, 123, 0);
    }
    flush_out();
}


static void send(const SEND *e, int quiet)
{
    int c = e->b[0] & 15, what = e->b[0] & 0xf0, note = e->b[1];

    if (e->more)
    {
        if (e->b[0] == 0xf0)
            put(e->b, 1);
        put(e->more, e->count - 1);
        return;
    }
    if (what == 0xc0)
    {
        ch[c].program = e->b[1];
        if (ch[c].mine >= 0)
            return;
    }
    if ((what == 0x90) && e->b[2])
    {
        if (quiet || ch[c].silent)
            return;
        ch[c].low[note >> 5] |= 1UL << (note & 31);
        if (ch[c].level < e->b[2] * METER / 110 + 1)
            ch[c].level = e->b[2] * METER / 110 + 1;
        if (ch[c].level > METER)
            ch[c].level = METER;
    }
    else if ((what == 0x80) || (what == 0x90))
    {
        if (quiet)
            return;
        ch[c].low[note >> 5] &= ~(1UL << (note & 31));
    }
    put(e->b, e->count);
}


static unsigned long position(void)
{
    unsigned long t = playing ? now() - since : place;

    return t > song.length ? song.length : t;
}


static void instruments(void)
{
    int c;

    for (c = 0; c < 16; c++)
        if (ch[c].mine >= 0)
            put3(0xc0 | c, ch[c].mine, 0);
    flush_out();
}


/* everything but the notes is sent up to there, as if it had been played */
static void go_to(unsigned long ms)
{
    int c;

    all_off();
    for (c = 0; c < 16; c++)
    {
        put3(0xb0 | c, 121, 0);
        put3(0xb0 | c, 7, 100);
        put3(0xb0 | c, 10, 64);
        put3(0xe0 | c, 0, 64);
        ch[c].program = 0;
        if (ch[c].mine < 0)
            put3(0xc0 | c, 0, 0);
    }
    for (at = 0; (at < song.sends) && (song.send[at].ms < ms); at++)
        send(&song.send[at], 1);
    instruments();
    place = ms;
    since = now() - ms;
}


static void play(int on)
{
    if (!song.sends || (on == playing))
        return;
    if (on)
    {
        if (position() >= song.length)
            go_to(0);
        since = now() - place;
        playing = 1;
        return;
    }
    place = position();
    playing = 0;
    all_off();
}


/* what is due by now; 1: the end */
static int run(void)
{
    unsigned long t = now() - since;

    if (!playing)
        return 0;
    while ((at < song.sends) && (song.send[at].ms <= t))
        send(&song.send[at++], 0);
    flush_out();
    if ((at < song.sends) || (t < song.length + 1500))
        return 0;
    playing = 0;
    place = song.length;

    return 1;
}


/* ---- the window ---- */

static void colour(int c)
{
    vsf_color(vh, c);
}


static void box(int x, int y, int w, int h, int c)
{
    short p[4];

    p[0] = x;
    p[1] = y;
    p[2] = x + w - 1;
    p[3] = y + h - 1;
    colour(c);
    vr_recfl(vh, p);
}


static void frame(int x, int y, int w, int h)
{
    short p[10];

    p[0] = p[6] = p[8] = x;
    p[1] = p[3] = p[9] = y;
    p[2] = p[4] = x + w - 1;
    p[5] = p[7] = y + h - 1;
    v_pline(vh, 5, p);
}


static void text(int column, int row, const char *s)
{
    v_gtext(vh, wx + column * cw, wy + row * chh + chh / 4, (char *)s);
}


static void button(int column, int row, const char *s, int on)
{
    int x = wx + column * cw, y = wy + row * chh + chh / 8, w = 9 * cw, h = chh + chh / 4;

    box(x, y, w, h, on ? 1 : 0);
    frame(x, y, w, h);
    vst_color(vh, on ? 0 : 1);
    v_gtext(vh, x + (w - strlen(s) * cw) / 2, y + chh / 8, (char *)s);
    vst_color(vh, 1);
}


static void clock_text(char *s, unsigned long ms)
{
    ms /= 1000;
    sprintf(s, "%2lu:%02lu", ms / 60, ms % 60);
}


static void draw_place(void)
{
    char s[24], e[12];
    int x = wx + 34 * cw, w = 20 * cw, y = wy + chh / 8, h = chh + chh / 4;
    unsigned long t = position();

    clock_text(s, t);
    clock_text(e, song.length);
    strcat(s, " /");
    strcat(s, e);
    box(wx + 21 * cw, y, 13 * cw, h, 0);
    v_gtext(vh, wx + 21 * cw, y + chh / 8, s);
    box(x, y, w, h, 0);
    frame(x, y, w, h);
    if (song.length)
        box(x + 1, y + 1, (long)(w - 2) * (t / 16) / (song.length / 16 + 1), h - 2, colours >= 16 ? 4 : 1);
}


static void draw_meter(int c)
{
    int i, y = wy + (FIRST + c) * chh + chh / 4;

    for (i = 0; i < METER; i++)
    {
        int on = i < ch[c].level;

        box(wx + (C_METER + i) * cw + 1, y, cw - 2, chh * 5 / 8,
            on ? (colours < 16 ? 1 : i > METER * 4 / 5 ? 2 : i > METER / 2 ? 6 : 3) : (colours < 16 ? 0 : 8));
    }
    ch[c].shown = ch[c].level;
}


static void draw_channel(int c)
{
    char s[40];
    int used = (song.used >> c) & 1, y = wy + (FIRST + c) * chh;

    box(wx, y, C_METER * cw, chh, 0);
    if (!used)
        vst_effects(vh, 2);
    sprintf(s, " %2d", c + 1);
    v_gtext(vh, wx, y, s);
    if (used && (c == 9))
        v_gtext(vh, wx + C_NAME * cw, y, "Drums");
    else if (used)
    {
        sprintf(s, "%s %-22.22s", ch[c].mine >= 0 ? "*" : " ",
                instrument[ch[c].mine >= 0 ? ch[c].mine : ch[c].program]);
        v_gtext(vh, wx + (C_NAME - 2) * cw, y, s);
    }
    vst_effects(vh, 0);
    if (used)
    {
        draw_meter(c);
        box(wx + C_ON * cw, y, 4 * cw, chh, 0);
        v_gtext(vh, wx + C_ON * cw, y, ch[c].silent ? "off" : "on");
    }
}


static void draw_all(void)
{
    int c;

    box(wx, wy, ww, wh, 0);
    if (iconic)
    {
        v_gtext(vh, wx + 4, wy + 4, playing ? "Play" : "MIDI");
        return;
    }
    button(1, 0, "Open", 0);
    button(11, 0, playing ? "Pause" : "Play", playing);
    draw_place();
    vst_effects(vh, 1);
    text(1, 2, song.sends ? (song.title[0] ? song.title : name) : "Open a MIDI file (*.MID)");
    vst_effects(vh, 0);
    for (c = 0; c < 16; c++)
        draw_channel(c);
}


static void inside(void)
{
    wind_get(win, WF_WORKXYWH, &wx, &wy, &ww, &wh);
}


/* call it for each part of the window that can be seen */
static void seen(void (*draw)(void), const GRECT *only)
{
    GRECT r;
    short p[4];

    inside();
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
}


static int second = -1;

static void draw_moving(void)
{
    int c;

    if (iconic)
        return;
    if (second >= 0)
        draw_place();
    for (c = 0; c < 16; c++)
        if (((song.used >> c) & 1) && (ch[c].shown != ch[c].level))
            draw_meter(c);
}


static void moving(void)
{
    static unsigned long last;
    static short said[16];
    unsigned long t = now();
    int c, any = 0, half = position() / 250;

    if (t - last < 50)
        return;
    last = t;
    for (c = 0; c < 16; c++)
    {
        short p = ch[c].mine >= 0 ? ch[c].mine : ch[c].program;

        if (p != said[c])
        {
            said[c] = p;
            seen(draw_all, NULL);
            return;
        }
        any |= ch[c].shown != ch[c].level;
    }
    second = second == half ? -1 : half;
    if (any || (second >= 0))
        seen(draw_moving, NULL);
    second = half;
    for (c = 0; c < 16; c++)
        if (ch[c].level)
            ch[c].level--;
}


static void say_title(void)
{
    sprintf(title, " MIDI Player%s%s ", name[0] ? ": " : "", name);
    wind_set_str(win, WF_NAME, title);
}


static void open_song(const char *file)
{
    const char *n = strrchr(file, '\\');
    int r, c;

    play(0);
    song_free(&song);
    for (c = 0; c < 16; c++)
    {
        memset(&ch[c], 0, sizeof(ch[c]));
        ch[c].mine = -1;
    }
    at = 0;
    place = 0;
    name[0] = 0;
    graf_mouse(BUSYBEE, 0L);
    r = song_load(&song, file);
    graf_mouse(ARROW, 0L);
    if (r)
        form_alert(1, r == -1 ? "[1][The file cannot be read,|or there is not enough memory.][ OK ]"
                              : "[1][This is not a MIDI file.][ OK ]");
    else
    {
        sprintf(name, "%.60s", n ? n + 1 : file);
        go_to(0);
        play(1);
    }
    say_title();
    seen(draw_all, NULL);
}


static void choose(void)
{
    static char file[128];
    char full[400], *p;
    short ok = 0;

    if (!path[0])
    {
        path[0] = Dgetdrv() + 'A';
        path[1] = ':';
        Dgetpath(path + 2, 0);
        strcat(path, "\\*.MID");
    }
    fsel_exinput(path, file, &ok, "Open a MIDI file");
    if (!ok || !file[0])
        return;
    strcpy(full, path);
    p = strrchr(full, '\\');
    strcpy(p ? p + 1 : full, file);
    open_song(full);
}


/* the music stops for a dialog, and goes on if it is still the same */
static void waiting(void (*dialog)(void))
{
    int on = playing;
    unsigned char *was = song.file;

    play(0);
    dialog();
    if (on && (song.file == was))
        play(1);
}


/* ---- the instruments: a menu of families, then one of eight ---- */

static OBJECT list[24];
static char lines[20][32];

static int ask(int x, int y, const char *const *what, int n, int now_at)
{
    MENU in, answer;
    int i, w = 0;

    for (i = 0; i < n; i++)
    {
        sprintf(lines[i], " %c%s ", i == now_at ? 8 : ' ', what[i]);
        if (strlen(lines[i]) > w)
            w = strlen(lines[i]);
    }
    for (i = 0; i <= n; i++)
    {
        OBJECT *o = &list[i];

        o->ob_next = i ? (i == n ? 0 : i + 1) : -1;
        o->ob_head = i ? -1 : 1;
        o->ob_tail = i ? -1 : n;
        o->ob_type = i ? G_STRING : G_BOX;
        o->ob_flags = i ? (i == n ? OF_SELECTABLE | OF_LASTOB : OF_SELECTABLE) : 0;
        o->ob_state = i ? 0 : OS_SHADOWED;
        if (i)
            o->ob_spec.free_string = lines[i - 1];
        else
            o->ob_spec.index = 0x00ff1100L;
        o->ob_x = 0;
        o->ob_y = i ? (i - 1) * chh : 0;
        o->ob_width = w * cw;
        o->ob_height = i ? chh : n * chh;
    }
    in.mn_tree = list;
    in.mn_menu = 0;
    in.mn_item = 1;
    in.mn_scroll = 0;
    in.mn_keystate = 0;
    if (!menu_popup(&in, x, y, &answer) || (answer.mn_item < 1) || (answer.mn_item > n))
        return -1;

    return answer.mn_item - 1;
}


static void choose_instrument(int c, int x, int y)
{
    static const char *const as_file[] = { "Another instrument...", "What the file says" };
    int is = ch[c].mine >= 0 ? ch[c].mine : ch[c].program, f, i;

    if (ch[c].mine >= 0)
    {
        i = ask(x, y, as_file, 2, -1);
        if (i < 0)
            return;
        if (i == 1)
        {
            ch[c].mine = -1;
            put3(0xc0 | c, ch[c].program, 0);
            flush_out();
            return;
        }
    }
    f = ask(x, y, family, 16, is / 8);
    if (f < 0)
        return;
    i = ask(x, y, &instrument[f * 8], 8, is / 8 == f ? is % 8 : -1);
    if (i < 0)
        return;
    ch[c].mine = f * 8 + i;
    put3(0xc0 | c, ch[c].mine, 0);
    flush_out();
}


static void click(int x, int y)
{
    int column = (x - wx) / cw, row = (y - wy) / chh, c = row - FIRST;

    if (iconic)
        return;
    if (y < wy + chh * 3 / 2)
    {
        if (column < 10)
            waiting(choose);
        else if (column < 20)
            play(!playing);
        else if ((column >= 34) && (column < 54) && song.length)
        {
            int on = playing;

            go_to(song.length / 100 * ((long)(x - wx - 34 * cw) * 100 / (20 * cw)));
            playing = on;
        }
    }
    else if ((c >= 0) && (c < 16) && ((song.used >> c) & 1))
    {
        if (column >= C_ON)
        {
            ch[c].silent = !ch[c].silent;
            if (ch[c].silent)
            {
                notes_off(c);
                flush_out();
            }
        }
        else if ((column < C_METER) && (c != 9))
        {
            int on = playing;

            play(0);                    /* nothing plays while the menu is there */
            choose_instrument(c, wx + C_NAME * cw, wy + row * chh);
            play(on);
        }
    }
    seen(draw_all, NULL);
}


/* 0: the end */
static int message(short *m)
{
    GRECT r;

    switch (m[0])
    {
    case WM_REDRAW:
        r.g_x = m[4];
        r.g_y = m[5];
        r.g_w = m[6];
        r.g_h = m[7];
        seen(draw_all, &r);
        break;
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
        return 0;
    case 0x4711:                        /* VA_START: another file */
        if (*(char **)&m[3])
        {
            char f[256];

            sprintf(f, "%.250s", *(char **)&m[3]);
            open_song(f);
        }
        break;
    }

    return 1;
}


int main(int argc, char **argv)
{
    short work_in[11], work_out[57], msg[8], d, i, ev, mx, my, mb, ks, key, clicks;
    GRECT desk, r;
    int go = 1;

    if (appl_init() < 0)
        return 1;
    shel_write(9, 1, 0, NULL, NULL);
    vh = graf_handle(&cw, &chh, &d, &d);
    for (i = 0; i < 10; i++)
        work_in[i] = 1;
    work_in[10] = 2;
    v_opnvwk(work_in, &vh, work_out);
    if (!vh)
        return 1;
    colours = work_out[13];
    vst_alignment(vh, 0, 5, &d, &d);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_TRANS);
    for (i = 0; i < 16; i++)
        ch[i].mine = -1;
    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    wind_calc(WC_BORDER, KIND, desk.g_x + 40, desk.g_y + 40, WIDE * cw, ROWS * chh, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    if (r.g_y + r.g_h > desk.g_y + desk.g_h)
        r.g_y = desk.g_y + desk.g_h - r.g_h;
    if (r.g_y < desk.g_y)
        r.g_y = desk.g_y;
    win = wind_create(KIND, r.g_x, r.g_y, r.g_w, r.g_h);
    if (win < 0)
        return 1;
    say_title();
    graf_mouse(ARROW, 0L);
    wind_open(win, r.g_x, r.g_y, r.g_w, r.g_h);
    if (argc > 1)
        open_song(argv[1]);
    while (go)
    {
        ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                        msg, playing ? 5 : 100, &mx, &my, &mb, &ks, &key, &clicks);
        if (run())
            seen(draw_all, NULL);
        moving();
        if (ev & MU_MESAG)
            go = message(msg);
        if (ev & MU_BUTTON)
        {
            inside();
            if (wind_find(mx, my) == win && mx >= wx && my >= wy && mx < wx + ww && my < wy + wh)
                click(mx, my);
        }
        if (ev & MU_KEYBD)
        {
            int c = key & 0xff;

            if ((c == 17) || (c == 'q') || (c == 'Q'))
                go = 0;
            else if ((c == ' ') || (c == 13))
            {
                play(!playing);
                seen(draw_all, NULL);
            }
            else if ((c == 15) || (c == 'o') || (c == 'O'))
                waiting(choose);
        }
    }
    play(0);
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    appl_exit();

    return 0;
}
