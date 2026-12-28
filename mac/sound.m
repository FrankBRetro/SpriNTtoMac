/*
 * sound.m - the Mac's loudspeaker and microphone
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Two units of Core Audio: one asks host_sound() for the mix, 256 frames at a time, and the
 * other gives what the microphone hears to host_sound_in(). That one only runs while a program
 * wants it, and macOS asks its user first. Which devices they are is chosen in the menu, or by a
 * program; without a choice they are the ones of the system's settings.
 */
#import <Cocoa/Cocoa.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudio/CoreAudio.h>
#include <pthread.h>
#include "sound.h"
#include "midi.h"
#include "../host/audio.h"
#include "host.h"

#define PIECE 256
#define MOST 32
#define LONGEST 4096

static AudioUnit speaker, microphone;
static int mic_channels, mic_rate;
static bool mic_wanted;

/* what there is, for programs: any thread may ask */
typedef struct
{
	AudioDeviceID id;
	char name[64], uid[128];
} DEVICE;
static DEVICE list[2][MOST];            /* [1]: microphones */
static int lists[2];
static char choice[2][128];             /* the uid, or "" */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static NSString *key_of(int in) { return in ? @"soundin" : @"soundout"; }

/* ---- what is connected ---- */

static AudioObjectPropertyAddress property(AudioObjectPropertySelector what, int in, bool global)
{
	AudioObjectPropertyAddress a = { what, global ? kAudioObjectPropertyScopeGlobal
	                                 : in ? kAudioObjectPropertyScopeInput : kAudioObjectPropertyScopeOutput,
	                                 kAudioObjectPropertyElementMain };
	return a;
}

static UInt32 number(AudioObjectID o, AudioObjectPropertySelector what, int in)
{
	AudioObjectPropertyAddress a = property(what, in, false);
	UInt32 v = 0, n = sizeof(v);

	return AudioObjectGetPropertyData(o, &a, 0, NULL, &n, &v) == noErr ? v : 0;
}

static int channels(AudioDeviceID d, int in)
{
	AudioObjectPropertyAddress a = property(kAudioDevicePropertyStreamConfiguration, in, false);
	AudioBufferList *l;
	UInt32 n = 0, i;
	int c = 0;

	if (AudioObjectGetPropertyDataSize(d, &a, 0, NULL, &n) != noErr || !n || !(l = malloc(n)))
		return 0;
	if (AudioObjectGetPropertyData(d, &a, 0, NULL, &n, l) == noErr)
		for (i = 0; i < l->mNumberBuffers; i++)
			c += (int)l->mBuffers[i].mNumberChannels;
	free(l);
	return c;
}

static void text(AudioDeviceID d, AudioObjectPropertySelector what, char *to, size_t size)
{
	AudioObjectPropertyAddress a = property(what, 0, true);
	CFStringRef s = NULL;
	UInt32 n = sizeof(s);

	*to = 0;
	if (AudioObjectGetPropertyData(d, &a, 0, NULL, &n, &s) != noErr || !s)
		return;
	if (!CFStringGetCString(s, to, (CFIndex)size, kCFStringEncodingUTF8))
		*to = 0;
	CFRelease(s);
}

static void look(void)
{
	AudioObjectPropertyAddress a = property(kAudioHardwarePropertyDevices, 0, true);
	AudioDeviceID d[64];
	static DEVICE found[2][MOST];
	UInt32 n = sizeof(d), i;
	int in, k[2] = { 0, 0 };

	if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &n, d) != noErr)
		return;
	for (i = 0; i < n / sizeof(d[0]); i++)
		for (in = 0; in < 2; in++)
		{
			DEVICE *e;

			if (k[in] == MOST || !channels(d[i], in))
				continue;
			e = &found[in][k[in]++];
			e->id = d[i];
			text(d[i], kAudioObjectPropertyName, e->name, sizeof(e->name));
			text(d[i], kAudioDevicePropertyDeviceUID, e->uid, sizeof(e->uid));
		}
	pthread_mutex_lock(&lock);
	memcpy(list, found, sizeof(list));
	memcpy(lists, k, sizeof(lists));
	pthread_mutex_unlock(&lock);
}

