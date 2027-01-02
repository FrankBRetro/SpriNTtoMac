/*
 * main.m - SpriNTtoMac's window, menu, keyboard and mouse
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Only the Mac's side: the machine is behind host.h.
 */
#import <Cocoa/Cocoa.h>
#include <sys/sysctl.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

static NSString *log_file(void)
{
	return [NSHomeDirectory() stringByAppendingPathComponent:@"Library/Logs/SpriNTtoMac.log"];
}
#import <AudioToolbox/AudioToolbox.h>
#import <QuartzCore/QuartzCore.h>
#include <stdatomic.h>
#import "../host/robot.h"
#include "../host/live.h"
#include <IOKit/ps/IOPowerSources.h>
#include "host.h"
#include "clip.h"
#include "files.h"
#include "smp.h"
#include "guest.h"
#import "settings.h"
#import "pad.h"
#include "keys.h"
#include "drive.h"
#import "gpu.h"
#import "midi.h"
#import "sound.h"

/* ---- the picture ------------------------------------------------------- */

static volatile bool asked;             /* the Mac does say which keys are down */

/* is it down now? Asked by the machine's own thread, before it repeats a key */
static bool key_is_down(int st)
{
	int k;

	if (!asked)
		return true;
	for (k = 0; k < 128; k++)
		if (st_key[k] == st && CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, (CGKeyCode)k))
			return true;
	return false;
}

@interface ScreenView : NSView
{
	uint32_t *pixels, serial;
	int cap, width, height;
	/* with the GPU: three pictures in turn, as it may still show the last one */
	CAMetalLayer *metal;
	uint32_t *turn[3];
	int turn_cap[3], last, pw, ph;
	atomic_bool busy[3];
	BOOL again;
	CGColorSpaceRef space;
	CALayer *pic;
	NSCursor *noCursor;
	NSCursor *nowCursor;            /* the pointer, if the Mac shows it: see host_pointer() */
	HOSTPOINTER nowPointer;
	int nowHow;
	double nowSize;
	NSTrackingArea *area;
	NSEventModifierFlags flags;
	BOOL held[128], sure[128];      /* keys that are down; seen down by the Mac, too */
	int gone[128];                  /* so many looks in a row not down */
	BOOL before[128];               /* down since before the window came to the front: that one was for the Mac */
	BOOL caps;                      /* Caps Lock, as the Atari knows it */
	double fracX, fracY;
	int lostFlags;
	/* what a script tells, over all of it: see host/robot.h */
	CALayer *box;
	CATextLayer *words;
	uint32_t told;
	NSString *corner;
}
@property (nonatomic) BOOL captured;
@property (nonatomic, readonly) int width, height;
- (void)tick;
- (NSSize)shape;
- (void)capture:(BOOL)on;
- (void)letGo;
- (void)come;
- (void)checkKeys;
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
		last = -1;
		metal = metal_layer();
		pic = metal ? metal : [CALayer layer];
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

/* the size of the layer in pixels of the display */
- (NSSize)sharp
{
	double n = self.window.backingScaleFactor;

	return NSMakeSize(MIN(rint(pic.frame.size.width * n), 16384), MIN(rint(pic.frame.size.height * n), 16384));
}

- (BOOL)smooth
{
	return pic.magnificationFilter == kCAFilterLinear || [self sharp].width < pw;
}

/* the picture 'last' in the window */
- (void)show
{
	atomic_bool *b;

	if (last < 0 || !pw || !ph)
		return;
	b = &busy[last];
	atomic_store(b, true);
	again = !metal_show(metal, turn[last], pw, ph, [self sharp], [self smooth], ^{ atomic_store(b, false); });
	if (again)
		atomic_store(b, false);
}

- (void)tickMetal
{
	int w = width, h = height, scale = 1, i, nw = 0, nh = 0;

	if (!(self.window.occlusionState & NSWindowOcclusionStateVisible))
		return;                         /* it would have to wait for nothing */
	for (i = 0; i < 3 && (i == last || atomic_load(&busy[i])); i++)
		;
	if (i == 3)
		return;
	if (!host_picture(&turn[i], &turn_cap[i], &nw, &nh, &scale, &serial))
	{
		if (again && !(last >= 0 && atomic_load(&busy[last])))
			[self show];
		return;
	}
	last = i;
	pw = nw;
	ph = nh;
	width = pw / scale;
	height = ph / scale;
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	if (w != width || h != height)
		pic.frame = [self pictureRect];
	[self dots];
	[CATransaction commit];
	[self show];
	if (w != width || h != height)
		[NSApp.delegate performSelector:@selector(pictureSizeChanged)];
}

- (void)tick
{
	[self tell];
	[self pointer];
	[self paint];
}

- (void)paint
{
	int w = width, h = height, scale = 1;
	CGDataProviderRef p;
	CFDataRef d;
	CGImageRef i;

	if (metal)
	{
		[self tickMetal];
		return;
	}
	if (!host_picture(&pixels, &cap, &pw, &ph, &scale, &serial))
		return;
	width = pw / scale;                     /* those of the machine */
	height = ph / scale;
	d = CFDataCreate(NULL, (const UInt8 *)pixels, (CFIndex)pw * ph * 4);
	p = CGDataProviderCreateWithCFData(d);
	i = CGImageCreate(pw, ph, 8, 32, (size_t)pw * 4, space,
	                  kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little,
	                  p, NULL, false, kCGRenderingIntentDefault);
	[CATransaction begin];
	[CATransaction setDisableActions:YES];
	pic.contents = (__bridge id)i;
	if (w != width || h != height)
		pic.frame = [self pictureRect];
	[self dots];
	[CATransaction commit];
	CGImageRelease(i);
	CGDataProviderRelease(p);
	CFRelease(d);
	if (w != width || h != height)
		[NSApp.delegate performSelector:@selector(pictureSizeChanged)];
}

/* how many of the display's pixels does the machine have for one of its own? */
- (void)dots
{
	double n = width ? pic.frame.size.width * self.window.backingScaleFactor / width : 0;
	bool one = fabs(n - 1) < 0.01, two = fabs(n - 2) < 0.01;

	host_dots(one ? 1 : 2, (one || two) && ![NSUserDefaults.standardUserDefaults boolForKey:@"greytext"]);
	/* letters that are finer than the display, or do not fit its pixels */
	pic.magnificationFilter = fabs(n - rint(n)) < 0.01 && n < 3.5 ? kCAFilterNearest
	                          : fabs(n / 2 - rint(n / 2)) < 0.01 ? kCAFilterNearest : kCAFilterLinear;
}

/* ---- the caption of a script ---- */

- (NSAttributedString *)styled:(NSString *)s size:(double)z
{
	NSMutableAttributedString *all = [NSMutableAttributedString new];
	NSArray<NSString *> *line = [s componentsSeparatedByString:@"|"];
	NSUInteger i;

	for (i = 0; i < line.count; i++)
	{
		NSString *t = line[i];
		unichar c = t.length ? [t characterAtIndex:0] : 0;
		NSColor *col = [NSColor colorWithWhite:1 alpha:0.86];
		NSFont *f = [NSFont systemFontOfSize:z];
		NSMutableParagraphStyle *p = [NSMutableParagraphStyle new];

		p.paragraphSpacing = z * 0.28;
		if (i == 0)
		{
			f = [NSFont systemFontOfSize:z * 1.45 weight:NSFontWeightSemibold];
			col = NSColor.whiteColor;
		}
		else if (c == '+')              /* done */
		{
			t = [@"\u2713  " stringByAppendingString:[t substringFromIndex:1]];
			col = [NSColor colorWithWhite:1 alpha:0.5];
		}
		else if (c == '>')              /* now */
		{
			t = [@"\u25b8  " stringByAppendingString:[t substringFromIndex:1]];
			f = [NSFont systemFontOfSize:z weight:NSFontWeightSemibold];
			col = [NSColor colorWithRed:1 green:0.83 blue:0.35 alpha:1];
		}
		else if (c == '-')              /* to come */
		{
			t = [@"\u2007  " stringByAppendingString:[t substringFromIndex:1]];
			col = [NSColor colorWithWhite:1 alpha:0.34];
		}
		if (i + 1 < line.count)
			t = [t stringByAppendingString:@"\n"];
		[all appendAttributedString:[[NSAttributedString alloc] initWithString:t
		      attributes:@{ NSFontAttributeName: f, NSForegroundColorAttributeName: col, NSParagraphStyleAttributeName: p }]];
	}
	return all;
}

