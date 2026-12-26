# Stapley, for SpriNTtoMac.  Needs GCC for the Atari (m68k-atari-mint) and gemlib.
#   make install    to the drive, in C:\STAPLEY
CC      = m68k-atari-mint-gcc
CFLAGS  = -m68030 -m68881 -O2 -fomit-frame-pointer -ffast-math -fno-builtin -Wall
LIBM    = -lm
DRIVE   = ../../drive

stapley.app: stapley.c body.c tips.c stapley.h ../taskman/rxsdk.c ../sprgl/sprgl.c ../sprgl/sprgl.h ../demos/fpu.h
	$(CC) $(CFLAGS) -s -o $@ stapley.c body.c tips.c ../taskman/rxsdk.c ../sprgl/sprgl.c -lgem $(LIBM)

install: stapley.app
	mkdir -p $(DRIVE)/STAPLEY
	cp stapley.app $(DRIVE)/STAPLEY/STAPLEY.APP
	cp stapley.txt $(DRIVE)/STAPLEY/STAPLEY.TXT

clean:
	rm -f stapley.app

.PHONY: install clean