/* the one that is chosen, if it is there, or what the system says */
static AudioDeviceID device(int in)
{
	AudioObjectPropertyAddress a = property(in ? kAudioHardwarePropertyDefaultInputDevice : kAudioHardwarePropertyDefaultOutputDevice, 0, true);
	AudioDeviceID d = kAudioObjectUnknown;
	UInt32 n = sizeof(d);
	int i;

	for (i = 0; i < lists[in]; i++)
		if (*choice[in] && !strcmp(choice[in], list[in][i].uid))
			return list[in][i].id;
	return AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &n, &d) == noErr ? d : kAudioObjectUnknown;
}

static int64_t late(AudioDeviceID d, int in)
{
	AudioObjectPropertyAddress a = property(kAudioDevicePropertyNominalSampleRate, in, true),
	                           b = property(kAudioDevicePropertyStreams, in, false);
	AudioStreamID s[8];
	Float64 rate = 0;
	UInt32 n = sizeof(rate), frames;

	if (AudioObjectGetPropertyData(d, &a, 0, NULL, &n, &rate) != noErr || rate < 1)
		return 0;
	frames = number(d, kAudioDevicePropertyLatency, in) + number(d, kAudioDevicePropertySafetyOffset, in)
	         + number(d, kAudioDevicePropertyBufferFrameSize, in);
	n = sizeof(s);
	if (AudioObjectGetPropertyData(d, &b, 0, NULL, &n, s) == noErr && n >= sizeof(s[0]))
		frames += number(s[0], kAudioStreamPropertyLatency, in);
	return (int64_t)(frames * 1e9 / rate);
}

static void tell_late(void)
{
	host_sound_late(speaker ? late(device(0), 0) : 0, microphone ? late(device(1), 1) : 0);
}

/* ---- the two units ---- */

static AudioUnit unit(AudioDeviceID d)
{
	AudioComponentDescription c = { kAudioUnitType_Output, kAudioUnitSubType_HALOutput, kAudioUnitManufacturer_Apple, 0, 0 };
	AudioComponent k = AudioComponentFindNext(NULL, &c);
	AudioUnit u = NULL;

	if (d == kAudioObjectUnknown || !k || AudioComponentInstanceNew(k, &u) != noErr)
		return NULL;
	return u;
}

static void small_pieces(AudioDeviceID d, int in)
{
	AudioObjectPropertyAddress a = property(kAudioDevicePropertyBufferFrameSize, in, false);
	UInt32 n = PIECE;

	AudioObjectSetPropertyData(d, &a, 0, NULL, sizeof(n), &n);
}

static AudioStreamBasicDescription pcm(double rate, int c)
{
	AudioStreamBasicDescription f = { 0 };

	f.mSampleRate = rate;
	f.mFormatID = kAudioFormatLinearPCM;
	f.mFormatFlags = kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsPacked;
	f.mBytesPerPacket = f.mBytesPerFrame = (UInt32)(2 * c);
	f.mFramesPerPacket = 1;
	f.mChannelsPerFrame = (UInt32)c;
	f.mBitsPerChannel = 16;
	return f;
}

static OSStatus fill(void *user, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *t, UInt32 bus, UInt32 n, AudioBufferList *l)
{
	(void)user; (void)flags; (void)t; (void)bus;
	host_sound(l->mBuffers[0].mData, (int)n);
	return noErr;
}

static OSStatus heard(void *user, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *t, UInt32 bus, UInt32 n, AudioBufferList *none)
{
	static int16_t in[LONGEST * 2];
	AudioBufferList l;
	OSStatus r;
	int i;

	(void)user; (void)none;
	if (n > LONGEST || !microphone)
		return noErr;
	l.mNumberBuffers = 1;
	l.mBuffers[0].mNumberChannels = (UInt32)mic_channels;
	l.mBuffers[0].mDataByteSize = n * 2 * (UInt32)mic_channels;
	l.mBuffers[0].mData = in;
	r = AudioUnitRender(microphone, flags, t, bus, n, &l);
	if (r != noErr)
		return r;
	if (mic_channels == 1)
		for (i = (int)n - 1; i >= 0; i--)
			in[i * 2] = in[i * 2 + 1] = in[i];
	host_sound_in(in, (int)n, mic_rate);
	return noErr;
}

