/*
 * more.c - SpIDE's library in native programs: small things that are in files of lib/ which are not used here
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#include <execinfo.h>
#include <signal.h>
#include <unistd.h>
#include <formlow.h>

static unsigned seed = 1;

int _sp_rand(void)
{
	seed = seed * 1103515245 + 12345;
	return seed >> 16 & 32767;
}

void _sp_srand(unsigned n)
{
	seed = n;
}

/* a program that crashes says where, on the Terminal that SpriNTtoMac was started from */
static void crashed(int s)
{
	void *at[40];

	signal(s, SIG_DFL);
	backtrace_symbols_fd(at, backtrace(at, 40), 2);
	raise(s);
}

__attribute__((constructor)) static void watch(void)
{
	void *at[2];

	backtrace(at, 2);               /* (it loads something the first time) */
	signal(SIGSEGV, crashed);
	signal(SIGBUS, crashed);
	signal(SIGABRT, crashed);
}
