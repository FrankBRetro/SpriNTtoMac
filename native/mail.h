/*
 * mail.h - what a native program, its stub for the 68030 and SpriNTtoMac have together
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * The mailbox begins with a struct native_mail, in the order of bytes of this computer: the stub does
 * not look at it.  A letter is at NATIVE_LETTER, with the highest byte first, as the 68030 has it:
 *     long count                      how many calls
 *     and for each, from NATIVE_CALLS on:
 *     word trap, word bytes           1, 13, 14: GEMDOS, BIOS, XBIOS.  2: AES and VDI.  3: nf_call(), 4: nf_id()
 *     long result                     what was in d0 afterwards
 *     char args[bytes]                what belongs on the stack; for trap 2: d0 and d1.  An even number
 * All addresses in there are the machine's.
 *
 * The file is a program for the 68030.  At the end of its data are the images for the computers that
 * it was made for, each of them a whole file of that computer, and then, highest byte first:
 *     for each image: long machine, long offset in the data, long length
 *     long images, long flags (1: it is a GEM program), "SPRINT64"
 *
 * Or the file is a whole program for the 68030, and behind it, where the loader of an Atari does not look,
 * come the stub (label 0) and the images, with the same list at the end of the file.  Then the offsets count from
 * the beginning of the file, and flags has 2 as well, and 0x100 if the 68030's version shall be started.
 */
#ifndef MAIL_H
#define MAIL_H

#define NATIVE_VERSION   1              /* of all this */
#define NATIVE_LETTER    1024
#define NATIVE_CALLS     1028
#define NATIVE_ENV       0x8000         /* the environment, as GEMDOS has it */
#define NATIVE_ROOM      0xc000         /* for the program: what its calls point to */
#define NATIVE_MAIL      0x100000       /* the size of the mailbox */
#define NATIVE_ARGS      64
#define NATIVE_ARGBYTES  2048

#define NATIVE_FD_MAIL   20             /* the machine's memory */
#define NATIVE_FD_WAKE   21
#define NATIVE_FD_BELL   22

#define NATIVE_ARM64     1
#define NATIVE_X64       2
#define NATIVE_X86       3              /* with 32 bits */
#if defined(__aarch64__) || defined(__arm64__)
#define NATIVE_CPU       NATIVE_ARM64
#else
#define NATIVE_CPU       NATIVE_X64
#endif
#ifdef __APPLE__
#define NATIVE_SYSTEM    1              /* a program for macOS */
#else
#define NATIVE_SYSTEM    2              /* for Linux */
#endif                                  /* 3: SpriNTtoDOS, whose labels are 0x302 and 0x303 */
#define NATIVE_MACHINE   (NATIVE_SYSTEM << 8 | NATIVE_CPU)

#ifndef __mc68000__
#include <stdatomic.h>
struct native_mail
{
	unsigned version;
	atomic_uint asked, answered;
	atomic_int sleeps;              /* the program wants a byte in its pipe */
	atomic_uint keys;               /* counts; and the last of them, as the keyboard sends them: + 128 when let go */
	unsigned char key[256];
	atomic_int wants_mouse;         /* the program's window is in front, and it can do with moves */
	atomic_int captured;            /* the computer's mouse moves for ever: where it is says nothing now */
	atomic_int dx, dy;              /* how far it went in all; they wrap around */
};
#endif
#endif
