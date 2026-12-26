TASKMAN, FOR SEVERAL PROCESSORS

The task manager of https://github.com/FrankBRetro/taskman (MIT licence, see LICENSE), as a
component of SpriNTtoMac: a graph and a bar for each processor, from U:\KERN\cpus of SpriNT.
On a machine without that file it is the same as the original.

It was taken from c3cb07e there; only taskman.c is changed. taskman.app is ready to run.
To build it, with the MiNT cross compiler, MiNTLib and gemlib:
   m68k-atari-mint-gcc -Os -fomit-frame-pointer -m68000 -Wall -o taskman.app taskman.c rxsdk.c -lgem
   m68k-atari-mint-strip taskman.app
