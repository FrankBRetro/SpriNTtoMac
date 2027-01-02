/*
 * mint/osbind.h - GEMDOS, BIOS and XBIOS for native programs
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * The names and arguments are those of MiNT-Lib, so a source can be used for both.
 */
#ifndef NV_OSBIND_H
#define NV_OSBIND_H

#ifdef __cplusplus
extern "C" {
#endif

/* memory of the machine: what GEM and other programs shall see, a few large blocks.  malloc() is this program's
   own, with 64 bits.  The program can read all that the machine has, but only write into its own blocks */
void *Malloc(long n);
void *Mxalloc(long n, short mode);
void *Logbase(void);
long Bconstat(short dev);
long Bconin(short dev);
long Bconout(short dev, short c);

long Mfree(void *p);

long Cconin(void);
long Cconout(short c);
long Cconws(const char *s);
long Cconis(void);
long Crawcin(void);
long Cnecin(void);

long Fcreate(const char *name, short attr);
long Fopen(const char *name, short mode);
long Fclose(short h);
long Fread(short h, long n, void *b);
long Fwrite(short h, long n, const void *b);
long Fseek(long at, short h, short how);
long Fdelete(const char *name);
long Frename(short zero, const char *from, const char *to);
long Fattrib(const char *name, short set, short attr);
long Dcreate(const char *name);
long Ddelete(const char *name);
long Dsetpath(const char *name);
long Dgetpath(char *b, short drive);            /* (MiNT's names must be at most 256 bytes) */
short Dgetdrv(void);
long Dsetdrv(short drive);

/* MiNT's */
short Pgetpid(void);
short Pgetppid(void);
long Pkill(short pid, short sig);
long Pnice(short by);
long Psetpriority(short which, short who, short pri);
long Fselect(unsigned short ms, long *r, long *w, long *x);
long Fcntl(short h, long arg, short cmd);       /* arg: a number, or nv_addr() */
long Fpipe(short h[2]);
long Dopendir(const char *name, short flag);
long Dreaddir(short len, long dir, char *b);
long Dclosedir(long dir);
long Syield(void);
long Pexec(short mode, const char *name, const char *tail, const char *env);   /* mode 0 or 100 */

/* BIOS and XBIOS */
long Kbshift(short v);
short Sversion(void);
long Random(void);
unsigned long hz200(void);                      /* 200 a second, as in the variable _hz_200 */

#ifdef __cplusplus
}
#endif
#endif
