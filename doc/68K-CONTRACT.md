# 68k programs on SpriNTtoMac and SpriNTtoDOS: what both promise

Proposed on 2 January 2027, for the two projects together. A program for the 68030 must not be able to tell which of the two it
runs on, other than by asking for the name. Where this text and the code differ, it is a fault of one of them; whoever changes a rule
changes it here first and tells the other. Open points are at the end.

The two are built the other way round, and that is fine:

| | SpriNTtoMac | SpriNTtoDOS |
|---|---|---|
| Kernel, AES, VDI | for the 68030, in the machine's memory; the VDI draws natively | native, for the PC's processor |
| 68k programs | call them with a trap, in the same machine | their traps go **out**, to native code |
| Native programs | their calls go **in**, through a mailbox (`native/mail.h`) | call the system directly |

So the contract is what stands between a 68k program and the system: traps, structures in memory, signals. Nothing below it is shared
of necessity, and much of it can be.

## 1. Which version of a program runs

1. A fat file (`native/mail.h`): the version for this computer, if there is one and the user allows it. Else the 68k one.
2. Labels are `system << 8 | processor`: `0x101` macOS ARM64, `0x102` macOS x86-64, `0x201` and `0x202` Linux, `0x302` DOS with 64 bits,
   `0x303` DOS with 32. A PC that can do 64 bits tries `0x302` first, then `0x303`.
3. `SPRINT_CPU=68030` or `SPRINT_CPU=native` in the environment asks for one of them, for tests. The list of programs says nothing of it.
4. Programs for the ST, TT and Falcon alone are never fat.

## 2. The processor

- A 68030 at the user's level, with a 68882. `_CPU` is 30, `_FPU` says so, addresses have 32 bits. Nothing of the 68030's own MMU.
- The FPU may calculate with 64 bits; `FMOVE.X` and `FSAVE` have their 80 bits in memory.
- Supervisor mode works (`Super`, `Supexec`): it is the program's own affair, see 4.
- Code that a program writes or loads itself runs after the cache has been cleared as on a 68030 (`CACR`, `CPUSH`, `Ssystem(S_FLUSHCACHE)`).

## 3. The memory

- **One address space for all 68k programs.** GEM passes addresses from one to another, and so do STREX, the clipboard and AV. One 32-bit
  process of the PC with all of them in it is right for that; what protects them from each other is section 4, not processes.
- ST RAM from 0, fast RAM from `0x01000000`. The first 2 KB have the system variables that programs read with `Supexec()`: at least `0x420` to `0x5b4`, with
  `_sysbase`, `_hz_200` (which counts), `phystop`, `ramtop` and `_p_cookies` right.
- **There is one such page for all 68k programs**, with one cookie jar. A cookie or a vector that one program sets is there for the others.
- Cookies, as SpriNTtoMac has them today: `_CPU` 30, `_FPU` 0x00060000, `_MCH` 0x00030000, `_VDO` 0x00030000, `_SND` 0x1f, `_SWI` 0xbf,
  `_AKP`, `_IDT` by country, `_FLK` 0, `MiNT` 0x0108, `SprT` 0x0100, `SprA` 2 where there is `U:\DEV\AUDIO`. Those of its EmuTOS and its hard disk
  (`_FRB`, `_FDC`, `XHDI`, `SCSI`, `__NF`) are not promised.
- **Vectors** (`Setexc`, or written in supervisor mode) count for all 68k programs, from the next call on. When a program ends while one still
  goes into its memory, the kernel puts back what was there before; not after `Ptermres()`. What others have changed since stays.
- The screen: `Logbase()` is an address that can be read, highest byte first, with 32 planes `0x00RRGGBB`. Who wants to write there gets a
  workspace like an ST's, see 6.
- All numbers in memory have their highest byte first. Native code never stores a pointer of its own there, only 32-bit addresses of this space.

## 4. Memory protection

The rules are those of MultiTOS, with the same names and numbers, and the same as in SpriNT's plan for the Falcon and TT
(`sprint/doc/MEMORY-PROTECTION.txt`):

