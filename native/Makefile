# The stub of the native programs, for the 68030: needs the MiNT cross toolchain.  stub.prg is in the
# repository, so that programs can be made without it (ncc.sh).
# SpriNT. Copyright (C) 2027 Francis C Bullen.  SPDX-License-Identifier: MIT
CROSS ?= m68k-atari-mint-

stub.prg: stub.c mail.h
	$(CROSS)gcc -m68000 -Os -fomit-frame-pointer -ffreestanding -fno-builtin -fno-strict-aliasing \
	  -fno-zero-initialized-in-bss -fno-toplevel-reorder -fno-tree-loop-distribute-patterns -Wall \
	  -nostdlib -nostartfiles -Wl,-e,_start -s -o $@ stub.c
