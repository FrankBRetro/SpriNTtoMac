/*
 * ATARI.C - an Atari in a window, for programs that use the hardware themselves
 *
 * SpriNTtoMac. Copyright (C) 2026-2027 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The machine itself is a part of this program, in threads of its own: see MACHINE.H.
 * Here are its window, menu and settings. Fifty times a second we look whether it
 * has a new picture, fetch it as big as the window, and copy it to the screen.
 */
#include "FORMS.H"
#include "MACHINE.H"
#include <draw.h>
#include <easy.h>
#include <formlow.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <tos.h>

enum { WF_FIRST = 11, WF_NEXT = 12, WF_ONTOP = 10 };

static int machine;                     /* there is one */
static short state[10];                 /* what machine_info() says */
static short shown = -1, nice_w, nice_h;
enum { DRIVE, DISK, PROGRAM };          /* what it starts from: the folder in the settings, ... */
static int from;
static int games;                       /* the STE for games, not what the settings say */
static int planes, smooth, joystick, paused, grabbed, hidden;
static short *picture; static long picture_size;
static GRECT view;                      /* where the picture is on the screen, black around it */

static const char *const names[] = { "ST", "Mega ST", "STE", "Mega STE", "TT", "Falcon" };

/* ---- the picture ----------------------------------------------------------- */

/* the inside of the canvas, and in it the picture in its right shape */
static int place(GRECT *in)
{
    ctl_rect(&main_screen, in);
    in->x++; in->y++; in->w -= 2; in->h -= 2;
    if (in->w < 16 || in->h < 16 || !state[I_WIDE]) return 0;
    if ((long)in->w * state[I_HIGH] < (long)in->h * state[I_WIDE])
    {
        view.w = in->w; view.h = (short)((long)in->w * state[I_HIGH] / state[I_WIDE]);
    }
    else
    {
        view.h = in->h; view.w = (short)((long)in->h * state[I_WIDE] / state[I_HIGH]);
    }
    view.x = in->x + (in->w - view.w) / 2; view.y = in->y + (in->h - view.h) / 2;
    return 1;
}

static int fetch(void)
{
    PICTURE_OP op; long wrap = (long)((view.w + 15) & ~15) * (planes / 8), size = wrap * view.h;

    if (size > picture_size)
    {
        if (picture) Mfree(picture);
        picture_size = 0; picture = Mxalloc(size, 3);
        if (!picture) return 0;
        picture_size = size;
    }
    op.to = picture; op.wrap = (short)wrap; op.planes = planes; op.x = op.y = 0;
    op.w = op.all_w = view.w; op.h = op.all_h = view.h; op.flags = smooth;
    return machine_draw(&op);
}

/* the part of the window that lies in clip; the screen is ours to draw on */
static void put(const GRECT *in, const GRECT *clip)
{
    static const MFDB screen = { 0 }; MFDB from; short p[8]; GRECT r, b; int i;

    if (view.w != in->w || view.h != in->h)             /* black beside it */
    {
        vsf_interior(app_vdi, 1); vsf_color(app_vdi, 1); vswr_mode(app_vdi, 1);
        for (i = 0; i < 4; i++)
        {
            b = *in;
            if (i == 0) b.h = view.y - in->y;
            if (i == 1) { b.y = view.y + view.h; b.h = in->y + in->h - b.y; }
            if (i == 2) b.w = view.x - in->x;
            if (i == 3) { b.x = view.x + view.w; b.w = in->x + in->w - b.x; }
            if (b.w > 0 && b.h > 0 && rc_intersect(clip, &b)) vr_recfl(app_vdi, &b);
        }
    }
    r = view;
    if (!rc_intersect(clip, &r)) return;
    from.fd_addr = picture; from.fd_w = view.w; from.fd_h = view.h; from.fd_wdwidth = (view.w + 15) / 16;
    from.fd_stand = 0; from.fd_nplanes = planes; from.fd_r1 = from.fd_r2 = from.fd_r3 = 0;
    p[0] = r.x - view.x; p[1] = r.y - view.y; p[2] = p[0] + r.w - 1; p[3] = p[1] + r.h - 1;
    p[4] = r.x; p[5] = r.y; p[6] = r.x + r.w - 1; p[7] = r.y + r.h - 1;
    vro_cpyfm(app_vdi, 3, p, &from, &screen);
}

