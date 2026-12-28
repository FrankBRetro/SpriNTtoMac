# Dasher, for SpriNTtoMac.  Needs GCC for the Atari (m68k-atari-mint) and gemlib.
#   make install    to the drive, in C:\APPS\DASHER
CC      = m68k-atari-mint-gcc
CFLAGS  = -m68030 -O2 -fomit-frame-pointer -Wall
DRIVE   = ../../drive

dasher.app: dasher.c ../sprshape/sprshape.c ../sprshape/sprshape.h
	$(CC) $(CFLAGS) -s -o $@ dasher.c ../sprshape/sprshape.c -lgem

install: dasher.app
	mkdir -p $(DRIVE)/APPS/DASHER
	cp dasher.app $(DRIVE)/APPS/DASHER/DASHER.APP

clean:
	rm -f dasher.app

.PHONY: install clean