static void end(AudioUnit *u)
{
	AudioUnit was = *u;

	if (!was)
		return;
	AudioOutputUnitStop(was);
	*u = NULL;
	AudioUnitUninitialize(was);
	AudioComponentInstanceDispose(was);
}

static void start_speaker(void)
{
	AudioDeviceID d = device(0);
	AudioStreamBasicDescription f = pcm(host_sound_rate(), 2);
	AURenderCallbackStruct c = { fill, NULL };
	UInt32 most = LONGEST;
	AudioUnit u;
	OSStatus r;

	end(&speaker);
	u = unit(d);
	if (!u)
		return;
	small_pieces(d, 0);
	r = AudioUnitSetProperty(u, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &d, sizeof(d));
	if (r == noErr)
		r = AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &f, sizeof(f));
	if (r == noErr)
		r = AudioUnitSetProperty(u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &c, sizeof(c));
	AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &most, sizeof(most));
	if (r == noErr)
		r = AudioUnitInitialize(u);
	if (r == noErr)
		r = AudioOutputUnitStart(u);
	speaker = u;
	if (r != noErr)
	{
		NSLog(@"sound: no loudspeaker, error %d", (int)r);
		end(&speaker);
	}
	tell_late();
}

static void start_microphone(void)
{
	AudioDeviceID d = device(1);
	AudioStreamBasicDescription f;
	AURenderCallbackStruct c = { heard, NULL };
	UInt32 yes = 1, no = 0, most = LONGEST, n = sizeof(f);
	AudioUnit u;
	OSStatus r;

	end(&microphone);
	u = unit(d);
	if (!u)
	{
		host_sound_in_state(-2);
		return;
	}
	small_pieces(d, 1);
	r = AudioUnitSetProperty(u, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Input, 1, &yes, sizeof(yes));
	if (r == noErr)
		r = AudioUnitSetProperty(u, kAudioOutputUnitProperty_EnableIO, kAudioUnitScope_Output, 0, &no, sizeof(no));
	if (r == noErr)
		r = AudioUnitSetProperty(u, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &d, sizeof(d));
	if (r == noErr)
		r = AudioUnitGetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 1, &f, &n);
	if (r == noErr)
	{
		mic_channels = f.mChannelsPerFrame > 1 ? 2 : 1;
		mic_rate = (int)f.mSampleRate;
		f = pcm(f.mSampleRate, mic_channels);
		r = AudioUnitSetProperty(u, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 1, &f, sizeof(f));
	}
	if (r == noErr)
		r = AudioUnitSetProperty(u, kAudioOutputUnitProperty_SetInputCallback, kAudioUnitScope_Global, 0, &c, sizeof(c));
	AudioUnitSetProperty(u, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &most, sizeof(most));
	if (r == noErr)
		r = AudioUnitInitialize(u);
	microphone = u;
	if (r == noErr)
		r = AudioOutputUnitStart(u);
	if (r != noErr)
	{
		NSLog(@"sound: no microphone, error %d", (int)r);
		end(&microphone);
		host_sound_in_state(-2);
	}
	tell_late();
}

/* on the main thread: a program wants the microphone, or nobody any more */
static void want_microphone(bool on)
{
	mic_wanted = on;
	if (!on)
	{
		end(&microphone);
		host_sound_in_state(1);
		return;
	}
	switch ([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio])
	{
	case AVAuthorizationStatusAuthorized:
		start_microphone();
		break;
	case AVAuthorizationStatusNotDetermined:
		host_sound_in_state(1);
		[AVCaptureDevice requestAccessForMediaType:AVMediaTypeAudio completionHandler:^(BOOL yes) {
			(void)yes;
			dispatch_async(dispatch_get_main_queue(), ^{
				if (mic_wanted)
					want_microphone([AVCaptureDevice authorizationStatusForMediaType:AVMediaTypeAudio]
					                != AVAuthorizationStatusNotDetermined);
			});
		}];
		break;
	default:
		host_sound_in_state(-1);
		break;
	}
}

/* ---- for programs, from any thread ---- */

static void record(bool on)
{
	dispatch_async(dispatch_get_main_queue(), ^{ want_microphone(on); });
}