void screen_draw(FORM *f, CONTROL *c)           /* something of it has come to light */
{
    GRECT in, clip; int x, y, w, h, x0, y0;

    ctl_rect(c, &in);
    if (machine && place(&in) && fetch())
    {
        draw_area(&x, &y, &w, &h); draw_origin(&x0, &y0);
        clip.x = x + x0; clip.y = y + y0; clip.w = w; clip.h = h;
        if (rc_intersect(&in, &clip)) put(&in, &clip);
        return;
    }
    draw_box(0, 0, in.w, in.h);
    if (planes != 16 && planes != 32)
    {
        draw_color(WHITE); draw_text(16, 16, "This needs a screen with 16 or 32 bits for each pixel.");
    }
}

/* a new picture: without the canvas's own background, which would flicker */
static void show(void)
{
    GRECT in, r;

    if (!place(&in)) return;
    if (!wind_update(0x101)) return;            /* a menu or so has the screen: the next one, then */
    if (fetch())
    {
        graf_mouse(256, 0);
        wind_rect(frm_main.win, WF_FIRST, &r);
        while (r.w && r.h)
        {
            if (rc_intersect(&in, &r)) { vs_clip(app_vdi, 1, &r); put(&in, &r); }
            wind_rect(frm_main.win, WF_NEXT, &r);
        }
        vs_clip(app_vdi, 0, &in);
        graf_mouse(257, 0);
        shown = state[I_SERIAL];
    }
    wind_update(0);
}

/* ---- the window ------------------------------------------------------------ */

static void fit(int percent)                    /* so big that the picture is so much of its size */
{
    GRECT now, in;

    if (!state[I_WIDE]) return;
    form_where(&frm_main, &now); ctl_rect(&main_screen, &in);
    form_place(&frm_main, now.x, now.y, now.w - in.w + 2 + (int)((long)state[I_WIDE] * percent / 100),
               now.h - in.h + 2 + (int)((long)state[I_HIGH] * percent / 100));
}
void size_1(FORM *f, CONTROL *c) { fit(100); }
void size_2(FORM *f, CONTROL *c) { fit(200); }
void main_close(FORM *f, CONTROL *c) { app_quit(); }          /* not an Atari that nobody sees */
void main_resize(FORM *f, CONTROL *c) { shown = -1; }
void main_front(FORM *f, CONTROL *c) { shown = -1; }        /* with it f->in_front is kept, too */

static char path[140];                  /* the disk image or the program */
static char disks[140];                 /* where the last disk was */

static const char *name_of(const char *p) { const char *e = strrchr(p, '\\'); return e ? e + 1 : p; }

static void title(void)
{
    static char now[120]; char b[120];

    sprintf(b, "%s%s%.60s%s", names[games ? 2 : setting_number("setup.machine", 2) % 6], from == DRIVE ? "" : "  ",
            from == DRIVE ? "" : name_of(path), !machine ? "  (off)" : paused ? "  (paused)" : "");
    if (strcmp(b, now)) { strcpy(now, b); form_title(&frm_main, now); }
}

/* ---- the machine ----------------------------------------------------------- */

static char home[140];                  /* the program's folder: EmuTOS is there, as TOS.IMG */

static void where(void)
{
    char *e;

    home[0] = (char)('A' + Dgetdrv()); home[1] = ':';
    if (Dgetpath(home + 2, 0) < 0) home[2] = 0;
    strcat(home, "\\TOS.IMG");
    if (Fattrib(home, 0, 0) < 0) { strcpy(home, "TOS.IMG"); shel_find(home); }
    e = strrchr(home, '\\'); if (e) *e = 0; else strcpy(home, ".");
}

