/*
 * lines.c - curves that glow and leave a trail, on glass
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "fpu.h"
#include "demo.h"

const char demo_name[] = "Lines";
const int demo_w = 360, demo_h = 260, demo_depth = 0, demo_glass = 1072;
const char demo_menu[] = "+ More of them|- Fewer of them";
const char demo_help[] = "+ and -: more or fewer of them";

#define MOST    12
#define POINTS  4

static double px[MOST][POINTS], py[MOST][POINTS], vx[MOST][POINTS], vy[MOST][POINTS];
static int curves = 5;


int demo_size(VIEW *v)
{
    int i, k;

    for (i = 0; i < MOST; i++)
        for (k = 0; k < POINTS; k++)
        {
            px[i][k] = v->w * (0.5 + 0.45 * sin(i * 1.7 + k * 2.1));
            py[i][k] = v->h * (0.5 + 0.45 * cos(i * 2.3 + k * 1.3));
            vx[i][k] = v->w * 0.32 * cos(i * 0.9 + k * 1.1);
            vy[i][k] = v->h * 0.38 * sin(i * 1.3 + k * 0.7 + 0.4);
        }
    return 1;
}


/* light comes on top of light */
static void add(pixel *d, int r, int g, int b, int part)
{
    int cr = (int)(*d >> 16 & 255) + (r * part >> 8);
    int cg = (int)(*d >> 8 & 255) + (g * part >> 8);
    int cb = (int)(*d & 255) + (b * part >> 8);

    *d = (pixel)(cr > 255 ? 255 : cr) << 16 | (pixel)(cg > 255 ? 255 : cg) << 8 | (cb > 255 ? 255 : cb);
}


static void line(VIEW *v, float x0, float y0, float x1, float y1, int r, int g, int b)
{
    float dx = x1 - x0, dy = y1 - y0, n = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy);
    int i, count = (int)n + 1, x, y, part;

    dx /= count;
    dy /= count;
    for (i = 0; i < count; i++, x0 += dx, y0 += dy)
    {
        x = (int)x0;
        y = (int)y0;
        if ((x < 1) || (y < 1) || (x >= v->w - 1) || (y >= v->h - 1))
            continue;
        if (fabsf(dx) > fabsf(dy))      /* shared by the pixels above and below */
        {
            pixel *d = v->pix + (long)y * v->line + x;

            part = (int)((y0 - y) * 256);
            add(d, r, g, b, 256 - part);
            add(d + v->line, r, g, b, part);
            add(d - v->line, r, g, b, (256 - part) >> 2);
        }
        else
        {
            pixel *d = v->pix + (long)y * v->line + x;

            part = (int)((x0 - x) * 256);
            add(d, r, g, b, 256 - part);
            add(d + 1, r, g, b, part);
            add(d - 1, r, g, b, (256 - part) >> 2);
        }
    }
}


static void fade(VIEW *v)
{
    long i, n = (long)v->line * v->h;
    pixel *d = v->pix, c;

    for (i = 0; i < n; i++, d++)
        if ((c = *d) != 0)
            *d = ((c & 0xff00ff) * 243 >> 8 & 0xff00ff) | ((c & 0x00ff00) * 243 >> 8 & 0x00ff00);
}


void demo_draw(VIEW *v)
{
    int i, k, s, steps = 40;
    float x, y, ox, oy, t, u, h;

    fade(v);
    for (i = 0; i < curves; i++)
    {
        for (k = 0; k < POINTS; k++)
        {
            px[i][k] += vx[i][k] * v->step;
            py[i][k] += vy[i][k] * v->step;
            if (((px[i][k] < 0) && (vx[i][k] < 0)) || ((px[i][k] > v->w) && (vx[i][k] > 0)))
                vx[i][k] = -vx[i][k];
            if (((py[i][k] < 0) && (vy[i][k] < 0)) || ((py[i][k] > v->h) && (vy[i][k] > 0)))
                vy[i][k] = -vy[i][k];
        }
        h = v->time * 0.5f + i * 1.25f;
        ox = px[i][0];
        oy = py[i][0];
        for (s = 1; s <= steps; s++)
        {
            t = (float)s / steps;
            u = 1 - t;
            x = u * u * u * px[i][0] + 3 * t * u * u * px[i][1] + 3 * t * t * u * px[i][2] + t * t * t * px[i][3];
            y = u * u * u * py[i][0] + 3 * t * u * u * py[i][1] + 3 * t * t * u * py[i][2] + t * t * t * py[i][3];
            line(v, ox, oy, x, y, (int)(64 + 60 * sinf(h)), (int)(64 + 60 * sinf(h + 2.1f)), (int)(64 + 60 * sinf(h + 4.2f)));
            ox = x;
            oy = y;
        }
    }
}


void demo_key(int key)
{
    if ((key == '+') && (curves < MOST))
        curves++;
    if ((key == '-') && (curves > 1))
        curves--;
}


const int demo_makers = 1 << MAKE_68030;

int demo_maker(int who)
{
    (void)who;

    return MAKE_68030;
}
