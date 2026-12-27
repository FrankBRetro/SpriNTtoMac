/*
 * jit_host.cpp - the JIT for 64-bit ARM in our engine
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "jit_host.h"

#if defined(SPRINT_JIT)

#include "comptbl_arm.h"
#include "compemu_arm.h"

uae_u8 *jit_natmem, *jit_readable, *jit_writable;
int jit_countdown, jit_special_mem;
bool jit_on;
struct jit_prefs jit_currprefs;

static void flush_icache_none(int);
void (*flush_icache)(int) = flush_icache_none;

void jit_write_log(const char *format, ...)
{
	static const bool wanted = getenv("SPRINT_JIT_LOG") != NULL;
	va_list args;

	if (!wanted)
		return;
	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);
}

void jit_abort(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	fprintf(stderr, "JIT: ");
	vfprintf(stderr, format, args);
	fputc('\n', stderr);
	va_end(args);
	abort();
}

void *jit_code_memory(size_t size)
{
	int flags = MAP_PRIVATE | MAP_ANONYMOUS;

#if defined(__APPLE__)
	flags |= MAP_JIT;
#endif
	return mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC, flags, -1, 0);
}

extern "C" uae_u8 *jit_memory(uae_u8 *base)
{
	if (jit_natmem)
		return jit_natmem;
	jit_natmem = base;
	jit_readable = (uae_u8 *)calloc(65536, 1);
	jit_writable = (uae_u8 *)calloc(65536, 1);
	return jit_natmem;
}

extern "C" void jit_map(uaecptr addr, bool readable, bool writable)
{
	if (!jit_readable)
		return;
	jit_readable[addr >> 16] = readable;
	jit_writable[addr >> 16] = writable;
}

#include "compemu_support_arm.cpp"

/* one instruction by the interpreter, called from compiled code */
void jit_interpret(uae_u32 opcode)
{
	regs.opcode = opcode;
	regs.instruction_pc = m68k_getpc();
	cpufunctbl[opcode](opcode);
}

/* the clock and the interrupts are looked at in m68k_run_jit() */
void do_nothing(void)
{
}

void execute_exception(uae_u32)
{
	uae_u32 nr = regs.jit_exception;

	regs.jit_exception = 0;
	if (nr)
		Exception_cpu(nr);
}

/* does the program counter point to memory at all? */
static inline bool pc_is_wild(void)
{
	uaecptr pc = m68k_getpc();

	return (pc & 1) || !jit_readable[pc >> 16];
}

/* the interpreter fetches from there, and finds out what is wrong with it */
static void run_wild(void)
{
	uaecptr pc = m68k_getpc();

	m68k_setpc(pc);
	jit_countdown = 0;
	if (pc & 1)
	{
		Exception_cpu(3);
		return;
	}
	regs.opcode = get_word(pc);     /* a bus error does not come back */
	jit_interpret(regs.opcode);
}

void exec_nostats(void)
{
	if (pc_is_wild())
	{
		run_wild();
		return;
	}
	for (;;)
	{
		uae_u32 opcode = do_get_mem_word((uae_u16 *)regs.pc_p);

		jit_interpret(opcode);
		jit_countdown--;
		if (end_block(opcode) || regs.spcflags)
			return;
	}
}

void execute_normal(void)
{
	static cpu_history history[MAXRUN];
	uae_u8 *next;
	int n = 0;

	if (check_for_cache_miss())
		return;
	if (pc_is_wild())
	{
		run_wild();
		return;
	}
	/* the lists of blocks go by the address in our memory */
	m68k_setpc(m68k_getpc());
	start_pc_p = regs.pc_oldp;
	start_pc = regs.pc;
	for (;;)
	{
		uae_u32 opcode = do_get_mem_word((uae_u16 *)regs.pc_p);

		history[n].location = (uae_u16 *)regs.pc_p;
		history[n++].specmem = 0;
		next = regs.pc_p;
		jit_interpret(opcode);
		jit_countdown--;
		if (regs.spcflags & SPCFLAG_END_COMPILE)
		{
			/* an exception or the like: what came before it is still a block */
			if (!end_block(opcode) && --n == 0)
				return;
		}
		if (end_block(opcode) || regs.spcflags || n >= MAXRUN || regs.pc_p < next)
		{
			compile_block(history, n, n);
			return;
		}
	}
}

extern "C" void jit_init(void)
{
	const char *mb = getenv("SPRINT_JIT_CACHE");

	jit_currprefs.cpu_model = 68030;
	jit_currprefs.cachesize = (mb ? atoi(mb) : 32) * 1024;
	jit_currprefs.compnf = true;
	jit_currprefs.comp_hardflush = false;
	if (jit_on && jit_natmem)
	{
		static bool built;

		if (!built)
		{
			build_comp();
			built = jit_on;
		}
		set_cache_state(1);
	}
}

extern "C" void jit_run(void)
{
	((void (*)(void))pushall_call_handler)();
}

extern "C" void jit_flush(void)
{
	flush_icache(3);
}

uae_u8 jit_code_at[65536], jit_code_in[1 << 20];
void flush_icache_part(uae_u8 *start, size_t n);

extern "C" void jit_flush_part(uaecptr a, uae_u32 n)
{
	uae_u32 p, last = (a + (n - 1)) >> 12;

	if (!jit_on || !n)
		return;
	for (p = a >> 12; p <= last; p = jit_code_at[p >> 4] ? p + 1 : (p | 15) + 1)
		if (jit_code_in[p])
		{
			flush_icache_part(jit_natmem + a, n);
			return;
		}
}

extern "C" void jit_report(void)
{
	if (jit_on)
		jit_write_log("JIT: %u KB of code\n", get_jitted_size() / 1024);
}

#endif
