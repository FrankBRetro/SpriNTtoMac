# SHAPES.APP, the example for sprshape.h.  Needs GCC for the Atari (m68k-atari-mint) and gemlib.
CC = m68k-atari-mint-gcc
CFLAGS = -m68030 -O2 -fomit-frame-pointer -Wall

shapes.app: example.c sprshape.c sprshape.h
	$(CC) $(CFLAGS) -s -o $@ example.c sprshape.c -lgem

clean:
	rm -f shapes.app
