# For SpriNTtoDOS: programs with native images

SpriNTtoMac has programs for the computer's own processor since 2 January 2027 (doc/NATIVE-PROGRAMS.txt). Francis would
like the same kind of file for SpriNTtoDOS. This is the format and what could be shared; the rest is yours to decide.

- The labels are `system << 8 | processor`, see `native/mail.h`. Used: system 1 macOS, 2 Linux; processor 1 ARM64, 2 x86-64.
  Yours, settled on 2 January 2027: system 3 DOS, processor 3 x86 with 32 bits: `0x303`, and `0x302` with 64 bits. `pack` takes
  them in front of the image's name, `0x303:FILE`, as it cannot tell your ELF files from Linux's.
- Fat files: the file is the whole 68k program, and the stub (label 0) and the images are behind its relocation data, where the
  loader of a real Atari does not look: see `native/mail.h` and `native/tools/pack.c`. The ST's packages are made without them.
- The library (`native/lib`, `native/include`, MIT licence) has gemlib's names. Its transport is in `nv_send()` and below; where
  GEM can be called directly, only that part is needed.
- `ps -i` and the TaskMan made with SpIDE show what a process reads, writes and waits for, from `U:\KERN\<pid>\IO`. Its lines are in
  doc/NATIVE-PROGRAMS.txt; the counting is in kernel/file.c, net.c and sched.c (`count_up()`), a few instructions for each call.
  Without the file both programs show a dash, so it can wait. `Cpu:` is free text of at most seven letters: `x86-32` for yours.
- SpIDE's projects as native programs: `native/spide/build.sh` with spasm's `lib` (it compiles for 64 bits; `big.h` is for numbers
  in the system's memory and in files). Our ATARI.PRG, Hatari as a program of SpriNT, is made this way: `apps/atari/native`.
- 68k programs: `doc/68K-CONTRACT.md` is what both systems promise them: processor, memory, protection, calls, tests. Please change it there, and tell us.
