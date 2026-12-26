/*
 * midi.m - the Mac plays what the machine sends to its MIDI port
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * With the synthesizer that is a part of macOS: the instruments of General MIDI. Other
 * programs of the Mac see a port with our name in both directions, and what is connected to the
 * Mac can be chosen in the menu.
 */
#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreMIDI/CoreMIDI.h>
#include <mach/mach_time.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <unistd.h>
#include "midi.h"
#include "../host/midi.h"
#include "guest.h"

static AVAudioEngine *engine;
static AVAudioUnitMIDIInstrument *synth;
static AudioUnit unit;                  /* NULL: not there (yet) */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static volatile bool wanted = true, starting;
static MIDIClientRef client;
static MIDIEndpointRef source, sink;    /* our port */
static MIDIPortRef outport, inport;
#define PORTS 16
static MIDIEndpointRef to[PORTS];
static int tos;
static volatile bool leaving;

static NSUserDefaults *settings(void) { return NSUserDefaults.standardUserDefaults; }

static NSString *name_of(MIDIEndpointRef e)
{
	CFStringRef s = NULL;

	MIDIObjectGetStringProperty(e, kMIDIPropertyDisplayName, &s);
	return s ? (NSString *)CFBridgingRelease(s) : @"?";
}

/* ---- the synthesizer: it starts with the first note ---- */

static void run_engine(void)
{
	NSError *e = nil;

	if (![engine startAndReturnError:&e])
		NSLog(@"MIDI: %@", e.localizedDescription);
}

static void start_synth(void)
{
	AudioComponentDescription d = { kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth,
	                                kAudioUnitManufacturer_Apple, 0, 0 };

	if (engine)
		return;
	engine = [AVAudioEngine new];
	synth = [[AVAudioUnitMIDIInstrument alloc] initWithAudioComponentDescription:d];
	if (!synth)
	{
		NSLog(@"MIDI: this Mac has no synthesizer");
		return;
	}
	[engine attachNode:synth];
	[engine connect:synth to:engine.mainMixerNode format:nil];
	run_engine();
	/* headphones came or went */
	[NSNotificationCenter.defaultCenter addObserverForName:AVAudioEngineConfigurationChangeNotification
	 object:engine queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *n) { (void)n; run_engine(); }];
	pthread_mutex_lock(&lock);
	unit = synth.audioUnit;
	pthread_mutex_unlock(&lock);
	NSLog(@"MIDI: the Mac's synthesizer plays");
}

static void play(const uint8_t *m, int n)
{
	if (m[0] == 0xf0)
		MusicDeviceSysEx(unit, m, (UInt32)n);
	else if (m[0] < 0xf0)
		MusicDeviceMIDIEvent(unit, m[0], n > 1 ? m[1] : 0, n > 2 ? m[2] : 0, 0);
}

/* what came before it was ready */
static uint8_t early[4096];
static int earlies;

static void hush(void)
{
	uint8_t m[3] = { 0xb0, 120, 0 };
	int i;

	pthread_mutex_lock(&lock);
	for (i = 0; unit && i < 16; i++)
	{
		m[0] = 0xb0 | i;
		play(m, 3);
	}
	pthread_mutex_unlock(&lock);
}

/* ---- a message from the machine, or from an ST in a window: any thread ---- */

static void message(const uint8_t *m, int n)
{
	pthread_mutex_lock(&lock);
	if (wanted && unit)
	{
		int at = 0;

		while (at < earlies)
		{
			play(early + at + 1, early[at]);
			at += early[at] + 1;
		}
		earlies = 0;
		play(m, n);
	}
	else if (wanted)
	{
		/* the instruments that are chosen before the first note */
		if (n < 256 && earlies + n + 1 <= (int)sizeof(early))
		{
			early[earlies++] = (uint8_t)n;
			memcpy(early + earlies, m, (size_t)n);
			earlies += n;
		}
		if (!starting && (m[0] & 0xf0) == 0x90)
		{
			starting = true;
			dispatch_async(dispatch_get_main_queue(), ^{ start_synth(); });
		}
	}
	if (source)
	{
		static uint8_t buf[65536 + 512];
		MIDIPacketList *l = (MIDIPacketList *)buf;
		MIDIPacket *p = MIDIPacketListInit(l);
		int at, k;

		/* a packet is not longer than 65535 bytes, and a long one goes in pieces */
		for (at = 0; p && at < n; at += k)
		{
			k = n - at < 256 ? n - at : 256;
			p = MIDIPacketListAdd(l, sizeof(buf), p, mach_absolute_time(), (ByteCount)k, m + at);
		}
		if (p)
		{
			for (k = 0; k < tos; k++)
				MIDISend(outport, to[k], l);
			MIDIReceived(source, l);
		}
	}
	pthread_mutex_unlock(&lock);
}

static void came(const MIDIPacketList *l)
{
	const MIDIPacket *p = &l->packet[0];
	UInt32 i;

	for (i = 0; i < l->numPackets; i++, p = MIDIPacketNext(p))
		if (!guest_midi_in(p->data, p->length))
			host_midi_in(p->data, p->length);
}

/* those in windows are processes of their own: somebody has to look */
static void *watch(void *none)
{
	(void)none;
	pthread_setname_np("MIDI");
	pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
	while (!leaving)
		usleep(guest_midi(message) ? 2000 : 200000);
	return NULL;
}

/* ---- what is connected ---- */