- (void)tell
{
	char *t = robot_caption(&told);
	NSAttributedString *a;
	NSString *s;
	NSRange n;
	NSRect r, b = [self pictureRect];
	double z = MAX(13, MIN(20, b.size.height / 52)), edge = z * 1.1;

	if (!t)
		return;
	s = [NSString stringWithUTF8String:t];
	free(t);
	if (s.length < 4)
	{
		box.hidden = YES;
		return;
	}
	if (!box)
	{
		box = [CALayer layer];
		box.backgroundColor = [NSColor colorWithRed:0.07 green:0.08 blue:0.13 alpha:0.84].CGColor;
		box.borderColor = [NSColor colorWithWhite:1 alpha:0.22].CGColor;
		box.borderWidth = 1;
		box.cornerRadius = 14;
		box.shadowOpacity = 0.55;
		box.shadowRadius = 16;
		box.shadowOffset = CGSizeMake(0, -5);
		words = [CATextLayer layer];
		words.wrapped = YES;
		[box addSublayer:words];
		[self.layer addSublayer:box];
	}
	/* TL, TR, BL, BR, or a number: then it is the right one at the top */
	n = [s rangeOfString:@" "];
	corner = n.location == NSNotFound ? @"" : [s substringToIndex:n.location];
	a = [self styled:n.location == NSNotFound ? s : [s substringFromIndex:NSMaxRange(n)] size:z];
	r = [a boundingRectWithSize:NSMakeSize(b.size.width * 0.34, b.size.height)
	     options:NSStringDrawingUsesLineFragmentOrigin | NSStringDrawingUsesFontLeading];
	r.size.width = ceil(r.size.width) + 4;
	r.size.height = ceil(r.size.height) + 4;
	[CATransaction begin];
	[CATransaction setAnimationDuration:box.hidden ? 0 : 0.25];
	words.contentsScale = self.window.backingScaleFactor;
	words.string = a;
	words.frame = CGRectMake(edge, edge * 0.8, r.size.width, r.size.height);
	r.size.width += edge * 2;
	r.size.height += edge * 1.6;
	r.origin.x = [corner hasSuffix:@"L"] ? b.origin.x + 18 : NSMaxX(b) - 18 - r.size.width;
	r.origin.y = [corner hasPrefix:@"B"] ? b.origin.y + 18 : NSMaxY(b) - 40 - r.size.height;
	box.frame = r;
	box.hidden = NO;
	box.opacity = 1;
	[CATransaction commit];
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
	again = YES;                            /* its size may be another one */
}

- (void)resetCursorRects
{
	[self addCursorRect:[self pictureRect] cursor:nowCursor ? nowCursor : noCursor];
}

/* the machine's pointer for the Mac, as large as it is in the picture */
- (NSCursor *)cursorOf:(const HOSTPOINTER *)p size:(double)z
{
	int k = MAX(1, MIN(8, (int)lrint(z * self.window.backingScaleFactor))), n = 16 * k, x, y;
	NSBitmapImageRep *b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL pixelsWide:n pixelsHigh:n bitsPerSample:8 samplesPerPixel:4
	                       hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:n * 4 bitsPerPixel:32];
	NSSize size = NSMakeSize(16 * z, 16 * z);
	NSImage *i = [[NSImage alloc] initWithSize:size];
	unsigned char *d = b.bitmapData;

	if (!d)
		return nil;
	for (y = 0; y < n; y++)
		for (x = 0; x < n; x++, d += 4)
		{
			int bit = 0x8000 >> (x / k);
			uint32_t c = p->front[y / k] & bit ? p->fg : p->back[y / k] & bit ? p->bg : 0;

			d[0] = (unsigned char)(c >> 16);
			d[1] = (unsigned char)(c >> 8);
			d[2] = (unsigned char)c;
			d[3] = (unsigned char)(c >> 24);
		}
	b.size = size;
	[i addRepresentation:b];
	return [[NSCursor alloc] initWithImage:i hotSpot:NSMakePoint((p->hx + 0.5) * z, (p->hy + 0.5) * z)];
}

- (void)pointer
{
	HOSTPOINTER p;
	double z = width ? pic.frame.size.width / width : 1;
	int how;

	memset(&p, 0, sizeof(p));
	how = host_pointer(!captured && self.window.isKeyWindow, &p);
	if (how != POINTER_SHAPE)
		memset(&p, 0, sizeof(p));
	if (how == nowHow && z == nowSize && !memcmp(&p, &nowPointer, sizeof(p)))
		return;
	nowHow = how;
	nowPointer = p;
	nowSize = z;
	nowCursor = how == POINTER_ARROW ? NSCursor.arrowCursor : how == POINTER_SHAPE ? [self cursorOf:&p size:z] : nil;
	[self.window invalidateCursorRectsForView:self];
	if (self.window.isKeyWindow && NSPointInRect([self convertPoint:self.window.mouseLocationOutsideOfEventStream fromView:nil], [self pictureRect]))
		[nowCursor ? nowCursor : noCursor set];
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
- (void)mouseDown:(NSEvent *)e
{
	NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];

	if (!captured && box && !box.hidden && NSPointInRect(p, box.frame))
	{
		robot_stop();
		box.opacity = 0.4;
		return;
	}
	[self moved:e];
	host_button(0, true);
}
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
	memset(held, 0, sizeof(held));
	flags = 0;
}

/*
 * The window is in front again.  The key that has brought it there (Command-Tab, Control and an arrow)
 * may still be down, and what the Mac then says about it is not for the Atari, which would click
 */
- (void)come
{
	int k;

	for (k = 0; k < 128; k++)
		before[k] = CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, (CGKeyCode)k);
	flags = NSEvent.modifierFlags & NSEventModifierFlagCommand;
}

/* Caps Lock may have changed elsewhere: the Atari learns that with the next key, so that it does not click without one */
- (void)tellCaps:(NSEventModifierFlags)n
{
	BOOL on = (n & NSEventModifierFlagCapsLock) != 0;

	if (on == caps)
		return;
	caps = on;
	host_key(0x3a, true);
	host_key(0x3a, false);
}

/*
 * Now and then the Mac doesn't say that a key went up (a system shortcut, a
 * menu, a slow moment), and the Atari would repeat it.  So ask how the keys
 * are; but believe "up" only for a key that was seen down, or after a quarter
 * of a second if the Mac has ever said that a key is down.
 */
