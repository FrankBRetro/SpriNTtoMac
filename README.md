# SpriNTtoMac

SpriNT ("Sprint is Not TOS"), its AES and its desktop as a Mac program: a small Atari machine in
a window, with nothing of Atari's in it.

- ROM: EmuTOS (`rom/tos.img`, GPL v2 or later, built from https://github.com/FrankBRetro/faes)
- kernel: SpriNT (https://github.com/FrankBRetro/sprint)
- engine: Hatari's (`engine/`)

Copyright (C) 2026 Francis C Bullen. GNU GPL version 2 or later, see `COPYING`.

## Build and start (Mac)

Needs the Xcode command line tools and cmake (`brew install cmake`).

    sh build.sh
    sh run.sh

Drive C comes from `../sprint/drives/distro`, or from the folder in `SPRINT_C`. On Linux
`build.sh` makes only `build/headless`, the machine without a window, for tests.

## Where things are

- `host/` the machine behind the window: picture, sound, keys, mouse, its own thread
- `mac/` the window; the only part that knows about macOS
- `test/headless.c` runs steps (clicks, keys) and writes pictures
- `machine.cnf` which machine it is

## Keys

Option is Alternate; F11 Help, F12 Undo. Command belongs to the Mac: Command-M captures the
mouse for games, Command-1 and -2 set the size, Control-Command-F is full screen.

## Plan

1. it starts (here)
2. a Mac folder as a drive with long names, in the background; copy and paste
3. the VDI draws on the Mac's side: 16 and 32 bits, any size, Retina
4. Metal: a layer for each window, old programs scaled, draggable screens, a Mac window for each workspace
5. JIT compiler for Apple Silicon
6. networking
