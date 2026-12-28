/*
 * tour.c - TOUR.PRG: a box with what the tour shows, to tick, then it starts STREX
 * with the script that does it: TOUR.REX, beside this program
 *
 *   TOUR.PRG chapter ...   starts at once with these; -chapter: with all but this; ALL
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <gem.h>
#include <osbind.h>
#include <string.h>

#define PLACE "C:\\STREX\\"

static const struct { const char *word, *text; } chapters[] =
{
    { "WINDOWS", "   Windows as layers, moved while they draw" },
    { "THEMES",  "   Nine other systems, with programs at work" },
    { "LOOKS",   "   Another theme in each workspace" },
    { "GLASS",   "   Seeing through windows, dialogs and menus" },
    { "SHELLS",  "   MShell as Unix, Amiga, VMS, CP/M and DOS" },
    { "JOBS",    "   Jobs in the shell: stop, go on, end" },
    { "DEMOS",   "   Ten demos at once" },
    { "CPUS",    "   Processors, switched off and on" },
    { "LOAD",    "   40 programs that never wait" },
    { "SPACES",  "   Workspaces, pulled down with the mouse" },
    { "SMALL",   "   The ST's low resolution in a window" },
    { "WORD",    "   EdWord: small, large and smooth" },
    { "HIRES",   "   The ST's high resolution, up to Retina" },
    { "DOCK",    "   The dock, also over an ST's screen" },
    { "EXPOSE",  "   All windows and workspaces at a glance" },
    { "LOUPE",   "   A magnifying glass, and one for that" },
    { "APPS",    "   All the programs made with SpIDE" },
    { "PC",      "   A PC with its own GEM, EdWord and Fbench" },
    { "SOUND",   "   Modules, MIDI and the mixer" },
    { "GAMES",   "   Spectrum and ST games, if there are any" },
    { "AMIGA",   "   An Amiga demo in UAE, if there is one" },
    { "WATER",   "   Windows that sink and rise" },
    { "BUILD",   "   A program designed and built with SpIDE" },
    { "STAPLEY", "   Stapley, and what can be done about him" },
};
#define N ((int)(sizeof(chapters) / sizeof(chapters[0])))

enum { TITLE = 1, NOTE1, NOTE2, FIRST, START = FIRST + N, CANCEL, NOBJ };

static OBJECT box[NOBJ];
static char path[128], line[130];


/* what Stapley made the last time, so that he can begin again: only this folder, and only files in it */
static void clear(void)
{
    static const char folder[] = "C:\\TOUR\\BUTTON";
    _DTA dta, *was = Fgetdta();
    char name[64];

    Fsetdta(&dta);
    strcpy(name, folder);
    strcat(name, "\\*.*");
    while (Fsfirst(name, 0) == 0)
    {
        char file[64];

        strcpy(file, folder);
        strcat(file, "\\");
        strcat(file, dta.dta_name);
        if (Fdelete(file) < 0)
            break;
    }
    Ddelete(folder);
    Fsetdta(was);
}


static int run(const char *program, const char *arg)
{
    line[0] = strlen(arg);
    strcpy(line + 1, arg);

    return shel_write(1, 1, 100, (char *)program, line);
}


static void object(int i, int type, int flags, long spec, int x, int y, int w, int h)
{
    OBJECT *o = box + i;

    o->ob_next = (i == NOBJ - 1) ? ROOT : i + 1;
    o->ob_head = o->ob_tail = -1;
    o->ob_type = type;
    o->ob_flags = flags;
    o->ob_state = 0;
    o->ob_spec.index = spec;
    o->ob_x = x;
    o->ob_y = y;
    o->ob_width = w;
    o->ob_height = h;
}


