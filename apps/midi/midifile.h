/*
 * midifile.h - a MIDI file as one list of what is to be sent, and when
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef MIDIFILE_H
#define MIDIFILE_H

typedef struct
{
    unsigned long ms;                   /* since the beginning */
    const unsigned char *more;          /* system exclusive: the bytes after 0xf0 */
    unsigned long count;                /* bytes: 1 to 3 in 'b', or 1 + how many are in 'more' */
    unsigned char b[3];
} SEND;

typedef struct
{
    unsigned char *file;
    SEND *send;
    long sends;
    unsigned long length;               /* ms */
    char title[48];
    short used;                         /* bit n: channel n has notes */
} SONG;

int song_load(SONG *s, const char *path);       /* 0: good, -1: not there or no memory, -2: not a MIDI file */
void song_free(SONG *s);

#endif
