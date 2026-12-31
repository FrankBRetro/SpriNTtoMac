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
#include "m68000.h"
#include "floppy.h"
#include "createBlankImage.h"
#include "inffile.h"
#include "atari.h"

void atari_key(int stcode, bool down)
{
	if (stcode <= 0 || stcode > 127 || Keyboard.KeyStates[stcode] == down)
		return;
	Keyboard.KeyStates[stcode] = down;
	IKBD_PressSTKey((uint8_t)stcode, down);
}

uint32_t atari_linea(void)
{
	uint32_t a;
	int w, h, planes, wrap;

	/* they start with the planes and the bytes in a line; the size is before that */
	for (a = 0x0800; a < 0x10000; a += 2)
	{
		planes = STMemory_ReadWord(a);
		if (planes != 1 && planes != 2 && planes != 4 && planes != 8 && planes != 16)
			continue;
		wrap = STMemory_ReadWord(a + 2);
		w = STMemory_ReadWord(a - 0x0c);
		h = STMemory_ReadWord(a - 0x04);
		if (w >= 320 && w <= 4096 && h >= 200 && h <= 4096 && wrap == w * planes / 8
		    && STMemory_ReadWord(a - 0x02) == wrap)
			return a;
	}
	return 0;
}

bool atari_mouse(uint32_t linea, int *x, int *y)
{
	*x = (int16_t)STMemory_ReadWord(linea - 0x25a); /* GCURX */
	*y = (int16_t)STMemory_ReadWord(linea - 0x258); /* GCURY */
	/* the VDI is not up before it knows a screen */
	return STMemory_ReadWord(linea - 0x0c) != 0 && *x >= 0 && *y >= 0;
}

void atari_zoom(int *zx, int *zy)
{
	*zx = nScreenZoomX > 0 ? nScreenZoomX : 1;
	*zy = nScreenZoomY > 0 ? nScreenZoomY : 1;
}

void atari_autostart(const char *program)
{
	INF_SetAutoStart(program, 0);
}

void atari_disk(int drive, const char *path)
{
	Floppy_EjectDiskFromDrive(drive);
	Floppy_SetDiskFileNameNone(drive);
	/* not the second disk of a game, too: the program says what it wants */
	ConfigureParams.DiskImage.bAutoInsertDiskB = false;
	if (*path && Floppy_SetDiskFileName(drive, path, NULL))
		Floppy_InsertDiskIntoDrive(drive);
}

void atari_disks_keep(void)
{
	int i;

	for (i = 0; i < MAX_FLOPPYDRIVES; i++)
		if (EmulationDrives[i].bDiskInserted && EmulationDrives[i].bContentsChanged)
			Floppy_SaveChanges(i);
}

bool atari_disk_new(const char *path, int sectors, int sides)
{
	return CreateBlankImage_CreateFile(path, 80, sectors, sides, NULL);
}

uint32_t atari_long(uint32_t addr)
{
	return STMemory_ReadLong(addr);
}

void atari_own_picture(bool (*picture)(void))
{
	SprintHost_Picture = picture;
}

void atari_speed(int times)
{
	SprintHost_Speed = times < 0 ? 0 : times > 64 ? 64 : times;
}

extern bool SprintHost_FireApart;       /* ikbd.c */
extern bool SprintHost_FloppyAtOnce;    /* fdc.c */

void atari_desktop(void)
{
	SprintHost_FireApart = true;
	SprintHost_FloppyAtOnce = true;
}

void atari_jit(int on)
{
	SprintHost_Jit = on;
}

void atari_resume(void)
{
	SprintHost_Resume();
}

void atari_stop(void)
{
	extern void NMI(void);  /* newcpu.c */

	NMI();
}

uint32_t atari_sr(void)
{
	MakeSR();
	return regs.sr;
}

uint32_t atari_pc(void)
{
	return M68000_GetPC();
}

uint32_t atari_sp(void)
{
	return m68k_areg(regs, 7);
}
