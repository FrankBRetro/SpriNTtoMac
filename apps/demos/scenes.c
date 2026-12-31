/*
 * scenes.c - the live pictures of the desktop in a window, as fine as the GPU can
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 *
 * The pictures themselves are in host/scenes: a small file for each.
 */
#include <stdio.h>
#include <gem.h>
#include "fpu.h"
#include "gltools.h"

const char demo_name[] = "Scenes";
const int demo_w = 640, demo_h = 400, demo_depth = 0, demo_glass = -1;
const char demo_menu[] = "1 Wreck in the sea|2 Highland glen|3 Northern lights|4 Past the planets|5 Rain on the window|F Finer or faster|D Time of the day|W Use as wallpaper";
const char demo_help[] = "Hold the mouse button to look around.|F: finer or faster, D: time of the day|S: by the GPU or the Mac's processor|W: use it as wallpaper";
const int demo_makers = 1 << MAKE_GPU | 1 << MAKE_MAC;

#define SCENES  5

static const char *const fine[3] = { "fast", "fine", "finest" };
static const char *const times[6] = { "goes by", "dawn", "morning", "noon", "evening", "dusk" };
static const float hour[6] = { -1, 0.045f, 0.22f, 0.50f, 0.80f, 0.955f };
/* as host/live.cpp calls them for the desktop */
static const char *const wall[SCENES] = { "Live: Wreck in the sea", "Live: Highland glen", "Live: Northern lights",
                                          "Live: Past the planets", "Live: Rain on the window" };
#define SHW_WORKSPACE   0x57    /* shel_write() of our AES */
#define WSO_WALL        21      /* + 0x4000: the picture behind the caller's workspace */
static float told;
static int which = 1, quality = 2, day, soft, fresh, rate;
static float turn, look, since;


int demo_size(VIEW *v)
{
    (void)v;

    return gl_begin();
}


void demo_draw(VIEW *v)
{
    float to_turn = 0, to_look = 0, k = v->step > 0.2 ? 0.5f : (float)v->step * 2.5f;
    int is;

    if (v->down)
    {
        to_turn = (2.0f * v->mx - v->w) / v->w;
        to_look = (v->h - 2.0f * v->my) / v->h;
    }
    turn += (to_turn - turn) * k;
    look += (to_look - look) * k;
    is = sglScene(demo_window, which, v->time + 20, hour[day], quality, turn, look, soft);
    demo_shown = 1;
    if (!is)
    {
        sprintf(demo_note, "  one moment...");
        return;
    }
    /* the GPU may need longer than a picture of ours: only the new ones count */
    fresh += is > 1;
    since += v->step;
    told -= v->step;
    if (since >= 1)
    {
        rate = (int)(fresh / since + 0.5f);
        since = 0;
        fresh = 0;
    }
    sprintf(demo_note, "  %d new, %s, %s", rate, fine[soft ? 0 : quality - 1], soft ? "CPU" : "GPU");
    if (told > 0)
        sprintf(demo_note, "  is the wallpaper now");
    else if (which == 1 && day)
        sprintf(demo_note, "  %d new, %s, %s, %s", rate, times[day], fine[soft ? 0 : quality - 1], soft ? "CPU" : "GPU");
}


void demo_key(int key)
{
    if ((key >= '1') && (key < '1' + SCENES))
        which = key - '1';
    else if ((key == 'f') || (key == 'F'))
        quality = quality % 3 + 1;
    else if ((key == 'd') || (key == 'D'))
        day = (day + 1) % 6;
    else if ((key == 'w') || (key == 'W'))
    {
        if (shel_write(SHW_WORKSPACE, WSO_WALL, 0x4000, (char *)wall[which], NULL))
            told = 3;
    }
    else if ((key == 's') || (key == 'S'))
        soft = !soft;
}


int demo_maker(int who)
{
    if (who >= 0)
        soft = who != MAKE_GPU;

    return soft ? MAKE_MAC : MAKE_GPU;
}
