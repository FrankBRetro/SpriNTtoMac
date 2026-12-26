; NATIVE.S - native features: calls to the program that this Atari runs in
; Copyright (C) 2026 Francis C Bullen
; SPDX-License-Identifier: GPL-2.0-or-later
	section	text

; long nf_there(void): is there a cookie __NF? For Supexec
_nf_there:
	move.l	$5a0.w,d0
	beq.s	.no
	move.l	d0,a0
.next:	tst.l	(a0)
	beq.s	.no
	cmp.l	#$5f5f4e46,(a0)
	beq.s	.yes
	addq.l	#8,a0
	bra.s	.next
.yes:	moveq	#1,d0
	rts
.no:	moveq	#0,d0
	rts

; long nf_id(const char *name)
_nf_id:	dc.w	$7300
	rts

; long nf_call(long what, ...)
_nf_call:
	dc.w	$7301
	rts
