# For SpriNTtoDOS: programs with native images

SpriNTtoMac has programs for the computer's own processor since 2 January 2027 (doc/NATIVE-PROGRAMS.txt). Francis would
like the same kind of file for SpriNTtoDOS. This is the format and what could be shared; the rest is yours to decide.

- The labels are `system << 8 | processor`, see `native/mail.h`. Used: system 1 macOS, 2 Linux; processor 1 ARM64, 2 x86-64.
  Proposed for you: system 3 DOS, processor 3 x86 with 32 bits. Please say so if you take others, so that no number is used twice.
- Fat files: the file is the whole 68k program, and the stub (label 0) and the images are behind its relocation data, where the
  loader of a real Atari does not look: see `native/mail.h` and `native/tools/pack.c`. The ST's packages are made without them.
- The library (`native/lib`, `native/include`, MIT licence) has gemlib's names. Its transport is in `nv_send()` and below; where
  GEM can be called directly, only that part is needed.
- `ps -i` and the TaskMan made with SpIDE show what a process reads, writes and waits for, from `U:\KERN\<pid>\IO`. Its lines are in
  doc/NATIVE-PROGRAMS.txt; the counting is in kernel/file.c, net.c and sched.c (`count_up()`), a few instructions for each call.
  Without the file both programs show a dash, so it can wait. `Cpu:` is free text of at most seven letters: `x86-32` for yours.