- (void)checkKeys
{
	/* Shift and the like: a screenshot (Command-Shift-4) takes the way up for itself */
	NSEventModifierFlags all = 0x20000 | 0x40000 | 0x80000, now = NSEvent.modifierFlags & all;
	int k;

	if (flags & all & ~now)
	{
		if (++lostFlags > 3)
			[self setFlags:flags & ~(all | 0x6f)];
	}
	else
		lostFlags = 0;
	for (k = 0; k < 128; k++)
	{
		if (before[k] && !CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, (CGKeyCode)k))
			before[k] = NO;
		if (!held[k])
			continue;
		if (CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, (CGKeyCode)k))
		{
			sure[k] = YES;
			asked = true;
			gone[k] = 0;
		}
		else if (sure[k] || (asked && ++gone[k] > 30))
		{
			held[k] = NO;
			host_key(st_key[k], false);
		}
	}
}

- (void)keyDown:(NSEvent *)e
{
	int c = e.keyCode < 128 ? st_key[e.keyCode] : 0;

	/* the Atari repeats keys by itself; Command belongs to the Mac */
	if (c && !(e.modifierFlags & NSEventModifierFlagCommand) && !e.isARepeat && !before[e.keyCode])
	{
		[self tellCaps:e.modifierFlags];
		held[e.keyCode] = YES;
		sure[e.keyCode] = NO;
		gone[e.keyCode] = 0;
		host_key(c, true);
	}
}

- (void)keyUp:(NSEvent *)e
{
	int c = e.keyCode < 128 ? st_key[e.keyCode] : 0;

	if (c)
	{
		held[e.keyCode] = NO;
		before[e.keyCode] = NO;
		host_key(c, false);
	}
}

- (void)flagsChanged:(NSEvent *)e
{
	NSEventModifierFlags n = e.modifierFlags;

	/* what is pressed together with Command is for the Mac */
	if (n & NSEventModifierFlagCommand)
		n &= ~(NSEventModifierFlags)(0x20000 | 0x40000 | 0x80000 | 0x6f);
	else if (e.keyCode == 0x39)             /* that key itself */
		[self tellCaps:n];
	[self setFlags:n];
}

- (void)setFlags:(NSEventModifierFlags)n
{
	static const struct { NSEventModifierFlags f; int st; } k[] = {
		{ 0x0002, 0x2a },       /* left shift */
		{ 0x0004, 0x36 },       /* right shift */
		{ 0x0001 | 0x2000, 0x1d },              /* control, both */
		{ 0x0020 | 0x0040, 0x38 },              /* option, both: Alternate */
	};
	size_t i;

	for (i = 0; i < sizeof(k) / sizeof(k[0]); i++)
	{
		BOOL was = (flags & k[i].f) != 0, is = (n & k[i].f) != 0;

		if (was != is)
			host_key(k[i].st, is);
	}
	/* with Command down the Mac doesn't tell when another key goes up */
	if (n & ~flags & NSEventModifierFlagCommand)
	{
		host_keys_up();
		memset(held, 0, sizeof(held));
	}
	flags = n;
}

@end

/* ---- the program ------------------------------------------------------- */

@interface App : NSObject <NSApplicationDelegate, NSWindowDelegate, NSMenuItemValidation>
{
	NSWindow *window;
	ScreenView *view;
	NSTimer *timer;
	int ticks;
	NSInteger fastram;              /* MB, from the next start */
	NSInteger text_seen;                    /* the clipboard, when GEM's had the same text */
	NSInteger files_own, files_read;        /* the clipboard, when our desktop has put files there; when we have looked */
	NSArray<NSURL *> *files_there;
	NSString *drive;                /* where drive C is */
	NSString *called;               /* in the window's title */
	NSString *disk[2];              /* the images in A and B, or nil */
	NSInteger cpus;                 /* the same */
	NSString *screen;               /* 1024x768x32, from the next start */
	NSMenu *screens;
	BOOL paused, sized;
}
@end

@implementation App

/* pictures for the desktop: -wallpaper <folder>, beside the app, or in it */
- (NSString *)wallpaperFolder
{
	NSString *p = [NSUserDefaults.standardUserDefaults stringForKey:@"wallpaper"];
	BOOL dir = NO;

	if (p.length)
		return p.stringByExpandingTildeInPath;
	p = [NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent
	     stringByAppendingPathComponent:@"WALLPAPER"];
	if ([NSFileManager.defaultManager fileExistsAtPath:p isDirectory:&dir] && dir)
		return p;
	return [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"WALLPAPER"];
}

static NSString *user_folder(NSSearchPathDirectory d)
{
	return NSSearchPathForDirectoriesInDomains(d, NSUserDomainMask, YES).firstObject;
}

/* the user's own C:, outside the program, so that a new version of that does not touch it.  It is
 * used where it is, and there is no other one: nothing is ever copied into Library */
- (NSString *)ownDrive
{
	return [user_folder(NSDocumentDirectory) stringByAppendingPathComponent:@DRIVE_NAME];
}

static NSString *find_in(NSString *folder, int (*how)(const char *, char *, int))
{
	char b[1024];

	if (!folder.length || !how(folder.fileSystemRepresentation, b, sizeof(b)))
		return nil;
	return [NSFileManager.defaultManager stringWithFileSystemRepresentation:b length:strlen(b)];
}

static NSInteger say(NSString *what, NSString *more, NSArray<NSString *> *buttons)
{
	NSAlert *a = [NSAlert new];

	a.messageText = what;
	a.informativeText = more;
	for (NSString *t in buttons)
		[a addButtonWithTitle:t];
	return [a runModal] - NSAlertFirstButtonReturn;
}

static BOOL unpack(NSString *zip, NSString *to)
{
	NSTask *t = [NSTask new];

	t.executableURL = [NSURL fileURLWithPath:@"/usr/bin/ditto"];
	t.arguments = @[ @"-xk", zip, to ];
	if (![t launchAndReturnError:nil])
		return NO;
	[t waitUntilExit];
	return t.terminationStatus == 0;
}

/*
 * The drive belongs into Documents; not everybody puts it there.  from: a folder or the zip that
 * the user has shown us, or nil: we look where such things are after a download.  What is unpacked
 * already is moved there, else it is unpacked.  nil: there is nothing
 */
- (NSString *)bringDriveFrom:(NSString *)from
{
	NSFileManager *fm = NSFileManager.defaultManager;
	NSString *docs = user_folder(NSDocumentDirectory), *here = NSBundle.mainBundle.bundlePath.stringByDeletingLastPathComponent, *p, *to;
	BOOL dir = NO;
	char b[200];

	for (NSString *f in from ? @[ from ] : @[ here, user_folder(NSDownloadsDirectory), user_folder(NSDesktopDirectory), docs ])
	{
		p = f;
		if (![fm fileExistsAtPath:p isDirectory:&dir])
			continue;
		if (dir)
		{
			/* the folder itself, if it was shown to us */
			p = from && drive_version(f.fileSystemRepresentation, b, sizeof(b)) ? f : find_in(f, drive_find);
			if (p)
			{
				to = [docs stringByAppendingPathComponent:@DRIVE_NAME];
				/* one that was shown to us may be anywhere, but not where things are cleared away */
				if ((from && ![p hasPrefix:user_folder(NSDownloadsDirectory)] && ![p hasPrefix:user_folder(NSDesktopDirectory)]) || [p hasPrefix:[docs stringByAppendingString:@"/"]] || [fm fileExistsAtPath:to] || ![fm moveItemAtPath:p toPath:to error:nil])
					return p;       /* then it stays where it is */
				return to;
			}
			p = find_in(f, drive_zip);
		}
		if (p && unpack(p, docs) && (to = find_in(docs, drive_find)))
			return to;
	}
	return nil;
}

