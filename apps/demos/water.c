/*
 * water.c - rain on a pool: waves that run, meet and die, and bend what is on the ground
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "fpu.h"
#include <stdlib.h>
#include <string.h>
#include "demo.h"

const char demo_name[] = "Water";
const int demo_w = 320, demo_h = 240, demo_depth = 0, demo_glass = -1;
const char demo_menu[] = "R Rain";
const char demo_help[] = "Draw in it with the mouse button.|R: rain";

static short *now, *old;
static pixel *ground;
static int ww, wh, gw, rain = 1;
static double owed, next_drop;


static int chance(int n)
{
    return (int)((unsigned)rand() % n);
}


/* tiles, a little uneven, with light from above */
static void lay_tiles(VIEW *v)
{
    int x, y, t = 32;

    for (y = 0; y < v->h; y++)
        for (x = 0; x < gw; x++)
        {
            int tx = x % t, ty = y % t, n = ((x / t) * 7 + (y / t) * 13) % 5;
            int edge = (tx < 2) || (ty < 2), r, g, b;
            double wave = 6 * sin(x * 0.05) * cos(y * 0.043);

            r = 28 + n * 5;
            g = 118 + n * 9;
            b = 150 + n * 8;
            if (edge)
                r = 150, g = 196, b = 205;
            else if ((tx < 4) || (ty < 4))
                r += 22, g += 24, b += 22;
            else if ((tx > t - 3) || (ty > t - 3))
                r -= 12, g -= 20, b -= 20;
            r += wave;
            g += wave;
            b += wave;
            ground[(long)y * gw + x] = (pixel)(r < 0 ? 0 : r) << 16 | (pixel)(g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b);
        }
}


int demo_size(VIEW *v)
{
    ww = v->w;
    wh = v->h;
    gw = v->w;
    free(now);
    free(old);
    free(ground);
    now = calloc((size_t)ww * wh, sizeof(short));
    old = calloc((size_t)ww * wh, sizeof(short));
    ground = malloc((size_t)gw * wh * sizeof(pixel));
    if (!now || !old || !ground)
        return 0;
    lay_tiles(v);
    return 1;
}


static void drop(int cx, int cy, int r, int deep)
{
    int x, y;

    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if ((x * x + y * y <= r * r) && (cx + x > 0) && (cx + x < ww - 1) && (cy + y > 0) && (cy + y < wh - 1))
                now[(long)(cy + y) * ww + cx + x] -= deep;
}


static void flow(void)
{
    short *t;
    int x, y, h;

    for (y = 1; y < wh - 1; y++)
    {
        short *a = now + (long)y * ww, *o = old + (long)y * ww;

        for (x = 1; x < ww - 1; x++)
        {
            h = ((a[x - 1] + a[x + 1] + a[x - ww] + a[x + ww]) >> 1) - o[x];
            o[x] = h - (h >> 6);
        }
    }
    t = now;
    now = old;
    old = t;
}


void demo_draw(VIEW *v)
{
    int x, y;

    if (v->down)
        drop(v->mx, v->my, 5, 60);
    if (rain && (v->time > next_drop))
    {
        drop(chance(ww), chance(wh), 3 + chance(4), 260);
        next_drop = v->time + 0.12 + chance(30) * 0.01;
    }
    owed += v->step * 60;
    if (owed > 3)
        owed = 3;
    for ( ; owed >= 1; owed--)
        flow();

    for (y = 0; y < wh; y++)
    {
        const short *a = now + (long)y * ww, *below = y < wh - 1 ? a + ww : a;
        pixel *d = v->pix + (long)y * v->line;

        for (x = 0; x < ww; x++)
        {
            int dx = x < ww - 1 ? a[x] - a[x + 1] : 0, dy = a[x] - below[x];
            int gx = x + (dx >> 3), gy = y + (dy >> 3), light = dx + dy, r, g, b;
            pixel c;

            gx = gx < 0 ? 0 : gx >= gw ? gw - 1 : gx;
            gy = gy < 0 ? 0 : gy >= wh ? wh - 1 : gy;
            c = ground[(long)gy * gw + gx];
            light = light > 160 ? 160 : light < -90 ? -90 : light;
            r = (int)(c >> 16 & 255) + light;
            g = (int)(c >> 8 & 255) + light;
            b = (int)(c & 255) + light;
            r = r < 0 ? 0 : r > 255 ? 255 : r;
            g = g < 0 ? 0 : g > 255 ? 255 : g;
            b = b < 0 ? 0 : b > 255 ? 255 : b;
            *d++ = (pixel)r << 16 | (pixel)g << 8 | b;
        }
    }
}


void demo_key(int key)
{
    if ((key == 'r') || (key == 'R'))
        rain = !rain;
}


const int demo_makers = 1 << MAKE_68030;

int demo_maker(int who)
{
    (void)who;

    return MAKE_68030;
}
