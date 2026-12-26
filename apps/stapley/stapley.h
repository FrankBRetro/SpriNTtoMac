/*
 * stapley.h - Stapley, the office assistant that nobody has asked for
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#ifndef STAPLEY_H
#define STAPLEY_H

#define STAPLES 6

typedef struct
{
    int on;
    float x, y, z, vx, vy, vz, turn;
} STAPLE;

typedef struct
{
    float up, squash, jaw, turn, lean;  /* how high; flat; open (degrees); turned; bent forward */
    float look_x, look_y;               /* where he looks: -1 to 1, 0 is at the user */
    float lid;                          /* 0: open, 1: closed */
    float hot;                          /* 0: as always, 1: about to go off */
    STAPLE staple[STAPLES];
} BODY;

int body_begin(void);                   /* 0: no SprGL here */
void body_draw(const BODY *b, short window, int width, int height);

/* he goes off, in a larger window; x, y: where his own one is in that, and its size */
void boom_begin(const BODY *b);
int boom_draw(short window, int width, int height, int x, int y, int w, int h, float dt);   /* 0: it is over */

/* ---- what he knows: tips.c ---- */

#define TIP_TEXT    240

typedef struct
{
    char app[32];                       /* the start of its name, or several, with commas; "*": any */
    char when;                          /* T: on top for so many seconds, B: load over n / 10, */
                                        /* F: less than n MB free, W: so many windows, I: idle seconds, */
                                        /* R: 'run' is running, D: a program has said that it does it */
    char run[12];
    int seen;                           /* R, D: it was */
    int again;                          /* not before so many seconds */
    int n;
    char title[24];                     /* this is in the title of the window, too, or empty */
    char say[TIP_TEXT];                 /* | is a new line */
    char button[32];                    /* or empty: he only wanted to say it */
    long script;                        /* where in the file it is */
    long check;                         /* and the one that finds out whether it fits, or 0 */
    long used;                          /* when he has said it last, 0: not yet */
} TIP;

extern TIP tips[];
extern int tip_count;

int tips_read(const char *file);
int tips_script(const TIP *t, int check, const char *to);  /* writes the script; 0: it could not */

#endif
