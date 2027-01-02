/*
  Hatari - gemdos.h

  This file is distributed under the GNU General Public License, version 2
  or at your option any later version. Read the file gpl.txt for details.
*/
#ifndef HATARI_GEMDOS_H
#define HATARI_GEMDOS_H


typedef struct {
  char hd_emulation_dir[FILENAME_MAX];     /* hd emulation directory (Host OS) */
  char fs_currpath[FILENAME_MAX];          /* current path (Host OS) */
  int drive_number;                        /* drive number (C: = 2, D: = 3...) */
} EMULATEDDRIVE;

extern EMULATEDDRIVE **emudrives;
#define  GEMDOS_EMU_ON  (emudrives != NULL)

extern bool bInitGemDOS;

extern void GemDOS_Init(void);
extern void GemDOS_Reset(void);
extern void GemDOS_InitDrives(void);
extern void GemDOS_UnInitDrives(void);
extern void GemDOS_MemorySnapShot_Capture(bool bSave);
extern void GemDOS_CreateHardDriveFileName(int Drive, const char *pszFileName, char *pszDestName, int nDestNameLen);
extern bool GemDOS_IsDriveEmulated(int drive);
extern void GemDOS_Info(FILE *fp, uint32_t bShowOpcodes);
extern void GemDOS_InfoDTA(FILE *fp, uint32_t addrDTA);
extern int GemDOS_Trap(void);
extern void GemDOS_Boot(void);
extern int GemDOS_LoadAndReloc(const char *psPrgName, uint32_t baseaddr, uint32_t *offsets, uint32_t *bssEnd, bool bFullBpSetup);
extern void GemDOS_PexecBpCreated(void);

extern int GemDOS_NextOnes(uint32_t dta, uint32_t to, int n);
extern void GemDOS_GiveBack(uint32_t to, int n, int i);
extern void GemDOS_AddDrive(int drive, const char *folder);
extern const char *GemDOS_Folder(int drive);
extern bool GemDOS_Look(const char *abs, uint8_t *dta);
extern bool GemDOS_HostName(const char *abs, char *name, int size);
extern int GemDOS_Search(const char *abs, char *to, int size);
extern bool GemDOS_Found(const char *dir, const char *file, int wanted, uint8_t *dta);
extern int GemDOS_Names(const char *abs, char *to, int size, bool plain);
extern bool GemDOS_LongNames;                                   /* the setting longnames= */
#endif /* HATARI_GEMDOS_H */