static void pointer(int away)
{
    static const short none[37] = { 0, 0, 1, 0, 1 };

    if (away == hidden) return;
    hidden = away;
    graf_mouse(away ? 255 : 0, away ? none : 0);
}

static void stop(void)
{
    pointer(0);
    if (machine) machine_close();
    machine = 0; shown = -1; paused = 0;
}

static void start(void)
{
    static const short memory[] = { 512, 1024, 2048, 4096, 8192, 14336 }, clock[] = { 8, 8, 8, 16, 32, 16 };
    static const char *const engine[] = { "st", "megast", "ste", "megaste", "tt", "falcon" };
    static const char *const why[] = { "", "", "",
        "The folder for drive C: is not there. See Machine > Settings.", "The TOS image is not there. See Machine > Settings.",
        "The disk image is not there.", "It did not start." };
    int m = games ? 2 : (int)setting_number("setup.machine", 2) % 6, mem = games ? 3 : (int)setting_number("setup.memory", 3) % 6;
    int mon = games ? 0 : (int)setting_number("setup.monitor", 0) % 3, fast = games ? 0 : (int)setting_number("setup.speed", 0) % 5, big = m >= 4;
    char b[1800], *p = b, folder[140]; const char *name = name_of(path);

    stop();
    if (!machine_here()) return;
    p += sprintf(p, "system=%s\n", home);
    p += sprintf(p, "hatari_machinetype=%s\nhatari_cpu_level=%d\nhatari_cpu_clock=%d\nhatari_memory_size=%d\n",
                 engine[m], big ? 3 : 0, clock[m], memory[mem]);
    p += sprintf(p, "hatari_cpu_addr24=%s\nhatari_fpu_type=%s\nhatari_mmu=disabled\nhatari_dsp_type=none\nhatari_blitter=%s\n",
                 m == 4 ? "disabled" : "enabled", big ? "68882" : "none", m == 0 || m == 4 ? "disabled" : "enabled");
    p += sprintf(p, "hatari_monitor_type=%s\nhatari_borders=%s\nhatari_fast_floppy=%s\nhatari_fastboot=enabled\nhatari_drive_b_enable=enabled\n",
                 mon == 1 ? "mono" : m == 4 || (mon == 2 && big) ? "vga" : "rgb",
                 setting_number("setup.borders", 0) ? "enabled" : "disabled", setting_number("setup.quick", 1) ? "enabled" : "disabled");
    p += sprintf(p, "hatari_cpu_cycle_exact=%s\nhatari_cpu_data_cache=%s\nhatari_cpu_compatible=%s\nspeed=%d\n",
                 big || fast ? "disabled" : "enabled", big ? "disabled" : "enabled", big ? "disabled" : "enabled", fast == 4 ? 0 : 1 << fast);
    if (from == DRIVE) p += sprintf(p, "drive=%s\n", setting_text("setup.drive", "../../sprint/drives/st"));
    if (from == DISK) p += sprintf(p, "disk=%s\n", path);          /* and nothing else: no drive C: */
    if (from == PROGRAM)                /* its folder is C:, and it can reach nothing else */
    {
        strcpy(folder, path); folder[name - path - 1] = 0;
        p += sprintf(p, "drive=%s\nprogram=C:\\%s\n", folder, name);
    }
    name = setting_text("setup.tos", "");
    if (*name) p += sprintf(p, "tos=%s\n", name); else p += sprintf(p, "tos=%s\\TOS.IMG\n", home);
    p += sprintf(p, "joykeys=%d\n", joystick);
    machine = machine_open(b);
    if (machine < 0)
    {
        m = -machine; machine = 0;
        app_say(m == 3 && from == PROGRAM ? "The folder of that program is not there." : why[m > 6 ? 6 : m]);
    }
    memset(state, 0, sizeof(state)); title();
}

