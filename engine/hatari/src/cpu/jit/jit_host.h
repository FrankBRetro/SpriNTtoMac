/*
 * jit_host.h - what the JIT for 64-bit ARM needs from our engine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The JIT itself is ARAnyM's (src/uae_cpu/compiler/arm64), see README.md. This
 * takes the place of ARAnyM's aranym_arm64.h.
 */
#ifndef JIT_HOST_H
#define JIT_HOST_H

#include <string>
#include <cassert>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <unistd.h>
#include <sys/mman.h>
#if defined(__APPLE__)
#include <pthread.h>
#include <libkern/OSCacheControl.h>
#endif

extern "C"
{
#include "main.h"
#include "sysconfig.h"
#include "sysdeps.h"
#include "options_cpu.h"
#include "memory.h"
#include "readcpu.h"
#include "newcpu.h"
#include "jit_engine.h"
}

/* as ARAnyM builds the JIT, not as an Amiga emulator does */
#undef UAE
#undef NOFLAGS_SUPPORT_GENCOMP
#undef USE_JIT_FPU
#define ARANYM_ARM64 1
#ifndef CPU_AARCH64
#define CPU_AARCH64 1
#endif
#define AMIBERRY 1              /* the way that exceptions leave compiled code */

typedef uae_u8 uint8;
typedef uae_u32 uint32;
typedef uint64_t uintptr;
typedef int64_t intptr;

#define ROMBaseHost (jit_natmem + 0xe00000)
#define ROMSize 0x100000

#define NATMEM_OFFSET jit_natmem
#define jit_n_addr_unsafe 0
#define jit_n_addr_bank_unsafe 0
#define special_mem jit_special_mem
extern int jit_special_mem;     /* always 0: compiled code looks for itself */
#ifndef S_READ
#define S_READ 1
#define S_WRITE 2
#define S_N_ADDR 4
#endif
#define canbang jit_canbang

/* the settings by the names that the JIT knows */
struct jit_prefs
{
	int cpu_model, cachesize;
	bool comp_constjump, comp_hardflush, compfpu, compnf;
	int comptrustbyte, comptrustword, comptrustlong, comptrustnaddr;
	bool address_space_24, cpu_compatible, cputester;
	int uaeboard;
};
extern struct jit_prefs jit_currprefs;
#define currprefs jit_currprefs
#define changed_prefs jit_currprefs

#define countdown jit_countdown
#define do_extra_cycles(cycles) do {} while (0)
#undef write_log
#define write_log jit_write_log
void jit_write_log(const char *format, ...);
#undef _T
#define _T(text) text

#define regs_nzcv cznv
#define nzcv cznv

struct comptbl
{
	uae_u32 (*handler)(uae_u32);
	uae_u32 opcode;
	uae_u32 specific;
};
typedef uae_u32 compop_func(uae_u32);
#define COMP_OPCODE_ISJUMP      0x0001
#define COMP_OPCODE_LONG_OPCODE 0x0002
#define COMP_OPCODE_CMOV        0x0004
#define COMP_OPCODE_ISADDX      0x0008
#define COMP_OPCODE_ISCJUMP     0x0010
#define COMP_OPCODE_USES_FPU    0x0020

/* an instruction that is not compiled */
void jit_interpret(uae_u32 opcode);

static inline uae_u32 uae_bswap_32(uae_u32 v) { return __builtin_bswap32(v); }
static inline uae_u16 uae_bswap_16(uae_u16 v) { return __builtin_bswap16(v); }

/* memory for the code and for the lists */
#define VM_MAP_DEFAULT 1
#define VM_MAP_32BIT 2
#define VM_MAP_FAILED MAP_FAILED
void *jit_code_memory(size_t size);
static inline void *vm_acquire_code(size_t size, int = 0) { return jit_code_memory(size); }
static inline void *jit_data_memory(size_t size)
{
	return mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
}
#define vm_acquire(size, options) jit_data_memory(size)
static inline void vm_release(void *p, size_t size) { munmap(p, size); }
static inline size_t uae_vm_page_size() { return getpagesize(); }
static inline void uae_vm_jit_write_protect(bool on)
{
#if defined(__APPLE__)
	pthread_jit_write_protect_np(on);
#else
	(void)on;
#endif
}

#endif
