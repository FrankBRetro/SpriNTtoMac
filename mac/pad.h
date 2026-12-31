/*
 * pad.h - joysticks and game controllers of the Mac
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import <Foundation/Foundation.h>

void pad_start(void);                   /* from now on: look for them, also for those that come later */
void pad_use(BOOL on);                  /* does the user want them? */
void pad_front(BOOL front);             /* they are only ours while we are the active program */
NSArray<NSString *> *pad_names(void);   /* those that are plugged in; the first is in port 1 */
extern void (^pad_changed)(void);       /* one has come or gone */