static void connect_all(void)
{
	NSArray *a = [settings() arrayForKey:@"midito"], *b = [settings() arrayForKey:@"midifrom"];
	ItemCount i;

	pthread_mutex_lock(&lock);
	tos = 0;
	for (i = 0; i < MIDIGetNumberOfDestinations() && tos < PORTS; i++)
	{
		MIDIEndpointRef e = MIDIGetDestination(i);

		if (e != sink && [a containsObject:name_of(e)])
			to[tos++] = e;
	}
	pthread_mutex_unlock(&lock);
	for (i = 0; i < MIDIGetNumberOfSources(); i++)
	{
		MIDIEndpointRef e = MIDIGetSource(i);

		if (e == source)
			continue;
		MIDIPortDisconnectSource(inport, e);
		if ([b containsObject:name_of(e)])
			MIDIPortConnectSource(inport, e, NULL);
	}
}

@interface MidiMenu : NSObject <NSMenuDelegate>
@end

@implementation MidiMenu

- (void)menuNeedsUpdate:(NSMenu *)m
{
	NSArray *a = [settings() arrayForKey:@"midito"], *b = [settings() arrayForKey:@"midifrom"];
	NSMenuItem *i;
	ItemCount k;
	bool any = false;

	[m removeAllItems];
	i = [m addItemWithTitle:@"Play with the Mac's Instruments" action:@selector(playHere:) keyEquivalent:@""];
	i.target = self;
	i.state = wanted ? NSControlStateValueOn : NSControlStateValueOff;
	i = [m addItemWithTitle:@"Old Program: Instruments of a Roland MT-32" action:@selector(old:) keyEquivalent:@""];
	i.target = self;
	i.state = [settings() boolForKey:@"mt32"] ? NSControlStateValueOn : NSControlStateValueOff;
	i = [m addItemWithTitle:@"Silence" action:@selector(silence:) keyEquivalent:@""];
	i.target = self;
	for (k = 0; k < MIDIGetNumberOfDestinations(); k++)
	{
		MIDIEndpointRef e = MIDIGetDestination(k);
		NSString *n = name_of(e);

		if (e == sink)
			continue;
		if (!any)
			[m addItem:NSMenuItem.separatorItem];
		any = true;
		i = [m addItemWithTitle:[@"Send to " stringByAppendingString:n] action:@selector(port:) keyEquivalent:@""];
		i.target = self;
		i.representedObject = @[ @"midito", n ];
		i.state = [a containsObject:n] ? NSControlStateValueOn : NSControlStateValueOff;
	}
	any = false;
	for (k = 0; k < MIDIGetNumberOfSources(); k++)
	{
		MIDIEndpointRef e = MIDIGetSource(k);
		NSString *n = name_of(e);

		if (e == source)
			continue;
		if (!any)
			[m addItem:NSMenuItem.separatorItem];
		any = true;
		i = [m addItemWithTitle:[@"Listen to " stringByAppendingString:n] action:@selector(port:) keyEquivalent:@""];
		i.target = self;
		i.representedObject = @[ @"midifrom", n ];
		i.state = [b containsObject:n] ? NSControlStateValueOn : NSControlStateValueOff;
	}
}

- (void)playHere:(id)s
{
	(void)s;
	hush();
	wanted = !wanted;
	[settings() setBool:!wanted forKey:@"nosynth"];
}

- (void)old:(id)s
{
	bool on = ![settings() boolForKey:@"mt32"];

	(void)s;
	[settings() setBool:on forKey:@"mt32"];
	host_midi_mt32(on);
}

- (void)silence:(id)s { (void)s; hush(); }

- (void)port:(NSMenuItem *)i
{
	NSString *key = i.representedObject[0], *n = i.representedObject[1];
	NSMutableArray *a = [NSMutableArray arrayWithArray:[settings() arrayForKey:key] ?: @[]];

	if ([a containsObject:n])
		[a removeObject:n];
	else
		[a addObject:n];
	[settings() setObject:a forKey:key];
	connect_all();
}

@end

static MidiMenu *menu;

void mac_midi_menu(NSMenu *m)
{
	if (!menu)
		menu = [MidiMenu new];
	m.delegate = menu;
}

void mac_midi_start(void)
{
	pthread_t t;
	OSStatus r;

	wanted = ![settings() boolForKey:@"nosynth"];
	host_midi_mt32([settings() boolForKey:@"mt32"]);
	r = MIDIClientCreateWithBlock(CFSTR("SpriNTtoMac"), &client, ^(const MIDINotification *n) {
		if (n->messageID == kMIDIMsgSetupChanged)
			dispatch_async(dispatch_get_main_queue(), ^{ connect_all(); });
	});
	if (r == noErr)
	{
		MIDIEndpointRef e = 0;

		MIDIOutputPortCreate(client, CFSTR("out"), &outport);
		MIDIInputPortCreateWithBlock(client, CFSTR("in"), &inport, ^(const MIDIPacketList *l, void *from) {
			(void)from;
			came(l);
		});
		MIDIDestinationCreateWithBlock(client, CFSTR("SpriNTtoMac"), &sink, ^(const MIDIPacketList *l, void *from) {
			(void)from;
			came(l);
		});
		if (MIDISourceCreate(client, CFSTR("SpriNTtoMac"), &e) == noErr)
			source = e;
		connect_all();
	}
	else
	{
		NSLog(@"MIDI: no ports, error %d", (int)r);
	}
	host_midi(message);
	if (!pthread_create(&t, NULL, watch, NULL))
		pthread_detach(t);
}

void mac_midi_stop(void)
{
	leaving = true;
	host_midi(NULL);
	hush();
	[engine stop];
	if (client)
		MIDIClientDispose(client);
}
