/*
 * MACHINE.C - no Atari behind the window: see MACHINE.H
 *
 * SpriNTtoMac. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "MACHINE.H"

int machine_here(void) { return 0; }
int machine_open(const char *settings) { return MACHINE_NOT_HERE; }
void machine_close(void) { }
int machine_info(short *info) { return 0; }
int machine_draw(const PICTURE_OP *op) { return 0; }
void machine_input(int front, int over, long x, long y, int buttons) { }
int machine_disk(int drive, const char *name) { return 0; }
void machine_reset(void) { }
void machine_pause(int on) { }
void machine_joystick(int on) { }
