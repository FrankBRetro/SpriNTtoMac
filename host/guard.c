/*
 * guard.c - see guard.h.  The first step of memory protection (doc/FPU-AND-PROTECTION.txt): only a log.
 *
 * The kernel has a list of all pieces of memory, with their owner and what others may do with them.  It says once
 * where that list is, and we look there ourselves when a program in user mode reads or writes.  Supervisor
 * mode may do everything, as with MultiTOS.
 *
 * A program's memory only changes in system calls, so what was found to be allowed holds until the next time that
 * the processor is in supervisor mode: a few ranges are remembered until then.
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "configuration.h"
#include "m68000.h"
#include "stMemory.h"
#include "guard.h"
#include "small.h"

/* the kernel's table, one long each */
enum { G_VERSION, G_CURPROC, G_PROCLIST, P_TK, P_TGID, P_NAME, P_NEXT, T_MEM, T_NMEM, R_BASE, R_LEN, R_FLAGS, R_PROT, R_NEXT, G_ARENAS, P_VFORK, T_KIN, G_ALL };
enum { M_INUSE = 1, M_KERNEL = 0x20 };
enum { PRIVATE, GLOBAL, SUPER, READABLE };

static bool wanted;
static uint32_t g[G_ALL];               /* g[0] is 0 until the kernel is there */

static struct { uint32_t from, to; bool write; } fine[8];
static int fines, next_fine;

typedef struct { uint32_t reg, from, to; int flags, prot; } PIECE;

static uint32_t get(uint32_t a) { return small_memory(a, 4) ? STMemory_ReadLong(a) : 0; }
static uint32_t get2(uint32_t a) { return small_memory(a, 2) ? STMemory_ReadWord(a) : 0; }

static void piece(uint32_t reg, PIECE *p)
{
	p->reg = reg;
	p->from = get(reg + g[R_BASE]);
	p->to = p->from + get(reg + g[R_LEN]);
	p->flags = (int)get2(reg + g[R_FLAGS]);
	p->prot = (int)get2(reg + g[R_PROT]);
}

/* is it a piece of this process? */
static bool has_itself(uint32_t proc, uint32_t a, uint32_t reg, PIECE *p)
{
	uint32_t tk = get(proc + g[P_TK]), mem = tk ? get(tk + g[T_MEM]) : 0;
	int i, n = tk ? (int)get2(tk + g[T_NMEM]) : 0;

	for (i = 0; i < n; i++)
	{
		uint32_t r = get(mem + (uint32_t)i * 8);

		if (!r || (reg && r != reg))
			continue;
		if (reg)
			return true;
		piece(r, p);
		if (a >= p->from && a < p->to)
			return true;
	}
	return false;
}

/* the one that this has its memory from: after Pvfork(), until it starts something of its own, and with Pexec(4) and (104) */
static uint32_t parent(uint32_t proc)
{
	uint32_t p = get(proc + g[P_VFORK]), tk = get(proc + g[P_TK]), kin = tk ? get2(tk + g[T_KIN]) : 0;

	if (!p && kin)
		for (p = get(g[G_PROCLIST]); p && get2(p + g[P_TGID]) != kin; p = get(p + g[P_NEXT]))
			;
	return p;
}

static bool has(uint32_t proc, uint32_t a, uint32_t reg, PIECE *p)
{
	int n;

	for (n = 0; proc && n < 4; n++, proc = parent(proc))
		if (has_itself(proc, a, reg, p))
			return true;
	return false;
}

/* which one of all?  false: SpriNT does not manage it; p is the range around it then */
static bool find(uint32_t a, PIECE *p)
{
	uint32_t from = 0, to = 0xffffffffu, r;
	int i;

	for (i = 0; i < 3; i++)
		for (r = get(get(g[G_ARENAS] + (uint32_t)i * 4)); r; r = get(r + g[R_NEXT]))
		{
			piece(r, p);
			if (a >= p->from && a < p->to)
				return true;
			if (p->to <= a && p->to > from)
				from = p->to;
			if (p->from > a && p->from < to)
				to = p->from;
		}
	p->from = from;
	p->to = to;
	return false;
}

