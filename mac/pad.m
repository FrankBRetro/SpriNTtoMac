/*
 * pad.m - joysticks and game controllers of the Mac are the Atari's joysticks
 *
 * The first one is in port 1, where nearly all games want it, the second one in port 0,
 * which it shares with the mouse, as on the ST.  Controllers that macOS knows (Xbox,
 * PlayStation, Switch and so on) come from GameController; everything else that calls itself
 * a joystick or a gamepad, such as an old one with a USB adapter, from the HID manager.
 * Every direction pad, stick and hat moves it, and every button fires.
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import "pad.h"
#import <GameController/GameController.h>
#import <IOKit/hid/IOHIDLib.h>
#include "host.h"

enum { LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8, FIRE = 16 };

@interface Pad : NSObject
{
@public
	NSString *name;
	id controller;                  /* a GCController, or nil */
	IOHIDDeviceRef device;          /* or this one */
	unsigned axis, stick, hat;      /* directions: of the stick, of a second one or pad, of the hat */
	unsigned long long buttons;
}
@end
@implementation Pad
@end

void (^pad_changed)(void);
static NSMutableArray<Pad *> *pads;
static IOHIDManagerRef manager;
static BOOL wanted = YES, active = YES;

static void tell(void)
{
	static unsigned was[2];
	unsigned now[2] = { 0, 0 };
	NSUInteger i;

	for (i = 0; i < pads.count && i < 2 && wanted && active; i++)
		now[i] = pads[i]->axis | pads[i]->stick | pads[i]->hat | (pads[i]->buttons ? FIRE : 0);
	for (i = 0; i < 2; i++)
		if (now[i] != was[i])
			host_stick(i == 0, was[i] = now[i]);
}

static void came(Pad *p)
{
	[pads addObject:p];
	fprintf(stderr, "joystick: %s\n", p->name.UTF8String);
	if (pad_changed)
		pad_changed();
}

static void went(Pad *p)
{
	[pads removeObjectIdenticalTo:p];
	tell();
	if (pad_changed)
		pad_changed();
}

/* x to the right, y up: -1 to 1; not from the smallest movement on */
static unsigned directions(float x, float y)
{
	return (x < -.4f ? LEFT : x > .4f ? RIGHT : 0) | (y > .4f ? UP : y < -.4f ? DOWN : 0);
}

/* ---- those that macOS knows ---- */

static void controller_came(GCController *c)
{
	Pad *p;

	for (p in pads)
		if (p->controller == c)
			return;
	if (!c.extendedGamepad && !c.microGamepad)
		return;
	p = [Pad new];
	p->name = c.vendorName.length ? c.vendorName : @"Game controller";
	p->controller = c;
	c.handlerQueue = dispatch_get_main_queue();
	if (c.extendedGamepad)
		c.extendedGamepad.valueChangedHandler = ^(GCExtendedGamepad *g, GCControllerElement *e)
		{
			(void)e;
			p->axis = directions(g.leftThumbstick.xAxis.value, g.leftThumbstick.yAxis.value);
			p->stick = directions(g.rightThumbstick.xAxis.value, g.rightThumbstick.yAxis.value);
			p->hat = directions(g.dpad.xAxis.value, g.dpad.yAxis.value);
			p->buttons = g.buttonA.pressed || g.buttonB.pressed || g.buttonX.pressed || g.buttonY.pressed
			             || g.leftShoulder.pressed || g.rightShoulder.pressed
			             || g.leftTrigger.pressed || g.rightTrigger.pressed;
			tell();
		};
	else
		c.microGamepad.valueChangedHandler = ^(GCMicroGamepad *g, GCControllerElement *e)
		{
			(void)e;
			p->hat = directions(g.dpad.xAxis.value, g.dpad.yAxis.value);
			p->buttons = g.buttonA.pressed || g.buttonX.pressed;
			tell();
		};
	came(p);
}

static void controller_went(GCController *c)
{
	Pad *p;

	for (p in [pads copy])
		if (p->controller == c)
			went(p);
}

/* ---- all others ---- */

static Pad *pad_of(IOHIDDeviceRef d)
{
	Pad *p;

	for (p in pads)
		if (p->device && p->device == d)
			return p;
	return nil;
}

static void device_came(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
	NSString *n = (__bridge NSString *)IOHIDDeviceGetProperty(d, CFSTR(kIOHIDProductKey));
	Pad *p;

	(void)context; (void)result; (void)sender;
	if (pad_of(d) || [GCController supportsHIDDevice:d])
		return;                         /* that one comes from the other side */
	p = [Pad new];
	p->name = [n isKindOfClass:NSString.class] && n.length ? [n copy] : @"Joystick";
	p->device = d;
	came(p);
}

