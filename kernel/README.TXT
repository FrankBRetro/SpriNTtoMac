THE KERNEL OF SPRINTTOMAC

This is SpriNT for SpriNTtoMac only.  It was the same as the one in the repository
"sprint" (src/) until 27 December 2026.  From then on they go their own ways:

sprint/src   the ST, STE, TT and Falcon.  Small and quick; bugs are fixed there.
here         several processors (smp.c), the network (net.c), the sound of several
             programs at once (audio.c), as many processes as there is memory for,
             memory beyond 2 GB.  Needs a 68030.

WHAT MUST STAY THE SAME
Programs see one SpriNT: the numbers and arguments of the calls (sprint.h: SPR_...),
the version, struct plist, the cookie, 0x1f3 and what lies there.  A new call gets a
number that the other one does not use for anything else.  Test both with
sprint/tests/sprtest.ttp and with the tests of the AES.

A BUG IN ONE OF THEM
Look whether the other has it.  Most files are still nearly the same:
    diff -u ../../sprint/src/file.c file.c

AES and desktop have one source, in fAES: LAYERS=1 builds them for here.
system/make.sh builds all three and puts them where run.sh and build.sh take them.
