/*
 * fire.c - flames: heat that rises, spreads and cools.  Where there is none one sees
 * through the window.
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdlib.h>
#include <string.h>
#include "demo.h"

const char demo_name[] = "Fire";
const int demo_w = 320, demo_h = 220, demo_depth = 0, demo_glass = 15;
const char demo_menu[] = "B More fire|L Less fire";
const char demo_help[] = "Hold the mouse button in it.|B: more, L: less fire";

static unsigned char *heat;
static int fw, fh, power = 235;
static unsigned long seed = 1;
static pixel glow[256];
static double owed;


static int chance(int n)
{
    seed = seed * 1103515245UL + 12345;
    return (int)((seed >> 16) % n);
}


int demo_size(VIEW *v)
{
    int i;

    free(heat);
    fw = v->w / 2 + 2;                  /* its dots are 2 x 2, and soft */
    fh = v->h / 2 + 6;
    heat = calloc(fw, fh);
    for (i = 0; i < 256; i++)
    {
        int r = i * 3, g = (i - 70) * 2, b = (i - 170) * 3;

        r = r > 255 ? 255 : r;
        g = g < 0 ? 0 : g > 255 ? 255 : g;
        b = b < 0 ? 0 : b > 255 ? 255 : b;
        glow[i] = i < 36 ? 0 : (pixel)r << 16 | (pixel)g << 8 | b;
    }
    return heat != NULL;
}


static void burn(VIEW *v)
{
    int x, y, sum;
    unsigned char *d, *s;

    /* coals */
    for (y = fh - 3; y < fh; y++)
        for (x = 0; x < fw; x++)
            heat[y * fw + x] = chance(256) < power ? 160 + chance(96) : chance(60);
    if (v->down)
        for (y = -5; y <= 5; y++)
            for (x = -5; x <= 5; x++)
                if ((x * x + y * y < 26) && (v->mx / 2 + x >= 0) && (v->mx / 2 + x < fw) && (v->my / 2 + y >= 0) && (v->my / 2 + y < fh))
                    heat[(v->my / 2 + y) * fw + v->mx / 2 + x] = 200 + chance(56);

    /* each dot is what was below it, less a little: the higher the window, the slower it cools */
    for (y = 0; y < fh - 2; y++)
    {
        d = heat + y * fw;
        s = d + fw;
        for (x = 1; x < fw - 1; x++)
        {
            sum = s[x - 1] + s[x] * 2 + s[x + 1] + s[x + fw] * 2 + s[x + fw - 1] + s[x + fw + 1];
            sum = (sum * 31) >> 8;
            sum -= (seed >> ((x & 7) + 8) & 1) + (fh < 160 ? 1 : 0);
            if (!(x & 7))
                seed = seed * 69069UL + 1;
            d[x] = sum > 0 ? sum : 0;
        }
        d[0] = d[1];
        d[fw - 1] = d[fw - 2];
    }
}


void demo_draw(VIEW *v)
{
    int x, y;

    owed += v->step * 60;
    if (owed > 3)
        owed = 3;
    for ( ; owed >= 1; owed--)
        burn(v);

    for (y = 0; y < v->h; y++)
    {
        const unsigned char *a = heat + (y >> 1) * fw, *b = y & 1 ? a + fw : a;
        pixel *d = v->pix + (long)y * v->line;

        for (x = 0; x < v->w; x++)
        {
            int i = x >> 1, k = i + (x & 1);

            *d++ = glow[(a[i] + a[k] + b[i] + b[k]) >> 2];
        }
    }
}


void demo_key(int key)
{
    if (((key == 'b') || (key == 'B')) && (power < 250))
        power += 12;
    if (((key == 'l') || (key == 'L')) && (power > 120))
        power -= 12;
}


const int demo_makers = 1 << MAKE_68030;

int demo_maker(int who)
{
    (void)who;

    return MAKE_68030;
}
