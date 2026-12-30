/*
 * settings.m - see settings.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import "settings.h"

#define WIDE 470
#define HIGH 356

@interface Settings : NSObject <NSWindowDelegate>
{
	NSWindow *window;
	NSSlider *ramSlide, *cpuSlide;
	NSTextField *ram, *cpus, *width, *height, *times;
	NSPopUpButton *colours;
}
@property (copy) void (^saved)(NSInteger, NSInteger, NSString *, BOOL);
@end

NSInteger settings_cpus(void)
{
	NSInteger n = NSProcessInfo.processInfo.activeProcessorCount;

	return n < 1 ? 1 : n > MOST_CPUS ? MOST_CPUS : n;
}

static NSInteger within(NSInteger v, NSInteger low, NSInteger high)
{
	return v < low ? low : v > high ? high : v;
}

@implementation Settings

/* y is counted from the top */
- (void)put:(NSView *)v x:(CGFloat)x y:(CGFloat)y w:(CGFloat)w h:(CGFloat)h
{
	v.frame = NSMakeRect(x, HIGH - y - h, w, h);
	[window.contentView addSubview:v];
}

- (NSTextField *)label:(NSString *)t x:(CGFloat)x y:(CGFloat)y w:(CGFloat)w
{
	NSTextField *l = [NSTextField labelWithString:t];

	[self put:l x:x y:y w:w h:18];
	return l;
}

- (void)note:(NSString *)t y:(CGFloat)y
{
	NSTextField *l = [self label:t x:130 y:y w:WIDE - 150];

	l.font = [NSFont systemFontOfSize:NSFont.smallSystemFontSize];
	l.textColor = NSColor.secondaryLabelColor;
}

- (NSTextField *)field:(SEL)a x:(CGFloat)x y:(CGFloat)y
{
	NSTextField *f = [NSTextField textFieldWithString:@""];

	f.alignment = NSTextAlignmentRight;
	f.target = self;
	f.action = a;
	[self put:f x:x y:y w:58 h:22];
	return f;
}

- (NSSlider *)slider:(SEL)a from:(double)low to:(double)high y:(CGFloat)y
{
	NSSlider *s = [NSSlider sliderWithValue:low minValue:low maxValue:high target:self action:a];

	s.continuous = YES;
	[self put:s x:130 y:y w:220 h:24];
	return s;
}

- (NSButton *)button:(NSString *)t action:(SEL)a x:(CGFloat)x w:(CGFloat)w
{
	NSButton *b = [NSButton buttonWithTitle:t target:self action:a];

	[self put:b x:x y:HIGH - 48 w:w h:32];
	return b;
}

- (void)make
{
	NSInteger n = settings_cpus();

	window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, WIDE, HIGH)
	          styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
	          backing:NSBackingStoreBuffered defer:NO];
	window.releasedWhenClosed = NO;
	window.title = @"Settings";
	window.delegate = self;

	[self label:@"Fast RAM:" x:20 y:24 w:105];
	ramSlide = [self slider:@selector(ramSlid:) from:0 to:MOST_RAM y:21];
	ram = [self field:@selector(ramTyped:) x:360 y:22];
	[self label:@"MB" x:424 y:24 w:30];
	[self note:[NSString stringWithFormat:@"Any number up to %d. The Mac gives only what is used.", MOST_RAM] y:48];

	[self label:@"Processors:" x:20 y:88 w:105];
	cpuSlide = [self slider:@selector(cpuSlid:) from:1 to:n > 1 ? n : 2 y:85];
	cpuSlide.numberOfTickMarks = n > 1 ? n : 2;
	cpuSlide.allowsTickMarkValuesOnly = YES;
	cpuSlide.enabled = n > 1;
	cpus = [self field:@selector(cpuTyped:) x:360 y:86];
	[self note:[NSString stringWithFormat:@"This Mac has %ld. They sleep while there is nothing to do.", (long)n] y:114];

	[self label:@"Screen:" x:20 y:154 w:105];
	width = [self field:@selector(sizeTyped:) x:130 y:152];
	times = [self label:@"×" x:194 y:154 w:14];
	height = [self field:@selector(sizeTyped:) x:212 y:152];
	[self note:@"From 320 × 200 to 4096 × 2160; the width in steps of 16." y:178];
	[self label:@"Colours:" x:20 y:214 w:105];
	colours = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
	[colours addItemsWithTitles:@[ @"Millions (32 bits)", @"Thousands (16 bits)", @"The Falcon's own screen" ]];
	colours.target = self;
	colours.action = @selector(coloursChosen:);
	[self put:colours x:127 y:210 w:230 h:26];
	[self note:@"The machine gets all this when SpriNTtoMac is started again." y:262];

	[self button:@"Usual" action:@selector(usual:) x:14 w:84];
	[self button:@"Save" action:@selector(save:) x:222 w:84];
	[self button:@"Save and Restart" action:@selector(restart:) x:306 w:150].keyEquivalent = @"\r";
	[window center];
}

