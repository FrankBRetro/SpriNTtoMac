/*
 * loupe.c - a magnifying glass that lies on top of everything else
 *
 * It draws nothing.  Its window is empty, and the Mac shows what is below it in another way:
 * larger, soft, sharp, in blocks and so on (px_lens() in host/pixel.h).  That is part of
 * putting the windows together, so all below goes on living.  Two of them, one above the
 * other, magnify each other.
 *
 *   LOUPE [way [times]]        0 to 9, and 1 to 16
 *
 * Drag it with the mouse; a click takes the next way, the right button has a menu.
 *
 * SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 */
#include <gem.h>
#include <osbind.h>
#include <mintbind.h>
#include <stdlib.h>
#include <string.h>

#define WF_GLASS    0x5753              /* our AES: see its aesdefs.h */
#define WF_TAB      0x5755
#define FLOATS      8                   /* above the others, and never active */
#define FOR_ALL     16
#define MV_LENS     108

#define WAYS        10
#define LEAST       48                  /* half its width */
#define MOST        230

enum { TIMES = WAYS + 2, GLASS_MORE, GLASS_LESS, ANOTHER = GLASS_LESS + 2, AWAY, LINES };

static const char *const text[LINES] =
{
    "  Magnify", "  Blocks", "  Soft", "  Sharp", "  Relief", "  Edges", "  Negative", "  Television", "  Comic",
    "  Water", "------------------", "  Next strength", "  Larger glass", "  Smaller glass", "------------------",
    "  Another one", "  Put it away"
};
static const short strength[] = { 256, 384, 512, 768, 1024, 1536, 2048 };
#define STRENGTHS   ((int)(sizeof(strength) / sizeof(strength[0])))

static short window = -1, way, times = 512, radius = 84;
static GRECT at, desk;

typedef struct
{
    long magic;
    long (*id)(const char *name);
    long (*call)(long what, ...);
} NATFEATS;

static NATFEATS *nf;
static long feature, ask[6];


static long find_mac(void)
{
    unsigned long *c = *(unsigned long **)0x5a0L;

    for ( ; c && c[0]; c += 2)
        if (c[0] == 0x5f5f4e46UL)       /* __NF */
            nf = (NATFEATS *)c[1];
    if (nf && (nf->magic == 0x20021021L))
        feature = nf->id("SPRINTTOMAC");

    return 0;
}


static long tell_mac(void)
{
    return nf->call(feature + MV_LENS, ask[0], ask[1], ask[2], ask[3], ask[4], ask[5]);
}


static long hz200(void)
{
    return *(volatile long *)0x4ba;
}


/* the glass is at the upper left of the window, its handle goes to the lower right */
#define MIDDLE(r)   ((r) * 9 / 8 + 4)
#define WINDOW(r)   ((r) * 9 / 8 + (r) * 2 + 10)

static int show(short r)
{
    ask[0] = window;
    ask[1] = way;
    ask[2] = r;
    ask[3] = (long)MIDDLE(radius) << 16 | MIDDLE(radius);
    ask[4] = times;
    ask[5] = Supexec(hz200) * 5;

    return Supexec(tell_mac) == 1;
}


static void put(void)
{
    wind_set(window, WF_CURRXYWH, at.g_x, at.g_y, at.g_w, at.g_h);
}


static void size(int by)
{
    short was = MIDDLE(radius);

    radius += by;
    if (radius < LEAST)
        radius = LEAST;
    if (radius > MOST)
        radius = MOST;
    at.g_x += was - MIDDLE(radius);     /* its middle stays */
    at.g_y += was - MIDDLE(radius);
    at.g_w = at.g_h = WINDOW(radius);
    put();
    show(radius);
}


static void stronger(void)
{
    int i;

    for (i = 0; (i < STRENGTHS) && (strength[i] <= times); i++)
        ;
    times = strength[i % STRENGTHS];
}


/* the button went down on it: it is moved, or it was a click */
static void grabbed(void)
{
    short x, y, x0, y0, k, d, moved = 0;

    graf_mkstate(&x0, &y0, &k, &d);
    for (;;)
    {
        graf_mkstate(&x, &y, &k, &d);
        if (!(k & 1))
            break;
        if ((moved && ((x != x0) || (y != y0))) || (abs(x - x0) > 3) || (abs(y - y0) > 3))
        {
            moved = 1;
            at.g_x += x - x0;
            at.g_y += y - y0;
            x0 = x;
            y0 = y;
            put();
        }
        show(radius);
        evnt_timer(5L);
    }
    if (!moved)
        way = (way + 1) % WAYS;
}