/* is our workspace the one on the screen? Other systems do not have any */
static int here(void)
{
    short a, b, c, d;

    if (!appl_getinfo(0x5753, &a, &b, &c, &d)) return 1;             /* how many, ours, the one that is shown */
    return b == c;
}

/* the keys and the mouse, for the Atari; on: our window is in front */
static void input(int on)
{
    short x, y, b, k; int inside; long across, down;

    if (!on) { grabbed = 0; pointer(0); machine_input(0, 0, 0L, 0L, 0); return; }

    graf_mkstate(&x, &y, &b, &k);
    inside = x >= view.x && x < view.x + view.w && y >= view.y && y < view.y + view.h;
    if (inside && wind_find(x, y) != frm_main.win) inside = 0;
    if (inside && !b)                           /* is there a menu over it? */
    {
        if (wind_update(0x101)) wind_update(0); else inside = 0;
    }
    if (!b) grabbed = inside;
    pointer(inside && grabbed);
    across = (long)(x - view.x) * 65535 / view.w; down = (long)(y - view.y) * 65535 / view.h;
    across = across < 0 ? 0 : across > 65535 ? 65535 : across; down = down < 0 ? 0 : down > 65535 ? 65535 : down;
    machine_input(1, grabbed, across, down, b);
}

static void tick(FORM *f, CONTROL *c)
{
    GRECT in; int on;

    if (!machine) return;
    if (!machine_info(state))
    {
        stop(); title(); ctl_redraw(&main_screen);
        return;
    }
    if (!state[I_UP]) return;
    if (state[I_WIDE] != nice_w || state[I_HIGH] != nice_h)     /* the first picture, or another resolution */
    {
        int first = !nice_w;

        nice_w = state[I_WIDE]; nice_h = state[I_HIGH];
        if (!first || !frm_main.ex) fit(100);
        shown = -1;
    }
    on = frm_main.in_front && !frm_main.iconified && !form_waiting() && here();
    input(on && place(&in));
    if (state[I_SERIAL] != shown && !frm_main.iconified) show();
}

/*
 * The button is down in the window. Until it is let go the library would only look
 * at that, so we go on from here.
 */
void screen_click(FORM *f, CONTROL *c)
{
    short x, y, b, k;

    do
    {
        tick(f, c); evnt_timer(20);
        graf_mkstate(&x, &y, &b, &k);
    }
    while (b && machine);
    tick(f, c);
}

/* ---- the menu -------------------------------------------------------------- */

/* begin again, from where "from" and "path" say */
static void begin(void)
{
    menu_check(&menu_toggle_pause, 0); start(); ctl_redraw(&main_screen);
}

/* a disk image or a program: the desktop has given it to us, or it was picked */
static int take(const char *name)
{
    const char *e = strrchr(name_of(name), '.'); int program;

    program = e && (!stricmp(e, ".PRG") || !stricmp(e, ".APP") || !stricmp(e, ".TOS") || !stricmp(e, ".TTP") || !stricmp(e, ".GTP"));
    if (program && name_of(name) - name <= 3)
    {
        app_say("Put the program into a folder of its own first: that folder is the drive C: of its Atari.");
        return 0;
    }
    if (name != path) strcpy(path, name);
    from = program ? PROGRAM : DISK; games = 1;
    if (!joystick) { joystick = 1; menu_check(&menu_toggle_joystick, 1); }
    return 1;
}

static int choose(const char *what)
{
    if (!*disks) strcpy(disks, setting_text("disks", "C:\\"));
    if (!file_pick(disks, what, "*.*")) return 0;
    set_setting_text("disks", disks);
    return 1;
}

