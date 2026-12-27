/* sound.h - the Mac's loudspeaker and microphone. GPL-2.0-or-later */
#import <Cocoa/Cocoa.h>

void mac_sound_start(void);
void mac_sound_menu(NSMenu *m);         /* fills it, each time it is opened */
