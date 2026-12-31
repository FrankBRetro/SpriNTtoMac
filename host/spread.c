/*
 * spread.c - all windows, or all workspaces, side by side: one is chosen with the mouse
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The AES gives a list and asks now and then what has become of it (native feature 47).
 * Meanwhile the mouse and the keyboard are ours: the machine sees nothing of them, and
 * its programs go on working.
 */
#include <time.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "macvdi.h"
#include "layer.h"
#include "small.h"
#include "spread.h"
#include "live.h"
#include "gpu.h"
#include "crew.h"
#include "slide.h"

enum { MV_SPREAD = 47 };        /* 1, list, count, font, 0 or x, y, w, h of an icon: begin; 2: what is it? */
                                /* 0 not yet, -1 nothing, or the number of the entry from 1 */
enum { MOST = 10000, ENTRY = 32, MOVE = 14, GAP = 14, LABEL = 22 };

typedef struct
{
	int x, y, w, h;                 /* there on its screen */
	uint32_t *p;                    /* as one sees it, with how solid it is; w x h */
	size_t room;
} WIN;

typedef struct
{
	int number, id;                 /* workspace; window, or -1: all of the workspace */
	uint32_t base;
	int width, height, planes;      /* its screen */
	char name[100];
	int x, y, w, h;                 /* the window there */
	int tx, ty, tw, th;             /* the tile, in the picture's pixels */
	uint32_t *p;                    /* its picture as it was last, w x h */
	bool good;
	int set, part, last;            /* workspaces that belong together, its place there, 0 to 3; it was there last */
	int card;                       /* of the deck */
	WIN *win;                       /* its windows, the lowest first: they are not in 'p' */
	int wins, win_room;
	int live;                       /* a live picture behind it: its number + 1, and */
	const uint32_t *seen;           /* the one that is in 'p' now */
	int jolt;                       /* the number of the picture when it was pushed, or 0 */
	bool gone;                      /* its workspace has been closed: that memory is somebody else's now */
} TILE;

static TILE tile[MOST];
static int tiles;

/*
 * Each tile is a card, but workspaces that belong together are one for all of them: 1 and 2 above, 3 and 4 below,
 * with a line between them, and as large as that of a single one.  pick: the tile that is chosen in it
 */
typedef struct
{
	int set, cols, rows, pick;
	int x, y, w, h;                 /* side by side: its place, in the picture's pixels */
} CARD;
static CARD cards[MOST];
static int ncards;
static _Atomic bool on;
static int result;                      /* for the AES */
static int frame;                       /* sixtieths of a second since it began */
static int64_t asked;                   /* when the AES has asked last */
#define FORGOTTEN (clock_ns() - asked > 4000000000LL)
static int64_t began, sinks;            /* when that was; since when the panel goes */
static int over = -1;
static double fx, fy;
static _Atomic bool own_arrow;                  /* the Mac shows the pointer itself: then it is never late */

/*
 * The panel: a quarter of the display at most, with all workspaces, which go on.  It jumps out
 * of an icon and goes back into it
 */
enum { POP = 20, SINK = 10 };           /* pictures */
static struct
{
	bool on;
	int ix, iy, iw, ih;             /* the icon, in the pixels of the workspace */
	int x, y, w, h;                 /* where it is, in those of the display */
	int sink;                       /* it goes: so many pictures are left */
	int next;                       /* the tile that gets a new picture next */
	int pop;                        /* pictures until it is there */
	int64_t end, took;              /* when its inside was drawn last, and how long that took, in ns */
	int over;                       /* which one was marked then; -2: draw it again in any case */
	uint32_t *p, *out;
	size_t room, room2;
} panel;

/*
 * Alternate-Tab: a panel in the middle, for as long as Alternate is held.  Tab goes on, with
 * Shift back; then the picture that was chosen becomes that window
 */
static struct
{
	bool on, alt, shift;
	int tabs;                       /* so often until the AES had the list */
	double x, y;                    /* the mouse as it was: only one that moves counts */
	int gone;                       /* the entry that flies to its window, or -1 */
} tasks;

/*
 * The deck, after a long press on the gadget or the menu bar.  The workspace that is shown becomes the first card;
 * the next ones lie behind it in their order, each with its menu bar to be seen, and those before it lie in front of
 * it at the lower edge.  Each is there once.  Screens that belong together are one card, 1 and 2 above, 3 and 4 below
 */
static struct
{
	bool on, held;                  /* held: the button is still down since then */
	bool wet;                       /* it has begun with the sea */
	int cur;                        /* the tile that was shown */
	double from;                    /* where the button went down */
	double open;                    /* 0: the first card is the whole picture; 1: all of them are seen */
	double pos;                     /* the first card; behind it lies the next one */
	int sel;                        /* where that goes */
	int leave;                      /* so many pictures are left (LEAVE), or 0; -1: only the AES has to do it now */
	int64_t left, told;             /* since then; the AES knows since then */
	int answer;
	int last;                       /* the last picture's number */
	int set_out;                    /* since then the first card comes, see apart() */
} deck;
enum { LEAVE = 16, MOST_SEEN = 20 };
static bool button;
static double pressed;

/* side by side: the arrow keys mark one, until the mouse moves again */
static struct
{
	int at;                         /* that one, or -1 */
	int under;                      /* and this one is below the mouse */
	double x, y;
} keyed;

/* the tiles into cards */
static void make_cards(void)
{
	int i, c;

	ncards = 0;
	for (i = 0; i < tiles; i++)
	{
		TILE *t = &tile[i];

		for (c = 0; c < ncards; c++)
			if (t->set && cards[c].set == t->set)
				break;
		if (c == ncards)
		{
			cards[c].set = t->set;
			cards[c].cols = t->set ? 2 : 1;
			cards[c].rows = 1;
			cards[c].pick = i;
			ncards++;
		}
		if (t->part > 1)
			cards[c].rows = 2;
		if (t->last)
			cards[c].pick = i;
		t->card = c;
	}
}

static int64_t clock_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

static int sixtieths(int64_t since)
{
	return 1 + (int)((clock_ns() - since) * 60 / 1000000000);
}

/* what moves goes by the clock: with much to draw there are fewer pictures, but it does not take longer */
static void step(void)
{
	int n;

	if (!began)
		began = clock_ns();
	n = sixtieths(began);
	frame = n > frame ? n : frame + 1;
}

static void leave(int what)
{
	int i;

	if (deck.on)
		live_forget(LIVE_DECK);

	for (i = 0; i < tiles; i++)
	{
		int k;

		for (k = 0; k < tile[i].win_room; k++)
			free(tile[i].win[k].p);
		free(tile[i].win);
		free(tile[i].p);
	}
	memset(tile, 0, sizeof(tile));
	tiles = 0;
	on = false;
	panel.sink = 0;
	panel.on = false;
	deck.on = false;
	tasks.on = false;
	tasks.tabs = 0;
	result = what;
}

void spread_arrow(bool mac)
{
	own_arrow = mac;
}

void spread_reset(void)
{
	leave(-1);
}

bool spread_on(void)
{
	return on;
}

bool spread_panel(void)
{
	return panel.on;
}

/* it is over; a panel is seen for a moment longer */
static void done(int what)
{
	if (deck.on)
	{
		int to = what > 0 ? what - 1 : deck.cur;

		if (deck.leave)
			return;
		deck.sel = tile[to].card;
		cards[deck.sel].pick = to;
		deck.answer = what > 0 ? what : -1;
		deck.leave = LEAVE;
		deck.left = clock_ns();
		deck.held = false;
		return;
	}
	if (!panel.on)
	{
		leave(what);
		return;
	}
	on = false;
	result = what;
	tasks.tabs = 0;
	tasks.gone = what > 0 ? what - 1 : -1;
	panel.sink = SINK;
	sinks = clock_ns();
}

static uint32_t shown_at;                       /* the screen when the view was opened */

/* a workspace is closed (macvdi.c): its last picture stays, but nobody looks into its memory again */
void spread_gone(uint32_t base)
{
	int i;

	for (i = 0; base && i < tiles; i++)
		if (tile[i].base == base)
			tile[i].gone = true;
}

/* somebody else has gone to another workspace while the view was open, a program or STREX: then it ends */
static void moved_on(void)
{
	uint32_t base = macvdi_shown();

	if (on && base != shown_at && !tasks.on && !(deck.on && deck.leave))
		leave(-1);
}

/* the next one that is marked: so many further */
static void further(int by)
{
	if (tiles > 0)
		over = ((over + by) % tiles + tiles) % tiles;
}

static void read_name(char *d, int most, uint32_t addr)
{
	const uint8_t *p = addr ? small_memory(addr, most) : NULL;
	int i;

	for (i = 0; p && i < most - 1 && p[i]; i++)
		d[i] = (char)p[i];
	d[i] = 0;
	while (*d == ' ')
		memmove(d, d + 1, strlen(d));
	for (i = (int)strlen(d); i > 0 && d[i - 1] == ' '; )
		d[--i] = 0;
}

