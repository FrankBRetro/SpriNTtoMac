/*
 * mint/falcon.h - the XBIOS sound calls of the Falcon, for native programs
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * The samples are the machine's: 16 bits with the highest byte first.  In SpriNTtoMac each program
 * has a sound of its own, and all are mixed.
 */
#ifndef NV_FALCON_H
#define NV_FALCON_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { char *play, *record; long reserved1, reserved2; } SndBufPtr;
enum { ADDERIN = 4, MATIN = 2 };
enum { MODE_STEREO8, MODE_STEREO16, MODE_MONO };
enum { SR_PLAY, SR_RECORD };
enum { SB_PLA_ENA = 1, SB_PLA_RPT = 2 };
enum { DMAPLAY = 0, DAC = 8, CLK25M = 0, NO_SHAKE = 1 };
enum { CLK50K = 1, CLK33K, CLK25K, CLK20K, CLK16K, CLK12K = 7, CLK10K = 9, CLK8K = 11 };
long Locksnd(void);
long Unlocksnd(void);
long Soundcmd(short mode, short data);
long Setbuffer(short reg, void *from, void *end);
long Setmode(short mode);
long Settracks(short play, short rec);
long Setmontracks(short track);
long Buffoper(short mode);
long Devconnect(short from, short to, short clock, short prescale, short protocol);
long Sndstatus(short reset);
long Buffptr(SndBufPtr *p);
#ifdef __cplusplus
}
#endif
#endif
