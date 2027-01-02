/*
 * forms.c - a SpIDE project's forms for a native program
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 *   forms FORMS.S OUT.S MAIN.C
 * spform (spasm/ide) writes the forms for the 68000: words and longs, one for each field of lib/form.h's
 * structures.  This makes the same for the compiler of this computer: addresses and longs have 64 bits and lie where the
 * compiler expects them.  OUT.S is for its assembler, and MAIN.C has main().
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { LINE = 20000, CONTROL = 30, ENTRY = 6 };         /* so many fields has a CONTROL, a MENUITEM */
#ifdef __APPLE__
#define C_NAME(s) (s)
#define LOCAL "L"
#else
#define C_NAME(s) ((s) + 1)                             /* without the _ that other systems put before each name */
#define LOCAL ".L"
#endif

static char **line, form[80], calls[8][80];
static int lines, ncalls;
static FILE *out;

static void fail(const char *why, const char *s)
{
	fprintf(stderr, "forms: %s: %s\n", why, s);
	exit(1);
}

/* a name or a number as the assembler here wants it */
static const char *name(const char *s)
{
	static char b[200];

	if (*s == '.')
		snprintf(b, sizeof(b), LOCAL "%s_%s", form, s + 1);
	else if (*s == '_')
		snprintf(b, sizeof(b), "%s", C_NAME(s));
	else
		snprintf(b, sizeof(b), "%s", s);
	return b;
}

static void label(const char *s)
{
	if (*s != '.')
		fprintf(out, "\t.globl\t%s\n", name(s));
	fprintf(out, "%s:\n", name(s));
}

/* names of controls: "_main_list equ _frm_main+184+96*k", already added up.  The one with the number k of this form */
static void control_names(int k)
{
	char a[100], b[100];
	int i;
	long at;

	for (i = 0; i < lines; i++)
		if (sscanf(line[i], "%99[^\t ] equ %99[^+]+%ld", a, b, &at) == 3 && !strcmp(b, form) && at == 184 + 96L * k)
			label(a);
}

int main(int argc, char **argv)
{
	static char b[LINE];
	FILE *f;
	int i, k, in_controls = 0, in_menu = 0, fields = 0, control = 0, text = 1;

	if (argc != 4 || !(f = fopen(argv[1], "r")))
		fail("usage", "forms FORMS.S OUT.S MAIN.C");
	while (fgets(b, sizeof(b), f))
	{
		if (!(lines & 1023) && !(line = realloc(line, (size_t)(lines + 1024) * sizeof(*line))))
			return 1;
		b[strcspn(b, "\r\n")] = 0;
		line[lines++] = strdup(b);
	}
	fclose(f);
	if (!(out = fopen(argv[2], "w")))
		fail("cannot write", argv[2]);
	fprintf(out, "\t.data\n");
	for (i = 0; i < lines; i++)
	{
		char *s = line[i], *p, op[20] = "", lab[100] = "";
		int big = 0;

		if (*s == ';' || !*s)
			continue;
		if (*s != '\t')
		{
			for (k = 0; s[k] && s[k] != ':' && !isspace((unsigned char)s[k]) && k < 99; k++)
				lab[k] = s[k];
			lab[k] = 0;
			s += k + (s[k] == ':');
		}
		s += strspn(s, "\t ");
		if (!strncmp(s, "equ", 3))
			continue;
		sscanf(s, "%19s", op);
		s += strlen(op);
		s += strspn(s, "\t ");
		if (!strcmp(op, "section"))
		{
			text = !strcmp(s, "text");
			continue;
		}
		if (text)                       /* main: calls, one after the other */
		{
			if ((!strcmp(op, "jsr") || !strcmp(op, "jmp") || !strcmp(op, "bsr")) && ncalls < 8)
				snprintf(calls[ncalls++], 80, "%s", s + 1);
			continue;
		}
		if (*lab)
		{
			if (*lab != '.')
				snprintf(form, sizeof(form), "%s", lab);
			if (strcmp(op, "dc.b"))
				fprintf(out, "\t.balign\t8\n");
			label(lab);
			in_controls = !strcmp(lab, ".c");
			in_menu = !strcmp(lab, "_app_menu") || (in_menu && !strncmp(lab, "_menu_", 6));
			fields = 0;
			if (in_controls)
				control_names(control = 0);
		}
		if (!*op || !strcmp(op, "even"))
			continue;
		if (!strcmp(op, "incbin"))
		{
			fprintf(out, "\t.incbin\t%s\n", s);
			continue;
		}
		if (!strncmp(op, "dcb.", 4))
		{
			long n = strtol(s, &p, 10);

			fprintf(out, "%s", op[4] == 'l' ? "\t.balign\t8\n" : "");
			fprintf(out, op[4] == 'l' ? "\t.fill\t%ld, 8, %s\n" : "\t.fill\t%ld, 2, %s\n", n, p + 1);
			fields += (int)n;
			goto end;
		}
		if (strncmp(op, "dc.", 3))
			fail("not known", line[i]);
		if (op[3] == 'b')
		{
			fprintf(out, "\t.byte\t%s\n", s);
			continue;
		}
		if (op[3] == 'l')               /* the size of a file that follows stays as it is: lib/image.c */
		{
			big = !(i + 1 < lines && strstr(line[i + 1], "incbin"));
			fprintf(out, big ? "\t.balign\t8\n" : "\t.balign\t4\n");
		}
		for (p = strtok(s, ","); p; p = strtok(NULL, ","))
		{
			fprintf(out, op[3] == 'w' ? "\t.short\t%s\n" : big ? "\t.quad\t%s\n" : "\t.long\t%s\n", name(p));
			fields++;
		}
end:
		if (in_controls && fields >= CONTROL)
		{
			fprintf(out, "\t.balign\t8\n");
			fields = 0;
			control_names(++control);
		}
		if (in_menu && fields >= ENTRY)
		{
			fprintf(out, "\t.balign\t8\n");
			fields = 0;
		}
	}
#ifdef __linux__
	fprintf(out, "\t.section\t.note.GNU-stack,\"\",%%progbits\n");
#endif
	fclose(out);
	if (!(out = fopen(argv[3], "w")))
		fail("cannot write", argv[3]);
	fprintf(out, "/* made by SpriNTtoMac's native/spide/forms.c: changes here are lost */\n");
	for (i = 0; i < ncalls; i++)
		fprintf(out, "int %s();\n", calls[i]);
	fprintf(out, "void _sp_args(int argc, char **argv);\nint main(int argc, char **argv)\n{\n\t_sp_args(argc, argv);\n");
	for (i = 0; i < ncalls; i++)
		fprintf(out, i < ncalls - 1 ? "\t%s(argc, argv);\n" : "\treturn %s(argc, argv);\n", calls[i]);
	fprintf(out, "}\n");
	fclose(out);
	return 0;
}
