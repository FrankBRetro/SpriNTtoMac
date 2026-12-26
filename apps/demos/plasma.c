/*
 * plasma.c - waves of colour that run through each other
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include "fpu.h"
#include "demo.h"

const char demo_name[] = "Plasma";
const int demo_w = 320, demo_h = 240, demo_depth = 0, demo_glass = -1;
const char demo_menu[] = "C Other colours";
const char demo_help[] = "C: other colours";

#define WAVE 2048                       /* once round */
static short wave[WAVE];                /* -256 to 256 */
static pixel ramp[3][1024];
static int set;


int demo_size(VIEW *v)
{
    int i, k;

    (void)v;
    if (wave[WAVE / 4])
        return 1;
    for (i = 0; i < WAVE; i++)
        wave[i] = (short)(256 * sin(i * 2 * M_PI / WAVE));
    for (k = 0; k < 3; k++)
        for (i = 0; i < 1024; i++)
        {
            double a = i * 2 * M_PI / 1024, r, g, b;

            if (k == 0)
            {
                r = sin(a), g = sin(a + 2.1), b = sin(a + 4.2);
            }
            else if (k == 1)
            {
                r = sin(a), g = sin(a) * 0.6 - 0.35, b = sin(a * 2) * 0.4 - 0.6;
            }
            else
            {
                r = sin(a * 2) * 0.4 - 0.6, g = sin(a + 0.6) * 0.7 - 0.2, b = sin(a);
            }
            ramp[k][i] = (pixel)(127.5 + 127 * r) << 16 | (pixel)(127.5 + 127 * g) << 8 | (pixel)(127.5 + 127 * b);
        }
    return 1;
}


void demo_draw(VIEW *v)
{
    int t = (int)(v->time * 400), x, y, a, b, c, e, base;
    const pixel *colour = ramp[set];
    pixel *d;

    for (y = 0; y < v->h; y++)
    {
        d = v->pix + (long)y * v->line;
        base = wave[(y * 7 + t) & (WAVE - 1)] + wave[(y * 3 - t * 2) & (WAVE - 1)];
        a = t * 2;
        b = y * 5 - t;
        c = y * 4 + t * 3 / 2;
        e = wave[(y * 4 + t / 2) & (WAVE - 1)];
        for (x = 0; x < v->w; x++)
        {
            int s = base + wave[a & (WAVE - 1)] + wave[(b + e) & (WAVE - 1)] + wave[(c + wave[(x * 5) & (WAVE - 1)]) & (WAVE - 1)];

            *d++ = colour[(s + t / 3) & 1023];
            a += 6;
            b += 4;
            c += 5;
        }
    }
}


void demo_key(int key)
{
    if ((key == 'c') || (key == 'C'))
        set = (set + 1) % 3;
}


const int demo_makers = 1 << MAKE_68030;

int demo_maker(int who)
{
    (void)who;

    return MAKE_68030;
}
