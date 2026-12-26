/* midi.h - the Mac plays what the machine sends to its MIDI port. GPL-2.0-or-later */
#import <Cocoa/Cocoa.h>

void mac_midi_start(void);
void mac_midi_menu(NSMenu *m);          /* fills it, each time it is opened */
void mac_midi_stop(void);
