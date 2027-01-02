# The SpriNT kernel of SpriNTtoMac
# Copyright (C) 2026 Francis C Bullen
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
#
# Build with the MiNT cross toolchain:
#     make            -> sprint.prg
#     make install    -> ../system/AUTO/SPRINT.PRG, which run.sh and build.sh put on drive C
#     make tests      -> tests/*.tos
#
# This is a fork of the kernel in the repository "sprint" (src/), which is for the ST, STE,
# TT and Falcon.  See README.TXT here.

CROSS   ?= m68k-atari-mint-
CC      := $(CROSS)gcc
STRIP   := $(CROSS)strip

KCFLAGS := -m68030 -O2 -fomit-frame-pointer -ffreestanding -fno-builtin \
           -fno-strict-aliasing -Wall -Wno-unused-parameter
KASM    := start entry switch romtrap xcall
KC      := clock main proc sched lock exec signal mem kmalloc file pipe con \
           dos bios cnf cookie mmu rom util kprintf procfs kernfs xfs shm smp net native audio
KOBJS   := $(addsuffix .o,$(KASM) fpu $(KC))

sprint.prg: $(KOBJS)
	$(CC) -m68000 -nostdlib -nostartfiles -o $@ $(KOBJS) -lgcc
	$(STRIP) $@

%.o: %.S asm.h
	$(CC) $(KCFLAGS) -c $< -o $@

%.o: %.c sprint.h shared.h types.h mintfs.h spraudio.h
	$(CC) $(KCFLAGS) -c $< -o $@

install: sprint.prg
	mkdir -p ../system/AUTO
	cp sprint.prg ../system/AUTO/SPRINT.PRG

tests: tests/smptest.tos tests/filtest.tos tests/nettest.tos tests/audtest.tos tests/ringtest.tos tests/thrsmp.tos

tests/smptest.tos: tests/smptest.c
	$(CC) -m68030 -m68881 -O2 -Wall -s -o $@ $<

SPRTHRD := ../../sprint/include
tests/thrsmp.tos: tests/thrsmp.c
	$(CC) -m68030 -O2 -Wall -s -I$(SPRTHRD) -o $@ $< $(SPRTHRD)/sprthrd.c $(SPRTHRD)/sprthrd.S

tests/%.tos: tests/%.c spraudio.h
	$(CC) -m68000 -O2 -Wall -s -I. -o $@ $<

clean:
	rm -f *.o sprint.prg tests/*.tos

.PHONY: install tests clean
