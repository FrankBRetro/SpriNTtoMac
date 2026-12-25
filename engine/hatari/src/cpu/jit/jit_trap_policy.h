/*
 * jit_trap_policy.h - blocks with these instructions are not compiled
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * They change what the processor itself is doing (exceptions, control
 * registers, caches, the MMU) and are rare. What belongs to ordinary programs,
 * such as divisions, only has the interpreter called for that one instruction.
 */
#ifndef JIT_TRAP_POLICY_H
#define JIT_TRAP_POLICY_H

static inline bool jit_trap_demote_mnemo(int mnemo)
{
	static const int whole_block[] =
	{
		i_ILLG, i_BKPT, i_TRAPV, i_TRAPcc, i_FTRAPcc,
		i_RTE, i_STOP, i_RESET,
		i_MOVEC2, i_MOVE2C, i_MOVES,
		i_CINVL, i_CINVP, i_CINVA, i_CPUSHL, i_CPUSHP, i_CPUSHA,
		i_MMUOP030, i_PFLUSHN, i_PFLUSH, i_PFLUSHAN, i_PFLUSHA, i_PTESTR, i_PTESTW
	};

	for (int m : whole_block)
	{
		if (m == mnemo)
			return true;
	}
	return false;
}

#endif