- (void)showRam:(NSInteger)mb cpus:(NSInteger)n screen:(NSString *)s
{
	NSArray<NSString *> *p = [s componentsSeparatedByString:@"x"];

	mb = within(mb, 0, MOST_RAM);
	n = within(n, 1, settings_cpus());
	ramSlide.integerValue = ram.integerValue = mb;
	cpuSlide.integerValue = cpus.integerValue = n;
	width.integerValue = p.count == 3 ? p[0].integerValue : 1024;
	height.integerValue = p.count == 3 ? p[1].integerValue : 768;
	[colours selectItemAtIndex:p.count != 3 ? 2 : p[2].integerValue == 16 ? 1 : 0];
	[self coloursChosen:nil];
}

- (void)ramSlid:(id)s
{
	NSInteger v = ramSlide.integerValue;

	(void)s;
	ram.integerValue = v < 64 ? v : v / 16 * 16;    /* a number that is not in steps can be typed */
}

- (void)ramTyped:(id)s
{
	(void)s;
	ram.integerValue = within(ram.integerValue, 0, MOST_RAM);
	ramSlide.integerValue = ram.integerValue;
}

- (void)cpuSlid:(id)s { (void)s; cpus.integerValue = cpuSlide.integerValue; }

- (void)cpuTyped:(id)s
{
	(void)s;
	cpus.integerValue = within(cpus.integerValue, 1, settings_cpus());
	cpuSlide.integerValue = cpus.integerValue;
}

- (void)sizeTyped:(id)s
{
	(void)s;
	width.integerValue = within(width.integerValue, 320, 4096) & ~15;
	height.integerValue = within(height.integerValue, 200, 2160);
	/* 32 MB for screens, at 4 bytes a pixel */
	if (width.integerValue * height.integerValue > 8372224)
		height.integerValue = 8372224 / width.integerValue;
}

- (void)coloursChosen:(id)s
{
	BOOL own = colours.indexOfSelectedItem == 2;

	(void)s;
	width.enabled = height.enabled = !own;
	times.textColor = own ? NSColor.disabledControlTextColor : NSColor.labelColor;
}

- (void)usual:(id)s
{
	(void)s;
	[self showRam:3072 cpus:8 screen:@"1024x768x32"];
}

- (void)keep:(BOOL)restart
{
	[window makeFirstResponder:nil];        /* what is being typed counts as well */
	[self ramTyped:nil];
	[self cpuTyped:nil];
	[self sizeTyped:nil];
	[window orderOut:nil];
	self.saved(ram.integerValue, cpus.integerValue,
	           colours.indexOfSelectedItem == 2 ? @"falcon"
	           : [NSString stringWithFormat:@"%ldx%ldx%d", (long)width.integerValue, (long)height.integerValue,
	              colours.indexOfSelectedItem == 1 ? 16 : 32], restart);
}

- (void)save:(id)s { (void)s; [self keep:NO]; }
- (void)restart:(id)s { (void)s; [self keep:YES]; }

- (void)show
{
	if (!window)
		[self make];
	[window makeKeyAndOrderFront:nil];
}

@end

void settings_show(NSInteger ram, NSInteger cpus, NSString *screen,
                   void (^saved)(NSInteger, NSInteger, NSString *, BOOL))
{
	static Settings *s;

	if (!s)
		s = [Settings new];
	s.saved = saved;
	[s show];
	[s showRam:ram cpus:cpus screen:screen];
}