static void disk(int which)
{
    if (!machine || !choose(which ? "Disk for drive B" : "Disk for drive A")) return;
    if (!machine_disk(which, disks)) app_say("That disk image cannot be read.");
}
void disk_start(FORM *f, CONTROL *c)
{
    if (choose("A floppy disk image or a program") && take(disks)) begin();
}
void disk_a(FORM *f, CONTROL *c) { disk(0); }
void disk_b(FORM *f, CONTROL *c) { disk(1); }
void disks_out(FORM *f, CONTROL *c)
{
    if (!machine) return;
    machine_disk(0, NULL); machine_disk(1, NULL);
}

void restart(FORM *f, CONTROL *c)
{
    if (!machine) begin();
    else machine_reset();
}

void start_c(FORM *f, CONTROL *c)
{
    from = DRIVE; games = 0; begin();
}

void toggle_pause(FORM *f, CONTROL *c)
{
    if (!machine) return;
    paused = !paused; menu_check((MENUITEM *)c, paused);
    machine_pause(paused); title();
}

void setup_done(FORM *f, CONTROL *c)            /* the dialog is closed */
{
    if (!f->result) return;
    if (machine && !app_yes("The Atari has to start again for that. Now?")) return;
    games = 0; begin();                  /* what was running, on the machine of the settings */
}

void toggle_smooth(FORM *f, CONTROL *c)
{
    smooth = !smooth; menu_check((MENUITEM *)c, smooth); set_setting_number("smooth", smooth); shown = -1;
}

void toggle_joystick(FORM *f, CONTROL *c)
{
    joystick = !joystick; menu_check((MENUITEM *)c, joystick); set_setting_number("joystick", joystick);
    machine_joystick(joystick);
}

static void pick(CONTROL *to, const char *title, int folder)
{
    char path[140]; const char *s = ctl_text(to); char *e;

    strcpy(path, s[0] && s[1] == ':' ? s : "C:\\");
    if (!file_pick(path, title, "*.*")) return;
    e = strrchr(path, '\\');
    if (folder && e) e[e == path + 2] = 0;       /* C:\, or a folder without its last backslash */
    ctl_set_text(to, path);
}
void pick_drive(FORM *f, CONTROL *c) { pick(&setup_drive, "Any file in the folder", 1); }
void pick_tos(FORM *f, CONTROL *c) { pick(&setup_tos, "The TOS image", 0); }

/* machine_input() has the keys already: here they would only be shortcuts of this program. With Control and Alternate they are */
static int keys(int key, int ks)
{
    return machine && frm_main.in_front && (ks & 12) != 12;
}

static void (*at_end)(void);
static void the_end(void) { stop(); if (at_end) at_end(); }

extern char *_argv[];                   /* START.S has put them there; the list ends with 0 */

static int clicked(void)                /* what was double-clicked on the desktop */
{
    return _argv[0] && _argv[1] && strlen(_argv[1]) < 139 && take(_argv[1]);
}

/* ---- the start ------------------------------------------------------------- */

void main_open(FORM *f, CONTROL *c)
{
    short out[57]; static int before;

    if (before) return;
    before = 1;
    vq_extnd(app_vdi, 1, out); planes = out[4];
    where();
    if (!setting_number("made", 0))             /* what the dialog shows the first time */
    {
        set_setting_number("setup.machine", 2); set_setting_number("setup.memory", 3); set_setting_number("setup.monitor", 0);
        set_setting_number("setup.speed", 0); set_setting_number("setup.quick", 1); set_setting_text("setup.drive", "../../sprint/drives/st");
        set_setting_number("made", 1);
    }
    smooth = (int)setting_number("smooth", 0); joystick = (int)setting_number("joystick", 0);
    menu_check(&menu_toggle_smooth, smooth); menu_check(&menu_toggle_joystick, joystick);
    at_end = hook_end; hook_end = the_end; hook_keys = keys;
    if (!machine_here())
    {
        title();
        app_say("This program is too much for a 68030. Let SpriNT run it in the computer's own code: SpriNTtoMac has Allow Programs for the Mac's Processor in its Machine menu.");
        return;
    }
    clicked();
    if (planes == 16 || planes == 32) start();
    title();
    app_every(20, tick);
}