/* nil: the user has given up */
- (NSString *)findDrive
{
	NSUserDefaults *d = NSUserDefaults.standardUserDefaults;
	NSString *p = [d stringForKey:@"drive"];        /* also: -drive <folder> */
	NSFileManager *fm = NSFileManager.defaultManager;
	NSString *own = [self ownDrive], *from, *docs = user_folder(NSDocumentDirectory);
	NSString *help = @"SpriNTtoMac came with a second zip, “SpriNT Drive.zip”. It has the system and all programs in it, and belongs into your Documents folder.\n\n"
		"Set It Up looks for it in Downloads and on the desktop, and puts it there for you. macOS may ask whether SpriNTtoMac can use these folders: choose Allow.";
	BOOL dir = NO;

	if (p.length)
	{
		p = p.stringByExpandingTildeInPath;
		if ([fm fileExistsAtPath:p isDirectory:&dir] && dir)
			return p;
	}
	/* where it belongs */
	p = find_in(docs, drive_find);
	if (p)
		return p;
	/* one that somebody has built himself has a drive in it, to begin with */
	from = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"C"];
	if ([fm fileExistsAtPath:from] && ![fm fileExistsAtPath:own] && [fm copyItemAtPath:from toPath:own error:nil])
		return own;
	while (!p)
	{
		NSInteger n = say(@"Where is SpriNT’s drive?", help, @[ @"Set It Up", @"Choose…", @"Quit" ]);

		if (n == 2)
			return nil;
		from = nil;
		if (n == 1)
		{
			NSOpenPanel *o = [NSOpenPanel openPanel];

			o.canChooseDirectories = YES;
			o.message = @"“SpriNT Drive.zip”, or the folder “SpriNT Drive” that was in it";
			if ([o runModal] != NSModalResponseOK)
				continue;
			from = o.URL.path;
		}
		p = [self bringDriveFrom:from];
		if (p)
			say(@"SpriNT’s drive is ready.", [NSString stringWithFormat:@"It is the folder “%@” in %@. Leave it there: it is drive C, and your own files on it are in there, too.",
				p.lastPathComponent, p.stringByDeletingLastPathComponent.lastPathComponent], @[ @"Start" ]);
		else if (![fm contentsOfDirectoryAtPath:docs error:nil])
			say(@"SpriNTtoMac may not use your Documents folder.",
			     @"Allow it in System Settings > Privacy & Security > Files & Folders > SpriNTtoMac, and try again.", @[ @"OK" ]);
		else
			say(@"It was not found.", from ? @"That is not SpriNT’s drive, or the zip is not complete. Is there enough room on the disk?" :
			     @"“SpriNT Drive.zip” is in the zip that SpriNTtoMac came in, beside the program. Press Choose… and show it. If it is not there any more, download SpriNTtoMac again.", @[ @"OK" ]);
	}
	[d setObject:p forKey:@"drive"];
	return p;
}

- (NSString *)driveFolder
{
	if (!drive && !(drive = [self findDrive]))
		exit(0);                                /* nothing has been started yet */
	return drive;
}

/* the folder with the files of an update: this one, or the one in it */
static NSString *files_in(NSString *p)
{
	char b[200];

	if (drive_version(p.fileSystemRepresentation, b, sizeof(b)))
		return p;
	for (NSString *n in [NSFileManager.defaultManager contentsOfDirectoryAtPath:p error:nil])
	{
		NSString *q = [p stringByAppendingPathComponent:n];

		if (drive_version(q.fileSystemRepresentation, b, sizeof(b)))
			return q;
	}
	return nil;
}

/* before the machine starts: an update that was chosen in the menu, or what came with a newer SpriNTtoMac */
- (void)updateDrive
{
	NSUserDefaults *d = NSUserDefaults.standardUserDefaults;
	NSFileManager *fm = NSFileManager.defaultManager;
	NSString *to = [self driveFolder], *from = [d stringForKey:@"driveupdate"], *temp = nil;
	NSAlert *a = [NSAlert new];
	DRIVE_NEWS w;
	BOOL chosen = from.length > 0, dir = NO;

	[d removeObjectForKey:@"driveupdate"];
	if (chosen)
	{
		if ([fm fileExistsAtPath:from isDirectory:&dir] && !dir)
		{
			temp = [NSTemporaryDirectory() stringByAppendingPathComponent:NSUUID.UUID.UUIDString];
			unpack(from, temp);
			from = temp;
		}
		from = files_in(from);
	}
	else
	{
		long long there, stamp;

		from = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"C"];
		stamp = drive_stamp(from.fileSystemRepresentation);
		there = drive_stamp(to.fileSystemRepresentation);
		/* only our own drive, and each version is offered once */
		if (![to isEqualToString:[self ownDrive]] || stamp <= there || [d stringForKey:@"drivelater"].longLongValue >= stamp)
			return;
		a.messageText = @"Update drive C?";
		a.informativeText = @"This SpriNTtoMac has newer programs than your drive C. Files that you have made or changed stay as they are.";
		[a addButtonWithTitle:@"Update"];
		[a addButtonWithTitle:@"Not Now"];
		if ([a runModal] != NSAlertFirstButtonReturn)
		{
			[d setObject:[NSString stringWithFormat:@"%lld", stamp] forKey:@"drivelater"];
			return;
		}
	}
	a = [NSAlert new];
	if (!from || !drive_update(from.fileSystemRepresentation, to.fileSystemRepresentation, &w))
	{
		a.messageText = @"That is not a drive C for SpriNTtoMac.";
		a.informativeText = @"Nothing was changed.";
	}
	else
	{
		a.messageText = w.failed ? @"Drive C was not updated completely." : @"Drive C is up to date.";
		a.informativeText = [NSString stringWithFormat:@"%d files are new, %d were replaced, %d removed.%@%@", w.added, w.replaced, w.removed,
			w.kept ? [NSString stringWithFormat:@"\n\n%d files that you have changed stay as they are. The new ones are in C:\\SPRINT\\NEW.", w.kept] : @"",
			w.failed ? [NSString stringWithFormat:@"\n\n%d files could not be written. Is the disk full? Do it again: it goes on from there.", w.failed] : @""];
	}
	if (temp)
		[fm removeItemAtPath:temp error:nil];
	[a runModal];
}

/* Machine > Update Drive C: a package that was downloaded.  It is done when nothing is running */
- (void)chooseUpdate:(id)s
{
	NSOpenPanel *p = [NSOpenPanel openPanel];

	(void)s;
	p.canChooseDirectories = YES;
	p.message = @"“SpriNT Drive.zip” of the newer version, or the folder that was in it";
	p.prompt = @"Update";
	if ([p runModal] != NSModalResponseOK)
		return;
	NSAlert *a = [NSAlert new];
	a.messageText = @"Restart SpriNTtoMac and update drive C?";
	a.informativeText = @"All programs in it are ended. Save what you are working on first. Files that you have made or changed stay as they are.";
	[a addButtonWithTitle:@"Restart and Update"];
	[a addButtonWithTitle:@"Cancel"];
	if ([a runModal] != NSAlertFirstButtonReturn)
		return;
	[NSUserDefaults.standardUserDefaults setObject:p.URL.path forKey:@"driveupdate"];
	[self startAgain];
}

/* ---- floppy disks ---- */

static NSArray<NSString *> *disk_types(void)
{
	return @[ @"st", @"msa", @"dim", @"stx" ];
}

- (void)putDisk:(NSString *)path into:(int)n
{
	/* one disk is not in both drives */
	if (path && [path isEqualToString:disk[!n]])
		[self putDisk:nil into:!n];
	disk[n] = path;
	host_disk(n, path ? path.fileSystemRepresentation : "");
}

