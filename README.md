# SpriNTtoMac

SpriNT ("Sprint is Not TOS"), its AES and its desktop as a Mac program: a small Atari machine in
a window, with nothing of Atari's in it.

- ROM: EmuTOS (`rom/tos.img`, GPL v2 or later, built from https://github.com/FrankBRetro/faes)
- kernel: SpriNT for several processors (`kernel/`), a fork of https://github.com/FrankBRetro/sprint
- engine: Hatari's (`engine/`)

New parts: Copyright (C) 2026 Francis C Bullen. The whole: GNU GPL version 2 or later, see `COPYING`.

## Based on the work of others

- **Hatari**, by Thomas Huth, Nicolas Pomarède and the Hatari team: the machine (https://www.hatari-emu.org/)
- **WinUAE and UAE**, by Toni Wilen and Bernd Schmidt: the processor, in Hatari
- **ARAnyM**, by the ARAnyM team and TomB: the JIT (https://aranym.github.io/)
- **EmuTOS**, by the EmuTOS development team, from GEM by Digital Research, Caldera and Lineo: the ROM and VDI, and
  what our AES and desktop are made from (https://emutos.sourceforge.io/)
- SoftFloat by John Hauser, libretro.h by the RetroArch team, stb_image by Sean Barrett, DejaVu Sans Mono

Their code keeps their copyright and licences.

This is a separate project. The people named here did not make it, have not approved it, and are
not to blame for its faults: please report problems at https://github.com/FrankBRetro/SpriNTtoMac/issues
and not to them.

The new code was written with an AI model, Anthropic's Claude, directed and tested by Francis C Bullen.

## Build and start (Mac)

Needs the Xcode command line tools and cmake (`brew install cmake`).

    sh build.sh
    sh run.sh

`sh run-test.sh` starts it on a drive of its own for tests, the folder `drive-test`, which it makes the first time. Your own drive is not
touched, and both can run at the same time; `-new` begins again, `-copy APPS/DOZE` takes something along from your own.

The program and its drive C are two things. `build.sh` makes the app, with a drive C in it that a new user begins with, and
`build/SpriNT Drive.zip`, the drive alone. `package.sh` makes what others get: the app without a drive, that zip, and a page that says where they
go. The user's own drive is the folder `SpriNT Drive` in Documents; `mac/drive.c` brings it up to
date and leaves alone what the user has made or changed (`sh test/drivetest.sh`). What goes in is decided by `tools/mkdist.py` of sprint, or is all
of the folder in `SPRINT_C`. On Linux
`build.sh` makes only `build/headless`, the machine without a window, for tests.

## Where things are

- `host/` the machine behind the window: picture, sound, keys, mouse, its own thread
- `host/macvdi.c` the 16 and 32-bit screen, and the drawing for the VDI in our EmuTOS
- `mac/` the window; the only part that knows about macOS
- `test/headless.c` runs steps (clicks, keys) and writes pictures
- `kernel/` SpriNT; `system/` the files of drive C that belong to it; `apps/` demos, tour, mixer, MIDI player, Stapley
- `machine.cnf` which machine it is: screen, fast RAM, speed of the processor

## Keys

Option is Alternate; F11 Help, F12 Undo. Command belongs to the Mac: Command-M captures the
mouse for games, Command-1 and -2 set the size, Control-Command-F is full screen.

## Speed

With `speed=0` in `machine.cnf` the processor is as fast as the Mac can make it, and only the clock,
the picture and the sound keep an Atari's time. When nothing runs, SpriNT stops the processor and the
Mac's sleeps too. A JIT compiles the 68030's programs for Apple Silicon, see `doc/JIT.txt`. `speed=1` to `64` is so many times 32 MHz, for programs that need a steady speed.

## Screen

The menu Machine > Screen has the sizes, with 16 or 32 bits; it counts from the next start. A new
workspace can have one of the Falcon's or the ST's own resolutions, for older programs.

EmuTOS's VDI works out what to draw, and the Mac's processor draws it (`tests/vdidraw` in fAES
draws the same with both, to compare). `screen=1024x768x-16` in `machine.cnf` lets EmuTOS draw.

## Version 1.0 "Tyndrum"

Windows as layers, drawn by the Mac's GPU; workspaces; themes; several 68030s; sound, MIDI, network
and clipboard of the Mac; a Hatari in a window for what needs a real ST.  The manual is
`doc/manual/SpriNTtoMac.pdf`, and `C:\TOUR\TOUR.PRG` shows it all by itself.

Next: memory protection (`doc/FPU-AND-PROTECTION.txt`), finer locks in the kernel
(`doc/LOCKS.txt`), other computers than the Mac (`doc/PORTS.txt`).
