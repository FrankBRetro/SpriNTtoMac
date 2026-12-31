# The tour, for SpriNTtoMac.  Needs GCC for the Atari (m68k-atari-mint) and gemlib.
#   make install    to the drive, in C:\TOUR
CC      = m68k-atari-mint-gcc
CFLAGS  = -m68030 -O2 -fomit-frame-pointer -Wall
DRIVE   = ../../drive

tour.prg: tour.c
	$(CC) $(CFLAGS) -s -o $@ tour.c -lgem

install: tour.prg
	mkdir -p $(DRIVE)/TOUR
	cp tour.prg $(DRIVE)/TOUR/TOUR.PRG
	cp TOUR.REX *.RTF *.CSV *.ICS *.VCF *.WAV *.TXT *.XM $(DRIVE)/TOUR/

clean:
	rm -f tour.prg

.PHONY: install clean
