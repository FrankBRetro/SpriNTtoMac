/*
 * tips.c - reads STAPLEY.TXT: what he says, when, and what he can do about it
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stapley.h"

#define MOST 240

TIP tips[MOST];
int tip_count;
static char path[128];


/* the rest of the line behind 'word', or NULL */
static char *after(char *line, const char *word)
{
    int n = strlen(word);

    if (strncmp(line, word, n) || (line[n] != ' '))
        return NULL;
    for (line += n; *line == ' '; line++)
        ;

    return line;
}


static void keep(char *d, const char *s, int size)
{
    strncpy(d, s, size - 1);
    d[size - 1] = '\0';
}


int tips_read(const char *file)
{
    char line[256], *p;
    TIP *t = NULL;
    int script = 0;
    FILE *f;

    keep(path, file, sizeof(path));
    tip_count = 0;
    f = fopen(file, "rb");
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f))
    {
        line[strcspn(line, "\r\n")] = '\0';
        if (script)
        {
            script = strcmp(line, "END") != 0;
            continue;
        }
        if ((line[0] == ';') || !line[0])
            continue;
        if ((p = after(line, "APP")) != NULL)
        {
            if (tip_count == MOST)
                break;
            t = &tips[tip_count++];
            memset(t, 0, sizeof(*t));
            t->when = 'T';
            t->n = 5;
            t->again = 600;
            keep(t->app, p, sizeof(t->app));
        }
        if (!t)
            continue;
        if ((p = after(line, "WHEN")) != NULL)
        {
            t->when = *p;
            p += strcspn(p, " ");
            while (*p == ' ')
                p++;
            t->n = atoi(p);
            keep(t->run, p, sizeof(t->run));
        }
        else if ((p = after(line, "TITLE")) != NULL)
            keep(t->title, p, sizeof(t->title));
        else if ((p = after(line, "SAY")) != NULL)
        {
            if (t->say[0])
                strncat(t->say, "|", sizeof(t->say) - strlen(t->say) - 1);
            strncat(t->say, p, sizeof(t->say) - strlen(t->say) - 1);
        }
        else if ((p = after(line, "AGAIN")) != NULL)
            t->again = atoi(p);
        else if (!strcmp(line, "IF"))
        {
            t->check = ftell(f);
            script = 1;
        }
        else if ((p = after(line, "DO")) != NULL)
        {
            keep(t->button, p, sizeof(t->button));
            t->script = ftell(f);
            script = 1;
        }
    }
    fclose(f);

    return tip_count;
}


/*
 * What every script has: it ends quietly if a port is not there or a program does not want
 * to, and can say something with "call tell 'text'".  One that finds out whether something
 * fits says "call yes", perhaps with another text and what is on the button.
 */
int tips_script(const TIP *t, int check, const char *to)
{
    static const char before[] =
        "/* Stapley has written this */\r\n"
        "options results\r\ntrace off\r\nsignal on syntax\r\n";
    static const char behind[] =
        "exit 0\r\n"
        "syntax:\r\n"
        "call tell 'That did not work, I am afraid.|I blame the printer.'\r\n"
        "exit 5\r\n";
    static const char no[] =
        "call reply 'NO'\r\n"
        "exit 0\r\n"
        "syntax:\r\n"
        "call reply 'NO'\r\n"
        "exit 5\r\n"
        "yes:\r\n"
        "call reply 'YES' || '0d0a'x || arg(1) || '0d0a'x || arg(2)\r\n"
        "exit 0\r\n"
        "only:\r\n"
        "call reply 'YES' || '0d0a'x || arg(1) || '0d0a'x || '-'\r\n"
        "exit 0\r\n"
        "no:\r\n"
        "call reply 'NO'\r\n"
        "exit 0\r\n"
        "reply: procedure\r\n"
        "parse arg text\r\n"
        "if open('told', 'C:\\STAPLEY\\YES.NEW', 'W') then do\r\n"
        "  call writeln 'told', text; call close 'told'\r\n"
        "end\r\n"
        "return\r\n";
    static const char both[] =
        "tell: procedure\r\n"
        "parse arg text\r\n"
        "if open('told', 'C:\\STAPLEY\\TOLD.NEW', 'W') then do\r\n"
        "  call writeln 'told', text; call close 'told'\r\n"
        "end\r\n"
        "return\r\n"
        "/* starts a program and waits for its port */\r\n"
        "port: procedure\r\n"
        "parse arg name, program\r\n"
        "if show('P', name) then return 1\r\n"
        "address command 'RUN' program\r\n"
        "do 60 until show('P', name); call delay 10; end\r\n"
        "return show('P', name)\r\n"
        "/* has he talked about that already?  From now on he has */\r\n"
        "seen: procedure\r\n"
        "parse arg mark\r\n"
        "list = noted('SEEN.TXT')\r\n"
        "if pos('~' || mark || '~', list) > 0 then return 1\r\n"
        "call note 'SEEN.TXT', right(list || mark || '~', 400, '~')\r\n"
        "return 0\r\n"
        "note: procedure\r\n"
        "parse arg name, what\r\n"
        "if open('note', 'C:\\STAPLEY\\' || name, 'W') then do\r\n"
        "  call writeln 'note', what; call close 'note'\r\n"
        "end\r\n"
        "return\r\n"
        "noted: procedure\r\n"
        "parse arg name\r\n"
        "line = ''\r\n"
        "if open('note', 'C:\\STAPLEY\\' || name, 'R') then do\r\n"
        "  line = readln('note'); call close 'note'\r\n"
        "end\r\n"
        "return line\r\n"
        "/* MShell's tabs, the one in front first */\r\n"
        "tabs: procedure\r\n"
        "address 'AES.1' 'WINDOWS'\r\n"
        "parse var result ' A ' . n ':'\r\n"
        "address 'MSHELL.1' 'TABS'\r\n"
        "list = result; first = ''\r\n"
        "do while list <> ''\r\n"
        "  parse var list one ';' list\r\n"
        "  if word(one, 1) = n then first = one || ';' || first\r\n"
        "  else first = first || one || ';'\r\n"
        "end\r\n"
        "return first\r\n";
    char line[256];
    FILE *f = fopen(path, "rb"), *o;

    if (!f)
        return 0;
    o = fopen(to, "wb");
    if (!o)
    {
        fclose(f);
        return 0;
    }
    fputs(before, o);
    fseek(f, check ? t->check : t->script, SEEK_SET);
    while (fgets(line, sizeof(line), f) && strncmp(line, "END", 3))
        fputs(line, o);
    fputs(check ? no : behind, o);
    fputs(both, o);
    fclose(o);
    fclose(f);

    return 1;
}
