/*
 * protest.c - what a program may do with memory, and what not: for memprot=log (host/guard.c).
 * Each line says what is expected; the log on the Mac has to agree.  Does no harm: it writes back what it has read.
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING
 */
#include <mint/osbind.h>
#include <mint/mintbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile long own = 1;

static void touch(const char *what, volatile long *p, int bad)
{
	long v;

	printf("%s %s at %08lx\n", bad ? "FAULT" : "fine ", what, (long)p);
	fflush(stdout);
	v = *p;
	*p = v;
}

int main(int argc, char **argv)
{
	long stack = 0, *a, *b;
	char line[130];

	if (argc > 1)                   /* started by itself, with an address of the first one */
	{
		touch("another program's Malloc", (long *)strtol(argv[1], NULL, 16), 1);
		touch("another program's Malloc for all", (long *)strtol(argv[2], NULL, 16), 0);
		return 0;
	}
	a = (long *)Mxalloc(1000L, 3);
	touch("own data", &own, 0);
	touch("own stack", &stack, 0);
	touch("Malloc", a, 0);
	touch("the end of Malloc", a + 249, 0);
	b = (long *)Mxalloc(200000L, 3);
	Mfree(b);
	touch("given back", b + 1000, 1);
	b = (long *)Mxalloc(1000L, 0x23);
	touch("Malloc for all", b, 0);
	sprintf(line + 1, "%lx %lx", (long)a, (long)b);
	line[0] = (char)strlen(line + 1);
	Pexec(0, "C:\\PROTEST.TOS", line, 0L);
	printf("done\n");
	return 0;
}