static const char *name(uint32_t proc, char *to)
{
	int i;

	for (i = 0; i < 15 && proc && small_memory(proc + g[P_NAME] + (uint32_t)i, 1); i++)
		if (!(to[i] = (char)STMemory_ReadByte(proc + g[P_NAME] + (uint32_t)i)))
			break;
	to[i] = 0;
	return to;
}

/* once for each instruction of a program */
static void report(uint32_t proc, uint32_t a, int size, bool write, const PIECE *p)
{
	static struct { uint32_t pc; int id; } seen[4096];
	static int lines;
	uint32_t pc = M68000_GetPC(), q;
	int id = (int)get2(proc + g[P_TGID]), i, n;
	char who[16], whose[16];
	PIECE code;

	for (i = (int)((pc >> 1 ^ (uint32_t)id * 61) & 4095), n = 0; n < 64 && seen[i].pc; i = (i + 1) & 4095, n++)
		if (seen[i].pc == pc && seen[i].id == id)
			return;
	seen[i].pc = pc;
	seen[i].id = id;
	if (++lines > 5000)
		return;
	for (q = get(g[G_PROCLIST]); q && !has(q, 0, p->reg, NULL); q = get(q + g[P_NEXT]))
		;
	fprintf(stderr, "guard: %s (%d) %s %d at %08x", name(proc, who), id, write ? "writes" : "reads", size, a);
	if (!(p->flags & M_INUSE))
		fprintf(stderr, ", free memory");
	else if (p->flags & M_KERNEL)
		fprintf(stderr, ", the kernel's");
	else
		fprintf(stderr, ", %s (%d) + %x of %x, %s", q ? name(q, whose) : "nobody", q ? (int)get2(q + g[P_TGID]) : 0, a - p->from, p->to - p->from,
		        p->prot == READABLE ? "readable" : p->prot == SUPER ? "super" : "private");
	if (find(pc, &code))
		fprintf(stderr, "; pc %08x, %s%x\n", pc, has(proc, 0, code.reg, NULL) ? "its " : "not its ", pc - code.from);
	else
		fprintf(stderr, "; pc %08x\n", pc);
}

/* each access of the processor, as long as we want to see them */
static void look(uint32_t a, int size, int write)
{
	uint32_t proc, last;
	bool ok, own, in = true;
	PIECE p;
	int i;

	if (regs.s)
	{
		fines = 0;
		return;
	}
	if (!g[G_VERSION])
		return;
	for (i = 0; i < fines; i++)
		if (a >= fine[i].from && a + (uint32_t)size <= fine[i].to && (fine[i].write || !write))
			return;
	proc = get(g[G_CURPROC]);
	if (!proc)
		return;
	for (last = a + (uint32_t)size - 1; ; a = last)
	{
		own = has(proc, a, 0, &p);
		in = own || find(a, &p);
		ok = own || !in;
		if (!ok && (p.flags & M_INUSE) && !(p.flags & M_KERNEL))
			ok = p.prot == GLOBAL || (p.prot == READABLE && !write);
		if (!ok)
		{
			report(proc, a, size, write, &p);
			return;
		}
		if (last < p.to)
			break;
	}
	i = next_fine++ % 8;
	fine[i].from = p.from;
	fine[i].to = p.to;
	fine[i].write = own || !in || p.prot != READABLE;
	fines = fines < i + 1 ? i + 1 : fines;
}

void guard_set(const char *how)
{
	wanted = how && !strcmp(how, "log");
	SprintHost_Look = wanted ? look : NULL;
	if (wanted)
		SprintHost_Jit = 0;
}

bool guard_on(void)
{
	return wanted;
}

bool guard_native(uint32_t what, uint32_t arg, uint32_t *ret)
{
	int i;

	if (what != GUARD_TABLE)
		return false;
	*ret = wanted;
	if (!wanted || STMemory_ReadLong(arg) != 1)
		return true;
	for (i = G_ALL - 1; i >= 0; i--)
		g[i] = STMemory_ReadLong(arg + (uint32_t)i * 4);
	fprintf(stderr, "guard: the kernel is there\n");
	return true;
}
