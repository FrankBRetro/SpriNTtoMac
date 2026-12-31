/*
 * guest.h - an Atari of its own in a window of the machine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GUEST_H
#define GUEST_H

#include <stdint.h>
#include <stdbool.h>

/* a call from the machine: GST_..., see guest.c. args: where they are */
bool guest_native(uint32_t what, uint32_t args, uint32_t *ret);
void guest_picture(void);               /* the machine has shown a picture: time goes by */
void guest_hold(bool hold);             /* the machine pauses */
void guest_stop(void);                  /* all of them */
/* input from the window: true if it went to a guest */
bool guest_key(int stcode, bool down);
bool guest_keys_up(void);
bool guest_button(int which, bool down);
bool guest_move(int dx, int dy);
void guest_stick(int port, unsigned state);      /* a joystick: for all of them */
void guest_at(void);                    /* the mouse is not captured */
bool guest_midi(void (*to)(const uint8_t *message, int n));     /* theirs */
bool guest_midi_in(const uint8_t *m, int n);
void guest_sound(int16_t *out, int n);  /* adds theirs */

/* main() asks: is this process a guest? Then it does not return */
void guest_main(int argc, const char *const *argv);

#endif
