/*
 * gpu.h - the Mac's GPU: puts the windows together, and shows the picture
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>

/* before the machine starts. false: this Mac's is not of use to us, all goes on as without */
bool metal_start(NSString *resources);
/* a layer to show pictures in, or nil */
CAMetalLayer *metal_layer(void);
/* pixels: from gpu_room(). Nothing may be written there until 'done' is called. false: not now */
bool metal_show(CAMetalLayer *l, uint32_t *pixels, int w, int h, NSSize size, bool soft, void (^done)(void));