bool spread_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t list;
	int i, n, tabs = tasks.tabs;

	if (what != MV_SPREAD)
		return false;
	*ret = 0;
	if (STMemory_ReadLong(stack) == 2)
	{
		asked = clock_ns();
		if (deck.on && deck.leave < 0)          /* its last picture stays until the workspace is there */
		{
			if (!deck.told)
				deck.told = asked;
			*ret = (uint32_t)deck.answer;
			return true;
		}
		*ret = on ? 0 : (uint32_t)result;
		return true;
	}
	leave(-1);
	list = STMemory_ReadLong(stack + 4);
	n = (int)STMemory_ReadLong(stack + 8);
	if (STMemory_ReadLong(stack) != 1 || n <= 0 || !small_memory(list, (int64_t)(n > MOST ? MOST : n) * ENTRY))
		return true;
	small_font(STMemory_ReadLong(stack + 12));
	panel.iw = (int)STMemory_ReadLong(stack + 24);
	panel.ih = (int)STMemory_ReadLong(stack + 28);
	panel.ix = (int)STMemory_ReadLong(stack + 16);
	panel.iy = (int)STMemory_ReadLong(stack + 20);
	for (i = 0; i < n && i < MOST; i++, list += ENTRY)
	{
		TILE *t = &tile[i];
		uint32_t v;

		t->number = (int)STMemory_ReadLong(list);
		t->id = (int)STMemory_ReadLong(list + 4);
		t->base = STMemory_ReadLong(list + 8);
		v = STMemory_ReadLong(list + 12);
		t->width = (int)(v >> 16);
		t->height = (int)(v & 0xffff);
		t->planes = (int)STMemory_ReadLong(list + 16);
		read_name(t->name, sizeof(t->name), STMemory_ReadLong(list + 20));
		v = STMemory_ReadLong(list + 24);
		t->x = (int16_t)(v >> 16);
		t->y = (int16_t)v;
		v = STMemory_ReadLong(list + 28);
		t->w = (int)(v >> 16);
		t->h = (int)(v & 0xffff);
		if (t->id == -1 && t->x > 0)
		{
			t->set = t->x;
			t->part = t->y & 3;
			t->last = t->w;
		}
		if (t->id < 0)
		{
			t->x = t->y = 0;
			t->w = t->width;
			t->h = t->planes < 16 && t->width > 400 && t->height <= 256 ? 2 * t->height : t->height;
		}
		if (t->w < 1 || t->h < 1 || t->w > 8192 || t->h > 8192)
			t->w = t->h = 16;
	}
	tiles = i;
	make_cards();
	frame = 0;
	asked = clock_ns();
	began = 0;
	over = -1;
	on = true;
	panel.w = 0;
	panel.over = -2;
	panel.end = panel.took = 0;
	panel.pop = POP;
	tasks.on = panel.iw < 0;
	panel.on = tasks.on || (panel.iw > 0 && panel.ih > 0);
	shown_at = macvdi_shown();
	keyed.at = keyed.under = -1;
	keyed.x = fx;
	keyed.y = fy;
	for (i = 0; i < tiles && tile[0].id == -1; i++)
		if (tile[i].base == macvdi_shown())
			keyed.at = i;           /* where one is */
	if (panel.iw == -2)                     /* x: the workspace that is shown */
	{
		tasks.on = panel.on = false;
		memset(&deck, 0, sizeof(deck));
		deck.on = true;
		for (i = 0; i < tiles; i++)
			if (tile[i].number == panel.ix)
				deck.cur = i;
		deck.pos = deck.sel = tile[deck.cur].card;
		cards[deck.sel].pick = deck.cur;
		deck.held = button;
		deck.from = pressed;
	}
	if (tasks.on)
	{
		panel.pop = POP / 2;
		tasks.x = fx;
		tasks.y = fy;
		over = 0;
		further(tabs ? tabs : 1);
	}
	*ret = 1;
	return true;
}

/* ---- the pictures ---- */

/*
 * Rows of pixels, shared among the cores: on a display with many millions of them one core
 * would take so long that the mouse stumbles
 */
static struct { uint32_t *desk, *keep, *out; size_t room; int w, width, height, dots; } all;
enum { ROWS = 24 };                     /* so many in one piece of work */
typedef struct { uint32_t *d; const uint32_t *s; int width, height; size_t to, from; bool solid; } ROWJOB;

static void rows_job(void *arg, int n)
{
	const ROWJOB *j = arg;
	int y, x;

	for (y = n * ROWS; y < (n + 1) * ROWS && y < j->height; y++)
	{
		const uint32_t *s = j->s + (size_t)y * j->from;
		uint32_t *d = j->d + (size_t)y * j->to;

		if (!j->solid)
			memcpy(d, s, (size_t)j->width * 4);
		else
			for (x = 0; x < j->width; x++)
				d[x] = 0xff000000u | s[x];
	}
}

/* all of a picture; solid: nothing in it is seen through */
void spread_rows(uint32_t *d, const uint32_t *s, size_t from, int w, int h, bool solid)
{
	ROWJOB j = { d, s, w, h, (size_t)w, from, solid };

	crew_for((h + ROWS - 1) / ROWS, rows_job, &j);
}

/* the windows of a workspace, each for itself: they lie above it, and move */
static void its_windows(TILE *t)
{
	const LAYER *l;
	int i, n = 0;

	for (i = 0; (l = layer_nth(t->base, i)) != NULL; i++)
	{
		WIN *w;

		if (!l->p || l->w < 1 || l->h < 1)
			continue;
		if (n == t->win_room)
		{
			w = realloc(t->win, (n + 8) * sizeof(WIN));
			if (!w)
				break;
			memset(w + n, 0, 8 * sizeof(WIN));
			t->win = w;
			t->win_room = n + 8;
		}
		w = &t->win[n];
		if (w->room < (size_t)l->w * l->h)
		{
			free(w->p);
			w->room = (size_t)l->w * l->h;
			w->p = malloc(w->room * 4);
			if (!w->p)
			{
				w->room = 0;
				continue;
			}
		}
		w->x = l->x;
		w->y = l->y;
		w->w = l->w;
		w->h = l->h;
		layer_seen(t->base, l, w->p);
		n++;
	}
	t->wins = n;
}