/* the box; arg gets the chapters.  0: not now */
static int ask(char *arg)
{
    short x, y, w, h, cw, ch, d, r, i, n;

    graf_handle(&cw, &ch, &d, &d);
    object(ROOT, G_BOX, OF_FL3DBAK, 0x00021100L, 0, 0, 50 * cw, (N + 8) * ch);
    box[ROOT].ob_next = -1;
    box[ROOT].ob_head = 1;
    box[ROOT].ob_tail = NOBJ - 1;
    box[ROOT].ob_state = OS_OUTLINED;
    object(TITLE, G_STRING, 0, (long)"A tour of SpriNTtoMac", 2 * cw, ch, 21 * cw, ch);
    object(NOTE1, G_STRING, 0, (long)"It moves the mouse by itself: please let it.", 2 * cw, 2 * ch + ch / 2, 44 * cw, ch);
    object(NOTE2, G_STRING, 0, (long)"This is what it shows:", 2 * cw, 3 * ch + ch / 2, 22 * cw, ch);
    for (i = 0; i < N; i++)
    {
        object(FIRST + i, G_STRING, OF_SELECTABLE | OF_TOUCHEXIT, (long)chapters[i].text, 3 * cw, 5 * ch + i * ch, 45 * cw, ch);
        box[FIRST + i].ob_state = OS_CHECKED;
    }
    object(START, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT, (long)"Start", 22 * cw, (N + 6) * ch, 11 * cw, ch + 2);
    object(CANCEL, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, (long)"Not now", 36 * cw, (N + 6) * ch, 11 * cw, ch + 2);

    form_center(box, &x, &y, &w, &h);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    objc_draw(box, ROOT, 8, x, y, w, h);
    for (;;)
    {
        r = form_do(box, 0) & 0x7fff;
        if (r >= START)
            break;
        /* a tick in front of it, or none */
        if (r >= FIRST)
        {
            box[r].ob_state = (box[r].ob_state & OS_CHECKED) ^ OS_CHECKED;
            objc_draw(box, ROOT, 8, box[ROOT].ob_x + box[r].ob_x, box[ROOT].ob_y + box[r].ob_y, box[r].ob_width,
                      box[r].ob_height);
        }
    }
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
    if (r != START)
        return 0;
    for (i = n = 0; i < N; i++)
        n += (box[FIRST + i].ob_state & OS_CHECKED) != 0;
    if (!n)
        return 0;
    /* a command line has 125 letters: the shorter list, of what to show or of what not */
    for (i = 0; (n < N) && (i < N); i++)
        if (((box[FIRST + i].ob_state & OS_CHECKED) != 0) == (n <= N / 2))
        {
            strcat(arg, (n <= N / 2) ? " " : " -");
            strcat(arg, chapters[i].word);
        }

    return 1;
}


int main(int argc, char **argv)
{
    static char arg[256];
    int i;

    appl_init();
    graf_mouse(ARROW, NULL);
    path[0] = 'A' + Dgetdrv();
    path[1] = ':';
    Dgetpath(path + 2, 0);
    strcat(path, "\\TOUR.REX");
    if (Fattrib(path, 0, 0) < 0)
        strcpy(path, "C:\\TOUR\\TOUR.REX");
    if ((Fattrib(PLACE "RX.PRG", 0, 0) < 0) || (Fattrib(path, 0, 0) < 0))
    {
        form_alert(1, "[1][The tour needs STREX in C:\\STREX|and TOUR.REX beside TOUR.PRG.][ OK ]");
        appl_exit();
        return 1;
    }
    strcpy(arg, "-m 0 -q ");
    strcat(arg, path);
    if (argc > 1)
    {
        for (i = 1; (i < argc) && (strlen(arg) + strlen(argv[i]) < 120); i++)
            if (strcmp(argv[i], "ALL"))
            {
                strcat(arg, " ");
                strcat(arg, argv[i]);
            }
    }
    else if (!ask(arg))
    {
        appl_exit();
        return 0;
    }
    clear();
    if (appl_find("REXXD   ") < 0)
    {
        run(PLACE "REXXD.PRG", "");
        for (i = 0; (i < 50) && (appl_find("REXXD   ") < 0); i++)
            evnt_timer(100L);
        evnt_timer(500L);
    }
    run(Fattrib(PLACE "RX030.PRG", 0, 0) < 0 ? PLACE "RX.PRG" : PLACE "RX030.PRG", arg);
    evnt_timer(1000L);                /* it wants to find us alive */
    appl_exit();

    return 0;
}
