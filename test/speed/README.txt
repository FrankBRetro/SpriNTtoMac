How long single calls take, and whether the VDI still draws the same (2 January 2027)

VTIME   each kind of VDI call, in a window of its own: C:\VTIME.TXT
ATIME   the same for the AES: C:\ATIME.TXT
LINES   400 lines, curves and shapes by chance, always the same ones: take a picture with the old ROM and with the new one
        (test/headless.c, step s) and compare them.  Look at the picture, too: two that both lack something are also alike
m68k-atari-mint-gcc -O2 vtime.c -o VTIME.PRG -lgem

What came out of it, with the interpreter on a PC (with the JIT on a Mac all of it is faster):
- the VDI is 10 to 20 % of a processor that is itself only 7 % busy while EdWord or FSheet scroll all the time.  So not all of it is
  native, only what took long: a polyline is one call now (MV_LINES in host/macvdi.c), also as the outline of filled shapes and curves
       128 points           341 -> 74 us         rounded box          51 -> 8 us
       circle               121 -> 50            arc                 103 -> 37
- each call of the AES made two calls of the kernel to lock and unlock it.  The kernel on the ST tells the AES where its lock is (0x1ff), and
  this one now does, too: graf_mkstate() 16.7 -> 5.9 us, wind_get() 19.5 -> 6.9, evnt_timer(0) 11.1 -> 3.7
- what is left in objc_draw() and windows is many small steps, none of them large
Not touched: bold and large letters of the system font (4 to 6 us for each letter), copying what one sees of several windows (0.7 ms)