| Memory | By another program |
|---|---|
| private (`Mxalloc` bits 4 to 6: 1, or none and the program's flags say private) | neither |
| global (2) | read and write |
| super (3) | only in supervisor mode |
| readable (4) | read |

- **Its own** is: what it was given, its code, data and stack; the parent's after `Pvfork()`, until it starts something; that of the process
  it was made from with `Pexec(4)` and `(104)`, or whose code it runs.
- **Never** allowed in user mode: free memory, and the kernel's. The first 2 KB are for
  supervisor mode only, as on every Atari.
- In supervisor mode all is allowed, as on MultiTOS.
- A page has at most 8 KB. What `Mxalloc()` gives begins at a page if it is private, so that neighbours are really apart.
- A wrong access is a bus error at that instruction: signal 10 (SIGBUS). The program's own
  handler is called; without one it ends, and the others go on. The message names the program, the address and the counter.
- **System calls check, too**: an address that the program may not use gives an error, MiNT's `EFAULT`,
  and is no reason to end it. Nobody gets round the protection by letting the system write.
- The setting (`memprot=` in SpriNTtoMac, `MEMPROT=` in `SPRINT.CNF`) has three values: `off`; `log`, which writes one line for each instruction that would be a fault, and lets
  it go on; `on`. At first `log` is for us and `off` is what users get. `on` becomes the rule after the same list of programs has run with
  both systems without a wrong alarm. A single program can be let off in the launcher's dialog.
- `kernel/tests/protest.c` has one line for each rule, with what is expected. Both systems have to agree with it.

Native programs are other processes: the computer's own protection keeps them apart. On the Mac they can read the whole 68k memory and write
only into their own pieces of it.

## 5. The calls

- Everything through traps 1, 2, 13 and 14, with registers as TOS and MiNT leave them (d0 the result, d1, d2, a0 to a2 may change).
- **Who converts:** the system, at the trap. A native AES or VDI gets its arrays in its own order of bytes, and writes back what it changed.
  A list of which call has what in `addrin` is in `native/spide/gem64.c`, `kind_of()`: message, text, tree, path, rectangle list. It is
  there for the way in; the way out needs the same list, and we should have only one.
- Object trees: read for each call, `ob_state`, the place and the size written back, and editable texts. A tree that `menu_bar()` has stays
  the program's: the AES looks at it again whenever it draws.
- What the system keeps after a call (titles, the menu, a desktop's tree, a mouse pointer's form, `v_opnbm` bitmaps) is an address in this space,
  not a copy, if a program may change it later.
- `USERDEF` and `evnt` routines are called back in the 68k program, in user mode, on its own stack.
- `MFDB`: address 0 is the screen. Pictures are as the screen has them, highest byte first, also for native programs.
- Path names, drives, `U:\PROC`, `U:\KERN`, signals, `Pexec` modes and error numbers are the kernel's, which is the same source for both.

## 6. Programs that use the hardware

- Only GEM and TOS: they run side by side with the others.
- They write to the screen's memory or set its base: a workspace with an ST's screen (320 x 200 x 16, 640 x 200 x 4, 640 x 400 x 2), shown
  as large as fits or in a window (`SMALL-SCREENS.txt`). The workspace is theirs while they run.
- They take over interrupts, the video or the sound chip: promised only in `ATARI.PRG`, Hatari as a program of its own. On the Mac some run in
  a small workspace, too, because there the machine below is Hatari's; that is not part of this contract.

## 7. What one sees of them

TaskMan, `ps` and Pulse show 68k programs like all others. `U:\KERN\<pid>\IO` has `Cpu: 68030` for them and `x86-32` or `x86-64` for native
ones. Times are those that the program used, with what the JIT needs for it.

## 8. Tests that both run

`SPRTEST`, `PROTEST.TOS`, `NVTEST` for native programs, the JIT's comparison with the interpreter (`test/jit`), and a list of about 30 old
programs. Those stay on Francis's machines and are in no repository; only the results are, as `name: runs / faults / does not run`.

## Open

1. Pages: 8 KB on the Mac (the JIT's map), 4 KB or a map like ours on a PC. The program only notices where `Mxalloc()` begins: proposed 8 KB for both.
2. One list of the calls (section 5), as data in a file of its own that both build with. SpriNTtoMac makes it, as it has most of it.
3. Accessories for the 68030 on SpriNTtoDOS: each a process with its own `kin` (section 4), or all in one?
