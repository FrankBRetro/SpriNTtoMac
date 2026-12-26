# The mixer of SpriNTtoMac.  Needs GCC for the Atari and gemlib.
#   make install    to the drive, in C:\APPS\MIXER
CC    = m68k-atari-mint-gcc
DRIVE = ../../drive

mixer.app: mixer.c spraudio.h
	$(CC) -m68000 -O2 -Wall -s -o $@ mixer.c -lgem

install: mixer.app
	mkdir -p $(DRIVE)/APPS/MIXER
	cp mixer.app $(DRIVE)/APPS/MIXER/MIXER.APP

clean:
	rm -f mixer.app

.PHONY: install clean
