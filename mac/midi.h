/* midi.h - the Mac plays what the machine sends to its MIDI port. GPL-2.0-or-later */
#import <Cocoa/Cocoa.h>

void mac_midi_start(void);
void mac_midi_menu(NSMenu *m);          /* fills it, each time it is opened */
void mac_midi_stop(void);

/* for programs that send and listen with a time (host/audio.c): any thread */
#include <stdint.h>
#include <stdbool.h>
void mac_midi_send(int port, const uint8_t *m, int n, int64_t after);   /* in so many ns */
void mac_midi_listen(int port, bool on);
void mac_midi_volume(int v);            /* of the synthesizer, 0 to 256 */
