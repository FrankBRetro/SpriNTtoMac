/*
 * atari.c - the few looks into the emulated machine itself
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The only file of ours that includes the engine's own headers.
 */
#include "main.h"
#include "ikbd.h"
#include "screen.h"
#include "conv_st.h"
#include "stMemory.h"
#include "atari.h"

void atari_key(int stcode, bool down)
{
	if (stcode <= 0 || stcode > 127 || Keyboard.KeyStates[stcode] == down)
		return;
	Keyboard.KeyStates[stcode] = down;
	IKBD_PressSTKey((uint8_t)stcode, down);
}

bool atari_mouse(uint32_t linea, int *x, int *y, int *w, int *h)
{
	if (!linea)
		return false;
	*w = STMemory_ReadWord(linea - 0x0c);           /* V_REZ_HZ */
	*h = STMemory_ReadWord(linea - 0x04);           /* V_REZ_VT */
	*x = (int16_t)STMemory_ReadWord(linea - 0x25a); /* GCURX */
	*y = (int16_t)STMemory_ReadWord(linea - 0x258); /* GCURY */
	return *w >= 320 && *w <= 4096 && *h >= 200 && *h <= 4096
	       && *x >= 0 && *x < *w && *y >= 0 && *y < *h;
}

void atari_zoom(int *zx, int *zy)
{
	*zx = nScreenZoomX > 0 ? nScreenZoomX : 1;
	*zy = nScreenZoomY > 0 ? nScreenZoomY : 1;
}

uint32_t atari_long(uint32_t addr)
{
	return STMemory_ReadLong(addr);
}
