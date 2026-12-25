/*
 * main.m - SpriNTtoMac's window, menu, keyboard, mouse and sound
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Only the Mac's side: the machine is behind host.h.
 */
#import <Cocoa/Cocoa.h>
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include "host.h"
#include "keys.h"

/* ---- the picture ------------------------------------------------------- */

@interface ScreenView : NSView
{
	uint32_t *pixels, serial;
	int cap, width, height;
	CGColorSpaceRef space;
	CALayer *pic;
	NSCursor *noCursor;
	NSTrackingArea *area;
	NSEventModifierFlags flags;
	double fracX, fracY;
}
@property (nonatomic) BOOL captured;
@property (nonatomic, readonly) int width, height;
- (void)tick;
- (NSSize)shape;
- (void)capture:(BOOL)on;
- (void)letGo;
@end

@implementation ScreenView

@synthesize captured, width, height;

- (instancetype)initWithFrame:(NSRect)r
{
	self = [super initWithFrame:r];
	if (self)
	{
		NSImage *empty = [[NSImage alloc] initWithSize:NSMakeSize(16, 16)];

		space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
		noCursor = [[NSCursor alloc] initWithImage:empty hotSpot:NSZeroPoint];
		self.wantsLayer = YES;
		self.layer.backgroundColor = CGColorGetConstantColor(kCGColorBlack);
		pic = [CALayer layer];
		pic.contentsGravity = kCAGravityResize;
		pic.magnificationFilter = kCAFilterNearest;
		pic.minificationFilter = kCAFilterLinear;
		[self.layer addSublayer:pic];
		self.layerContentsRedrawPolicy = NSViewLayerContentsRedrawNever;
	}
	return self;
}

- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (BOOL)isOpaque { return YES; }

- (void)tick
{
	int w = width, h = height;
	CGDataProviderRef p;
	CFDataRef d;
	CGImageRef i;

	if (!host_picture(&pixels, &cap, &width, &height, &serial))
		return;
	d = CFDataCreate(NULL, (const UInt8 *)pixels, (CFIndex)width * height * 4);
	p = CGDataProviderCreateWithCFData(d);
	i = CGImageCreate(width, height, 8, 32, (size_t)width * 4, space,
	                  kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little,
	                  p, NULL, false, kCGRenderingIntentDefault);
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	pic.contents = (__bridge id)i;
	if (w != width || h != height)
		pic.frame = [self pictureRect];
	[CATransaction commit];
	CGImageRelease(i);
	CGDataProviderRelease(p);
	CFRelease(d);
	if (w != width || h != height)
		[NSApp.delegate performSelector:@selector(pictureSizeChanged)];
}

/* the size in square dots: 640x200 has tall ones, 320x480 wide ones */
- (NSSize)shape
{
	return NSMakeSize(width < 480 && height >= 400 ? width * 2 : width,
	                  width >= 600 && height <= 280 ? height * 2 : height);
}

/* where the picture is inside the view */
- (NSRect)pictureRect
{
	NSRect b = self.bounds;
	NSSize z = [self shape];
	double s;

	if (!width || !height)
		return b;
	s = MIN(b.size.width / z.width, b.size.height / z.height);
	return NSMakeRect((b.size.width - z.width * s) / 2, (b.size.height - z.height * s) / 2,
	                  z.width * s, z.height * s);
}

- (void)layout
{
	[super layout];
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	pic.frame = [self pictureRect];
	[CATransaction commit];
}

- (void)resetCursorRects
{
	[self addCursorRect:[self pictureRect] cursor:noCursor];
}

- (void)updateTrackingAreas
{
	[super updateTrackingAreas];
	if (area)
		[self removeTrackingArea:area];
	area = [[NSTrackingArea alloc] initWithRect:NSZeroRect
	        options:NSTrackingMouseMoved | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
	        owner:self userInfo:nil];
	[self addTrackingArea:area];
}

