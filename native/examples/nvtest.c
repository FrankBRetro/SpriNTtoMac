/*
 * nvtest.c - a test of native programs, for a terminal
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 *   nvtest            all tests, and how long a call takes
 *   nvtest crash      writes where no memory is
 *   nvtest exit <n>   ends with n
 *   nvtest spin       works until somebody ends it
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <mint/osbind.h>
#include <sprint64.h>

static int bad;

static void check(const char *what, int ok)
{
	printf("%-28s %s\n", what, ok ? "ok" : "WRONG");
	bad += !ok;
}

static double now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

int main(int argc, char **argv)
{
	static char big[1000000], back[1000000];
	char line[100];
	volatile double x = 0;
	double t;
	void *m;
	FILE *f;
	short p[2];
	long h, r;
	int i;

	if (argc > 1 && !strcmp(argv[1], "crash"))
		for (m = NULL; ; m = (char *)m + 4096)
			*(volatile char *)m = 1;
	if (argc > 2 && !strcmp(argv[1], "exit"))
		return atoi(argv[2]);
	if (argc > 1 && !strcmp(argv[1], "spin"))
		for (printf("working as %d\n", Pgetpid());; )
			x = x + 1;
	printf("a program with %d bits, process %d of SpriNT, parent %d\n", (int)sizeof(void *) * 8, Pgetpid(), Pgetppid());
	for (i = 1; i < argc; i++)
		printf("argument %d: [%s]\n", i, argv[i]);
	printf("PATH is %s\n", getenv("PATH") ? getenv("PATH") : "not set");

	m = Malloc(100000);
	check("Malloc", m && nv_addr(m) && !nv_addr(big));
	check("Mfree", Mfree(m) == 0);
	for (i = 0; i < (int)sizeof(big); i++)
		big[i] = (char)(i * 7 + i / 999);
	h = Fcreate("NVTEST.TMP", 0);
	check("Fcreate", h >= 0);
	check("Fwrite, 1,000,000 bytes", Fwrite((short)h, sizeof(big), big) == sizeof(big));
	check("Fseek", Fseek(0, (short)h, 0) == 0);
	check("Fread", Fread((short)h, sizeof(back), back) == sizeof(back) && !memcmp(big, back, sizeof(big)));
	check("Fclose", Fclose((short)h) == 0);
	check("Fdelete", Fdelete("NVTEST.TMP") == 0);
	check("Fopen of what is not there", Fopen("NVTEST.TMP", 0) == -33);
	f = nv_fopen("NVTEST.TXT", "w");
	check("nv_fopen", f != NULL);
	if (f)
	{
		fprintf(f, "one %d\ntwo %s\n", 1, "zwei");
		check("fclose", !fclose(f));
		f = nv_fopen("NVTEST.TXT", "r");
		check("fgets", f && fgets(line, sizeof(line), f) && !strcmp(line, "one 1\n")
		               && fgets(line, sizeof(line), f) && !strcmp(line, "two zwei\n") && !fgets(line, sizeof(line), f));
		if (f)
			fclose(f);
		Fdelete("NVTEST.TXT");
	}
	f = fopen("C:\\NVTEST.TXT", "w");
	check("fopen with a drive", f && fputs("direct", f) >= 0 && !fclose(f));
	f = fopen("nvtest.txt", "r");
	check("fopen, small letters", f && fgets(line, sizeof(line), f) && !strcmp(line, "direct"));
	if (f)
		fclose(f);
	check("remove", !remove("C:\\nvtest.txt") && Fopen("C:\\NVTEST.TXT", 0) == -33);
	check("Fpipe", Fpipe(p) == 0 && Fwrite(p[1], 5, "abcd") == 5 && Fread(p[0], 5, line) == 5 && !strcmp(line, "abcd"));
	h = Dopendir(".", 0);
	for (i = 0; h > 0 && Dreaddir(80, h, line) == 0; i++)
		;
	if (h > 0)
		Dclosedir(h);
	check("Dreaddir", i > 0);

	t = now();
	for (i = 0; i < 5000; i++)
		r = Pgetpid();
	(void)r;
	printf("a call and its answer: %.1f us\n", (now() - t) * 1e6 / 5000);
	printf("%s\n", bad ? "THERE ARE ERRORS" : "all is well");
	return bad;
}
