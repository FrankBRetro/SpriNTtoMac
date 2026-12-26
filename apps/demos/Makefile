# The demos of SpriNTtoMac.  Needs GCC for the Atari (m68k-atari-mint) and gemlib.
#   make            all of them
#   make install    to the drive, in C:\DEMOS
CC      = m68k-atari-mint-gcc
CFLAGS  = -m68030 -m68881 -O2 -fomit-frame-pointer -ffast-math -fno-builtin -Wall
LIBM    = -lm
DRIVE   = ../../drive
GL      = teapots.app flight.app planet.app galaxy.app
ALL     = teapot.app shapes.app plasma.app fire.app water.app lines.app $(GL)
SPRGL   = ../sprgl/sprgl.c gltools.c soft3d.c
HEADS   = demo.h fpu.h soft3d.h pot.h gltools.h ../sprgl/sprgl.h ../sprgl/sprglop.h

all: $(ALL)

teapot.app teapots.app: %.app: %.c demo.c pot.c $(SPRGL) $(HEADS)
	$(CC) $(CFLAGS) -s -o $@ $*.c demo.c pot.c $(SPRGL) -lgem $(LIBM)

shapes.app flight.app planet.app galaxy.app: %.app: %.c demo.c $(SPRGL) $(HEADS)
	$(CC) $(CFLAGS) -s -o $@ $*.c demo.c $(SPRGL) -lgem $(LIBM)

plasma.app fire.app water.app lines.app: %.app: %.c demo.c $(HEADS)
	$(CC) $(CFLAGS) -s -o $@ $*.c demo.c -lgem

install: all
	mkdir -p $(DRIVE)/DEMOS
	for i in $(ALL); do cp $$i $(DRIVE)/DEMOS/`echo $$i | tr a-z A-Z`; done

clean:
	rm -f $(ALL)

.PHONY: all install clean
