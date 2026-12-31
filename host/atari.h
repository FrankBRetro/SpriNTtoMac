/*
 * atari.h - the few looks into the emulated machine itself
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef ATARI_H
#define ATARI_H

#include <stdint.h>
#include <stdbool.h>

void atari_key(int stcode, bool down);
/* where the Atari's mouse is; false before the VDI is up */
bool atari_mouse(uint32_t linea, int *x, int *y);
/* the variables of the VDI (line-A), in whatever TOS it is; 0: not there yet */
uint32_t atari_linea(void);
uint32_t atari_long(uint32_t addr);     /* for tests */
uint32_t atari_pc(void);
uint32_t atari_sp(void);
uint32_t atari_sr(void);
void atari_stop(void);              /* level 7: the kernel ends the program that hangs */
void atari_autostart(const char *program);           /* before the machine starts: "C:\\GAME.PRG" */
void atari_disk(int drive, const char *path);   /* "": none */
void atari_disks_keep(void);        /* what was written to them goes into their files */
/* an empty disk, formatted: 80 tracks; sectors: 9, 10, or 18 for HD */
bool atari_disk_new(const char *path, int sectors, int sides);
void atari_own_picture(bool (*picture)(void));
void atari_speed(int times);        /* how much faster than 32 MHz the CPU is; 0: as fast as it can be */
void atari_jit(int on);             /* before the start: may programs be compiled? */
/* the desktop's own machine, no game's: the joystick's fire button is not the mouse's right one, and floppies take no time */
void atari_desktop(void);
void atari_resume(void);            /* after sleeping: that time does not count */
void atari_zoom(int *zx, int *zy);

#endif
