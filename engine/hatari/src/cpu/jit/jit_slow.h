/*
 * jit_slow.h - memory that compiled code may not touch itself
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Included by compemu_support_arm.cpp. Before an access, compiled code looks
 * into a map with a byte for each 64 KB. If that is 0 it jumps to a piece of
 * code behind its block, which writes the 68k's registers back to where the
 * engine expects them and calls the engine. If there is no memory at all,
 * the engine raises a bus error and never returns: the registers are right.
 */

enum
{
	SLOW_READ_B, SLOW_READ_W, SLOW_READ_L,
	SLOW_WRITE_B, SLOW_WRITE_W, SLOW_WRITE_L,
	SLOW_KINDS
};

struct slow_access
{
	uae_u32 *check;         /* the CBZ that leads here */
	uae_u32 *back;
	uae_u8 kind, adr, val;
	uae_u32 pc;             /* of the 68k's instruction */
	uae_s8 reg[16];         /* where the 68k's registers are, or -1 */
	bool is_const[16];
	uae_u32 constant[16];
};

#define SLOW_MAX 176            /* bytes of code for one of them, at most */
#define SLOW_ROOM (MAXRUN * 20)

static struct slow_access slow[SLOW_ROOM];
static int slow_count;
static uae_u32 jit_this_pc;
static uintptr slow_stub[SLOW_KINDS];

/* virt: the 68k's register that is just being read, or -1 */
static void jit_slow_add(uae_u32 *check, int kind, int adr, int val, int virt)
{
	struct slow_access *s;
	int r;

	if (slow_count >= SLOW_ROOM)
		jit_abort("too many memory accesses in a block");
	s = &slow[slow_count++];
	s->check = check;
	s->back = (uae_u32 *)get_target();
	s->kind = kind;
	s->adr = adr;
	s->val = val;
	s->pc = jit_this_pc;
	for (r = 0; r < 16; r++)
	{
		s->reg[r] = -1;
		s->is_const[r] = false;
		if (r == virt)
			continue;
		if (isconst(r))
		{
			s->is_const[r] = true;
			s->constant[r] = (uae_u32)live.state[r].val;
		}
		else if (live.state[r].status == DIRTY)
			s->reg[r] = live.state[r].realreg;
	}
}

/* at the end of a block */
static void jit_slow_emit(void)
{
	int i, r;

	for (i = 0; i < slow_count; i++)
	{
		struct slow_access *s = &slow[i];
		uae_u32 *branch;

		write_jmp_target(s->check, (uintptr)get_target());
		for (r = 0; r < 16; r++)
		{
			if (s->is_const[r])
			{
				LOAD_U32(REG_WORK3, s->constant[r]);
				STR_wXi(REG_WORK3, R_REGSTRUCT, r * 4);
			}
			else if (s->reg[r] >= 0)
				STR_wXi(s->reg[r], R_REGSTRUCT, r * 4);
		}
		STR_xXpre(RLR_INDEX, RSP_INDEX, -16);
		MOV_ww(REG_WORK1, s->adr);
		if (s->kind >= SLOW_WRITE_B)
			MOV_ww(REG_WORK2, s->val);
		LOAD_U32(REG_WORK3, s->pc);
		branch = (uae_u32 *)get_target();
		BL_i(0);
		*branch = 0x94000000u | (((slow_stub[s->kind] - (uintptr)branch) >> 2) & 0x03ffffff);
		LDR_xXpost(RLR_INDEX, RSP_INDEX, 16);
		if (s->kind < SLOW_WRITE_B)
			MOV_ww(s->val, REG_WORK1);
		branch = (uae_u32 *)get_target();
		B_i(0);
		write_jmp_target(branch, (uintptr)s->back);
	}
	slow_count = 0;
}

static void slow_begin(uae_u32 pc)
{
	regs.pc = regs.instruction_pc = pc;
	regs.pc_p = regs.pc_oldp = jit_natmem + pc;
}

static uae_u32 slow_read_b(uae_u32 a, uae_u32, uae_u32 pc) { slow_begin(pc); return get_byte(a) & 0xff; }
static uae_u32 slow_read_w(uae_u32 a, uae_u32, uae_u32 pc) { slow_begin(pc); return get_word(a) & 0xffff; }
static uae_u32 slow_read_l(uae_u32 a, uae_u32, uae_u32 pc) { slow_begin(pc); return get_long(a); }
static uae_u32 slow_write_b(uae_u32 a, uae_u32 v, uae_u32 pc) { slow_begin(pc); put_byte(a, v & 0xff); return 0; }
static uae_u32 slow_write_w(uae_u32 a, uae_u32 v, uae_u32 pc) { slow_begin(pc); put_word(a, v & 0xffff); return 0; }
static uae_u32 slow_write_l(uae_u32 a, uae_u32 v, uae_u32 pc) { slow_begin(pc); put_long(a, v); return 0; }

/* these keep all registers of the compiled code and its flags */
static void jit_slow_stubs(void)
{
	static uae_u32 (*const func[SLOW_KINDS])(uae_u32, uae_u32, uae_u32) =
	{
		slow_read_b, slow_read_w, slow_read_l, slow_write_b, slow_write_w, slow_write_l
	};
	int i, k;

	for (k = 0; k < SLOW_KINDS; k++)
	{
		slow_stub[k] = (uintptr)get_target();
		STP_xxXpre(0, 1, RSP_INDEX, -176);
		for (i = 2; i < 18; i += 2)
			STP_xxXi(i, i + 1, RSP_INDEX, i * 8);
		MRS_NZCV_x(REG_WORK4);
		STR_xXi(REG_WORK4, RSP_INDEX, 144);
		STR_xXi(RLR_INDEX, RSP_INDEX, 152);
		MOV_ww(0, REG_WORK1);
		MOV_ww(1, REG_WORK2);
		MOV_ww(2, REG_WORK3);
		LOAD_U64(16, (uintptr)func[k]);
		BLR_x(16);
		STR_wXi(0, RSP_INDEX, REG_WORK1 * 8);
		LDR_xXi(RLR_INDEX, RSP_INDEX, 152);
		LDR_xXi(REG_WORK4, RSP_INDEX, 144);
		MSR_NZCV_x(REG_WORK4);
		for (i = 2; i < 18; i += 2)
			LDP_xxXi(i, i + 1, RSP_INDEX, i * 8);
		LDP_xxXpost(0, 1, RSP_INDEX, 176);
		RET;
	}
}
