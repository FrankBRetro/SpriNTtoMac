/*
 * settings.m - see settings.h
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#import "settings.h"
#import "pad.h"

#define WIDE 470
#define HIGH 412

@interface Settings : NSObject <NSWindowDelegate>
{
	NSWindow *window;
	NSSlider *ramSlide, *cpuSlide;
	NSTextField *ram, *cpus, *width, *height, *times;
	NSPopUpButton *colours, *sizes;
	NSButton *joystick;
	NSTextField *found;             /* which there are */
}
@property (copy) void (^saved)(NSInteger, NSInteger, NSString *, BOOL);
@property (copy) void (^stick)(BOOL);
@property BOOL sticks;
@end

NSInteger settings_cpus(void)
{
	NSInteger n = NSProcessInfo.processInfo.activeProcessorCount;

	return n < 1 ? 1 : n > MOST_CPUS ? MOST_CPUS : n;
}

NSArray<NSString *> *settings_sizes(void)
{
	return @[ @"640x480", @"800x600", @"1024x768", @"1280x800", @"1440x900", @"1536x1152", @"1680x1050", @"1920x1080", @"2560x1440" ];
}

static NSInteger within(NSInteger v, NSInteger low, NSInteger high)
{
	return v < low ? low : v > high ? high : v;
}

/* what is in a field: only its digits, as a Mac may show 3072 as "3,072" */
static NSInteger number(NSTextField *f)
{
	NSInteger v = 0;
	NSUInteger i;

	for (i = 0; i < f.stringValue.length && v < 1000000; i++)
	{
		unichar c = [f.stringValue characterAtIndex:i];

		if (c >= '0' && c <= '9')
			v = v * 10 + c - '0';
	}
	return v;
}

static void show_number(NSTextField *f, NSInteger v)
{
	f.stringValue = [NSString stringWithFormat:@"%ld", (long)v];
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
	[self note:[NSString stringWithFormat:@"Any number up to %d (4 GB). The Mac gives only what is used.", MOST_RAM] y:48];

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
	sizes = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
	[sizes addItemsWithTitles:[@[ @"Usual sizes" ] arrayByAddingObjectsFromArray:settings_sizes()]];
	sizes.target = self;
	sizes.action = @selector(sizeChosen:);
	[self put:sizes x:284 y:150 w:150 h:26];
	[self note:@"From 320 × 200 to 4096 × 2160; the width in steps of 16." y:178];
	[self label:@"Colours:" x:20 y:214 w:105];
	colours = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
	[colours addItemsWithTitles:@[ @"Millions (32 bits)", @"Thousands (16 bits)", @"The Falcon's own screen" ]];
	colours.target = self;
	colours.action = @selector(coloursChosen:);
	[self put:colours x:127 y:210 w:230 h:26];
	[self note:@"The machine gets all this when SpriNTtoMac is started again." y:242];

	[self label:@"Joystick:" x:20 y:282 w:105];
	joystick = [NSButton checkboxWithTitle:@"Use the joysticks of the Mac" target:self action:@selector(stickChosen:)];
	[self put:joystick x:130 y:280 w:320 h:22];
	[self note:@"" y:304];
	found = (NSTextField *)window.contentView.subviews.lastObject;
	[self note:@"The first is in port 1, a second one in port 0, with the mouse. At once." y:322];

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
	ramSlide.integerValue = mb;
	show_number(ram, mb);
	cpuSlide.integerValue = n;
	show_number(cpus, n);
	show_number(width, p.count == 3 ? p[0].integerValue : 1024);
	show_number(height, p.count == 3 ? p[1].integerValue : 768);
	[colours selectItemAtIndex:p.count != 3 ? 2 : p[2].integerValue == 16 ? 1 : 0];
	[self coloursChosen:nil];
}

- (void)ramSlid:(id)s
{
	NSInteger v = ramSlide.integerValue;

	(void)s;
	show_number(ram, v / 16 * 16);  /* a number that is not in steps can be typed */
}

- (void)ramTyped:(id)s
{
	(void)s;
	show_number(ram, number(ram) ? within(number(ram), LEAST_RAM, MOST_RAM) : 0);
	ramSlide.integerValue = number(ram);
}

- (void)cpuSlid:(id)s { (void)s; show_number(cpus, cpuSlide.integerValue); }

- (void)cpuTyped:(id)s
{
	(void)s;
	show_number(cpus, within(number(cpus), 1, settings_cpus()));
	cpuSlide.integerValue = number(cpus);
}

- (void)sizeTyped:(id)s
{
	(void)s;
	show_number(width, within(number(width), 320, 4096) & ~15);
	show_number(height, within(number(height), 200, 2160));
	/* 32 MB for screens, at 4 bytes a pixel */
	if (number(width) * number(height) > 8372224)
		show_number(height, 8372224 / number(width));
}

- (void)sizeChosen:(id)s
{
	NSArray<NSString *> *p = [sizes.titleOfSelectedItem componentsSeparatedByString:@"x"];

	(void)s;
	if (p.count != 2)
		return;
	show_number(width, p[0].integerValue);
	show_number(height, p[1].integerValue);
}

- (void)coloursChosen:(id)s
{
	BOOL own = colours.indexOfSelectedItem == 2;

	(void)s;
	width.enabled = height.enabled = sizes.enabled = !own;
	times.textColor = own ? NSColor.disabledControlTextColor : NSColor.labelColor;
}

- (void)stickChosen:(id)s
{
	(void)s;
	self.sticks = joystick.state == NSControlStateValueOn;
	if (self.stick)
		self.stick(self.sticks);
}

- (void)look
{
	NSArray<NSString *> *n = pad_names();

	joystick.state = self.sticks ? NSControlStateValueOn : NSControlStateValueOff;
	found.stringValue = n.count ? [@"Plugged in: " stringByAppendingString:[n componentsJoinedByString:@", "]]
	                            : @"There is none now. It can be plugged in at any time.";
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
	self.saved(number(ram), number(cpus),
	           colours.indexOfSelectedItem == 2 ? @"falcon"
	           : [NSString stringWithFormat:@"%ldx%ldx%d", (long)number(width), (long)number(height),
	              colours.indexOfSelectedItem == 1 ? 16 : 32], restart);
}

- (void)save:(id)s { (void)s; [self keep:NO]; }
- (void)restart:(id)s { (void)s; [self keep:YES]; }

- (void)show
{
	if (!window)
		[self make];
	[self look];
	[window makeKeyAndOrderFront:nil];
}

@end

static Settings *the_settings(void)
{
	static Settings *s;

	if (!s)
		s = [Settings new];
	return s;
}

void settings_joystick(BOOL on, void (^changed)(BOOL on))
{
	Settings *s = the_settings();

	s.sticks = on;
	s.stick = changed;
	pad_changed = ^{ [s look]; };
}

void settings_show(NSInteger ram, NSInteger cpus, NSString *screen,
                   void (^saved)(NSInteger, NSInteger, NSString *, BOOL))
{
	Settings *s = the_settings();

	s.saved = saved;
	[s show];
	[s showRam:ram cpus:cpus screen:screen];
}
