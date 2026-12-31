/*
 * settings.h - the window "Settings": memory, processors and screen of the machine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import <Cocoa/Cocoa.h>

#define LEAST_RAM 16            /* or none at all */
#define MOST_RAM  4096          /* MB of fast RAM: all that a 68030 can address; host.c takes off what is the hardware's */
#define MOST_CPUS 32            /* MOST in host/smp.c, and the first one */

/* what this Mac can give */
NSInteger settings_cpus(void);
/* the usual sizes of the screen: "1024x768" */
NSArray<NSString *> *settings_sizes(void);

/* screen: "1024x768x32" or "falcon". saved: called with the new values; restart: the user wants them now */
void settings_show(NSInteger ram, NSInteger cpus, NSString *screen,
                   void (^saved)(NSInteger ram, NSInteger cpus, NSString *screen, BOOL restart));
/* the joystick: is it used, and what happens when that is changed; at once, without a restart */
void settings_joystick(BOOL on, void (^changed)(BOOL on));