static int menu(short x, short y)
{
    static OBJECT tree[LINES + 1];
    static char line[LINES][24];
    static char path[128];
    static char tail[2] = { 0, 0 };
    MENU from, chosen;
    short i, cw, ch, d, k;

    graf_handle(&cw, &ch, &d, &d);
    do
    {
        evnt_timer(10L);
        graf_mkstate(&d, &d, &k, &d);
    } while (k & 3);
    memset(tree, 0, sizeof(tree));
    for (i = 0; i <= LINES; i++)
    {
        tree[i].ob_next = i ? (i < LINES ? i + 1 : 0) : -1;
        tree[i].ob_head = i ? -1 : 1;
        tree[i].ob_tail = i ? -1 : LINES;
        tree[i].ob_type = i ? G_STRING : G_BOX;
        tree[i].ob_width = 18 * cw;
        tree[i].ob_height = i ? ch : LINES * ch;
        tree[i].ob_y = i ? (i - 1) * ch : 0;
        if (i)
        {
            strcpy(line[i - 1], text[i - 1]);
            tree[i].ob_spec.free_string = line[i - 1];
            if (text[i - 1][0] == '-')
                tree[i].ob_state = OS_DISABLED;
        }
        else
            tree[i].ob_spec.index = 0x00ff1100L;
    }
    tree[way + 1].ob_state = OS_CHECKED;
    tree[LINES].ob_flags = OF_LASTOB;
    from.mn_tree = tree;
    from.mn_menu = 0;
    from.mn_item = way + 1;
    from.mn_scroll = 0;
    from.mn_keystate = 0;
    if (!menu_popup(&from, x, y, &chosen))
        return 1;
    if (chosen.mn_item <= WAYS)
        way = chosen.mn_item - 1;
    else if (chosen.mn_item == TIMES)
        stronger();
    else if (chosen.mn_item == GLASS_MORE)
        size(radius / 4);
    else if (chosen.mn_item == GLASS_LESS)
        size(-radius / 5);
    else if (chosen.mn_item == ANOTHER)
    {
        strcpy(path, "LOUPE.APP");
        if (shel_find(path))
            shel_write(1, 1, 1, path, tail);
    }
    else if (chosen.mn_item == AWAY)
        return 0;

    return 1;
}


int main(int argc, char **argv)
{
    short msg[8], ev, d, x, y, k, id;

    id = appl_init();
    if (id < 0)
        return 1;
    graf_mouse(ARROW, NULL);
    Supexec(find_mac);
    if (argc > 1)
        way = abs(atoi(argv[1])) % WAYS;
    if (argc > 2)
        times = (short)(abs(atoi(argv[2])) * 256);
    if ((times < 256) || (times > 4096))
        times = 512;
    wind_get(0, WF_WORKXYWH, &desk.g_x, &desk.g_y, &desk.g_w, &desk.g_h);
    at.g_w = at.g_h = WINDOW(radius);
    at.g_x = desk.g_x + desk.g_w / 3 + (id * 37) % 120;
    at.g_y = desk.g_y + desk.g_h / 5 + (id * 23) % 90;
    window = wind_create(0, at.g_x, at.g_y, at.g_w, at.g_h);
    if ((window <= 0) || !feature || !show(radius))
    {
        form_alert(1, "[1][This glass needs SpriNTtoMac,|and a workspace whose windows|are layers.][ Oh ]");
        if (window > 0)
            wind_delete(window);
        appl_exit();
        return 1;
    }
    wind_set(window, WF_TAB, FLOATS, 0, 0, 0);
    wind_set(window, WF_GLASS, 0, 0, 0, 0);
    wind_open(window, at.g_x, at.g_y, at.g_w, at.g_h);

    for (;;)
    {
        show(radius);
        ev = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, way == 9 ? 20 : 60,
                        &x, &y, &k, &d, &d, &d);
        if (!(ev & MU_MESAG))
        {
            graf_mkstate(&x, &y, &k, &d);
            if ((k & 2) && (x >= at.g_x) && (y >= at.g_y) && (x < at.g_x + at.g_w) && (y < at.g_y + at.g_h) && !menu(x, y))
                break;
            continue;
        }
        if ((msg[0] == AP_TERM) || (msg[0] == WM_CLOSED))
            break;
        if ((msg[0] == WM_TOPPED) && (msg[3] == window))
            grabbed();
        if ((msg[0] == WM_MOVED) && (msg[3] == window))
        {
            at.g_x = msg[4];
            at.g_y = msg[5];
            put();
        }
    }
    show(0);
    wind_close(window);
    wind_delete(window);
    appl_exit();

    return 0;
}