- (void)moved:(NSEvent *)e
{
	NSRect r;
	NSPoint p;

	if (captured)
	{
		int dx, dy;

		fracX += e.deltaX;
		fracY += e.deltaY;
		dx = (int)fracX;
		dy = (int)fracY;
		fracX -= dx;
		fracY -= dy;
		if (dx || dy)
			host_mouse_move(dx, dy);
		return;
	}
	r = [self pictureRect];
	p = [self convertPoint:e.locationInWindow fromView:nil];
	host_mouse_at((p.x - r.origin.x) / r.size.width,
	              1.0 - (p.y - r.origin.y) / r.size.height);
}

- (void)mouseMoved:(NSEvent *)e        { [self moved:e]; }
- (void)mouseDragged:(NSEvent *)e      { [self moved:e]; }
- (void)rightMouseDragged:(NSEvent *)e { [self moved:e]; }
- (void)mouseDown:(NSEvent *)e         { [self moved:e]; host_button(0, true); }
- (void)mouseUp:(NSEvent *)e           { [self moved:e]; host_button(0, false); }
- (void)rightMouseDown:(NSEvent *)e    { [self moved:e]; host_button(1, true); }
- (void)rightMouseUp:(NSEvent *)e      { [self moved:e]; host_button(1, false); }

- (void)capture:(BOOL)on
{
	if (on == captured)
		return;
	captured = on;
	CGAssociateMouseAndMouseCursorPosition(!on);
	if (on)
		[NSCursor hide];
	else
		[NSCursor unhide];
}

/* the window is not in front any more */
- (void)letGo
{
	[self capture:NO];
	host_keys_up();
	flags = 0;
}

- (void)keyDown:(NSEvent *)e
{
	int c = e.keyCode < 128 ? st_key[e.keyCode] : 0;

	/* the Atari repeats keys by itself; Command belongs to the Mac */
	if (c && !(e.modifierFlags & NSEventModifierFlagCommand) && !e.isARepeat)
		host_key(c, true);
}

- (void)keyUp:(NSEvent *)e
{
	int c = e.keyCode < 128 ? st_key[e.keyCode] : 0;

	if (c)
		host_key(c, false);
}

- (void)flagsChanged:(NSEvent *)e
{
	static const struct { NSEventModifierFlags f; int st; } k[] = {
		{ 0x0002, 0x2a },       /* left shift */
		{ 0x0004, 0x36 },       /* right shift */
		{ 0x0001 | 0x2000, 0x1d },              /* control, both */
		{ 0x0020 | 0x0040, 0x38 },              /* option, both: Alternate */
	};
	NSEventModifierFlags n = e.modifierFlags;
	size_t i;

	for (i = 0; i < sizeof(k) / sizeof(k[0]); i++)
	{
		BOOL was = (flags & k[i].f) != 0, is = (n & k[i].f) != 0;

		if (was != is)
			host_key(k[i].st, is);
	}
	if ((n ^ flags) & NSEventModifierFlagCapsLock)
	{
		host_key(0x3a, true);
		host_key(0x3a, false);
	}
	/* with Command down the Mac doesn't tell when another key goes up */
	if (n & ~flags & NSEventModifierFlagCommand)
		host_keys_up();
	flags = n;
}

@end

/* ---- sound ------------------------------------------------------------- */

#define SNDBUF 512

static void fill(void *user, AudioQueueRef q, AudioQueueBufferRef b)
{
	(void)user;
	host_sound(b->mAudioData, SNDBUF);
	b->mAudioDataByteSize = SNDBUF * 4;
	AudioQueueEnqueueBuffer(q, b, 0, NULL);
}

static void start_sound(void)
{
	AudioStreamBasicDescription f = { 0 };
	AudioQueueRef q;
	AudioQueueBufferRef b;
	int i;

	f.mSampleRate = host_sound_rate();
	f.mFormatID = kAudioFormatLinearPCM;
	f.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
	f.mBytesPerPacket = f.mBytesPerFrame = 4;
	f.mFramesPerPacket = 1;
	f.mChannelsPerFrame = 2;
	f.mBitsPerChannel = 16;
	if (AudioQueueNewOutput(&f, fill, NULL, NULL, NULL, 0, &q) != noErr)
		return;
	for (i = 0; i < 3; i++)
	{
		if (AudioQueueAllocateBuffer(q, SNDBUF * 4, &b) == noErr)
			fill(NULL, q, b);
	}
	AudioQueueStart(q, NULL);
}