static bool one(bool input, int k, char name[64], bool *chosen)
{
	int in = input, i, now = 0;
	bool there;

	pthread_mutex_lock(&lock);
	for (i = 0; i < lists[in]; i++)
		if (*choice[in] && !strcmp(choice[in], list[in][i].uid))
			now = i + 1;
	there = k >= 0 && k <= lists[in];
	memset(name, 0, 64);
	if (there && k)
		memcpy(name, list[in][k - 1].name, 63);
	*chosen = k == now;
	pthread_mutex_unlock(&lock);
	return there;
}

static void choose(bool input, int k)
{
	int in = input;
	char uid[128] = "";
	NSString *s;

	pthread_mutex_lock(&lock);
	if (k > 0 && k <= lists[in])
		memcpy(uid, list[in][k - 1].uid, sizeof(uid));
	memcpy(choice[in], uid, sizeof(uid));
	pthread_mutex_unlock(&lock);
	s = [NSString stringWithUTF8String:uid];
	dispatch_async(dispatch_get_main_queue(), ^{
		[NSUserDefaults.standardUserDefaults setObject:s ?: @"" forKey:key_of(in)];
		if (!in)
			start_speaker();
		else if (mic_wanted)
			want_microphone(true);
	});
}

/* ---- the menu ---- */

@interface SoundMenu : NSObject <NSMenuDelegate>
@end

@implementation SoundMenu

- (void)menuNeedsUpdate:(NSMenu *)m
{
	int in, k;

	[m removeAllItems];
	for (in = 0; in < 2; in++)
	{
		char name[64];
		bool chosen;

		if (in)
			[m addItem:NSMenuItem.separatorItem];
		[m addItemWithTitle:in ? @"Record from:" : @"Play on:" action:NULL keyEquivalent:@""].enabled = NO;
		for (k = 0; one(in, k, name, &chosen); k++)
		{
			NSString *s = k ? [NSString stringWithUTF8String:name] : @"What the Mac's Settings Say";
			NSMenuItem *i = [m addItemWithTitle:s ?: @"?" action:@selector(choose:) keyEquivalent:@""];

			i.target = self;
			i.tag = in * 1000 + k;
			i.indentationLevel = 1;
			i.state = chosen ? NSControlStateValueOn : NSControlStateValueOff;
		}
	}
}

- (void)choose:(NSMenuItem *)i { choose(i.tag >= 1000, (int)(i.tag % 1000)); }

@end

static SoundMenu *menu;

void mac_sound_menu(NSMenu *m)
{
	if (!menu)
		menu = [SoundMenu new];
	m.autoenablesItems = NO;
	m.delegate = menu;
}

/* something was plugged in or out, or chosen in the system's settings */
static OSStatus changed(AudioObjectID o, UInt32 n, const AudioObjectPropertyAddress *a, void *user)
{
	(void)o; (void)n; (void)a; (void)user;
	dispatch_async(dispatch_get_main_queue(), ^{
		static AudioDeviceID was[2];
		AudioDeviceID d;

		look();
		d = device(0);
		if (d != was[0] || !speaker)
			start_speaker();
		was[0] = d;
		d = device(1);
		if (mic_wanted && (d != was[1] || !microphone))
			want_microphone(true);
		was[1] = d;
		tell_late();
	});
	return noErr;
}

void mac_sound_start(void)
{
	static const AudioObjectPropertySelector what[] = { kAudioHardwarePropertyDevices,
		kAudioHardwarePropertyDefaultOutputDevice, kAudioHardwarePropertyDefaultInputDevice };
	SOUND_FRONT f = { record, one, choose, mac_midi_send, mac_midi_listen, mac_midi_volume };
	unsigned i;
	int in;

	for (in = 0; in < 2; in++)
	{
		NSString *s = [NSUserDefaults.standardUserDefaults stringForKey:key_of(in)];

		if (s)
			strlcpy(choice[in], s.UTF8String, sizeof(choice[in]));
	}
	look();
	host_sound_in_state(1);
	host_sound_front(&f);
	for (i = 0; i < sizeof(what) / sizeof(what[0]); i++)
	{
		AudioObjectPropertyAddress a = property(what[i], 0, true);

		AudioObjectAddPropertyListener(kAudioObjectSystemObject, &a, changed, NULL);
	}
	start_speaker();
}
