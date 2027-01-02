/*
 * stub.c - the part of a native program that the 68030 has: see mail.h and host/native.c
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * No library, and no BSS: the images are put behind the data, and that must be its end.
 */
#include "mail.h"

#define NATIVETHERE  (('N' << 8) | 0)
#define NATIVESTART  (('N' << 8) | 1)
#define NATIVENEXT   (('N' << 8) | 2)
#define NATIVEWAIT   (('N' << 8) | 3)
#define NATIVEFILE   (('N' << 8) | 5)
#define NATIVESTATUS (('N' << 8) | 4)
#define EINTR        (-128L)
#define PAGE         16384L

typedef unsigned long ulong;
struct basepage { char *low, *high, *text; long tlen; char *data; long dlen; char *bss; long blen; char *dta;
                  struct basepage *parent; long x; char *env; char more[80]; char cmd[128]; };

struct natprog { long magic, stub, at, len, flags; char path[128]; };      /* kernel/sprint.h */

long call(short trap, const void *args, long bytes);

__asm__(
"	.text\n"
"	.globl	_start\n"
"_start:	move.l	4(%sp),%d0\n"
"	lea	stack_end,%sp\n"
"	move.l	%d0,-(%sp)\n"
"	jsr	_stub\n"
/* call(trap, args, bytes): the arguments on the stack, and then the trap */
"	.globl	_call\n"
"_call:	link	%a6,#0\n"
"	movem.l	%d2-%d7/%a2-%a5,-(%sp)\n"
"	move.l	12(%a6),%a0\n"
"	move.l	16(%a6),%d1\n"
"	move.w	10(%a6),%d2\n"
"	move.l	%sp,%a5\n"
"	cmp.w	#2,%d2\n"
"	beq.s	2f\n"
"	add.l	%d1,%a0\n"
"	lsr.l	#1,%d1\n"
"	bra.s	1f\n"
"0:	move.w	-(%a0),-(%sp)\n"
"1:	dbf	%d1,0b\n"
"	cmp.w	#13,%d2\n"
"	beq.s	3f\n"
"	cmp.w	#14,%d2\n"
"	beq.s	4f\n"
"	cmp.w	#3,%d2\n"
"	beq.s	6f\n"
"	cmp.w	#4,%d2\n"
"	beq.s	7f\n"
"	trap	#1\n"
"	bra.s	5f\n"
"2:	movem.l	(%a0),%d0-%d1\n"
"	trap	#2\n"
"	bra.s	5f\n"
"3:	trap	#13\n"
"	bra.s	5f\n"
"6:	bsr.s	8f\n"
"	bra.s	5f\n"
"7:	bsr.s	9f\n"
"	bra.s	5f\n"
"8:	.word	0x7301\n"                      /* native features: a call, and the number of a name */
"	rts\n"
"9:	.word	0x7300\n"
"	rts\n"
"4:	trap	#14\n"
"5:	move.l	%a5,%sp\n"
"	movem.l	(%sp)+,%d2-%d7/%a2-%a5\n"
"	unlk	%a6\n"
"	rts\n"
"	.data\n"
"	.even\n"
"stack:	.space	8192\n"
"stack_end:\n"
"	.text\n");

void *memcpy(void *to, const void *from, unsigned long n)       /* (for the compiler) */
{
	char *t = to;
	const char *f = from;

	while (n--)
		*t++ = *f++;
	return to;
}

#define PUT(n) struct __attribute__((packed)) n
static long dos_w(short fn, short a)            { short s[2] = { fn, a }; return call(1, s, 4); }
static long dos_l(short fn, const void *a)      { PUT(t) { short f; const void *a; } s = { fn, a }; return call(1, &s, 6); }
static long cntl(short h, void *arg, short cmd) { PUT(u) { short f, h; void *a; short c; } s = { 0x104, h, arg, cmd }; return call(1, &s, 10); }

static void end(long r)
{
	for (;;)
		dos_w(0x4c, (short)r);
}

static void say(const char *s, short gem)
{
	short contrl[5] = { 10, 0, 1, 0, 0 }, global[15], in[16], out[7];
	const void *addr[2];
	const void *pb[6] = { contrl, global, in, out, addr, addr };
	long d[2] = { 200, (long)pb };
	static char alert[160] = "[1][";
	short i = 4, n = 0;

	if (!gem) {
		dos_l(9, s);
		dos_l(9, "\r\n");
		return;
	}
	global[0] = 0;
	call(2, d, 8);
	if (!global[0])
		return;
	for (; *s && i < 140; s++, n++)
		if (*s == ' ' && n > 24)
			alert[i++] = '|', n = 0;
		else
			alert[i++] = *s;
	for (s = "][ OK ]"; (alert[i++] = *s++) != 0; )
		;
	in[0] = 1;
	addr[0] = alert;
	contrl[0] = 52; contrl[1] = 1; contrl[2] = 1; contrl[3] = 1; contrl[4] = 0;
	call(2, d, 8);
	contrl[0] = 19; contrl[1] = 0; contrl[3] = 0;
	call(2, d, 8);
}

static short same(const char *a, const char *b, short n)
{
	while (n && *a == *b)
		a++, b++, n--;
	return !n;
}

