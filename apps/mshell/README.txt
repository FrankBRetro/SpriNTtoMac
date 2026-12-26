MSHELL FOR SPRINTTOMAC
======================

with-sprint.patch adds the see-through window to MShell (src/term/mshell.c of
github.com/FrankBRetro/mshell, made for c700b5f).  Without the define the
program stays the same, byte for byte.

    git apply with-sprint.patch
    make OUT=/path/to/distro/APPS/MSHELL CFLAGS="-Os -fomit-frame-pointer -Wall -DWITH_SPRINT"

Only MSHELL.PRG differs.  On another AES the menu entry stays grey.