static uint32_t between(uint32_t a, uint32_t b, int f)          /* f: 0 to 256 */
{
	return 0xff000000u | (((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8 & 0xff00ff) | (((a & 0xff00) * (256 - f) + (b & 0xff00) * f) >> 8 & 0xff00);
}

/*
 * A live picture goes on while the rest of the workspace is as it was: only its pixels are done again, those that
 * have its mark in the machine's memory.  true: there was a new one
 */
typedef struct { const uint8_t *from; const uint32_t *live; uint32_t *d; int w, h, lw, lh, mark; } LIVEJOB;

static void live_job(void *arg, int part)
{
	const LIVEJOB *j = arg;
	int y = part * ROWS, end = y + ROWS < j->h ? y + ROWS : j->h, x;

	for (; y < end; y++)
	{
		const uint8_t *s = j->from + (size_t)y * j->w * 4;
		uint32_t *d = j->d + (size_t)y * j->w;
		int fy = (int)(((2 * (int64_t)y + 1) * j->lh * 128) / j->h) - 128, row, next, f;
		int64_t step = ((int64_t)j->lw << 16) / j->w, fx = step / 2 - 32768;
		const uint32_t *a, *b;

		fy = fy < 0 ? 0 : fy;
		f = fy & 255;
		row = fy >> 8 < j->lh ? fy >> 8 : j->lh - 1;
		next = row + 1 < j->lh ? row + 1 : row;
		a = j->live + (size_t)row * j->lw;
		b = j->live + (size_t)next * j->lw;
		for (x = 0; x < j->w; x++, s += 4, fx += step)
			if (s[0] == j->mark)
			{
				int k = fx < 0 ? 0 : (int)(fx >> 16), g = fx < 0 ? 0 : (int)(fx >> 8 & 255), l;

				k = k < j->lw ? k : j->lw - 1;
				l = k + 1 < j->lw ? k + 1 : k;
				d[x] = between(between(a[k], a[l], g), between(b[k], b[l], g), f);
			}
	}
}

/* for the desktop behind the views (macvdi.c): scene n where its marks are in the memory at from */
void spread_live(uint32_t *d, const uint8_t *from, int w, int h, int n)
{
	LIVEJOB j = { from, NULL, d, w, h, 0, 0, 0xe0 + n };

	j.live = live_background(n, w, h, &j.lw, &j.lh);
	if (j.live)
		crew_for((h + ROWS - 1) / ROWS, live_job, &j);
}

static bool goes_on(TILE *t)
{
	LIVEJOB j = { NULL, NULL, t->p, t->w, t->h, 0, 0, 0xe0 + t->live - 1 };

	if (!t->live || !t->good || t->id != -1 || t->gone)
		return false;
	j.live = live_background(t->live - 1, t->w, t->h, &j.lw, &j.lh);
	if (!j.live || j.live == t->seen)
		return false;
	j.from = small_memory(t->base, (int64_t)t->w * t->h * 4);
	if (!j.from)
		return false;
	t->seen = j.live;
	crew_for((t->h + ROWS - 1) / ROWS, live_job, &j);
	return true;
}

/* which one is it? */
static void find_live(TILE *t)
{
	const uint8_t *p = t->planes == 32 ? small_memory(t->base, (int64_t)t->w * t->h * 4) : NULL;
	size_t i, n = (size_t)t->w * t->h;

	t->live = 0;
	t->seen = NULL;
	for (i = 0; p && i < n; i += 7)
		if (LIVE_MARK(p[i * 4]))
		{
			t->live = (p[i * 4] & 15) + 1;
			break;
		}
}

static void fresh(TILE *t)
{
	uint32_t *p;
	int w = t->w, h = t->h, rows = h;

	if (t->id < -1 || t->gone)
		return;                         /* a program without a window: only its name */
	if (t->id < 0)
	{
		if (t->planes >= 16)
		{
			bool there;

			layer_bare = t->planes == 32;
			there = macvdi_other(t->base, w, h, t->planes, &p);
			layer_bare = false;
			if (!there)
				return;
			if (t->planes == 32)
				its_windows(t);
		}
		else if (!(p = small_last(t->number, &w, &h)))
			return;
		rows = h;
		if (t->planes < 16 && w > 400 && h <= 256)      /* 640x200: its pixels are twice as high as wide */
			h *= 2;
		if (!t->p || w != t->w || h != t->h)
		{
			free(t->p);
			t->p = malloc((size_t)w * h * 4);
			t->w = w;
			t->h = h;
		}
		if (t->p && rows == h)
			spread_rows(t->p, p, (size_t)w, w, h, true);
		for (rows = rows == h ? h : 0; t->p && rows < h; rows++)
			spread_rows(t->p + (size_t)rows * w, p + (size_t)(rows / 2) * w, (size_t)w, w, 1, true);
	}
	else
	{
		const LAYER *l = layer_window(t->base, t->id);

		if (!l || !l->p)
			return;                 /* it has been closed meanwhile */
		if (!t->p || l->w != t->w || l->h != t->h)
		{
			free(t->p);
			t->w = l->w;
			t->h = l->h;
			t->p = malloc((size_t)l->w * l->h * 4);
		}
		if (t->p)
			layer_seen(t->base, l, t->p);
	}
	t->good = t->p != NULL;
	if (t->id == -1)
	{
		find_live(t);
		goes_on(t);     /* at once: what is in the memory there is the still picture, which would flash */
	}
}

/* from the place of a card to that of tile t in it: all of it, or one of up to four */
static void place(const TILE *t, int *x, int *y, int *w, int *h)
{
	const CARD *c = &cards[t->card];
	int gap, cw, ch, tw, th;
	double sx, sy, s;

	if (!c->set)
		return;
	gap = *w / 160 + 1;
	cw = (*w - (c->cols + 1) * gap) / c->cols;
	ch = (*h - (c->rows + 1) * gap) / c->rows;
	sx = (double)cw / t->w;
	sy = (double)ch / t->h;
	s = sx < sy ? sx : sy;
	tw = (int)(t->w * s);
	th = (int)(t->h * s);
	*x += gap + (t->part & 1) * (cw + gap) + (cw - tw) / 2;
	*y += gap + (t->part >> 1) * (ch + gap) + (ch - th) / 2;
	*w = tw < 1 ? 1 : tw;
	*h = th < 1 ? 1 : th;
}

/*
 * Screens that belong together are a little apart when they come, and snap to each other.  So far apart are they
 * then, n sixtieths of a second after they have set out
 */
enum { THERE = 15, HIT = 22, SNAP = HIT + 13 + 9 };

static int apart(const CARD *c, int w, int dots, int n)
{
	double far = w * 0.055, k;
	int most = (deck.on ? 34 : panel.on ? 9 : 11) * dots;   /* (the others are not far away) */

	if (!c->set || n <= 0 || n >= SNAP)
		return 0;
	if (far > most)
		far = most;
	k = n < 11 ? n / 11.0 : 1;
	k = k * k * (3 - 2 * k);
	if (n > THERE)
	{
		double v = (double)(n - THERE) / (HIT - THERE);

		k = 1 - v * v;
	}
	/* they rebound twice */
	if (n > HIT)
		k = 0.36 * sin((n - HIT) * 3.14159 / 13);
	if (n > HIT + 13)
		k = 0.12 * sin((n - HIT - 13) * 3.14159 / 9);
	return k > 0 ? (int)(far * k + 0.5) : 0;
}

/* tile t moved by that much, and all of the card larger by it */
static void moved_by(const TILE *t, int by, int *x, int *y)
{
	*x += t->part & 1 ? by : -by;
	if (cards[t->card].rows > 1)
		*y += t->part >> 1 ? by : -by;
}

/* its width and height, as those of a single one */
static void shape(const CARD *c, double *w, double *h)
{
	const TILE *t = &tile[c->pick];

	*w = t->w;
	*h = c->set ? (double)t->h * c->rows / c->cols : t->h;
}

/* the cards have their places: now the tiles */
static void into_cards(void)
{
	int i;

	for (i = 0; i < tiles; i++)
	{
		TILE *t = &tile[i];
		const CARD *c = &cards[t->card];

		t->tx = c->x;
		t->ty = c->y;
		t->tw = c->w;
		t->th = c->h;
		place(t, &t->tx, &t->ty, &t->tw, &t->th);
	}
}

/* the tile there, or -1; between those of one card is no gap.  label: so much below them belongs to them too */
static int tile_at(double x, double y, int label)
{
	int c, i, best = -1;
	double nearest = 1e18;

	for (c = 0; c < ncards; c++)
		if (x >= cards[c].x && y >= cards[c].y && x < cards[c].x + cards[c].w && y < cards[c].y + cards[c].h + label)
			break;
	if (c == ncards)
		return -1;
	for (i = 0; i < tiles; i++)
	{
		double dx = x - tile[i].tx - tile[i].tw / 2.0, dy = y - tile[i].ty - tile[i].th / 2.0;

		if (tile[i].card == c && dx * dx + dy * dy < nearest)
		{
			nearest = dx * dx + dy * dy;
			best = i;
		}
	}
	return best;
}

/* the tile that is marked: by the mouse, or by a key */
static int marked_at(double x, double y, int label, int w, int h)
{
	keyed.under = tile_at(x, y, label);
	if (fabs(fx - keyed.x) * w > 3 || fabs(fy - keyed.y) * h > 3)
	{
		keyed.at = -1;
		keyed.x = -9;
	}
	return keyed.at >= 0 && keyed.at < tiles ? keyed.at : keyed.under;
}

/* the next one that way */
static void key_to(int dx, int dy)
{
	int from = over >= 0 && over < tiles ? over : keyed.at >= 0 ? keyed.at : 0, i, best = -1;
	double nearest = 1e18;

	for (i = 0; i < tiles; i++)
	{
		double x = tile[i].tx + tile[i].tw / 2.0 - tile[from].tx - tile[from].tw / 2.0;
		double y = tile[i].ty + tile[i].th / 2.0 - tile[from].ty - tile[from].th / 2.0;
		double along = x * dx + y * dy, beside = fabs(x * dy) + fabs(y * dx);

		if (along < 4 || along + 3 * beside > nearest || i == from)
			continue;
		nearest = along + 3 * beside;
		best = i;
	}
	keyed.at = best >= 0 ? best : from;
	keyed.x = fx;
	keyed.y = fy;
}

/* the name for all of them: without the number of the one and its programs */
static void name_of(const TILE *t, bool all_of_them, char *d, size_t most)
{
	char no[4] = { ' ', (char)('1' + t->part), 0 }, *p, *cut = NULL;

	snprintf(d, most, "%s", t->name);
	if (!t->set || !all_of_them)
		return;
	for (p = d; (p = strstr(p, no)) != NULL; p++)
		if (!cut && (!p[2] || p[2] == ':'))
			cut = p;
	if (cut)
		*cut = 0;
}

/* as many beside each other as makes them largest */
static void arrange(int width, int height, int dots)
{
	double best = 0;
	int c, i, cols = 1, rows, gap = GAP * dots, label = LABEL * dots, top = 24 * dots;

	for (c = 1; c <= ncards; c++)
	{
		double sum = 0;
		int cw = width / c - 2 * gap, ch;

		rows = (ncards + c - 1) / c;
		ch = (height - top) / rows - gap - label;
		if (cw < 8 || ch < 8)
			continue;
		for (i = 0; i < ncards; i++)
		{
			double tw, th, sx, sy, s;

			shape(&cards[i], &tw, &th);
			sx = cw / tw;
			sy = ch / th;
			s = sx < sy ? sx : sy;

			sum += s > dots ? dots : s;
		}
		if (sum > best * 1.02)
		{
			best = sum;
			cols = c;
		}
	}
	rows = (ncards + cols - 1) / cols;
	for (i = 0; i < ncards; i++)
	{
		CARD *t = &cards[i];
		int row = i / cols, in_row = row == rows - 1 ? ncards - row * cols : cols;
		int cw = width / cols, ch = (height - top) / rows, mw = cw - 2 * gap, mh = ch - gap - label;
		double s, sy, tw, th;

		if (mw < 8) mw = 8;
		if (mh < 8) mh = 8;
		shape(t, &tw, &th);
		s = mw / tw;
		sy = mh / th;
		if (sy < s) s = sy;
		if (s > dots) s = dots;
		t->w = (int)(tw * s) > 0 ? (int)(tw * s) : 1;
		t->h = (int)(th * s) > 0 ? (int)(th * s) : 1;
		t->x = (width - in_row * cw) / 2 + (i % cols) * cw + (cw - t->w) / 2;
		t->y = top + row * ch + (ch - label - t->h) / 2;
	}
	into_cards();
}

/* t into the rectangle; fast: while it moves */
typedef struct { const TILE *t; uint32_t *d; int width, height, x, y, w, h, n; bool near; int x1, y1, x2, y2; } PUTJOB;

static void put_job(void *arg, int part)
{
	const PUTJOB *j = arg;
	const TILE *t = j->t;
	int i = part * ROWS, end = i + ROWS < j->h ? i + ROWS : j->h, k, a, b, n = j->n, w = j->w, h = j->h;

	if (i < j->y1 - j->y)
		i = j->y1 - j->y;
	for (; i < end && j->y + i < j->y2; i++)
		for (k = j->x < j->x1 ? j->x1 - j->x : 0; k < w && j->x + k < j->x2; k++)
		{
			uint32_t r = 0, g = 0, bl = 0, c, f, *to;
			uint32_t seen = 0, solid = 0;

			for (a = 0; a < n; a++)
			{
				/* near: pixels beside each other, as a pattern of every other one (the desktop's) must stay
				 * a colour, and not become large squares */
				int row = j->near ? (int)((int64_t)i * t->h / h) + a : (int)(((int64_t)(i * n + a) * t->h) / ((int64_t)h * n));
				const uint32_t *s = t->p + (size_t)(row < t->h ? row : t->h - 1) * t->w;

				for (b = 0; b < n; b++)
				{
					int at = j->near ? (int)((int64_t)k * t->w / w) + b : (int)(((int64_t)(k * n + b) * t->w) / ((int64_t)w * n));

					c = s[at < t->w ? at : t->w - 1];
					if (!(c >> 24))
						continue;
					f = c >> 24;            /* (glass is less than 255) */
					seen++;
					solid += f;
					r += (c >> 16 & 255) * f;
					g += (c >> 8 & 255) * f;
					bl += (c & 255) * f;
				}
			}
			if (!seen)
				continue;
			to = &j->d[(size_t)(j->y + i) * j->width + j->x + k];
			c = *to;
			f = 255 * seen;
			a = (int)(f - solid);
			*to = 0xff000000u | (r + (c >> 16 & 255) * a) / f << 16 | (g + (c >> 8 & 255) * a) / f << 8 | (bl + (c & 255) * a) / f;
		}
}

static void put(const TILE *t, uint32_t *d, int width, int height, int x, int y, int w, int h, bool fast)
{
	PUTJOB j = { t, d, width, height, x, y, w, h, fast ? t->w > w ? 2 : 1 : t->w > w * 2 ? 4 : t->w > w ? 3 : 1, fast, 0, 0, width, height };

	crew_for((h + ROWS - 1) / ROWS, put_job, &j);
}

/* ---- its windows: they rise a little from their workspace, and jingle when that is moved ---- */

enum { JINGLE = 100 };                  /* pictures */

static double jingle(const TILE *t)
{
	double a = (frame - t->jolt) / 60.0;

	return t->jolt && a >= 0 && frame - t->jolt < JINGLE ? exp(-2.9 * a) * (1 - a * 60 / JINGLE) : 0;
}

static bool jingles(const TILE *t)
{
	return t->jolt && frame - t->jolt <= JINGLE && (t->wins || t->id >= 0);
}

/* so far have they risen, 0 to 1 */
static double risen(void)
{
	double k = deck.on ? deck.open : panel.on ? (double)frame / panel.pop : (double)frame / MOVE;

	k = k > 1 ? 1 : k;
	return k * k * (3 - 2 * k);
}

typedef struct { uint32_t *d; int width, x1, y1, x2, y2, f; } DIMJOB;

static void dim_job(void *arg, int part)
{
	const DIMJOB *j = arg;
	int y = j->y1 + part * ROWS, end = y + ROWS < j->y2 ? y + ROWS : j->y2, x;

	for (; y < end; y++)
		for (x = j->x1; x < j->x2; x++)
		{
			uint32_t *d = &j->d[(size_t)y * j->width + x];

			*d = 0xff000000u | ((*d & 0xff00ff) * j->f >> 8 & 0xff00ff) | ((*d & 0xff00) * j->f >> 8 & 0xff00);
		}
}

/* t into the rectangle, with its windows */
static void put_all(const TILE *t, uint32_t *d, int width, int height, int x, int y, int w, int h, bool fast)
{
	double sx = (double)w / t->w, sy = (double)h / t->h, e = jingle(t), up = risen(), a = (frame - t->jolt) / 60.0, size = w < h * 2 ? w : h * 2;
	int i, k, x1 = x < 0 ? 0 : x, y1 = y < 0 ? 0 : y, x2 = x + w > width ? width : x + w, y2 = y + h > height ? height : y + h;

	if (t->id >= 0 && e > 0)                /* a window: as far as there is room around it */
	{
		x += (int)lrint(sin(a * 17) * 3.4 * e * all.dots);
		y += (int)lrint(cos(a * 19 + 1) * 3.4 * e * all.dots);
	}
	put(t, d, width, height, x, y, w, h, fast);
	if (t->id >= 0 || !t->wins || x1 >= x2 || y1 >= y2)
		return;
	/* the first card of the deck lies on the water: there it goes on a little */
	if (deck.on && !deck.leave && cards[deck.sel].pick == t - tile)
	{
		double k2 = (frame - deck.set_out - 40) / 60.0;

		k2 = k2 < 0 ? 0 : k2 > 1 ? 1 : k2;
		up *= 1 + 0.45 * k2;
	}
	else
		a = -1;
	for (i = 0; i < t->wins; i++)
	{
		const WIN *o = &t->win[i];
		TILE pic;
		double f = 15 + 2.3 * (i % 5), lift, dx = 0, dy = 0, grow, wx, wy, ww, wh;

		lift = size * 0.011 * up;
		if (a != -1 && up > 1)
			lift *= 1 + 0.30 * sin(frame / 60.0 * 1.9 + i * 2.1);
		if (o->w >= t->w * 0.97 && o->h >= t->h * 0.85)         /* it is all of the screen */
			lift = 0;
		else if (e > 0)
		{
			double b = (frame - t->jolt) / 60.0;

			dx = sin(b * f + i) * size * 0.026 * e * (i & 1 ? -1 : 1) * (up > 1 ? 1 : up);
			dy = (cos(b * f * 1.13 + i) - 0.7) * size * 0.022 * e * (up > 1 ? 1 : up);
		}
		grow = 1 + lift / size * 1.6;
		ww = o->w * sx * grow;
		wh = o->h * sy * grow;
		wx = x + (o->x + o->w / 2.0) * sx - ww / 2 + dx;
		wy = y + (o->y + o->h / 2.0) * sy - wh / 2 + dy - lift;
		if (ww < 1 || wh < 1)
			continue;
		/* its shadow: softer to the edge */
		for (k = 3; lift > 0.5 && k > 0; k--)
		{
			double far = lift * 0.55 * k;
			DIMJOB j = { d, width, (int)(wx - far * 0.45 + lift * 0.5), (int)(wy + lift * 1.2), (int)(wx + ww + far + lift * 0.3), (int)(wy + wh + far + lift * 1.1), 226 };

			j.x1 = j.x1 < x1 ? x1 : j.x1;
			j.y1 = j.y1 < y1 ? y1 : j.y1;
			j.x2 = j.x2 > x2 ? x2 : j.x2;
			j.y2 = j.y2 > y2 ? y2 : j.y2;
			if (j.x1 < j.x2 && j.y1 < j.y2)
				crew_for((j.y2 - j.y1 + ROWS - 1) / ROWS, dim_job, &j);
		}
		memset(&pic, 0, sizeof(pic));
		pic.p = o->p;
		pic.w = o->w;
		pic.h = o->h;
		{
			int px = (int)lrint(wx), py = (int)lrint(wy), pw = (int)lrint(ww), ph = (int)lrint(wh);
			PUTJOB j = { &pic, d, width, height, px, py, pw < 1 ? 1 : pw, ph < 1 ? 1 : ph,
			             fast ? o->w > pw ? 2 : 1 : o->w > pw * 2 ? 4 : o->w > pw ? 3 : 1, fast, x1, y1, x2, y2 };

			crew_for((j.h + ROWS - 1) / ROWS, put_job, &j);
		}
	}
}

/* all of them, or one, are pushed; later: pictures until then */
static void push(int only, int later)
{
	int i;

	for (i = 0; i < tiles; i++)
	{
		TILE *t = &tile[i];

		if (only >= 0 && i != only)
			continue;
		t->jolt = frame + later + (only < 0 ? i % 5 * 2 : 0) + 1;
		/* those that belong together: when they hit each other */
		if (only < 0 && t->set && (!deck.on || t->card == deck.sel))
			t->jolt = (deck.on ? deck.set_out : (panel.on ? panel.pop : MOVE) - THERE) + HIT;
	}
}

/* does one on this card? */
static bool card_jingles(int c)
{
	int i;

	for (i = 0; i < tiles; i++)
		if (tile[i].card == c && jingles(&tile[i]))
			return true;
	return false;
}

/* not a window with a tab, or round corners: a line around it would be beside it */
static bool is_box(const TILE *t)
{
	return !t->good || (t->p[0] >> 24 && t->p[t->w - 1] >> 24);
}

static void outline(int x, int y, int w, int h, int thick, uint32_t c)
{
	small_box(x - thick, y - thick, w + 2 * thick, thick, c);
	small_box(x - thick, y + h, w + 2 * thick, thick, c);
	small_box(x - thick, y, thick, h, c);
	small_box(x + w, y, thick, h, c);
}

/* the desktop below them, darker: a part of the picture, or all of it */
typedef struct { const uint32_t *desk; uint32_t *d; int w, width, dots, dark, x1, y1, x2, y2; } DARKJOB;

static void dark_job(void *arg, int part)
{
	const DARKJOB *j = arg;
	int y = j->y1 + part * ROWS, end = y + ROWS < j->y2 ? y + ROWS : j->y2, x, dots = j->dots, dark = j->dark;

	for (; y < end; y++)
	{
		const uint32_t *s = j->desk + (size_t)(y / dots) * j->w;
		uint32_t *d = j->d + (size_t)y * j->width;

		for (x = j->x1; x < j->x2; x++)
		{
			uint32_t c = s[x / dots];

			d[x] = 0xff000000u | ((c & 0xff00ff) * dark >> 8 & 0xff00ff) | ((c & 0xff00) * dark >> 8 & 0xff00);
		}
	}
}

enum { DARK = 106 };                    /* of 256, when all are in their places */

static void ground(int x, int y, int w, int h, int dark)
{
	DARKJOB j = { all.desk, all.keep, all.w, all.width, all.dots, dark, x < 0 ? 0 : x, y < 0 ? 0 : y,
	              x + w > all.width ? all.width : x + w, y + h > all.height ? all.height : y + h };

	if (j.x1 < j.x2 && j.y1 < j.y2)
		crew_for((j.y2 - j.y1 + ROWS - 1) / ROWS, dark_job, &j);
}

/* a card with several screens; o: the tile with the mouse */
static void draw_set(const CARD *c, uint32_t *d, int width, int height, int dots, int o, int by)
{
	int i, bx = c->x - by, bw = c->w + 2 * by, up = c->rows > 1 ? by : 0, y = c->y - up, h = c->h + 2 * up;
	bool lit = o >= 0 && tile[o].card == c - cards;

	small_canvas(d, width, height, 1);
	small_box(bx, y, bw, h, 0xff101820);
	for (i = 0; i < tiles; i++)
	{
		const TILE *t = &tile[i];
		int tx = t->tx, ty = t->ty;

		if (t->card != c - cards)
			continue;
		moved_by(t, by, &tx, &ty);
		if (t->good)
			put_all(t, d, width, height, tx, ty, t->tw, t->th, false);
		else
			small_box(tx, ty, t->tw, t->th, 0xff25506e);
	}
	outline(bx, y, bw, h, dots, 0xff000000);
	{
		/* the one that the mouse is on, or until then that which was used last */
		const TILE *t = &tile[lit ? o : c->pick];
		int tx = t->tx, ty = t->ty;

		moved_by(t, by, &tx, &ty);
		outline(tx, ty, t->tw, t->th, (lit ? 3 : 2) * dots, 0xffffb020);
	}
	if (lit)
		outline(bx, y, bw, h, 2 * dots, 0xff4a90ff);
}

/* one of them in its place, with its name; picture: not only the line around it and the name */
static void one_of_all(int i, int o, bool picture)
{
	const TILE *t = &tile[i];
	const CARD *c = &cards[t->card];
	bool chosen = o >= 0 && tile[o].card == t->card;
	int dots = all.dots, most = (c->w / dots + 16) / 8, x, y, n;
	char s[100];

	name_of(chosen ? &tile[o] : t, !chosen, s, sizeof(s));
	if (most < 99)
		s[most < 0 ? 0 : most] = 0;
	n = (int)strlen(s) * 8;
	x = (c->x + c->w / 2) / dots - n / 2;
	y = (c->y + c->h) / dots + 5;
	if (c->set)
	{
		ground(c->x - 12 * dots, c->y - 12 * dots, c->w + 24 * dots, c->h + 24 * dots, DARK);
		draw_set(c, all.keep, all.width, all.height, dots, o, apart(c, c->w, dots, frame - MOVE + THERE));
	}
	else if (picture)
	{
		ground(t->tx - 4 * dots, t->ty - 4 * dots, t->tw + 8 * dots, t->th + 8 * dots, DARK);
		small_canvas(all.keep, all.width, all.height, 1);
		if (t->good)
			put_all(t, all.keep, all.width, all.height, t->tx, t->ty, t->tw, t->th, false);
		else
			small_box(t->tx, t->ty, t->tw, t->th, 0xff202020);
	}
	else
	{
		ground(t->tx - 4 * dots, t->ty - 4 * dots, t->tw + 8 * dots, 4 * dots, DARK);
		ground(t->tx - 4 * dots, t->ty + t->th, t->tw + 8 * dots, 4 * dots, DARK);
		ground(t->tx - 4 * dots, t->ty, 4 * dots, t->th, DARK);
		ground(t->tx + t->tw, t->ty, 4 * dots, t->th, DARK);
	}
	if (c->set)                             /* (the name of one of them is longer) */
		ground(c->x, (y - 1) * dots, c->w, 18 * dots, DARK);
	ground((x - 4) * dots, (y - 1) * dots, (n + 8) * dots, 18 * dots, DARK);
	small_canvas(all.keep, all.width, all.height, 1);
	if (!c->set && (chosen || is_box(t)))
		outline(t->tx, t->ty, t->tw, t->th, chosen ? 3 * dots : dots, chosen ? 0xff4a90ff : 0xff000000);
	small_canvas(all.keep, all.width, all.height, dots);
	if (chosen)
		small_box(x - 4, y - 1, n + 8, 18, 0xff4a90ff);
	else
		small_text(x + 1, y + 1, s, 0xff000000);
	small_text(x, y, s, 0xffffffff);
	small_canvas(all.keep, all.width, all.height, 1);
}

/* ---- the deck ---- */

/* where the card is that lies so far behind the first one; less than 0: before it, at the lower edge */
static void card(int c, double d, int *x, int *y, int *w, int *h)
{
	double W = all.width, H = all.height, b = d < 0 ? 0 : d, k = 0.61 * exp(-0.18 * b), top = 0.25 * exp(-0.31 * b);
	const TILE *t = &tile[cards[c].pick];
	double cw = W, ch = H * cards[c].rows / cards[c].cols;

	if (!cards[c].set)              /* the shape of that screen */
	{
		double sx = W / t->w, sy = H / t->h, s = sx < sy ? sx : sy;

		cw = t->w * s;
		ch = t->h * s;
	}
	if (d < 0)
	{
		b = d < -1 ? -1 - d : 0;
		top = d > -1 ? top - d * (0.888 - top) : 0.888 + 0.05 * b;
		k *= 1 - 0.05 * d;
	}
	*w = (int)(cw * k);
	*h = (int)(ch * k);
	*x = (all.width - *w) / 2;
	*y = (int)(H * top);
}

static double behind(int c)
{
	return c - deck.pos;
}

/*
 * The sea they stand on: scenes/deck.h, which the GPU makes in half the size, and which goes on by itself.  What lies
 * before the water is not drawn again for a new picture of it
 */
#define FAR_AWAY 0.2                    /* the horizon: as in scenes/deck.h */
#define HAZE 0xb4d6e6u                  /* what is far away goes into it */
typedef struct { int x, y, w, h; } AREA;
static struct
{
	const uint32_t *p;              /* its newest picture, or NULL */
	int w, h;
	AREA dry[2 * MOST_SEEN], wet[MOST_SEEN];        /* cards; and those that are seen in the water below them */
	int drys, wets;
	int x1, y1, x2, y2;             /* what is to be drawn */
	bool around;                    /* not where it is dry */
	double t;
	int64_t end, took;
} sea;

/* without the GPU's picture */
static uint32_t still_sea(int y)
{
	double v = (double)y / all.height;

	return v < FAR_AWAY ? between(0xff3d84d6, 0xffd0ebfa, (int)(256 * v / FAR_AWAY)) : between(0xff8cc4dc, 0xff0b6a8c, (int)(256 * sqrt((v - FAR_AWAY) / (1 - FAR_AWAY))));
}

static void sea_row(int y, int x1, int x2)
{
	uint32_t *d = all.keep + (size_t)y * all.width;
	int x, i;

	if (!sea.p)
	{
		uint32_t c = still_sea(y);

		for (x = x1; x < x2; x++)
			d[x] = c;
	}
	else
	{
		/* from its pixels to ours: between four of them */
		int64_t fy = ((2 * (int64_t)y + 1) * sea.h * 128) / all.height - 128, step = ((int64_t)sea.w << 16) / all.width, fx;
		int row = fy < 0 ? 0 : (int)(fy >> 8), f = fy < 0 ? 0 : (int)(fy & 255), next;
		const uint32_t *a, *b;

		row = row > sea.h - 1 ? sea.h - 1 : row;
		next = row + 1 < sea.h ? row + 1 : row;
		a = sea.p + (size_t)row * sea.w;
		b = sea.p + (size_t)next * sea.w;
		fx = x1 * step + step / 2 - 32768;
		for (x = x1; x < x2; x++, fx += step)
		{
			int k = fx < 0 ? 0 : (int)(fx >> 16), g = fx < 0 ? 0 : (int)(fx >> 8 & 255), l;

			k = k > sea.w - 1 ? sea.w - 1 : k;
			l = k + 1 < sea.w ? k + 1 : k;
			d[x] = between(between(a[k], a[l], g), between(b[k], b[l], g), f);
		}
	}
	for (i = 0; i < sea.wets; i++)
	{
		const AREA *c = &sea.wet[i];
		int below = y - c->y - c->h, deep = all.height / 9, from, shift, end, w;
		double u, t = sea.t;
		const uint32_t *up;

		if (below < 0 || below >= deep)
			continue;
		u = (double)below / deep;
		w = all.width;
		shift = (int)(w * (0.0012 + 0.010 * u) * (sin(u * 23 - t * 2.6) + 0.6 * sin(u * 51 + t * 3.7)));
		from = c->y + c->h - 1 - (int)(below * 1.15 + all.height * 0.004 * u * sin(u * 37 - t * 3.1));
		if (from < c->y || from < 0 || from >= all.height || from >= c->y + c->h)
			continue;
		up = all.keep + (size_t)from * w;
		x = c->x + shift > x1 ? c->x + shift : x1;
		end = c->x + c->w + shift < x2 ? c->x + c->w + shift : x2;
		for (; x < end; x++)
			if (x - shift >= 0 && x - shift < w)
				d[x] = between(d[x], up[x - shift], (int)(120 * (1 - u) * (1 - u)));
		/* where the water touches it */
		if (below < all.height / 260 + 1)
			for (x = c->x > x1 ? c->x : x1; x < c->x + c->w && x < x2; x++)
				d[x] = between(d[x], 0xfff2fbff, 120);
	}
}

static void sea_job(void *arg, int part)
{
	int y = sea.y1 + part * ROWS, end = y + ROWS < sea.y2 ? y + ROWS : sea.y2;

	(void)arg;
	for (; y < end; y++)
	{
		int x = sea.x1;

		while (x < sea.x2)
		{
			int i, stop = sea.x2, on_to = x;

			for (i = 0; sea.around && i < sea.drys; i++)
			{
				const AREA *c = &sea.dry[i];

				if (y < c->y || y >= c->y + c->h || x >= c->x + c->w)
					continue;
				if (x >= c->x)
					on_to = c->x + c->w > on_to ? c->x + c->w : on_to;
				else if (c->x < stop)
					stop = c->x;
			}
			if (on_to > x)
			{
				x = on_to;
				continue;
			}
			sea_row(y, x, stop);
			x = stop;
		}
	}
}

static void draw_sea(int x, int y, int w, int h, bool around)
{
	sea.x1 = x < 0 ? 0 : x;
	sea.y1 = y < 0 ? 0 : y;
	sea.x2 = x + w > all.width ? all.width : x + w;
	sea.y2 = y + h > all.height ? all.height : y + h;
	sea.around = around;
	if (sea.x1 < sea.x2 && sea.y1 < sea.y2)
		crew_for((sea.y2 - sea.y1 + ROWS - 1) / ROWS, sea_job, NULL);
}

/* is there a new picture of it? */
static bool new_sea(void)
{
	const uint32_t *was = sea.p;
	double moved = (frame - deck.set_out) / 60.0;
	LIVEPIC s = { all.width / 2, all.height / 2, 40 + (float)(clock_ns() - began) / 1e9f, 0.5f, 1, (float)moved, (float)exp(-1.3 * moved) };

	sea.t = s.time;
	if (all.dots < 2 && gpu)
	{
		s.w = all.width;
		s.h = all.height;
	}
	sea.p = live_program(LIVE_DECK, live_all() - 1, &s, false, &sea.w, &sea.h);
	return sea.p != was;
}

/* those behind come up out of it, one after the other: so much of them is still below, 0 to 1 */
enum { UP = 34 };
static double still_down(double d)
{
	double k = (frame - 6 - 7 * d) / UP;

	k = k < 0 ? 0 : k > 1 ? 1 : k;
	return (1 - k) * (1 - k) * (1 - k);
}

/* its name at the right, beside its menu bar */
static void its_name(int c, int chosen)
{
	int x, y, w, h, dots = all.dots, most, i, seen = tile[chosen].card == c ? chosen : cards[c].pick;
	double d = behind(c);
	char s[100];

	if (d < -6 || d > 5 || (c != tile[deck.cur].card && still_down(fabs(d)) > 0.02))
		return;
	card(c, d, &x, &y, &w, &h);
	most = (all.width - x - w) / dots / 8 - 3;
	if (y >= all.height || most < 1)
		return;
	snprintf(s, sizeof(s), "%.*s", most < 99 ? most : 99, tile[seen].name);
	small_canvas(all.keep, all.width, all.height, dots);
	x = (x + w) / dots + 10;
	y = y / dots + 1;
	for (i = 0; i < 3; i++)
		small_text(x + (i != 1), y + (i != 0), s, 0xff123a52);
	small_text(x, y, s, 0xffffffff);
	small_canvas(all.keep, all.width, all.height, 1);
}

static void shade(int x, int y, int w, int h, int f)
{
	int i, k;

	for (i = y < 0 ? 0 : y; i < y + h && i < all.height; i++)
	{
		uint32_t *d = all.keep + (size_t)i * all.width;

		for (k = x < 0 ? 0 : x; k < x + w && k < all.width; k++)
			d[k] = 0xff000000u | (((d[k] & 0xff00ff) * (256 - f) + (HAZE & 0xff00ff) * f) >> 8 & 0xff00ff) | (((d[k] & 0xff00) * (256 - f) + (HAZE & 0xff00) * f) >> 8 & 0xff00);
	}
}

/* which screen is there?  Of a card with several the nearest one: between them is no gap */
static int card_at(int mx, int my)
{
	int c, i, best = -1;

	for (c = 0; c < ncards; c++)            /* those before the first one cover it */
	{
		double d = behind(c), nearest = 1e18;
		int x, y, w, h;

		if (d < -6 || d > 12)
			continue;
		card(c, d, &x, &y, &w, &h);
		if (mx < x || mx >= x + w || my < y || my >= y + h)
			continue;
		for (i = 0; i < tiles; i++)
		{
			int tx = x, ty = y, tw = w, th = h;
			double dx, dy;

			if (tile[i].card != c)
				continue;
			place(&tile[i], &tx, &ty, &tw, &th);
			dx = mx - tx - tw / 2.0;
			dy = my - ty - th / 2.0;
			if (dx * dx + dy * dy < nearest)
			{
				best = i;
				nearest = dx * dx + dy * dy;
			}
		}
		return best;
	}
	return best;
}

static void draw_deck(int marked, bool fast)
{
	int c, dots = all.dots, first = cards[deck.sel].pick, grows = deck.leave ? first : deck.cur;
	int chosen = marked >= 0 ? marked : first;
	double e = deck.open * deck.open * (3 - 2 * deck.open);
	int by = deck.leave ? 0 : apart(&cards[deck.sel], all.width / 2, dots, frame - deck.set_out);

	sea.drys = sea.wets = 0;
	draw_sea(0, 0, all.width, all.height, false);
	for (c = ncards - 1; c >= 0; c--)               /* the last one first */
	{
		double d = behind(c);
		int x, y, w, h, f, i, cut, m = c == deck.sel ? by : 0, line;
		bool lit = tile[chosen].card == c;

		if (d < -6 || d > 12)
			continue;
		card(c, d, &x, &y, &w, &h);
		if (c == tile[grows].card && e < 1)
		{
			/* the card is so large that this screen of it is all of the picture */
			int tx = x, ty1 = y, tw = w, th = h;
			const TILE *t = &tile[grows];
			double sx = (double)all.width / t->w, sy = (double)all.height / t->h, z = sx < sy ? sx : sy, by;
			double X, Y;

			place(t, &tx, &ty1, &tw, &th);
			by = t->w * z / tw;
			X = (all.width - t->w * z) / 2 - (tx - x) * by;
			Y = (all.height - t->h * z) / 2 - (ty1 - y) * by;
			x = (int)floor(X * (1 - e) + x * e + 0.5);
			y = (int)floor(Y * (1 - e) + y * e + 0.5);
			w = (int)(w * by * (1 - e) + w * e + 0.5);
			h = (int)(h * by * (1 - e) + h * e + 0.5);
		}
		/* here it stands in the water: those before the first one have gone down but for their menu bars */
		cut = y + h;
		if (d < 0)
			cut = (int)(cut + (all.height * (0.937 + 0.047 * (d < -1 ? -1 - d : 0)) - cut) * (d < -1 ? 1 : -d));
		if (c != tile[grows].card && !deck.leave)
			y += (int)(still_down(fabs(d)) * (cut - y));
		if (deck.leave && d < 0)
			y += (int)((1 - e) * 1.6 * (all.height - y));   /* down and away, over the one that grows */
		else if (d < 0 && e < 0.98)
			continue;
		if (y >= all.height || y >= cut)
			continue;
		small_canvas(all.keep, all.width, all.height, 1);
		if (cards[c].set)
		{
			int up = cards[c].rows > 1 ? m : 0;

			small_box(x - m, y - up, w + 2 * m, h + 2 * up, 0xff101820);
		}
		for (i = 0; i < tiles; i++)
		{
			const TILE *t = &tile[i];
			int tx = x, ty1 = y, tw = w, th = h;

			if (t->card != c)
				continue;
			place(t, &tx, &ty1, &tw, &th);
			if (c == deck.sel)
				moved_by(t, by, &tx, &ty1);
			if (t->good)
				put_all(t, all.keep, all.width, all.height, tx, ty1, tw, th, fast);
			else
				small_box(tx, ty1, tw, th, 0xff25506e);
		}
		f = d > 0 ? (int)(200 * (1 - exp(-0.42 * d))) : (int)(-d * 12);
		if (lit)
			f = 0;
		if (f)
			shade(x, y, w, h, f > 180 ? 180 : f);
		if (e > 0.02)
		{
			int up = cards[c].rows > 1 ? m : 0;

			outline(x - m, y - up, w + 2 * m, h + 2 * up, (lit ? cards[c].set ? 2 : 3 : 1) * dots, lit ? 0xff4a90ff : 0xff000000);
			if (cards[c].set)               /* which one of them */
			{
				int tx = x, ty1 = y, tw = w, th = h, one = lit ? chosen : cards[c].pick;

				place(&tile[one], &tx, &ty1, &tw, &th);
				if (c == deck.sel)
					moved_by(&tile[one], by, &tx, &ty1);
				outline(tx, ty1, tw, th, (lit ? 3 : 2) * dots, 0xffffb020);
			}
		}
		/* the water before it, with its picture in that */
		line = e > 0.02 ? 3 * dots + m : 0;
		if (sea.wets < MOST_SEEN)
		{
			AREA a = { x - line, y - line, w + 2 * line, cut + (c == deck.sel && cards[c].rows > 1 ? m : 0) - y + line };

			sea.dry[sea.drys++] = a;
			if (d < 0.5)
				sea.wet[sea.wets++] = a;
			if (!deck.leave || c == tile[grows].card)
				draw_sea(a.x - all.width / 40, a.y + a.h, a.w + all.width / 20, all.height, false);
		}
	}
	if (e >= 0.98)
		for (c = 0; c < ncards; c++)
			its_name(c, chosen);
	small_canvas(all.keep, all.width, all.height, 1);
}

/* one more picture of it.  false: it is over */
static bool deck_picture(int width, int height, int dots, bool *same)
{
	static int was = -2, next[2], shown = -1;
	static bool its;
	static bool moved;
	int i, now, n;
	bool moves, snaps, water, lives = false;
	double k, old = deck.open, from = deck.pos;
	int64_t t0 = clock_ns();

	if (deck.leave < 0)
	{
		*same = true;
		/* (another one comes with its own hold on the picture, see slide.c) */
		if (deck.told && tile[deck.cur].planes >= 16 && (deck.answer < 0 || deck.answer - 1 == deck.cur))
			return false;           /* it is there already */
		return !deck.told || (!slide_on() && t0 - deck.told < 300000000);
	}
	if (!deck.wet)
	{
		deck.wet = true;
		sea.p = NULL;                   /* (that of the last time is gone) */
		sea.end = sea.took = 0;
	}
	n = frame - deck.last;
	deck.last = frame;
	if (deck.held)
	{
		/* the button is still down from the long press: let go on a card, that is chosen */
		if (!button)
		{
			deck.held = false;
			if (deck.open > 0.98 && fabs(fy - deck.from) > 0.03 && over >= 0)
				done(over + 1);
		}
	}
	if (!deck.leave)
		deck.open = deck.open + 0.07 * n > 1 ? 1 : deck.open + 0.07 * n;
	deck.pos += (deck.sel - deck.pos) * (1 - pow(0.78, n));
	if (fabs(deck.sel - deck.pos) < 0.004)
		deck.pos = deck.sel;
	if (deck.leave > 0)
	{
		k = (double)(sixtieths(deck.left) - 1) / LEAVE;
		if (deck.open > 1 - k)
			deck.open = 1 - k;
		if (deck.open <= 0)
		{
			deck.open = 0;
			deck.pos = deck.sel;
			deck.leave = -1;
		}
	}
	now = deck.open > 0.98 && !deck.leave ? card_at((int)(fx * width), (int)(fy * height)) : -1;
	over = now;
	/* the first card has the focus, wherever the mouse is; but as long as the button is down from the long press
	 * one sees what it would be let go on */
	if (!deck.held || fabs(fy - deck.from) < 0.03)
		now = -1;
	moves = old != deck.open || from != deck.pos;
	if (shown != cards[deck.sel].pick)
	{
		shown = cards[deck.sel].pick;
		was = -2;
	}
	/* what they show goes on; all of them are drawn then, as they lie one on the other */
	if (tiles && !deck.leave && t0 - panel.end > 4 * panel.took && t0 - panel.end > 100000000)
	{
		/* in turn those of the first card and the others that are seen */
		its = !its;
		for (i = 0; i < tiles; i++)
		{
			int c;

			n = (next[its] + i) % tiles;
			c = tile[n].card - deck.sel;
			if (its ? c == 0 : c >= -3 && c <= 5)
				break;
		}
		if (i < tiles)
		{
			fresh(&tile[n]);
			next[its] = n + 1;
		}
		was = -2;
	}
	snaps = cards[deck.sel].set && !deck.leave && frame - deck.set_out <= SNAP;
	if (frame < 6 + 7 * 6 + UP)
		snaps = true;                   /* they still come up */
	for (i = 0; i < tiles && !snaps; i++)
		snaps = jingles(&tile[i]) && abs(tile[i].card - deck.sel) < 7;
	/* the live pictures behind the workspaces that are seen */
	if (t0 - sea.end > 3 * sea.took && t0 - sea.end > 25000000)
		for (i = 0; i < tiles; i++)
			if (abs(tile[i].card - deck.sel) < 7 && goes_on(&tile[i]))
				lives = true;
	/* the sea goes on, in a quarter of the time at most */
	water = false;
	if (t0 - sea.end > 3 * sea.took && t0 - sea.end > 25000000)
		water = new_sea();
	else if (!sea.p || ((moves || snaps) && gpu && !gpu_stop))
		water = new_sea();
	*same = false;
	if (moves || moved || snaps || was != now || frame <= 2)
		draw_deck(now, moves || (snaps && crew_size() < 8));
	else if (lives || (water && tile[cards[deck.sel].pick].wins && !deck.leave))
		draw_deck(now, false);          /* its windows go on, too */
	else if (water)
	{
		int c;

		draw_sea(0, 0, all.width, all.height, true);
		for (c = 0; c < ncards; c++)
			its_name(c, now >= 0 ? now : cards[deck.sel].pick);
	}
	else
		*same = own_arrow;
	if (water || lives)
	{
		sea.end = clock_ns();
		sea.took = sea.end - t0;
	}
	if (was == -2)
	{
		panel.end = clock_ns();
		panel.took = panel.end - t0;
	}
	moved = moves;
	was = now;
	return true;
}

bool spread_desk(void)
{
	return on && !panel.on && frame == 0;
}

/*
 * They fly to their places; then only what is another one is drawn again: the window that has a new picture,
 * and those that the mouse comes to and leaves.  same: there is nothing new in it
 */
uint32_t *spread_picture(const uint32_t *desk, int w, int h, int dots, bool *same)
{
	static int was, drawn;
	static bool snapping;
	static int part_of;
	bool snaps, lives = false;
	int width = w * dots, height = h * dots, i, now = -1, one = -1;
	size_t n = (size_t)width * height;
	int64_t t0 = clock_ns();
	double part;

	*same = false;
	moved_on();
	if (!on || (FORGOTTEN && !deck.told))   /* the AES has forgotten it */
	{
		leave(-1);
		return NULL;
	}
	if (desk)
	{
		if (n > all.room)
		{
			free(all.desk);
			free(all.keep);
			free(all.out);
			all.desk = malloc(n * 4);
			all.keep = malloc(n * 4);
			all.out = malloc(n * 4);
			all.room = all.desk && all.keep && all.out ? n : 0;
		}
		if (all.room)
			spread_rows(all.desk, desk, (size_t)w, w, h, false);
		all.w = w;
		all.width = width;
		all.height = height;
		all.dots = dots;
		for (i = 0; i < tiles; i++)
			fresh(&tile[i]);
		if (!deck.on)
			arrange(width, height, dots);
		push(-1, deck.on ? 14 : MOVE - 3);
		drawn = 0;
	}
	if (!all.room || all.width != width || all.height != height || all.dots != dots)
	{
		leave(-1);
		return NULL;
	}
	step();
	if (deck.on)
	{
		if (!deck_picture(width, height, dots, same))
		{
			leave(-1);
			return NULL;
		}
		goto arrow;
	}
	now = marked_at(fx * width, fy * height, LABEL * dots, width, height);
	over = now;
	if (frame < MOVE)
	{
		part = (double)frame / MOVE;
		part = 1 - (1 - part) * (1 - part) * (1 - part);
		ground(0, 0, width, height, 256 - (int)((256 - DARK) * part));
		small_canvas(all.keep, width, height, 1);
		for (i = 0; i < tiles; i++)     /* from where it is */
		{
			const TILE *t = &tile[i];
			int by = apart(&cards[t->card], cards[t->card].w, dots, frame - MOVE + THERE), tx = t->tx, ty = t->ty;
			int tw = (int)(t->w * dots + (t->tw - t->w * dots) * part), th = (int)(t->h * dots + (t->th - t->h * dots) * part);

			moved_by(t, by, &tx, &ty);
			tx = (int)(t->x * dots + (tx - t->x * dots) * part);
			ty = (int)(t->y * dots + (ty - t->y * dots) * part);

			if (t->good)
				put_all(t, all.keep, width, height, tx, ty, tw, th, true);
			else
				small_box(tx, ty, tw, th, 0xff202020);
		}
	}
	else if (!drawn)
	{
		ground(0, 0, width, height, DARK);
		for (i = 0; i < tiles; i++)
			if (cards[tile[i].card].pick == i)
				one_of_all(i, now, true);
		drawn = 1;
		part_of = 0;
		snapping = true;
		was = now;
		panel.end = clock_ns();
		panel.took = 0;
	}
	else
	{
		/* one after the other gets a new picture, in a quarter of the time at most */
		if (tiles && t0 - panel.end > 3 * panel.took)
		{
			for (i = 0; i < tiles; i++)
				if (goes_on(&tile[i]))
				{
					one_of_all(i, now, true);
					lives = true;
				}
			/* where nothing is live, or not so often: all of it */
			if (!lives || frame - part_of > 3)
			{
				part_of = frame;
				one = panel.next++ % tiles;
				fresh(&tile[one]);
			}
		}
		/* they snap to each other */
		snaps = frame - MOVE + THERE <= SNAP;
		if (was != now && now >= 0)
			push(now, 0);
		for (i = 0; i < ncards; i++)
			if (((snaps || snapping) && cards[i].set) || card_jingles(i))
				one_of_all(cards[i].pick, now, true);
		snapping = snaps;
		if (was != now && was >= 0 && was < tiles)
			one_of_all(was, now, false);
		if (was != now && now >= 0)
			one_of_all(now, now, false);
		if (one >= 0)
		{
			one_of_all(one, now, true);
			panel.end = clock_ns();
			panel.took = panel.end - t0;
		}
		if (lives && one < 0)
		{
			panel.end = clock_ns();
			panel.took = panel.end - t0;
		}
		*same = own_arrow && one < 0 && was == now && !snaps && !lives;
		for (i = 0; *same && i < ncards; i++)
			*same = !card_jingles(i);
		was = now;
	}
arrow:
	if (own_arrow)
		return all.keep;
	spread_rows(all.out, all.keep, (size_t)width, width, height, false);
	macvdi_arrow(all.out, width, height, dots, (int)(fx * w), (int)(fy * h));
	return all.out;
}

/* ---- the panel ---- */

static void frosted(uint32_t *d, int w, int h, int dots, uint32_t colour)
{
	int r = 16 * dots, x, y;

	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
		{
			int cx = x < r ? r - x : x >= w - r ? x - (w - r - 1) : 0;
			int cy = y < r ? r - y : y >= h - r ? y - (h - r - 1) : 0;
			int far = cx && cy ? cx * cx + cy * cy : 0;
			uint32_t v = colour;                    /* how solid it is, and its colour */

			if (far > r * r)
				v = 0;
			else if (far > (r - dots) * (r - dots) || x < dots || y < dots || x >= w - dots || y >= h - dots)
				v = 0xf08494a8;
			d[(size_t)y * w + x] = v;
		}
}

/* how the panel is divided: the best number of columns for a quarter of the display */
static void lay_out(int w, int h, int dots)
{
	int gap = 12 * dots, label = 20 * dots, best = 0, cols = 1, c, i, tw = 0, th = 0, rows, cx, cy;
	double ratio = (double)h / w;           /* (what most of them look like) */

	for (c = 1; c <= ncards; c++)
	{
		int r = (ncards + c - 1) / c, most = (w * 11 / 20 - gap) / c - gap, high = (h * 11 / 20 - gap) / r - gap - label;

		if (high < most * ratio)
			most = (int)(high / ratio);
		if (most > w * 3 / 10)          /* two or one: no need for all of the room */
			most = w * 3 / 10;
		if (most > best)
		{
			best = most;
			cols = c;
		}
	}
	tw = best < 40 * dots ? 40 * dots : best;
	th = (int)(tw * ratio);
	rows = (ncards + cols - 1) / cols;
	panel.w = cols * (tw + gap) + gap;
	panel.h = rows * (th + label + gap) + gap;
	/* beside the icon, where there is room */
	cx = (panel.ix + panel.iw / 2) * dots;
	cy = (panel.iy + panel.ih / 2) * dots;
	panel.x = cx > w / 2 ? panel.ix * dots - panel.w - 14 * dots : (panel.ix + panel.iw + 14) * dots;
	panel.y = cy - panel.h / 2;
	if (tasks.on)
	{
		panel.x = (w - panel.w) / 2;
		panel.y = (h - panel.h) / 2;
		panel.ix = w / 2 / dots;
		panel.iy = h / 2 / dots;
		panel.iw = panel.ih = 0;
	}
	if (panel.x + panel.w > w - 8 * dots) panel.x = w - 8 * dots - panel.w;
	if (panel.x < 8 * dots) panel.x = 8 * dots;
	if (panel.y + panel.h > h - 8 * dots) panel.y = h - 8 * dots - panel.h;
	if (panel.y < 28 * dots) panel.y = 28 * dots;
	for (i = 0; i < ncards; i++)
	{
		CARD *t = &cards[i];
		double cw, ch, sx, sy;

		shape(t, &cw, &ch);
		sx = tw / cw;
		sy = th / ch;

		if (sy < sx) sx = sy;
		t->w = (int)(cw * sx);
		t->h = (int)(ch * sx);
		if (tile[t->pick].id < -1)                 /* a letter: any shape will do */
		{
			t->h = th;
			t->w = th * 4 / 3 < tw ? th * 4 / 3 : tw;
		}
		t->x = gap + (i % cols) * (tw + gap) + (tw - t->w) / 2;
		t->y = gap + (i / cols) * (th + label + gap) + (th - t->h) / 2;
	}
	into_cards();
}

static inline uint32_t blend(uint32_t a, uint32_t b, int f)
{
	uint32_t rb = ((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8 & 0xff00ff;
	uint32_t g = ((a & 0xff00) * (256 - f) + (b & 0xff00) * f) >> 8 & 0xff00;

	return 0xff000000u | rb | g;
}

static void darker(uint32_t *row, int w, int x, int end, int f)
{
	for (x = x < 0 ? 0 : x; x < end && x < w; x++)
		row[x] = blend(row[x], 0, f);
}

/* the panel on the picture */
typedef struct { uint32_t *out; int w, h, x0, y0, pw, ph; double part; } OVERJOB;

static void over_job(void *arg, int n)
{
	const OVERJOB *j = arg;
	int y = n * ROWS, end = y + ROWS < j->ph ? y + ROWS : j->ph, x;

	if (y < -j->y0)
		y = -j->y0;
	for (; y < end && j->y0 + y < j->h; y++)
	{
		const uint32_t *from = panel.p + (size_t)(y * panel.h / j->ph) * panel.w;
		uint32_t *d = j->out + (size_t)(j->y0 + y) * j->w;

		for (x = j->x0 < 0 ? -j->x0 : 0; x < j->pw && j->x0 + x < j->w; x++)
		{
			uint32_t v = from[j->pw == panel.w ? x : x * panel.w / j->pw];
			int a = (int)((v >> 24) * j->part);

			if (a)
				d[j->x0 + x] = blend(d[j->x0 + x], v, a + (a >> 7));
		}
	}
}

static uint32_t panel_colour(void)
{
	return tasks.on ? 0xb01c2430 : 0xe01c2430;
}

/* one of them in the panel, with its name; picture: not only the line around it and the name */
static void draw_tile(int i, int o, int dots, bool picture)
{
	const TILE *t = &tile[i];
	const CARD *c = &cards[t->card];
	bool chosen = o >= 0 && tile[o].card == t->card;
	char s[100];
	int most = c->w / dots / 8, x, y;

	small_canvas(panel.p, panel.w, panel.h, 1);
	outline(c->x, c->y, c->w, c->h, 4 * dots, panel_colour());
	small_box(c->x - 4 * dots, c->y + c->h, c->w + 8 * dots, 22 * dots, panel_colour());
	if (c->set)
	{
		outline(c->x, c->y, c->w, c->h, 11 * dots, panel_colour());
		draw_set(c, panel.p, panel.w, panel.h, dots, o, apart(c, c->w, dots, frame - panel.pop + THERE));
	}
	else if (picture)
	{
		small_box(t->tx, t->ty, t->tw, t->th, t->good ? panel_colour() : 0xff25506e);
		if (t->good)
			put_all(t, panel.p, panel.w, panel.h, t->tx, t->ty, t->tw, t->th, false);
		else if (t->id < -1)            /* its first letter */
		{
			char one[2] = { t->name[0], 0 };

			small_canvas(panel.p, panel.w, panel.h, 5 * dots);
			small_text((t->tx + t->tw / 2) / (5 * dots) - 4, (t->ty + t->th / 2) / (5 * dots) - 8, one, 0xffe8f0f8);
			small_canvas(panel.p, panel.w, panel.h, 1);
		}
	}
	if (!c->set && (chosen || is_box(t)))
		outline(t->tx, t->ty, t->tw, t->th, chosen ? 3 * dots : dots, chosen ? 0xff4a90ff : 0xff000000);
	name_of(chosen ? &tile[o] : t, !chosen, s, sizeof(s));
	if (most < 99)
		s[most] = 0;
	small_canvas(panel.p, panel.w, panel.h, dots);
	x = (c->x + c->w / 2) / dots - (int)strlen(s) * 4;
	y = (c->y + c->h) / dots + 4;
	small_text(x, y, s, chosen ? 0xff8fbcff : 0xffffffff);
	small_canvas(panel.p, panel.w, panel.h, 1);
}

uint32_t *spread_over(uint32_t *p, int w, int h, int dots)
{
	size_t n = (size_t)w * h;
	double part, size, u;
	int i, y, now = -1, x0, y0, pw, ph, cx, cy, fresh_one = -1;
	int64_t t0;
	bool timely;

	moved_on();
	if (!panel.on)
		return p;
	if ((on && FORGOTTEN) || (!on && (panel.sink = SINK - sixtieths(sinks)) <= 0))
	{
		leave(on ? -1 : result);
		return p;
	}
	if (on && (frame == 0 || !panel.w))
	{
		for (i = 0; i < tiles; i++)
			fresh(&tile[i]);
		lay_out(w, h, dots);
		push(-1, panel.pop - 4);
		all.dots = dots;
	}
	if (n > panel.room || !panel.out)
	{
		free(panel.p);
		free(panel.out);
		panel.p = malloc(n * 4);
		panel.out = malloc(n * 4);
		panel.room = panel.p && panel.out ? n : 0;
	}
	if (!panel.room || panel.w > w || panel.h > h)
	{
		leave(-1);
		return p;
	}
	step();
	/*
	 * What they show now.  This is the thread of the first 68030: on a large display each time takes many
	 * milliseconds, and with that in every picture programs had none left, so music stopped.  Now it
	 * has a sixth of the time at most, and 15 times a second is enough for small pictures
	 */
	t0 = clock_ns();
	timely = on && t0 - panel.end > 5 * panel.took && t0 - panel.end > 66000000;
	if (timely && tiles)
	{
		static int last;
		bool lives = false;

		last = last > frame ? 0 : last;
		for (i = 0; i < tiles && panel.over != -2; i++)
			if (goes_on(&tile[i]))
			{
				draw_tile(i, over, dots, true);
				lives = true;
			}
		if (!lives || frame - last > 5)
		{
			last = frame;
			fresh(&tile[fresh_one = panel.next++ % tiles]);
		}
	}
	if (on)
		now = tasks.on ? tile_at(fx * w - panel.x, fy * h - panel.y, 20 * dots) : marked_at(fx * w - panel.x, fy * h - panel.y, 20 * dots, w, h);
	if (on && (!tasks.on || (now >= 0 && (fabs(fx - tasks.x) * w > 3 || fabs(fy - tasks.y) * h > 3))))
	{
		over = now;
		tasks.x = tasks.y = -9;
	}
	if (on && tasks.on && !tasks.alt && frame > 1)
		done(over + 1);                 /* Alternate is up: that one */

	if (panel.over == -2)
	{
		frosted(panel.p, panel.w, panel.h, dots, panel_colour());
		for (i = 0; i < tiles; i++)
			if (cards[tile[i].card].pick == i)
				draw_tile(i, over, dots, true);
	}
	else
	{
		/* only what is another one: all of them each time was the most of the work */
		if (panel.over != over && panel.over >= 0 && panel.over < tiles)
			draw_tile(panel.over, over, dots, false);
		if (panel.over != over && over >= 0 && over < tiles)
			draw_tile(over, over, dots, false);
		if (fresh_one >= 0)
			draw_tile(fresh_one, over, dots, true);
	}
	{
		static bool snapping;
		bool snaps = on && frame - panel.pop + THERE <= SNAP;

		if (on && panel.over != over && over >= 0 && panel.over != -2)
			push(over, 0);
		for (i = 0; on && i < ncards; i++)
			if (((snaps || snapping) && cards[i].set) || card_jingles(i) || (frame <= panel.pop + 1 && tile[cards[i].pick].wins))
				draw_tile(cards[i].pick, over, dots, true);
		snapping = snaps;
	}
	panel.over = over;
	if (timely)
	{
		panel.end = clock_ns();
		panel.took = panel.end - t0;
	}

	/* it jumps a little too far, and back */
	u = on ? (frame >= panel.pop ? 1 : (double)frame / panel.pop) - 1 : 0;
	size = on ? 1 + 2.7 * u * u * u + 1.7 * u * u : (double)panel.sink / SINK;
	if (!on)
		size *= size;
	part = on ? (frame >= panel.pop / 2 ? 1 : (double)frame * 2 / panel.pop) : size;
	if (tasks.on)
		size = on ? 0.7 + 0.3 * size : 1;       /* it fades: what was chosen leaves it */
	if (size < 0.03)
		size = 0.03;
	pw = (int)(panel.w * size);
	ph = (int)(panel.h * size);
	cx = (panel.ix + panel.iw / 2) * dots;
	cy = (panel.iy + panel.ih / 2) * dots;
	/* its middle goes from the icon to its place */
	x0 = (int)(cx + (panel.x + panel.w / 2 - cx) * (size > 1 ? 1 : size)) - pw / 2;
	y0 = (int)(cy + (panel.y + panel.h / 2 - cy) * (size > 1 ? 1 : size)) - ph / 2;
	spread_rows(panel.out, p, (size_t)w, w, h, false);
	/* a soft shadow: rings, one around the other */
	for (i = 10 * dots; i > 0; i -= dots)
	{
		int f = (int)((12 * dots - i) * 8 / dots * part), top = y0 + i / 2 - i, end = y0 + ph + i / 2 + i;

		for (y = top < 0 ? 0 : top; y < end && y < h; y++)
		{
			uint32_t *d = panel.out + (size_t)y * w;

			if (y < top + dots || y >= end - dots)
				darker(d, w, x0 - i, x0 + pw + i, f);
			else
			{
				darker(d, w, x0 - i, x0 - i + dots, f);
				darker(d, w, x0 + pw + i - dots, x0 + pw + i, f);
			}
		}
	}
	{
		OVERJOB j = { panel.out, w, h, x0, y0, pw, ph, part };

		crew_for((ph + ROWS - 1) / ROWS, over_job, &j);
	}
	if (!on && tasks.on && tasks.gone >= 0 && tasks.gone < tiles && tile[tasks.gone].id >= 0 && tile[tasks.gone].good)
	{
		const TILE *t = &tile[tasks.gone];
		double to = 1 - (double)(panel.sink - 1) / (SINK - 1), k = 1 - (1 - to) * (1 - to);

		put(t, panel.out, w, h, (int)(x0 + t->tx + (t->x * dots - x0 - t->tx) * k), (int)(y0 + t->ty + (t->y * dots - y0 - t->ty) * k),
		    (int)(t->tw + (t->w * dots - t->tw) * k), (int)(t->th + (t->h * dots - t->th) * k), true);
	}
	if (on && !own_arrow)
		macvdi_arrow(panel.out, w, h, dots, (int)(fx * w / dots), (int)(fy * h / dots));
	return panel.out;
}

/* ---- mouse and keyboard ---- */

void spread_pointer(double x, double y)
{
	fx = x;
	fy = y;
}

void spread_button(bool down)
{
	if (down)
		live_ready(live_all() - 1);     /* for the deck, if it is a long one */
	button = down;
	if (down)
		pressed = fy;
}

void spread_click(void)
{
	if (deck.on)
	{
		if (deck.open < 0.98 || deck.held || deck.leave)
			return;
		if (over >= 0 && tile[over].card != deck.sel)
		{
			/* first it comes to the front; another click goes there */
			deck.sel = tile[over].card;
			cards[deck.sel].pick = over;
			deck.set_out = frame;
			push(-1, 3);
		}
		else
			done(over >= 0 ? over + 1 : -1);
		return;
	}
	if (on && frame > 2)
	{
		int it = tasks.on ? over : keyed.under;

		done(it >= 0 ? it + 1 : -1);
	}
}

bool spread_key(int scan, bool down)
{
	static bool held;               /* the key that ended it comes up again */

	if (scan == 0x38)
	{
		tasks.alt = down;
		if (down)
			tasks.tabs = 0;
	}
	if (scan == 0x2a || scan == 0x36)
		tasks.shift = down;
	if (scan == 0x0f && down && tasks.alt)
	{
		if (!on)
			tasks.tabs += tasks.shift ? -1 : 1;
		else if (tasks.on)
			further(tasks.shift ? -1 : 1);
	}
	if (on && tasks.on && down && (scan == 0x4b || scan == 0x4d))
		further(scan == 0x4b ? -1 : 1);

	if (on && !deck.on && !tasks.on && down && frame > 2)
	{
		if (scan == 0x48 || scan == 0x50)
			key_to(0, scan == 0x48 ? -1 : 1);
		if (scan == 0x4b || scan == 0x4d)
			key_to(scan == 0x4b ? -1 : 1, 0);
		if ((scan == 0x1c || scan == 0x72 || scan == 0x39) && over >= 0)
			done(over + 1);
	}
	if (on && deck.on && down && !deck.leave && !deck.held)
	{
		int i, by = scan == 0x4d ? 1 : scan == 0x4b ? -1 : 0, best = -1, now = tile[cards[deck.sel].pick].part;

		if (scan == 0x50 && deck.sel < ncards - 1)      /* down: the next one, as in the menu */
		{
			deck.sel++;
			deck.set_out = frame;
			push(-1, 3);
		}
		if (scan == 0x48 && deck.sel > 0)
		{
			deck.sel--;
			deck.set_out = frame;
			push(-1, 3);
		}
		/* right and left: 1 to 4 of those that belong together */
		for (i = 0; by && cards[deck.sel].set && i < tiles; i++)
			if (tile[i].card == deck.sel && (tile[i].part - now) * by > 0 && (best < 0 || (tile[i].part - tile[best].part) * by < 0))
				best = i;
		if (best >= 0)
		{
			cards[deck.sel].pick = best;
			push(best, 0);
		}
		if (scan == 0x1c || scan == 0x72 || scan == 0x39)
			done(cards[deck.sel].pick + 1);
	}

	if (!on)
	{
		if (held && scan == 0x01 && !down)
		{
			held = false;
			return true;
		}
		return false;
	}
	if (scan == 0x01 && down)
	{
		held = true;
		done(-1);
	}
	return down;                    /* what was down before may come up */
}