/* the strings one after the other, and an empty one at the end */
static void arguments(struct basepage *bp, char *to, char *file)
{
	char *end = to + NATIVE_ARGBYTES - 2, *e = bp->env, *c = bp->cmd + 1, q;
	short n = (unsigned char)bp->cmd[0];

	if (n == 127 && e)
		for (; *e; e++) {
			if (same(e, "ARGV=", 5)) {
				while (*e++)
					;
				while (*e && to < end) {
					while ((*to++ = *e++) != 0 && to < end)
						;
				}
				*to++ = 0;
				*to = 0;
				return;
			}
			while (*e)
				e++;
		}
	while (*file)
		*to++ = *file++;
	*to++ = 0;
	if (n > 124)
		n = 124;
	while (n > 0 && *c && to < end) {
		if (*c == ' ' || *c == '\t' || *c == '\r') {
			c++, n--;
			continue;
		}
		for (q = 0; n > 0 && *c && to < end && (q || (*c != ' ' && *c != '\t' && *c != '\r')); c++, n--)
			if (*c == '"' || *c == '\'') {
				if (!q)
					q = *c;
				else if (q == *c)
					q = 0;
				else
					*to++ = *c;
			} else
				*to++ = *c;
		*to++ = 0;
	}
	*to = 0;
}

/* what the program wants done */
static void letter(char *mail)
{
	long n = *(long *)(mail + NATIVE_LETTER);
	char *p = mail + NATIVE_CALLS;

	while (n-- > 0) {
		short trap = ((short *)p)[0], bytes = ((short *)p)[1], fn = ((short *)p)[4];

		if (trap == 1 && (fn == 0 || fn == 0x112 || fn == 0x11b || fn == 0x31))
			*(long *)(p + 4) = -32;         /* those that would take the stub with them, or make two of it */
		else
			*(long *)(p + 4) = call(trap, p + 8, bytes);
		p += 8 + bytes;
	}
}

void stub(struct basepage *bp)
{
	char *last = bp->data + bp->dlen - 16, *mail, *e, *to, args[NATIVE_ARGBYTES + 4];
	long *dir, *image = 0, want, n, h, r, l[6];
	struct natprog *nat = (struct natprog *)bp->bss;
	short gem;
	PUT(x) { short f; long n; short mode; } mx = { 0x44, NATIVE_MAIL + PAGE, 3 };
	PUT(o) { short f; const char *name; short mode; } op = { 0x3d, "U:\\DEV\\NATIVE", 2 };
	PUT(k) { short f, z; void *a; long n; } shrink = { 0x4a, 0, bp, 0 };
	PUT(s) { short f, pid, sig; } kill = { 0x111, 0, 0 };

	/* a program that has a version for the 68030, too: the kernel took us out of its file, and says where the image is */
	if (bp->blen >= (long)sizeof(struct natprog) && nat->magic == 0x4e415450L) {
		gem = (short)nat->flags & 1;
		n = 0;
	} else {
		nat = 0;
		if (!same(last + 8, "SPRINT64", 8))
			end(-66);
		n = ((long *)last)[0];
		gem = (short)((long *)last)[1] & 1;
	}
	h = call(1, &op, 8);
	want = h >= 0 ? cntl(h, 0, NATIVETHERE) : 0;
	if (want <= 0) {
		say("This program is for the processor of a Mac, a Raspberry Pi or a PC: it needs SpriNTtoMac.", gem);
		end(-32);
	}
	for (dir = (long *)last - 3 * n; dir < (long *)last; dir += 3)
		if (dir[0] == want)
			image = dir;
	if (!image && !nat) {
		say("This program was not made for the processor of this computer.", gem);
		end(-66);
	}
	shrink.n = bp->data + bp->dlen + bp->blen - (char *)bp;    /* a program has all memory at first */
	call(1, &shrink, 12);
	r = call(1, &mx, 8);
	if (r <= 0) {
		say("There is not enough memory for this program.", gem);
		end(-39);
	}
	mail = (char *)((r + PAGE - 1) & -PAGE);
	to = mail + NATIVE_ENV;
	for (e = bp->env; e && *e && to < mail + NATIVE_ROOM - 2; ) {
		if (same(e, "ARGV=", 5))
			break;
		while ((*to++ = *e++) != 0 && to < mail + NATIVE_ROOM - 2)
			;
	}
	*to++ = 0;
	*to = 0;
	arguments(bp, args, nat ? nat->path : "NATIVE");
	l[0] = nat ? (long)nat->path : (long)bp->data + image[1];
	l[1] = nat ? nat->len : image[2];
	l[5] = nat ? nat->at : 0;
	l[2] = (long)mail;
	l[3] = NATIVE_MAIL;
	l[4] = (long)args;
	r = cntl(h, l, nat ? NATIVEFILE : NATIVESTART);
	if (r < 0) {
		say(r == -36 ? "Programs for the computer's own processor are switched off. In SpriNTtoMac's menu Machine they can be allowed."
		             : "This program could not be started on this computer.", gem);
		end(r);
	}
	/* the images are not needed any more */
	if (!nat) {
		shrink.n = bp->data + ((long *)last - 3 * n)[1] - (char *)bp;
		call(1, &shrink, 12);
	}

	for (r = cntl(h, 0, NATIVEWAIT); ; ) {
		if (r == 1) {
			letter(mail);
			r = cntl(h, 0, NATIVENEXT);
		} else if (r == EINTR)
			r = cntl(h, 0, NATIVEWAIT);
		else
			break;
	}
	r = cntl(h, 0, NATIVESTATUS);
	if (r >= 256) {                         /* as if it had happened to us */
		kill.pid = (short)dos_w(0x10b, 0);
		kill.sig = (short)(r & 255);
		call(1, &kill, 6);
	}
	end(r);
}
