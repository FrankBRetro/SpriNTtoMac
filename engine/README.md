# engine

`hatari/` is the source of the Hatari emulator (https://github.com/hatari/hatari,
commit 893432a4cf67d23fece2651b47ef2def7514aa6d, 23 December 2026), GNU GPL version 2 or later;
see `hatari/gpl.txt` and `hatari/doc/authors.txt`. Only the engine is here. Left out: the SDL,
Windows and macOS windows, the Python user interface, tests, tools, documentation, and for now
the JIT compiler.

Changed for SpriNTtoMac on 25 December 2026:

- `CMakeLists.txt`: no doc, tests, python-ui, share
- `src/main.c`: with `SPRINT_HOST` the settings of an installed Hatari are not read

`libretro/libretro.h` is the API header of libretro (MIT licence, see the file).