/* tag: 0 drive A, 1 drive B */
- (void)insertDisk:(NSMenuItem *)i
{
	NSOpenPanel *p = [NSOpenPanel openPanel];

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
	p.allowedFileTypes = disk_types();
#pragma clang diagnostic pop
	p.message = [NSString stringWithFormat:@"The image of a disk (ST, MSA, DIM or STX) for drive %c", 'A' + (int)i.tag];
	p.prompt = @"Insert";
	if ([p runModal] == NSModalResponseOK)
		[self putDisk:p.URL.path into:(int)i.tag];
}

- (void)ejectDisk:(NSMenuItem *)i { [self putDisk:nil into:(int)i.tag]; }

- (void)newDisk:(id)s
{
	static const struct { const char *name; int sectors, sides; } kind[] = {
		{ "720 KB: two sides, for every ST", 9, 2 }, { "800 KB: two sides, 10 sectors", 10, 2 },
		{ "360 KB: one side, for the first STs", 9, 1 }, { "1.44 MB: HD, for the Mega STE, TT and Falcon", 18, 2 } };
	NSSavePanel *p = [NSSavePanel savePanel];
	NSView *v = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, 400, 74)];
	NSPopUpButton *size = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(72, 40, 320, 26) pullsDown:NO];
	NSPopUpButton *into = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(72, 8, 320, 26) pullsDown:NO];
	NSTextField *l;
	NSInteger n;
	size_t k;

	(void)s;
	for (k = 0; k < sizeof(kind) / sizeof(kind[0]); k++)
		[size addItemWithTitle:[NSString stringWithUTF8String:kind[k].name]];
	[into addItemsWithTitles:@[ @"Insert it into drive A", @"Insert it into drive B", @"Only make the file" ]];
	l = [NSTextField labelWithString:@"Size:"];
	l.frame = NSMakeRect(8, 44, 60, 18);
	[v addSubview:l];
	l = [NSTextField labelWithString:@"Then:"];
	l.frame = NSMakeRect(8, 12, 60, 18);
	[v addSubview:l];
	[v addSubview:size];
	[v addSubview:into];
	p.accessoryView = v;
	p.message = @"An empty disk, already formatted. With .msa at the end the file is smaller.";
	p.nameFieldStringValue = @"New Disk.st";
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
	p.allowedFileTypes = @[ @"st", @"msa" ];
#pragma clang diagnostic pop
	if ([p runModal] != NSModalResponseOK)
		return;
	/* it replaces one that is in a drive: that one is not written any more */
	for (n = 0; n < 2; n++)
		if ([p.URL.path isEqualToString:disk[n]])
			[self putDisk:nil into:(int)n];
	k = (size_t)size.indexOfSelectedItem;
	if (!host_disk_new(p.URL.path.fileSystemRepresentation, kind[k].sectors, kind[k].sides))
	{
		say(@"The disk could not be made.", @"Is there room, and may you write there?", @[ @"OK" ]);
		return;
	}
	if (into.indexOfSelectedItem < 2)
		[self putDisk:p.URL.path into:(int)into.indexOfSelectedItem];
}

- (void)showLog:(id)s
{
	(void)s;
	[NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[ [NSURL fileURLWithPath:log_file()] ]];
}

- (void)showManual:(id)s
{
	(void)s;
	[NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:[NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"SpriNTtoMac.pdf"]]];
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
	/* what was chosen in the menu comes after what is in the file */
	for (NSString *k in @[ @"fastram", @"screen", @"cpus", @"native" ])
	{
		NSString *v = [NSUserDefaults.standardUserDefaults stringForKey:k];

		/* a test version took 3,072 for 3 and kept that: no machine can work with so little */
		if ([k isEqualToString:@"fastram"] && v.integerValue > 0 && v.integerValue < LEAST_RAM)
			v = nil;
		if (v.length)
			[s addObject:[NSString stringWithFormat:@"%@=%@", k, v]];
	}
	for (NSString *l in s)
	{
		if ([l hasPrefix:@"fastram="])
			fastram = [l substringFromIndex:8].integerValue;
		if ([l hasPrefix:@"screen="])
			screen = [l substringFromIndex:7];
		if ([l hasPrefix:@"cpus="])
			cpus = [l substringFromIndex:5].integerValue;
	}
	[self updateDrive];
	[s addObject:[@"system=" stringByAppendingString:res]];
	[s addObject:[@"drive=" stringByAppendingString:[self driveFolder]]];
	[s addObject:[@"wallpaper=" stringByAppendingString:[self wallpaperFolder]]];
	for (i = 0; i < s.count && i < 63; i++)
	{
		list[i] = s[i].UTF8String;
		fprintf(stderr, "%s\n", list[i]);
	}
	list[i] = NULL;
	host_ask_key(key_is_down);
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

- (void)about:(id)sender
{
	(void)sender;
	[NSApp orderFrontStandardAboutPanelWithOptions:@{ NSAboutPanelOptionApplicationVersion: @"1.0 “Tyndrum”",
	                                                  NSAboutPanelOptionVersion: @"built " __DATE__ " " __TIME__ }];
}

