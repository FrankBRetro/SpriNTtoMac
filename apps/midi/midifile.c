/*
 * midifile.c - a MIDI file as one list of what is to be sent, and when: see midifile.h
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "midifile.h"

typedef struct
{
    const unsigned char *p, *end;
    unsigned long at;                   /* when its next event is, in ticks */
    unsigned char running;
    int over;
} TRACK;

static unsigned long get(const unsigned char *p, int n)
{
    unsigned long v = 0;

    while (n-- > 0)
        v = v << 8 | *p++;

    return v;
}


static unsigned long variable(TRACK *t)
{
    unsigned long v = 0;
    int i;

    for (i = 0; (i < 4) && (t->p < t->end); i++)
    {
        v = v << 7 | (*t->p & 127);
        if (!(*t->p++ & 128))
            break;
    }

    return v;
}


static void next(TRACK *t)
{
    if (t->p >= t->end)
        t->over = 1;
    else
        t->at += variable(t);
}


/* a time in ticks, from one change of the tempo to the next */
typedef struct
{
    unsigned long tick, ms, rest;       /* where the last change was; rest: 1/1000 ms */
    unsigned long tempo;                /* microseconds for 'division' ticks */
    unsigned long division;
} CLOCK;

static unsigned long when(CLOCK *c, unsigned long tick)
{
    unsigned long long us = (unsigned long long)(tick - c->tick) * c->tempo / c->division + c->rest;

    return c->ms + (unsigned long)(us / 1000);
}


static void change(CLOCK *c, unsigned long tick, unsigned long tempo)
{
    unsigned long long us = (unsigned long long)(tick - c->tick) * c->tempo / c->division + c->rest;

    c->ms += us / 1000;
    c->rest = us % 1000;
    c->tick = tick;
    c->tempo = tempo;
}


/* one event of a track into the list; 0: the list is full */
static int event(SONG *s, TRACK *t, CLOCK *c, long room, int first)
{
    SEND *e = &s->send[s->sends];
    unsigned long n;
    int what, len;

    if (t->p >= t->end)
    {
        t->over = 1;
        return 1;
    }
    what = *t->p;
    if (what & 0x80)
        t->p++;
    else
        what = t->running;
    if (what == 0xff)
    {
        int kind = t->p < t->end ? *t->p++ : 0x2f;

        n = variable(t);
        if ((kind == 0x2f) || (n > (unsigned long)(t->end - t->p)))
        {
            t->over = 1;
            return 1;
        }
        if ((kind == 0x51) && (n == 3))
            change(c, t->at, get(t->p, 3));
        if ((kind == 3) && first && !s->title[0])
        {
            int i, k = n < sizeof(s->title) - 1 ? n : sizeof(s->title) - 1;

            for (i = 0; i < k; i++)
                s->title[i] = t->p[i] < ' ' ? ' ' : t->p[i];
            s->title[k] = 0;
        }
        t->p += n;
        return 1;
    }
    if (s->sends >= room)
        return 0;
    e->ms = when(c, t->at);
    if ((what == 0xf0) || (what == 0xf7))
    {
        n = variable(t);
        if (n > (unsigned long)(t->end - t->p))
        {
            t->over = 1;
            return 1;
        }
        e->more = t->p;
        e->count = n + 1;
        e->b[0] = what;
        t->p += n;
        if (n)
            s->sends++;
        return 1;
    }
    if (what < 0x80)                    /* the file is broken here */
    {
        t->over = 1;
        return 1;
    }
    t->running = what;
    len = ((what & 0xe0) == 0xc0) ? 1 : 2;
    if (t->end - t->p < len)
    {
        t->over = 1;
        return 1;
    }
    e->b[0] = what;
    e->b[1] = t->p[0] & 127;
    e->b[2] = len > 1 ? t->p[1] & 127 : 0;
    e->count = len + 1;
    e->more = NULL;
    t->p += len;
    if (((what & 0xf0) == 0x90) && e->b[2])
        s->used |= 1 << (what & 15);
    s->sends++;

    return 1;
}


void song_free(SONG *s)
{
    free(s->file);
    free(s->send);
    memset(s, 0, sizeof(*s));
}


int song_load(SONG *s, const char *path)
{
    FILE *f = fopen(path, "rb");
    const unsigned char *p, *end;
    TRACK *track = NULL;
    CLOCK c;
    long size, room;
    int tracks, i, k = 0, format;

    memset(s, 0, sizeof(*s));
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    s->file = malloc(size + 1);
    if (!s->file || (fread(s->file, 1, size, f) != size))
    {
        fclose(f);
        song_free(s);
        return -1;
    }
    fclose(f);
    p = s->file;
    end = p + size;
    if ((size > 20) && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "RMID", 4))
        p += 20;
    if ((end - p < 14) || memcmp(p, "MThd", 4))
    {
        song_free(s);
        return -2;
    }
    format = get(p + 8, 2);
    tracks = get(p + 10, 2);
    memset(&c, 0, sizeof(c));
    c.tempo = 500000;
    c.division = get(p + 12, 2);
    if (c.division & 0x8000)            /* pictures a second, and ticks in each */
    {
        c.division = (256 - (c.division >> 8)) * (c.division & 255);
        c.tempo = 1000000;
    }
    p += 8 + get(p + 4, 4);
    room = size / 2 + 1;                /* an event has 2 bytes at least, with its time */
    track = calloc(tracks + 1, sizeof(TRACK));
    s->send = malloc(room * sizeof(SEND));
    if (!track || !s->send || !c.division)
    {
        free(track);
        song_free(s);
        return -1;
    }
    for (i = 0; (i < tracks) && (end - p >= 8); )
    {
        unsigned long n = get(p + 4, 4);

        if (n > (unsigned long)(end - p - 8))
            n = end - p - 8;
        if (!memcmp(p, "MTrk", 4))
        {
            track[i].p = p + 8;
            track[i].end = p + 8 + n;
            next(&track[i++]);
        }
        p += 8 + n;
    }
    tracks = i;
    for (;;)
    {
        int best = -1;

        for (i = format == 2 ? k : 0; i < tracks; i++)
        {
            if (!track[i].over && ((best < 0) || (track[i].at < track[best].at)))
                best = i;
            if ((format == 2) && (best >= 0))
                break;                  /* there they come one after the other */
        }
        if (best < 0)
            break;
        if (format == 2 && best != k)
        {
            k = best;
            change(&c, c.tick, c.tempo);
        }
        if (!event(s, &track[best], &c, room, best == 0))
            break;
        if (!track[best].over)
            next(&track[best]);
    }
    free(track);
    if (!s->sends)
    {
        song_free(s);
        return -2;
    }
    s->length = s->send[s->sends - 1].ms;

    return 0;
}
