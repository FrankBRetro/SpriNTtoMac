/*
 * host.h - the machine behind the window: what a front end needs
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Nothing in here knows about macOS: the Mac's window (mac/main.m) and the
 * test program without a window (test/headless.c) both use it.
 */
#ifndef HOST_H
#define HOST_H

#include <stdint.h>
#include <stdbool.h>

/* start the machine; settings are "name=value" pairs, ended by NULL:
 *   system=<folder with tos.img>   drive=<folder that becomes C:>
 *   and every option of the engine: hatari_memory_size=14336 ...
 */
bool host_init(const char *const *settings);
void host_frame(void);                  /* run until the next picture */
void host_exit(void);

/* the same, on a thread of its own and at the right speed */
bool host_start(void);
void host_stop(void);
void host_pause(bool pause);
void host_reset(void);
void host_small_toggle(void);           /* a program with a small screen: in a window or not */
void host_stop_program(void);           /* end the one that has the processor and does not let go */
bool host_off(void);                    /* has it switched itself off? */

/* the picture: copies it if it is newer than *serial. 0xffRRGGBB */
/* scale: 1, or 2 with finer letters: then it has twice as many pixels both ways */
bool host_picture(uint32_t **buf, int *cap, int *w, int *h, int *scale, uint32_t *serial);
/*
 * The pointer, if the front end shows it: it goes with the mouse then, however long a picture takes.
 * can: it is able to do so now.  In the picture it is only where the front end has none to show
 */
enum { POINTER_IN_PICTURE, POINTER_ARROW, POINTER_SHAPE, POINTER_HIDDEN };
typedef struct
{
	uint16_t back[16], front[16];   /* bit 15 is on the left */
	uint32_t bg, fg;
	int hx, hy;                     /* this pixel of it is where the mouse is */
} HOSTPOINTER;
int host_pointer(bool can, HOSTPOINTER *p);
/* for those: pixels of the display for one of the machine (1 if it is not 2), and may its
 * red, green and blue be used on their own? Only if the picture is shown dot for dot */
void host_dots(int n, bool colour);
double host_rate(void);                 /* pictures per second */

/* input, from any thread */
void host_key(int stcode, bool down);   /* Atari scan code */
/* Control-Alternate and this key: an arrow, a digit or Tab, for the workspaces */
void host_workspace(int stcode);
void host_keys_up(void);                /* let go of everything (focus lost) */
/* how the front end says whether a key is down at this moment, from any thread */
void host_ask_key(bool (*down)(int stcode));
bool host_key_let_go(int stcode);       /* for the machine: before it repeats a key */
void host_button(int which, bool down); /* 0 left, 1 right */
void host_mouse_at(double x, double y); /* 0..1 of the picture */
void host_mouse_move(int dx, int dy);   /* captured mouse */

/* a floppy disk for drive 0 or 1; "": none */
void host_disk(int drive, const char *path);
/* makes the file of an empty disk: with 9 or 10 sectors a track, or 18 for HD.  From any thread */
bool host_disk_new(const char *path, int sectors, int sides);
/* the arrow keys and Alternate are the joystick in port 1 */
void host_joystick_keys(bool on);
/* a real one: port 1, or 0 where the mouse is; left 1, right 2, up 4, down 8, fire 16. For the
   machine and for the Ataris in its windows.  From any thread */
void host_stick(int port, unsigned state);
const char *host_setting(const char *name);
/* may programs for this computer's own processor run?  As the setting native=1; from any thread */
void host_native(bool on);

/* sound: fills n stereo samples, silence where there is none */
void host_sound(int16_t *out, int n);
int host_sound_rate(void);

/* what the last seconds looked like, for the title and the log */
void host_speed(double *fps, double *busy);

#endif