- (void)makeMenu
{
	NSMenu *bar = [NSMenu new], *m, *r;
	static const int mb[] = { 0, 16, 64, 128, 256, 512, 1024, 2048, 3072, 4096 };
	static const int processors[] = { 1, 2, 4, 6, 8, 10, 12, 16, 18, 20, 24, 32 };
	size_t n;
	NSMenuItem *i;

	m = [NSMenu new];
	[self add:m title:@"About SpriNTtoMac" action:@selector(about:) key:@""];
	[m addItem:NSMenuItem.separatorItem];
	[self add:m title:@"Settings…" action:@selector(settings:) key:@","];
	[m addItem:NSMenuItem.separatorItem];
	[self add:m title:@"Hide SpriNTtoMac" action:@selector(hide:) key:@"h"];
	[self add:m title:@"Quit SpriNTtoMac" action:@selector(terminate:) key:@"q"];
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];

	/* what programs copy is on the Mac's clipboard at once; the other way the user has to
	 * say so, or macOS asks each time whether we may look */
	m = [[NSMenu alloc] initWithTitle:@"Edit"];
	[self add:m title:@"Cut" action:@selector(cutText:) key:@"x"];
	[self add:m title:@"Copy" action:@selector(copyText:) key:@"c"];
	[self add:m title:@"Paste" action:@selector(pasteText:) key:@"v"];
	i = [self add:m title:@"Paste as Keys" action:@selector(pasteKeys:) key:@"v"];
	i.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagShift;
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];

	m = [[NSMenu alloc] initWithTitle:@"Machine"];
	[self add:m title:@"Show Drive C in Finder" action:@selector(showDrive:) key:@"d"];
	[self add:m title:@"Choose Drive C…" action:@selector(chooseDrive:) key:@""];
	[self add:m title:@"Update Drive C…" action:@selector(chooseUpdate:) key:@""];
	[m addItem:NSMenuItem.separatorItem];
	r = [[NSMenu alloc] initWithTitle:@"Floppy Disks"];
	[self add:r title:@"Insert into Drive A…" action:@selector(insertDisk:) key:@"a"].tag = 0;
	[self add:r title:@"Insert into Drive B…" action:@selector(insertDisk:) key:@"b"].tag = 1;
	for (i in r.itemArray)
		i.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagShift;
	[r addItem:NSMenuItem.separatorItem];
	[self add:r title:@"Eject A" action:@selector(ejectDisk:) key:@""].tag = 0;
	[self add:r title:@"Eject B" action:@selector(ejectDisk:) key:@""].tag = 1;
	[r addItem:NSMenuItem.separatorItem];
	[self add:r title:@"New Disk…" action:@selector(newDisk:) key:@"n"].keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagShift;
	i = [self add:m title:@"Floppy Disks" action:NULL key:@""];
	i.submenu = r;
	[m addItem:NSMenuItem.separatorItem];
	r = [[NSMenu alloc] initWithTitle:@"Fast RAM"];
	for (n = 0; n < sizeof(mb) / sizeof(mb[0]); n++)
	{
		i = [self add:r title:mb[n] >= 1024 ? [NSString stringWithFormat:@"%d GB", mb[n] / 1024]
		      : mb[n] ? [NSString stringWithFormat:@"%d MB", mb[n]] : @"None"
		      action:@selector(setFastRAM:) key:@""];
		i.tag = mb[n];
	}
	[r addItem:NSMenuItem.separatorItem];
	[self add:r title:@"Other…" action:@selector(settings:) key:@""];
	i = [self add:m title:@"Fast RAM" action:NULL key:@""];
	i.submenu = r;
	r = [[NSMenu alloc] initWithTitle:@"Processors"];
	for (n = 0; n < sizeof(processors) / sizeof(processors[0]); n++)
	{
		if (n && processors[n] > (int)NSProcessInfo.processInfo.activeProcessorCount)
			break;
		i = [self add:r title:[NSString stringWithFormat:@"%d", processors[n]] action:@selector(setCpus:) key:@""];
		i.tag = processors[n];
	}
	[r addItem:NSMenuItem.separatorItem];
	[self add:r title:@"Other…" action:@selector(settings:) key:@""];
	i = [self add:m title:@"Processors" action:NULL key:@""];
	i.submenu = r;
	screens = [[NSMenu alloc] initWithTitle:@"Screen"];
	for (NSString *t in settings_sizes())
		[self add:screens title:t action:@selector(setSize:) key:@""];
	[screens addItem:NSMenuItem.separatorItem];
	[self add:screens title:@"32 Bits (Millions of Colours)" action:@selector(setBits:) key:@""].tag = 32;
	[self add:screens title:@"16 Bits (Thousands of Colours)" action:@selector(setBits:) key:@""].tag = 16;
	[screens addItem:NSMenuItem.separatorItem];
	[self add:screens title:@"The Falcon's Own" action:@selector(setFalcon:) key:@""];
	[self add:screens title:@"Other…" action:@selector(settings:) key:@""];
	i = [self add:m title:@"Screen" action:NULL key:@""];
	i.submenu = screens;
	r = [[NSMenu alloc] initWithTitle:@"Sound"];
	mac_sound_menu(r);
	i = [self add:m title:@"Sound" action:NULL key:@""];
	i.submenu = r;
	r = [[NSMenu alloc] initWithTitle:@"MIDI"];
	mac_midi_menu(r);
	i = [self add:m title:@"MIDI" action:NULL key:@""];
	i.submenu = r;
	[self add:m title:@"Allow Programs for the Mac’s Processor" action:@selector(allowNative:) key:@""];
	[m addItem:NSMenuItem.separatorItem];
	[self add:m title:@"Pause" action:@selector(pauseMachine:) key:@"p"];
	[self add:m title:@"End the Program That Hangs" action:@selector(stopProgram:) key:@"."];
	[self add:m title:@"Restart" action:@selector(restart:) key:@"r"];
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];

	m = [[NSMenu alloc] initWithTitle:@"View"];
	[self add:m title:@"Actual Size" action:@selector(size1:) key:@"1"];
	[self add:m title:@"Double Size" action:@selector(size2:) key:@"2"];
	[self add:m title:@"Small Screen in a Window or Full" action:@selector(smallToggle:) key:@"3"];
	[self add:m title:@"Colour Smoothing of Text" action:@selector(colourText:) key:@""];
	[self add:m title:@"Capture Mouse (for games)" action:@selector(captureMouse:) key:@"m"];
	[m addItem:NSMenuItem.separatorItem];
	for (n = 0; n < 2; n++)                 /* also for who has another program that takes Control-Option and the arrows */
	{
		static const struct { NSString *__unsafe_unretained name; unichar key; int st; } way[] = {
			{ @"Workspace Above", NSUpArrowFunctionKey, 0x48 }, { @"Workspace Below", NSDownArrowFunctionKey, 0x50 } };

		i = [self add:m title:way[n].name action:@selector(goToSpace:) key:[NSString stringWithCharacters:&way[n].key length:1]];
		i.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagOption;
		i.tag = way[n].st;
	}
	i = [self add:m title:@"Next Workspace" action:@selector(goToSpace:) key:@"0"];
	i.tag = 0x0f;
	[m addItem:NSMenuItem.separatorItem];
	i = [self add:m title:@"Full Screen" action:@selector(toggleFullScreen:) key:@"f"];
	i.keyEquivalentModifierMask = NSEventModifierFlagCommand | NSEventModifierFlagControl;
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];
	m = [[NSMenu alloc] initWithTitle:@"Help"];
	[self add:m title:@"SpriNTtoMac Manual" action:@selector(showManual:) key:@"?"];
	[self add:m title:@"Show Log in Finder" action:@selector(showLog:) key:@""];
	i = [NSMenuItem new];
	i.submenu = m;
	[bar addItem:i];
	NSApp.mainMenu = bar;
	NSApp.helpMenu = m;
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
	/* -drivename "test drive", from run-test.sh: two of them can be on the screen */
	called = [NSUserDefaults.standardUserDefaults stringForKey:@"drivename"];
	called = called.length ? [NSString stringWithFormat:@"SpriNTtoMac (%@)", called] : @"SpriNTtoMac";
	window.title = called;
	/* -gpu 0: without it */
	if (![NSUserDefaults.standardUserDefaults objectForKey:@"gpu"] || [NSUserDefaults.standardUserDefaults boolForKey:@"gpu"])
		metal_start(NSBundle.mainBundle.resourcePath);
	window.delegate = self;
	window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
	view = [[ScreenView alloc] initWithFrame:NSMakeRect(0, 0, 640, 480)];
	window.contentView = view;
	[window center];
	[window makeFirstResponder:view];
	[window makeKeyAndOrderFront:nil];
	[NSApp activateIgnoringOtherApps:YES];

	[self startMachine];
	mac_sound_start();
	mac_midi_start();
	[self startJoysticks];
	files_own = files_read = text_seen = -1;
	clip_ask(program_pastes);
	timer = [NSTimer timerWithTimeInterval:1.0 / 120 target:self selector:@selector(tick:)
	         userInfo:nil repeats:YES];
	[NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
}