/* ---- the program ------------------------------------------------------- */

@interface App : NSObject <NSApplicationDelegate, NSWindowDelegate, NSMenuItemValidation>
{
	NSWindow *window;
	ScreenView *view;
	NSTimer *timer;
	int ticks;
	BOOL paused, sized;
}
@end

@implementation App

- (NSString *)driveFolder
{
	NSUserDefaults *d = NSUserDefaults.standardUserDefaults;
	NSString *p = [d stringForKey:@"drive"];        /* also: -drive <folder> */
	NSFileManager *fm = NSFileManager.defaultManager;
	NSString *own, *from;
	NSError *err = nil;
	BOOL dir = NO;

	if (p.length)
	{
		p = p.stringByExpandingTildeInPath;
		if ([fm fileExistsAtPath:p isDirectory:&dir] && dir)
			return p;
	}
	/* our own C:, made from the one in the program the first time */
	own = [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject
	       stringByAppendingPathComponent:@"SpriNTtoMac/C"];
	if (![fm fileExistsAtPath:own])
	{
		from = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"C"];
		[fm createDirectoryAtPath:own.stringByDeletingLastPathComponent
		    withIntermediateDirectories:YES attributes:nil error:nil];
		if (![fm copyItemAtPath:from toPath:own error:&err])
			NSLog(@"cannot make %@: %@", own, err);
	}
	return own;
}

- (void)startMachine
{
	NSString *res = NSBundle.mainBundle.resourcePath;
	NSString *text = [NSString stringWithContentsOfFile:[res stringByAppendingPathComponent:@"machine.cnf"]
	                  encoding:NSUTF8StringEncoding error:nil];
	NSMutableArray<NSString *> *s = [NSMutableArray array];
	const char *list[64];
	NSUInteger i;

	for (NSString *l in [text componentsSeparatedByCharactersInSet:NSCharacterSet.newlineCharacterSet])
	{
		NSString *t = [l stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];

		if (t.length && ![t hasPrefix:@"#"])
			[s addObject:t];
	}
	[s addObject:[@"system=" stringByAppendingString:res]];
	[s addObject:[@"drive=" stringByAppendingString:[self driveFolder]]];
	for (i = 0; i < s.count && i < 63; i++)
		list[i] = s[i].UTF8String;
	list[i] = NULL;
	if (!host_init(list) || !host_start())
	{
		NSAlert *a = [NSAlert new];

		a.messageText = @"The machine did not start.";
		[a runModal];
		[NSApp terminate:nil];
	}
}

- (NSMenuItem *)add:(NSMenu *)m title:(NSString *)t action:(SEL)a key:(NSString *)k
{
	return [m addItemWithTitle:t action:a keyEquivalent:k];
}

- (void)makeMenu
{
	NSMenu *bar = [NSMenu new], *m;
	NSMenuItem *i;

	m = [NSMenu new];
	[self add:m title:@"About SpriNTtoMac" action:@selector(orderFrontStandardAboutPanel:) key:@""];
	[m addItem:NSMenuItem.separatorItem];
	[self add:m title:@"Hide SpriNTtoMac" action:@selector(hide:) key:@"h"];
	[self add:m title:@"Quit SpriNTtoMac" action:@selector(terminate:) key:@"q"];
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];

	m = [[NSMenu alloc] initWithTitle:@"Machine"];
	[self add:m title:@"Show Drive C in Finder" action:@selector(showDrive:) key:@"d"];
	[self add:m title:@"Choose Drive C…" action:@selector(chooseDrive:) key:@""];
	[m addItem:NSMenuItem.separatorItem];
	[self add:m title:@"Pause" action:@selector(pauseMachine:) key:@"p"];
	[self add:m title:@"Restart" action:@selector(restart:) key:@"r"];
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];

	m = [[NSMenu alloc] initWithTitle:@"View"];
	[self add:m title:@"Actual Size" action:@selector(size1:) key:@"1"];
	[self add:m title:@"Double Size" action:@selector(size2:) key:@"2"];
	[self add:m title:@"Capture Mouse (for games)" action:@selector(captureMouse:) key:@"m"];
	i = [self add:m title:@"Full Screen" action:@selector(toggleFullScreen:) key:@"f"];
	i.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagControl;
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];
	NSApp.mainMenu = bar;
}

