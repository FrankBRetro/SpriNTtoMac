/*
 * tos.h - the system's calls for SpIDE projects as native programs: in place of the one in spasm/lib
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * Names and arguments are those of lib/tos.h.  What only the chips of an Atari have is not here, or does nothing.
 */
#ifndef TOS_H
#define TOS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define Dgetdrv()       ((long)(Dgetdrv)())
#define Sversion()      ((long)(Sversion)())
#define Pgetpid()       ((long)(Pgetpid)())
short (Dgetdrv)(void);
short (Sversion)(void);
short (Pgetpid)(void);
long Cconin(void); long Cconout(short a); long Crawcin(void); long Cnecin(void); long Cconws(const char *s); long Cconis(void);
long Dsetdrv(short a); long Dcreate(const char *path); long Ddelete(const char *path); long Dsetpath(const char *path);
long Dgetpath(char *buf, short drive);
long Fcreate(const char *name, short attr); long Fopen(const char *name, short mode); long Fclose(short h);
long Fread(short h, long n, void *buf); long Fwrite(short h, long n, const void *buf); long Fdelete(const char *name);
long Fseek(long pos, short h, short how); long Fattrib(const char *name, short set, short attr);
long Frename(short zero, const char *from, const char *to);
void *Mxalloc(long n, short mode); void *Malloc(long n); long Mfree(void *p);
long Pexec(short mode, const char *name, const char *tail, const char *env);
long Pkill(short pid, short signal); long Syield(void);
long Dopendir(const char *path, short mode); long Dreaddir(short size, long handle, char *buf); long Dclosedir(long handle);
long Kbshift(short a); long Random(void);

/* tos64.c */
long Pterm0(void); long Crawio(int a); long Cconrs(char *buf);
long Fsetdta(void *dta); void *Fgetdta(void); long Fsfirst(const char *spec, int attr); long Fsnext(void);
long Super(void *sp); long Supexec(long (*f)(void)); long Ssystem(int mode, long a, long b);
long Tgetdate(void); long Tgettime(void); long Dfree(long *buf, int drive); long Fdatime(void *t, int h, int set);
long Bconstat(int a); long Bconin(int a); long Bconout(int a, int b); long Setexc(int number, void *vector);
void *Physbase(void); void *Logbase(void); long Getrez(void); long Keytbl(void); long Vsync(void); long Blitmode(int a);
long Setscreen(void *log, void *phys, int rez); long Setpalette(const short *pal); long Setcolor(int a, int b);
long Giaccess(int a, int b); long Dosound(const void *p);
long Fdup(int h); long Fforce(int std, int h); long Pwaitpid(int pid, int nohang, void *usage);
long Finstat(int h); long Prenice(int pid, int by); long Psetpgrp(int pid, int group); long Psignal(int signal, void (*handler)(long signal));
long Fxattr(int link, const char *path, void *attributes); long Dpathconf(const char *path, int what);
/* as in lib/port.c.  A number for 'l' may be the address of a long of ours, where the call wants one */
long gemdos_call(int number, const char *kinds, ...);
long _ticks200(void);
#define TICKS200 _ticks200()
#define COOKIE_JAR ((long *)0)
typedef struct { char reserved[21]; char d_attrib; unsigned short d_time, d_date; long d_length; char d_fname[14]; } DTA;

#ifdef __cplusplus
}
#endif
#endif