- (void)tick:(NSTimer *)t
{
	if (host_off())
	{
		[t invalidate];
		[NSApp terminate:nil];
		return;
	}
	[view tick];
	[view checkKeys];
	if (ticks % 60 == 30)
		[self watchClipboard];
	if (ticks % 12 == 0)
	{
		[self writeFiles];
		if (files_wanted())
			[self readFiles];
	}
	if (ticks % 1200 == 0)
	{
		/* on battery the live picture of the desktop moves more slowly */
		CFTypeRef power = IOPSCopyPowerSourcesInfo();
		CFStringRef from = power ? IOPSGetProvidingPowerSourceType(power) : NULL;

		live_slow = NSProcessInfo.processInfo.lowPowerModeEnabled || (from && CFStringCompare(from, CFSTR("Battery Power"), 0) == kCFCompareEqualTo);
		if (power)
			CFRelease(power);
	}
	if (++ticks % 120 == 0)
	{
		double fps, busy;

		host_speed(&fps, &busy);
		window.title = [NSString stringWithFormat:@"%@  %d×%d  %.0f Hz  %.0f%%%@%@", called,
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
/* the red, green and blue of the display on their own, or greys only */
- (void)colourText:(id)s
{
	NSUserDefaults *d = NSUserDefaults.standardUserDefaults;

	(void)s;
	[d setBool:![d boolForKey:@"greytext"] forKey:@"greytext"];
}

- (void)captureMouse:(id)s { (void)s; [view capture:!view.captured]; }
- (void)restart:(id)s { (void)s; host_reset(); }
/* Control-C for the program; with Shift: in a terminal without marked text it then stops nothing */
- (void)copyText:(id)s
{
	(void)s;
	host_keys_up();
	host_key(0x1d, true);
	host_key(0x2a, true);
	host_key(0x2e, true);
	host_key(0x2e, false);
	host_key(0x2a, false);
	host_key(0x1d, false);
}

/* Control-X */
- (void)cutText:(id)s
{
	(void)s;
	host_keys_up();
	host_key(0x1d, true);
	host_key(0x2d, true);
	host_key(0x2d, false);
	host_key(0x1d, false);
}

/* ---- files, for the desktop: host/files.c ---- */

/* the files on the Mac's clipboard; only when the user wants to paste, or macOS asks why we look */
- (void)readFiles
{
	NSPasteboard *b = NSPasteboard.generalPasteboard;
	NSArray<NSURL *> *u;
	char **path;
	int n = 0;

	if (b.changeCount == files_own)
	{
		files_still_ours();
		return;
	}
	if (b.changeCount == files_read)        /* it was read for this one: Command-V */
		u = files_there;
	else
		u = [b readObjectsForClasses:@[ NSURL.class ] options:@{ NSPasteboardURLReadingFileURLsOnlyKey: @YES }];
	files_there = u;
	files_read = b.changeCount;
	path = calloc(u.count + 1, sizeof(char *));
	for (NSURL *one in u)
		if (path && one.path.length)
			path[n++] = strdup(one.path.fileSystemRepresentation);
	files_from_mac(path, n);
	while (n)
		free(path[--n]);
	free(path);
}

/* what the desktop has cut or copied: for the Finder */
- (void)writeFiles
{
	char **list = files_to_mac();
	NSMutableArray<NSURL *> *u = [NSMutableArray new];
	NSPasteboard *b = NSPasteboard.generalPasteboard;
	int i;

	if (!list)
		return;
	for (i = 0; list[i]; i++)
	{
		NSString *p = [NSFileManager.defaultManager stringWithFileSystemRepresentation:list[i] length:strlen(list[i])];

		if (p)
			[u addObject:[NSURL fileURLWithPath:p]];
		free(list[i]);
	}
	free(list);
	[b clearContents];
	[b writeObjects:u];
	files_own = b.changeCount;
}

/*
 * A program of the machine pastes by itself, with its menu or a key of its own: GEM's clipboard must have what was copied
 * on the Mac last.  Only now, as macOS may ask the user whenever somebody looks.  The machine's thread waits for it
 */
static void program_pastes(void)
{
	dispatch_semaphore_t done = dispatch_semaphore_create(0);

	dispatch_async(dispatch_get_main_queue(), ^{
		[(App *)NSApp.delegate newText];
		dispatch_semaphore_signal(done);
	});
	dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_SEC));
}

- (void)newText
{
	NSPasteboard *b = NSPasteboard.generalPasteboard;
	const char *drive = [self driveFolder].fileSystemRepresentation;
	NSString *t;

	if (b.changeCount == text_seen || b.changeCount == files_own || clip_waiting(drive))
		return;
	text_seen = b.changeCount;
	if (![b.types containsObject:NSPasteboardTypeString] || [b.types containsObject:NSPasteboardTypeFileURL])
		return;
	t = [b stringForType:NSPasteboardTypeString];
	if (t.length)
		clip_put(drive, t.UTF8String);
}

/* the Mac's text to GEM's clipboard, and Control-V for the program */
- (void)pasteText:(id)s
{
	NSString *t = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];

	BOOL files = NSPasteboard.generalPasteboard.changeCount == files_own
		|| [NSPasteboard.generalPasteboard canReadObjectForClasses:@[ NSURL.class ] options:@{ NSPasteboardURLReadingFileURLsOnlyKey: @YES }];

	(void)s;
	if (files)                              /* the desktop will ask for them; other programs get their names */
		[self readFiles];
	if ((!t.length || !clip_put([self driveFolder].fileSystemRepresentation, t.UTF8String)) && !files)
	{
		NSBeep();
		return;
	}
	text_seen = NSPasteboard.generalPasteboard.changeCount;
	host_keys_up();
	host_key(0x1d, true);
	host_key(0x2f, true);
	host_key(0x2f, false);
	host_key(0x1d, false);
}

/* for programs that do not know the clipboard: as if somebody typed it */
- (void)pasteKeys:(id)s
{
	NSString *t = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];

	(void)s;
	if (!t.length)
	{
		NSBeep();
		return;
	}
	host_keys_up();                 /* Command and Shift are still down */
	clip_type(t.UTF8String);
}

- (void)watchClipboard
{
	char *t = clip_changed([self driveFolder].fileSystemRepresentation);
	NSString *n = t ? [NSString stringWithUTF8String:t] : nil;

	free(t);
	if (!n.length)
		return;
	[NSPasteboard.generalPasteboard clearContents];
	[NSPasteboard.generalPasteboard setString:n forType:NSPasteboardTypeString];
	text_seen = NSPasteboard.generalPasteboard.changeCount;
}

- (void)smallToggle:(id)s { (void)s; host_small_toggle(); }
- (void)stopProgram:(id)s { (void)s; host_stop_program(); }
- (void)pauseMachine:(id)s { (void)s; paused = !paused; host_pause(paused); }

- (void)setFastRAM:(NSMenuItem *)i
{
	NSAlert *a = [NSAlert new];

	if (i.tag == fastram)
		return;
	fastram = i.tag;
	[NSUserDefaults.standardUserDefaults setObject:[NSString stringWithFormat:@"%ld", (long)fastram] forKey:@"fastram"];
	a.messageText = @"The machine gets this memory when SpriNTtoMac is started again.";
	[a runModal];
}

- (void)setCpus:(NSMenuItem *)i
{
	NSAlert *a = [NSAlert new];

	if (i.tag == cpus)
		return;
	cpus = i.tag;
	[NSUserDefaults.standardUserDefaults setObject:[NSString stringWithFormat:@"%ld", (long)cpus] forKey:@"cpus"];
	a.messageText = @"The machine gets these processors when SpriNTtoMac is started again.";
	a.informativeText = @"The control panel's SpriNT page can use fewer of them at any time.";
	[a runModal];
}

/* the same program again, once this one has ended */
- (void)startAgain
{
	NSTask *t = [NSTask new];
	NSMutableArray<NSString *> *a = [NSProcessInfo.processInfo.arguments mutableCopy];
	NSError *e = nil;

	[a removeObjectAtIndex:0];
	t.executableURL = [NSURL fileURLWithPath:@"/bin/sh"];
	t.arguments = [@[ @"-c", @"p=$1; app=$2; shift 2; while kill -0 $p 2>/dev/null; do sleep 0.2; done; open -n \"$app\" --args \"$@\"", @"sh",
	                  [NSString stringWithFormat:@"%d", NSProcessInfo.processInfo.processIdentifier],
	                  NSBundle.mainBundle.bundlePath ] arrayByAddingObjectsFromArray:a];
	if ([t launchAndReturnError:&e])
		[NSApp terminate:nil];
	else
		NSLog(@"cannot start again: %@", e);
}

/* on, unless the user has switched them off; only while our window is the one that is used */
- (void)startJoysticks
{
	NSUserDefaults *d = NSUserDefaults.standardUserDefaults;
	BOOL on = ![d objectForKey:@"joystick"] || [d boolForKey:@"joystick"];

	pad_use(on);
	settings_joystick(on, ^(BOOL use)
	{
		[NSUserDefaults.standardUserDefaults setBool:use forKey:@"joystick"];
		pad_use(use);
	});
	pad_start();
}