- (void)applicationDidFinishLaunching:(NSNotification *)n
{
	(void)n;
	[self makeMenu];
	window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 640, 480)
	          styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
	                    | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
	          backing:NSBackingStoreBuffered defer:NO];
	window.releasedWhenClosed = NO;
	window.title = @"SpriNTtoMac";
	window.delegate = self;
	window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
	view = [[ScreenView alloc] initWithFrame:NSMakeRect(0, 0, 640, 480)];
	window.contentView = view;
	[window center];
	[window makeFirstResponder:view];
	[window makeKeyAndOrderFront:nil];
	[NSApp activateIgnoringOtherApps:YES];

	[self startMachine];
	start_sound();
	timer = [NSTimer timerWithTimeInterval:1.0 / 120 target:self selector:@selector(tick:)
	         userInfo:nil repeats:YES];
	[NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
}

- (void)tick:(NSTimer *)t
{
	(void)t;
	[view tick];
	if (++ticks % 120 == 0)
	{
		double fps, busy;

		host_speed(&fps, &busy);
		window.title = [NSString stringWithFormat:@"SpriNTtoMac  %d×%d  %.0f Hz  %.0f%%%@%@",
		                view.width, view.height, fps, busy * 100,
		                paused ? @"  paused" : @"", view.captured ? @"  ⌘M frees the mouse" : @""];
	}
}

- (void)setScale:(double)s
{
	if (view.width && !(window.styleMask & NSWindowStyleMaskFullScreen))
	{
		NSSize z = [view shape];

		[window setContentSize:NSMakeSize(z.width * s, z.height * s)];
	}
}

/* the first real picture sets the window; after that only its shape follows */
- (void)pictureSizeChanged
{
	NSSize c = view.bounds.size;

	window.contentAspectRatio = [view shape];
	if (!sized)
	{
		sized = YES;
		[self setScale:view.width <= 640 ? 1.5 : 1];
		[window center];
	}
	else
	{
		[self setScale:c.width / [view shape].width];
	}
	[window invalidateCursorRectsForView:view];
}

- (void)size1:(id)s { (void)s; [self setScale:1]; }
- (void)size2:(id)s { (void)s; [self setScale:2]; }
- (void)captureMouse:(id)s { (void)s; [view capture:!view.captured]; }
- (void)restart:(id)s { (void)s; host_reset(); }
- (void)pauseMachine:(id)s { (void)s; paused = !paused; host_pause(paused); }

- (void)showDrive:(id)s
{
	(void)s;
	[NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:[self driveFolder]]];
}

- (void)chooseDrive:(id)s
{
	NSOpenPanel *p = [NSOpenPanel openPanel];

	(void)s;
	p.canChooseFiles = NO;
	p.canChooseDirectories = YES;
	p.directoryURL = [NSURL fileURLWithPath:[self driveFolder]];
	p.message = @"Folder to use as drive C (from the next start of SpriNTtoMac)";
	if ([p runModal] == NSModalResponseOK)
		[NSUserDefaults.standardUserDefaults setObject:p.URL.path forKey:@"drive"];
}

- (BOOL)validateMenuItem:(NSMenuItem *)i
{
	if (i.action == @selector(pauseMachine:))
		i.state = paused ? NSControlStateValueOn : NSControlStateValueOff;
	if (i.action == @selector(captureMouse:))
		i.state = view.captured ? NSControlStateValueOn : NSControlStateValueOff;
	return YES;
}

- (void)windowDidResignKey:(NSNotification *)n { (void)n; [view letGo]; }
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)a { (void)a; return YES; }

- (void)applicationWillTerminate:(NSNotification *)n
{
	(void)n;
	[view capture:NO];
	[timer invalidate];
	host_stop();
	host_exit();
}

@end

int main(int argc, const char **argv)
{
	(void)argc;
	(void)argv;
	@autoreleasepool
	{
		static App *app;

		[NSApplication sharedApplication];
		NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
		app = [App new];
		NSApp.delegate = app;
		[NSApp run];
	}
	return 0;
}
