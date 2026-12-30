/* drive.h - brings a drive C up to date, and leaves alone what is the user's.  See drive.c */
#ifndef DRIVE_H
#define DRIVE_H

typedef struct
{
	int added, replaced, removed;   /* files */
	int kept;                       /* the user has changed them: the new ones are in C:\SPRINT\NEW */
	int failed;                     /* not written; the next time goes on with them */
} DRIVE_NEWS;

/* 'text' gets the first line of folder/SPRINT/FILES.TXT: "SpriNTtoMac drive C 1.0 202612311200".  0: there is none */
int drive_version(const char *folder, char *text, int size);
/* the number at its end, by which two are compared.  0: none */
long long drive_stamp(const char *folder);
/* from: a folder with a FILES.TXT.  0: it is none, or cannot be read, and nothing was done */
int drive_update(const char *from, const char *to, DRIVE_NEWS *news);

#endif