/* native programs (host/native.c): off until the user wants them */
- (void)allowNative:(id)sender
{
	NSUserDefaults *d = NSUserDefaults.standardUserDefaults;
	BOOL on = ![d boolForKey:@"native"];

	(void)sender;
	if (on)
	{
		NSAlert *a = [NSAlert new];

		a.messageText = @"Allow programs for the Mac’s own processor?";
		a.informativeText = @"They are much faster than programs for the 68030. But they run on the Mac itself, not inside SpriNTtoMac, "
			@"and can do all that you can do there. Only start those that you trust.";
		[a addButtonWithTitle:@"Allow"];
		[a addButtonWithTitle:@"Cancel"];
		if ([a runModal] != NSAlertFirstButtonReturn)
			return;
	}
	[d setObject:on ? @"1" : @"0" forKey:@"native"];
	host_native(on);
}

- (void)settings:(id)sender
{
	App *me = self;

	(void)sender;
	settings_show(fastram, cpus, screen, ^(NSInteger mb, NSInteger n, NSString *s, BOOL again)
	{
		NSUserDefaults *d = NSUserDefaults.standardUserDefaults;
		NSAlert *a;

		me->fastram = mb;
		me->cpus = n;
		me->screen = s;
		[d setObject:[NSString stringWithFormat:@"%ld", (long)mb] forKey:@"fastram"];
		[d setObject:[NSString stringWithFormat:@"%ld", (long)n] forKey:@"cpus"];
		[d setObject:s forKey:@"screen"];
		if (!again)
			return;
		a = [NSAlert new];
		a.messageText = @"Restart SpriNTtoMac now?";
		a.informativeText = @"All programs in it are ended. Save what you are working on first.";
		[a addButtonWithTitle:@"Restart"];
		[a addButtonWithTitle:@"Later"];
		if ([a runModal] == NSAlertFirstButtonReturn)
			[me startAgain];
	});
}

/* the parts of "1024x768x32" */
- (NSString *)size
{
	NSArray *p = [screen componentsSeparatedByString:@"x"];

	return p.count == 3 ? [NSString stringWithFormat:@"%@x%@", p[0], p[1]] : @"";
}

- (NSInteger)bits
{
	NSArray<NSString *> *p = [screen componentsSeparatedByString:@"x"];

	return p.count == 3 ? p[2].integerValue : 0;
}

- (void)setScreen:(NSString *)s
{
	NSAlert *a = [NSAlert new];

	if ([s isEqualToString:screen])
		return;
	screen = s;
	[NSUserDefaults.standardUserDefaults setObject:s forKey:@"screen"];
	a.messageText = @"The machine gets this screen when SpriNTtoMac is started again.";
	[a runModal];
}

- (void)setSize:(NSMenuItem *)i
{
	[self setScreen:[NSString stringWithFormat:@"%@x%ld", i.title, (long)([self bits] ?: 32)]];
}

- (void)setBits:(NSMenuItem *)i
{
	NSString *s = [self size];

	[self setScreen:[NSString stringWithFormat:@"%@x%ld", s.length ? s : @"1024x768", (long)i.tag]];
}

- (void)setFalcon:(id)s { (void)s; [self setScreen:@"falcon"]; }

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
	if (i.action == @selector(ejectDisk:))
	{
		NSString *d = disk[i.tag];

		i.title = d ? [NSString stringWithFormat:@"Eject “%@” from Drive %c", d.lastPathComponent, 'A' + (int)i.tag]
		            : [NSString stringWithFormat:@"No Disk in Drive %c", 'A' + (int)i.tag];
		return d != nil;
	}
	if (i.action == @selector(pauseMachine:))
		i.state = paused ? NSControlStateValueOn : NSControlStateValueOff;
	if (i.action == @selector(setFastRAM:))
		i.state = i.tag == fastram ? NSControlStateValueOn : NSControlStateValueOff;
	if (i.action == @selector(setCpus:))
		i.state = i.tag == cpus ? NSControlStateValueOn : NSControlStateValueOff;
	if (i.action == @selector(setSize:))
		i.state = [i.title isEqualToString:[self size]] ? NSControlStateValueOn : NSControlStateValueOff;
	if (i.action == @selector(setBits:))
		i.state = i.tag == [self bits] ? NSControlStateValueOn : NSControlStateValueOff;
	if (i.action == @selector(setFalcon:))
		i.state = [self bits] ? NSControlStateValueOff : NSControlStateValueOn;
	if (i.action == @selector(colourText:))
		i.state = [NSUserDefaults.standardUserDefaults boolForKey:@"greytext"] ? NSControlStateValueOff : NSControlStateValueOn;
	if (i.action == @selector(allowNative:))
		i.state = [NSUserDefaults.standardUserDefaults boolForKey:@"native"] ? NSControlStateValueOn : NSControlStateValueOff;
	if (i.action == @selector(captureMouse:))
		i.state = view.captured ? NSControlStateValueOn : NSControlStateValueOff;
	return YES;
}

- (void)windowDidResignKey:(NSNotification *)n { (void)n; [view letGo]; pad_front(NO); }
- (void)windowDidBecomeKey:(NSNotification *)n { (void)n; [view come]; pad_front(YES); }
- (void)goToSpace:(NSMenuItem *)i { host_workspace((int)i.tag); }
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication *)a { (void)a; return YES; }

- (void)applicationWillTerminate:(NSNotification *)n
{
	(void)n;
	[view capture:NO];
	[timer invalidate];
	host_stop();
	mac_midi_stop();
	host_exit();
}

@end

/* ~/Library/Logs/SpriNTtoMac.log: what Mac this is and what the machine was given, for a
   user who writes that something does not work.  It stays on his Mac */
static void start_log(void)
{
	NSString *p = log_file();
	NSProcessInfo *i = NSProcessInfo.processInfo;
	char model[64] = "", chip[128] = "";
	size_t n = sizeof(model);
	int translated = 0, fd;
	struct stat st;

	/* run.sh has a file of its own for it */
	if (fstat(2, &st) || !S_ISREG(st.st_mode))
	{
		[NSFileManager.defaultManager createDirectoryAtPath:p.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
		fd = open(p.fileSystemRepresentation, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		if (fd < 0)
			return;
		if (fd != 2)
		{
			dup2(fd, 2);
			close(fd);
		}
	}
	setvbuf(stderr, NULL, _IOLBF, 0);
	sysctlbyname("hw.model", model, &n, NULL, 0);
	n = sizeof(chip);
	sysctlbyname("machdep.cpu.brand_string", chip, &n, NULL, 0);
	n = sizeof(translated);
	sysctlbyname("sysctl.proc_translated", &translated, &n, NULL, 0);
	fprintf(stderr, "SpriNTtoMac 1.0, built %s %s\n%s, %s%s, macOS %s\n%llu MB, %ld processors\n", __DATE__, __TIME__,
	        model, chip, translated ? " (translated)" : "", i.operatingSystemVersionString.UTF8String,
	        i.physicalMemory >> 20, (long)i.activeProcessorCount);
}

int main(int argc, const char **argv)
{
	smp_main(argc, argv);           /* another processor does not come back, */
	guest_main(argc, argv);         /* nor does an Atari in a window */
	@autoreleasepool
	{
		start_log();
		static App *app;

		[NSApplication sharedApplication];
		NSApp.activationPolicy = NSApplicationActivationPolicyRegular;
		app = [App new];
		NSApp.delegate = app;
		[NSApp run];
	}
	return 0;
}
