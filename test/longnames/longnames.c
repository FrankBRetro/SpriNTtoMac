/*
 * longnames.c - long names in the folders of the Mac: run in the machine as C:\LN.TOS, with the files that
 * longnames.sh puts into C:\LN; writes C:\LN.LOG
 *
 * Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <mint/osbind.h>
#include <mint/mintbind.h>
static FILE *o; static int bad;
#define T(name, x) do { int r_ = (x); fprintf(o, "%s %s\n", r_ ? "ok   " : "WRONG", name); if (!r_) bad++; } while (0)
static char alias[20], alias2[20];
static int dir(const char *p, int flag, const char *want)
{
    char b[260]; long h = Dopendir(p, flag), r; int n = 0;
    while (!(r = Dreaddir(260, h, b))) { fprintf(o, "      [%s]\n", b + (flag ? 0 : 4)); if (!strcmp(b + (flag ? 0 : 4), want)) n++; }
    Dclosedir(h); return n == 1;
}
static long put(const char *n, const char *t) { long h = Fcreate(n, 0); if (h < 0) return h; Fwrite(h, strlen(t), t); return Fclose(h); }
static int is(const char *n, const char *t) { char b[40]; long h = Fopen(n, 0), k; if (h < 0) return 0; k = Fread(h, 39, b); Fclose(h); b[k < 0 ? 0 : k] = 0; return !strcmp(b, t); }
int main(int argc, char **argv)
{
    _DTA d; long r, h; char b[200]; struct stat *x = (void *)b; int n = 0;
    o = fopen("C:\\LN.LOG", "w");
    fprintf(o, "Dpathconf %ld %ld %ld\n", Dpathconf("C:\\", 3), Dpathconf("C:\\", 5), Dpathconf("C:\\", 6));
    T("names 0", dir("C:\\LN", 0, "My long name.text"));
    T("names 1", !dir("C:\\LN", 1, "My long name.text"));
    T("open long", is("C:\\LN\\My long name.text", "one"));
    T("open long, other case", is("c:\\ln\\MY LONG NAME.TEXT", "one"));
    Fsetdta(&d);
    for (r = Fsfirst("C:\\LN\\*.*", 0x17); !r; r = Fsnext()) { fprintf(o, "      <%s>\n", d.dta_name); n++; }
    fprintf(o, "      %d\n", n);
    T("Fsfirst *.TEX", !Fsfirst("C:\\LN\\*.TEX", 0)); strcpy(alias, d.dta_name); T("8.3", strlen(alias) < 13 && strchr(alias, '~'));
    sprintf(b, "C:\\LN\\%s", alias); T("open 8.3", is(b, "one"));
    T("Fsfirst long", !Fsfirst("C:\\LN\\Document-2.txt", 0)); strcpy(alias2, d.dta_name);
    T("not there", Fopen("C:\\LN\\Document-9.txt", 0) == -33);
    T("not guessed", Fopen("C:\\LN\\SETTINGS.INF", 0) == -33);
    T("create 8.3 beside long", !put("C:\\LN\\SETTINGS.INF", "new") && is("C:\\LN\\SETTINGS.INF", "new") && is("C:\\LN\\settings-old.inf", "old"));
    T("create long", !put("C:\\LN\\A very long new name.with.dots", "two") && is("C:\\LN\\A very long new name.with.dots", "two"));
    T("two like DOCUMENT", is("C:\\LN\\Document-1.txt", "d1") && is("C:\\LN\\Document-2.txt", "d2"));
    sprintf(b, "C:\\LN\\%s", alias2); T("delete by 8.3", !Fdelete(b) && !is("C:\\LN\\Document-2.txt", "d2") && is("C:\\LN\\Document-1.txt", "d1"));
    T("rename", !Frename(0, "C:\\LN\\Document-1.txt", "C:\\LN\\Another document.txt") && is("C:\\LN\\Another document.txt", "d1"));
    T("rename case", !Frename(0, "C:\\LN\\Another document.txt", "C:\\LN\\ANOTHER Document.txt") && dir("C:\\LN", 0, "ANOTHER Document.txt"));
    T("rename onto", Frename(0, "C:\\LN\\SETTINGS.INF", "C:\\LN\\settings-old.inf") == -36);
    T("mkdir", !Dcreate("C:\\LN\\A new folder") && !put("C:\\LN\\A new folder\\inside it.txt", "in"));
    T("chdir", !Dsetdrv(2) + 1 && !Dsetpath("C:\\LN\\A new folder") && is("inside it.txt", "in") && is("..\\SETTINGS.INF", "new"));
    r = Dgetcwd(b, 0, 200); fprintf(o, "      cwd %s\n", b); T("cwd", !r && strstr(b, "A new folder"));
    r = Fxattr(0, "C:\\LN\\A new folder", (void *)b); T("Fxattr", !r && (*(unsigned short *)b & 0170000) == 0040000);
    T("rmdir not empty", Ddelete("C:\\LN\\A new folder") < 0); Dsetpath("C:\\");
    T("rmdir", !Fdelete("C:\\LN\\A new folder\\inside it.txt") && !Ddelete("C:\\LN\\A new folder"));
    T("U:", is("U:\\c\\LN\\My long name.text", "one"));
    T("umlaut", is("C:\\LN\\Gr\x81n und blau.txt", "gr"));
    T("too long", Fopen("C:\\LN\\xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", 0) < 0);
    { char c[2] = { 0, 0 }; r = Pexec(0, "C:\\LN\\A program with a name.tos", c, 0); T("Pexec", r == 7); }
    h = Fopen("C:\\LN\\My long name.text", 0); r = Fcntl(h, b, 0x4600); T("FSTAT", !r && *(long *)(b + 16) == 3); Fclose(h);
    fprintf(o, "%d WRONG\n", bad); fclose(o); return 0;
}
