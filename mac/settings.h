/*
 * settings.h - the window "Settings": memory, processors and screen of the machine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import <Cocoa/Cocoa.h>

#define MOST_RAM  3072          /* MB of fast RAM, as large as the processor's map allows */
#define MOST_CPUS 32            /* MOST in host/smp.c, and the first one */

/* what this Mac can give */
NSInteger settings_cpus(void);

/* screen: "1024x768x32" or "falcon". saved: called with the new values; restart: the user wants them now */
void settings_show(NSInteger ram, NSInteger cpus, NSString *screen,
                   void (^saved)(NSInteger ram, NSInteger cpus, NSString *screen, BOOL restart));
