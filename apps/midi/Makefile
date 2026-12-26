# MIDIPLAY for SpriNTtoMac and every Atari with GEM.  Needs GCC for the Atari and gemlib.
#   make install    to the drive, in C:\APPS\MIDI
CC    = m68k-atari-mint-gcc
DRIVE = ../../drive

midiplay.app: midiplay.c midifile.c midifile.h
	$(CC) -m68000 -O2 -Wall -s -o $@ midiplay.c midifile.c -lgem

PRELUDE.MID: tune.py
	python3 tune.py

install: midiplay.app PRELUDE.MID
	mkdir -p $(DRIVE)/APPS/MIDI
	cp midiplay.app $(DRIVE)/APPS/MIDI/MIDIPLAY.APP
	cp PRELUDE.MID $(DRIVE)/APPS/MIDI/

clean:
	rm -f midiplay.app

.PHONY: install clean
