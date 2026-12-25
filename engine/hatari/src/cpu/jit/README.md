# The JIT for 64-bit ARM

From ARAnyM (https://github.com/aranym/aranym, `src/uae_cpu/compiler/arm64`, commit c0c6372 of 25 December 2026),
which has it from Amiberry (commit 2cff105). GPL version 2 or later, `aarch64.h` MIT; see the notices in the files.

Ours, GPL version 2 or later:

- `jit_host.h`, `jit_host.cpp` what the JIT needs from the engine (in place of ARAnyM's `aranym_arm64.*`)
- `jit_engine.h` what the engine needs from the JIT
- `jit_slow.h` memory that compiled code may not touch itself
- `jit_trap_policy.h` which instructions are left to the interpreter

Changed in ARAnyM's files, look for SpriNTtoMac:

- `compemu_midfunc_arm64_2.cpp` every access looks at the map of the memory; BFINS and EXT.W corrected
- `compemu_support_arm.cpp`, `codegen_arm64.cpp`, `compemu_arm.h` the hooks for that, and our headers
- `compemu_arm.cpp` MOVEM register by register

`build.sh` compiles it on a 64-bit ARM only. Elsewhere the engine is as before.
