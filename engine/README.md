# engine

`hatari/` is the source of the Hatari emulator (https://github.com/hatari/hatari,
commit 893432a4cf67d23fece2651b47ef2def7514aa6d, 23 December 2026), GNU GPL version 2 or later;
see `hatari/gpl.txt` and `hatari/doc/authors.txt`. Only the engine is here. Left out: the SDL,
Windows and macOS windows, the Python user interface, tests, tools, documentation, and
what Hatari has for WinUAE's JIT compiler.

Changed for SpriNTtoMac on 25 December 2026:

- `src/cpu/newcpu.c`, `src/includes/m68000.h`: `SprintHost_Speed`, a faster CPU without cycle emulation, or as fast
  as the Mac can; `m68k_run_sprint_jit()`
- `src/cpu/jit/`: the JIT for 64-bit ARM from ARAnyM, see the README.md there
- `src/cpu/memory.c`: with the JIT all memory is one piece of the Mac's address space, and the map for the JIT
- `src/cpu/newcpu.h`, `src/cpu/sysconfig.h`, `src/cpu/machdep/m68k.h`: `SPRINT_JIT`, the flags as in an ARM
- `src/debug/natfeats.c`: the native feature `SPRINTTOMAC` (see `../host/macvdi.c`); natfeats always on
- `src/retro/screen.c`: the host's own picture instead of VIDEL's
- `src/ikbd.c`: with `SPRINT_HOST` the keyboard waits until its last byte has been read
- `CMakeLists.txt`: no doc, tests, python-ui, share
- `src/main.c`: with `SPRINT_HOST` the settings of an installed Hatari are not read

`libretro/libretro.h` is the API header of libretro (MIT licence, see the file).