static void device_went(void *context, IOReturn result, void *sender, IOHIDDeviceRef d)
{
	Pad *p = pad_of(d);

	(void)context; (void)result; (void)sender;
	if (p)
		went(p);
}

static void device_moved(void *context, IOReturn result, void *sender, IOHIDValueRef v)
{
	static const unsigned hats[8] = { UP, UP | RIGHT, RIGHT, RIGHT | DOWN, DOWN, DOWN | LEFT, LEFT, LEFT | UP };
	IOHIDElementRef e = IOHIDValueGetElement(v);
	Pad *p = pad_of(IOHIDElementGetDevice(e));
	uint32_t page = IOHIDElementGetUsagePage(e), usage = IOHIDElementGetUsage(e);
	CFIndex low = IOHIDElementGetLogicalMin(e), high = IOHIDElementGetLogicalMax(e), now;
	unsigned *where, both, one;

	(void)context; (void)result; (void)sender;
	if (!p || IOHIDValueGetLength(v) > 8)
		return;
	now = IOHIDValueGetIntegerValue(v);
	if (page == kHIDPage_Button && usage >= 1)
	{
		unsigned long long bit = 1ull << ((usage - 1) & 63);

		p->buttons = now ? p->buttons | bit : p->buttons & ~bit;
	}
	else if (page == kHIDPage_GenericDesktop && usage == kHIDUsage_GD_Hatswitch)
	{
		/* eight directions, or four; anything else is the middle */
		CFIndex n = high - low + 1;

		p->hat = now < low || now > high ? 0 : n == 4 ? hats[(now - low) * 2] : n == 8 ? hats[now - low] : 0;
	}
	else if (page == kHIDPage_GenericDesktop && usage >= kHIDUsage_GD_DPadUp && usage <= kHIDUsage_GD_DPadLeft)
	{
		one = usage == kHIDUsage_GD_DPadUp ? UP : usage == kHIDUsage_GD_DPadDown ? DOWN : usage == kHIDUsage_GD_DPadRight ? RIGHT : LEFT;
		p->stick = now ? p->stick | one : p->stick & ~one;
	}
	else if (page == kHIDPage_GenericDesktop && (usage == kHIDUsage_GD_X || usage == kHIDUsage_GD_Y) && high > low)
	{
		double at = 2.0 * (now - low) / (high - low) - 1;       /* -1 to 1; y goes down */

		where = &p->axis;
		both = usage == kHIDUsage_GD_X ? LEFT | RIGHT : UP | DOWN;
		one = at < -.4 ? LEFT | UP : at > .4 ? RIGHT | DOWN : 0;
		*where = (*where & ~both) | (one & both);
	}
	else
		return;
	tell();
}

void pad_start(void)
{
	NSNotificationCenter *n = NSNotificationCenter.defaultCenter;
	NSMutableArray *kinds = [NSMutableArray array];
	GCController *c;
	int u;

	pads = [NSMutableArray array];
	[n addObserverForName:GCControllerDidConnectNotification object:nil queue:NSOperationQueue.mainQueue
	   usingBlock:^(NSNotification *x) { controller_came(x.object); }];
	[n addObserverForName:GCControllerDidDisconnectNotification object:nil queue:NSOperationQueue.mainQueue
	   usingBlock:^(NSNotification *x) { controller_went(x.object); }];
	for (c in GCController.controllers)
		controller_came(c);

	manager = IOHIDManagerCreate(kCFAllocatorDefault, kIOHIDOptionsTypeNone);
	if (!manager)
		return;
	for (u = 0; u < 3; u++)
	{
		static const int usage[3] = { kHIDUsage_GD_Joystick, kHIDUsage_GD_GamePad, kHIDUsage_GD_MultiAxisController };

		[kinds addObject:@{ @(kIOHIDDeviceUsagePageKey): @(kHIDPage_GenericDesktop), @(kIOHIDDeviceUsageKey): @(usage[u]) }];
	}
	IOHIDManagerSetDeviceMatchingMultiple(manager, (__bridge CFArrayRef)kinds);
	IOHIDManagerRegisterDeviceMatchingCallback(manager, device_came, NULL);
	IOHIDManagerRegisterDeviceRemovalCallback(manager, device_went, NULL);
	IOHIDManagerRegisterInputValueCallback(manager, device_moved, NULL);
	IOHIDManagerScheduleWithRunLoop(manager, CFRunLoopGetMain(), kCFRunLoopCommonModes);
	IOHIDManagerOpen(manager, kIOHIDOptionsTypeNone);
}

void pad_use(BOOL on) { wanted = on; tell(); }
void pad_front(BOOL front) { active = front; tell(); }

NSArray<NSString *> *pad_names(void)
{
	NSMutableArray<NSString *> *a = [NSMutableArray array];
	Pad *p;

	for (p in pads)
		[a addObject:p->name];
	return a;
}
