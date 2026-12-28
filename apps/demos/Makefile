# The demos of SpriNTtoMac.  Needs GCC for the Atari (m68k-atari-mint) and gemlib.
#   make            all of them
#   make install    to the drive, in C:\DEMOS
CC      = m68k-atari-mint-gcc
CFLAGS  = -m68030 -m68881 -O2 -fomit-frame-pointer -ffast-math -fno-builtin -Wall -I../threads
LIBM    = -lm
DRIVE   = ../../drive
GL      = teapots.app flight.app planet.app galaxy.app scenes.app procs.app
ALL     = teapot.app shapes.app plasma.app fire.app water.app lines.app loupe.app $(GL)
THREADS = crew.c ../threads/sprthrd.c ../threads/sprthrd.S
SPRGL   = ../sprgl/sprgl.c gltools.c soft3d.c $(THREADS)
HEADS   = demo.h fpu.h soft3d.h crew.h pot.h gltools.h ../sprgl/sprgl.h ../sprgl/sprglop.h

all: $(ALL)

teapot.app teapots.app: %.app: %.c demo.c pot.c $(SPRGL) $(HEADS)
	$(CC) $(CFLAGS) -s -o $@ $*.c demo.c pot.c $(SPRGL) -lgem $(LIBM)

shapes.app flight.app planet.app galaxy.app scenes.app procs.app: %.app: %.c demo.c $(SPRGL) $(HEADS)
	$(CC) $(CFLAGS) -s -o $@ $*.c demo.c $(SPRGL) -lgem $(LIBM)

plasma.app fire.app water.app lines.app: %.app: %.c demo.c $(HEADS)
	$(CC) $(CFLAGS) -s -o $@ $*.c demo.c -lgem

loupe.app: loupe.c
	$(CC) -m68030 -O2 -fomit-frame-pointer -Wall -s -o $@ loupe.c -lgem

install: all
	mkdir -p $(DRIVE)/DEMOS
	for i in $(ALL); do cp $$i $(DRIVE)/DEMOS/`echo $$i | tr a-z A-Z`; done

clean:
	rm -f $(ALL)

.PHONY: all install clean
