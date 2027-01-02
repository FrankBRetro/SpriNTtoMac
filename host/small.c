/*
 * small.c - a workspace with a small screen, in a window on top of a larger one
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Programs that only know the ST's resolutions have a workspace of their own, and the
 * machine shows one workspace at a time.  Here the picture of such a one is put into a
 * frame, twice as large, on top of the workspace that it was started from, which goes
 * on working behind it.  A click beside it brings that one to the front.  The small one
 * stays where it is then: a program that has the machine for itself stands still, and
 * one sees its last picture.  A click on that goes back.
 *
 * The gadget at the right of the title, the same one in the workspace's menu bar and the
 * Mac's View menu let it have the whole picture instead, and back: it is always the
 * same small screen for the program.
 *
 * The AES says which workspaces are small: native feature 46, see small_native().
 */
#include <math.h>
#include <time.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "macvdi.h"
#include "layer.h"
#include "small.h"
#include "sysfont.h"
#include "spread.h"
#include "gpu.h"

enum { MV_SMALL = 46 };         /* number, behind it, 1 in front or 0 or -1 gone or 2 toggle or 3 full? or 4 has the gadget, */
                                /* its width << 16 | height, its planes, name, own base, font */
enum { MOST = 1000, EDGE = 3, BAR = 20 };

typedef struct
{
	int number;                     /* 0: free */
	int behind;                     /* the number of the other one */
	bool front, tos;
	bool gadget;                    /* its menu bar has ours */
	bool full;                      /* it has the whole picture now, */
	bool pulled;                    /* or it has been pulled down from there */
	int wx, wy;                     /* where its window was meanwhile */
	uint32_t base, own;             /* the screen of the other one, and ours if it is not VIDEL's */
	int width, height, planes;
	char name[24];
	int x, y;                       /* the frame, in the large one's pixels */
	bool placed;
	uint32_t *p;                    /* the last picture */
	int w, h, room;
	int cw, ch;                     /* its size there */
	/* its screen with 1, 2, 4 or 8 planes, for the time that another one is shown */
	uint32_t st;
	int st_w, st_h, st_planes, learned;
	uint32_t colour[256];
	bool known[256];
	int64_t turned;                 /* when it began to go into its window or to fill the picture: see turning() */
} SMALL;

static SMALL list[MOST];
static const uint8_t *font;             /* 8x16, 256 bytes for a line of all characters */
static uint32_t shown;                  /* the base of what the machine shows, 0: VIDEL's */
static int big_w, big_h;                /* the picture */
static int staged;                      /* see small_staged() */
static int leaving;                     /* it was, and its own screen is going to be shown */

static struct
{
	int x, y;                       /* the mouse in the picture */
	SMALL *over, *moves;
	bool grab;                      /* it is dragged from now on: dy is not known yet */
	int press_y, from;
	int dx, dy;                     /* where the title has been taken */
	int held;                       /* the button is down: what small_button() said */
	int want, click;
	bool in_bar, force;             /* the pointer may be in the small one's menu bar */
	int still, last_x, last_y;      /* pictures that it has not moved for */
	bool through;                   /* the click is also for what is below */
	double fx, fy;
	int rests;                      /* pictures that it has been at the upper edge for */
} mouse;

const uint8_t *small_memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0)
		return NULL;
	if (addr >= 0xe00000 && addr + len <= 0xf00000)
		return STMemory_STAddrToPointer(addr);
	if (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt : addr + len > st)
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static SMALL *find(int number)
{
	int i;

	for (i = 0; i < MOST; i++)
		if (list[i].number == number)
			return &list[i];
	return NULL;
}

static int64_t now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static void size(SMALL *s);
static void set_full(SMALL *s, bool on)
{
	if (on != s->full && !s->pulled && s->front && s->p && s->cw)
		s->turned = now();
	if (on && !s->pulled)
	{
		s->wx = s->x;
		s->wy = s->y;
	}
	macvdi_set_by(s->number, 0);
	if (!on && (s->full || s->pulled))
	{
		s->x = s->wx;
		s->y = s->wy;
	}
	s->full = on;
	s->pulled = false;
}

/* a screen stays as far down as it was let go */
static void place(SMALL *s)
{
	int by = s->full || s->pulled ? macvdi_by(s->number) : 0;

	if ((!s->full && !s->pulled) || mouse.moves == s)
		return;
	s->pulled = by > 0;
	s->full = !s->pulled;
	if (by)
		s->y = by - BAR;
}

static void drop(SMALL *s)
{
	if (staged && staged == s->number)
		staged = 0;
	free(s->p);
	memset(s, 0, sizeof(*s));
	if (mouse.over == s)
		mouse.over = NULL;
	if (mouse.moves == s)
		mouse.moves = NULL;
}

void small_reset(void)
{
	int i;

	for (i = 0; i < MOST; i++)
		drop(&list[i]);
	memset(&mouse, 0, sizeof(mouse));
	font = NULL;
}

bool small_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t a[12];
	const uint8_t *p;
	SMALL *s;
	int i;

	if (what != MV_SMALL)
		return false;
	for (i = 0; i < 12; i++)
		a[i] = STMemory_ReadLong(stack + i * 4);
	*ret = 0;
	s = a[0] ? find((int)a[0]) : NULL;
	if ((int32_t)a[2] < 0)
	{
		if (s)
			drop(s);
		return true;
	}
	if (a[2] == 2)
	{
		if (s)
			set_full(s, !s->full);
		*ret = s != NULL;
		return true;
	}
	if (a[2] == 5)                          /* its menu bar is dragged */
	{
		if (s && (s->full || s->pulled) && s->p && s->front && macvdi_set_by(s->number, macvdi_by(s->number)))
		{
			if (s->full)
				s->y = -BAR;
			s->full = false;
			s->pulled = true;
			mouse.moves = s;
			mouse.grab = true;
			*ret = 1;
		}
		return true;
	}
	if (a[2] == 6)                          /* the other workspace is shown next, but only what is for all */
	{
		if (s && !s->tos)
			staged = s->number;
		*ret = s != NULL;
		return true;
	}
	if (a[2] == 7)
	{
		*ret = (uint32_t)small_staged();
		return true;
	}
	if (a[2] == 4)
	{
		if (s)
			s->gadget = true;
		return true;
	}
	if (a[2] == 3)
	{
		*ret = s && (s->full || s->pulled);
		return true;
	}
	if (!s)
	{
		if (!a[0] || !(s = find(0)))
			return true;
		s->full = (a[1] & 0x20000) != 0;
	}
	s->number = (int)a[0];
	s->behind = (int)a[1] & 0xffff;
	s->tos = (a[1] & 0x10000) != 0;
	s->front = a[2] != 0;
	if (s->front)
	{
		leaving = staged == s->number ? staged : 0;
		staged = 0;
	}
	s->st = a[9];
	s->st_w = (int)(a[10] >> 16);
	s->st_h = (int)(a[10] & 0xffff);
	s->st_planes = (int)a[11];
	if (s->st_w < 16 || s->st_h < 16 || s->st_w > 2048 || s->st_h > 2048 || !s->st
	    || (s->st_planes != 1 && s->st_planes != 2 && s->st_planes != 4 && s->st_planes != 8))
		s->st = 0;
	if (s->front)
		place(s);
	else if (s->pulled)
	{
		s->pulled = false;
		s->full = true;
	}
	s->base = a[3];
	s->width = (int)(a[4] >> 16);
	s->height = (int)(a[4] & 0xffff);
	s->planes = (int)a[5];
	p = a[6] ? small_memory(a[6], sizeof(s->name)) : NULL;
	for (i = 0; p && i < (int)sizeof(s->name) - 1 && p[i]; i++)
		s->name[i] = (char)p[i];
	if (p)
		s->name[i] = 0;
	s->own = a[7];
	small_font(a[8]);
	if (s->width < 200 || s->height < 200 || (s->planes != 16 && s->planes != 32))
	{
		drop(s);
		return true;
	}
	*ret = 1;
	return true;
}

/* ---- drawing: x, y in the large one's pixels, 'scale' of the picture's for one of them ---- */

static uint32_t *to;
static int to_w, to_h, to_s;

void small_canvas(uint32_t *d, int width, int height, int scale)
{
	to = d;
	to_w = width;
	to_h = height;
	to_s = scale;
}

/* the header of a GEM font: the data at 76, bytes for a line at 80, lines at 82 */
void small_font(uint32_t addr)
{
	const uint8_t *p = addr ? small_memory(addr, 88) : NULL;

	if (p && p[80] == 1 && p[81] == 0 && p[83] == 16)
		font = small_memory((uint32_t)p[76] << 24 | (uint32_t)p[77] << 16 | (uint32_t)p[78] << 8 | p[79], 4096);
}

static void live(SMALL *s);

/* as large as it can be there: all of it, as a monitor does; unless the pixels would be far from square */
static void fit(const SMALL *s, int width, int height, int *cw, int *ch)
{
	int fx = s->w <= 400 ? 2 : 1, fy = s->h <= 256 ? 2 : 1;
	double wide = (double)width / (s->w * fx), high = (double)height / (s->h * fy);

	if (wide > high * 1.25) wide = high * 1.25;
	if (high > wide * 1.25) high = wide * 1.25;
	*cw = (int)(s->w * fx * wide + 0.5);
	*ch = (int)(s->h * fy * high + 0.5);
}

uint32_t *small_last(int number, int *w, int *h)
{
	SMALL *s = find(number);

	if (s)
		live(s);
	if (!s || !s->p || !s->w)
		return NULL;
	*w = s->w;
	*h = s->h;
	return s->p;
}

void small_draw(int number, uint32_t *d, int width, int height, int scale, int y1, int y2, bool down)
{
	SMALL *s = find(number);
	int w, h, x, y, x0, y0, cw, ch, last = -1;
	uint32_t *p = small_last(number, &w, &h), *t, *old = NULL;

	width *= scale;
	height *= scale;
	y1 *= scale;
	y2 *= scale;
	if (!p)
	{
		for (x = 0; x < (y2 - y1) * width; x++)
			d[(size_t)y1 * width + x] = 0xff000000u;
		return;
	}
	fit(s, width, height, &cw, &ch);
	x0 = (width - cw) / 2;
	y0 = y1 + (down ? 0 : (height - ch) / 2);
	for (y = y1; y < y2; y++)
	{
		const uint32_t *from;
		int line = y < y0 || y >= y0 + ch ? -2 : (y - y0) * h / ch;

		t = d + (size_t)y * width;
		if (line == last)
		{
			memcpy(t, old, (size_t)width * 4);
			continue;
		}
		last = line;
		old = t;
		for (x = 0; x < width; x++)
			t[x] = 0xff000000u;
		if (line < 0)
			continue;
		from = p + (size_t)line * w;
		for (x = 0; x < cw; x++)
			t[x0 + x] = 0xff000000u | from[x * w / cw];
	}
}

void small_box(int x, int y, int w, int h, uint32_t c)
{
	int i, k;

	x *= to_s; y *= to_s; w *= to_s; h *= to_s;
	for (i = y < 0 ? 0 : y; i < y + h && i < to_h; i++)
		for (k = x < 0 ? 0 : x; k < x + w && k < to_w; k++)
			to[(size_t)i * to_w + k] = c;
}

static uint32_t mixed(uint32_t a, uint32_t b, int f);

/* the machine's letters, 8 x 16, as fine as the canvas is; what has no outline as it is in the machine */
void small_text(int x, int y, const char *t, uint32_t c)
{
	int i, k;

	for ( ; *t; t++, x += 8)
	{
		const LETTERPIXEL *l = sysfont_letter((uint8_t)*t, 8 * to_s, 16 * to_s, LETTER_BOLD);

		for (i = 0; l && i < 16 * to_s; i++)
			for (k = 0; k < 8 * to_s; k++, l++)
			{
				int px = x * to_s + k, py = y * to_s + i;
				uint32_t *d = to + (size_t)py * to_w + px, a, m = l->mean * 4;

				if (!m || px < 0 || py < 0 || px >= to_w || py >= to_h)
					continue;
				/* (what is below may be see-through itself) */
				a = (*d >> 24) + ((255 - (*d >> 24)) * m >> 8);
				*d = a << 24 | (mixed(*d, c, (int)m) & 0xffffff);
			}
		if (l || !font)
			continue;
		for (i = 0; i < 16; i++)
			for (k = 0; k < 8; k++)
				if (font[i * 256 + (uint8_t)*t] & (0x80 >> k))
					small_box(x + k, y + i, 1, 1, c);
	}
}

/* how large it is there: the ST's pixels twice, and those of 640x200 twice as high */
static void size(SMALL *s)
{
	int fx = s->w <= 400 ? 2 : 1, fy = s->h <= 256 ? 2 : 1;

	if (s->full || s->pulled)
	{
		fit(s, s->width, s->height, &s->cw, &s->ch);
		s->x = (s->width - s->cw) / 2 - EDGE;
		if (s->full)
			s->y = (s->height - s->ch) / 2 - BAR;
		else if (s->y < -BAR)
			s->y = -BAR;
		else if (s->y > s->height - BAR - 30)
			s->y = s->height - BAR - 30;
		return;
	}
	s->cw = s->w * fx;
	s->ch = s->h * fy;
	if (!s->placed)
	{
		s->x = (s->width - s->cw) / 2 - EDGE + (s->number & 3) * 24 - 36;
		s->y = (s->height - s->ch - BAR) / 5 + (s->number & 3) * 8;
		s->placed = true;
	}
	if (s->x > s->width - 60) s->x = s->width - 60;
	if (s->x < 60 - s->cw) s->x = 60 - s->cw;
	if (s->y > s->height - BAR) s->y = s->height - BAR;
	if (s->y < 20) s->y = 20;               /* below the menu bar */
}

static void frame(const SMALL *s, bool front)
{
	int w = s->cw + 2 * EDGE, h = s->ch + BAR + EDGE, len = (int)strlen(s->name), i, k, x, y, x1, y1;
	uint32_t *d;

	if (s->pulled)
	{
		small_box(0, s->y + BAR, s->width, s->height, 0xff000000);
	}
	else
	{
		small_box(s->x - 1, s->y - 1, w + 4, h + 4, 0xff404040);              /* a shadow */
		small_box(s->x - 1, s->y - 1, w + 2, h + 2, 0xff000000);
		small_box(s->x, s->y, w, h, 0xffffffff);
		small_box(s->x + 1, s->y + 1, w - 1, h - 1, 0xff808080);
		small_box(s->x + 1, s->y + 1, w - 2, h - 2, front ? 0xffbbbbbb : 0xffd8d8d8);
		small_text(s->x + (w - len * 8) / 2, s->y + 2, s->name, front ? 0xff000000 : 0xff808080);
		/* the gadget */
		x = s->x + w - BAR;
		small_box(x, s->y + 1, 1, BAR - 2, 0xff808080);
		for (i = 0; i < 8; i++)
		{
			small_box(x + 10 - i / 2 - 1, s->y + 6 + i, 1, 1, front ? 0xff000000 : 0xff808080);
			small_box(x + 10 + i / 2, s->y + 6 + i, 1, 1, front ? 0xff000000 : 0xff808080);
		}
		small_box(x + 6, s->y + 14, 8, 1, front ? 0xff000000 : 0xff808080);
	}
	x = (s->x + EDGE) * to_s;
	y = (s->y + BAR) * to_s;
	x1 = s->cw * to_s;
	y1 = s->ch * to_s;
	if (!s->p)
	{
		small_box(s->x + EDGE, s->y + BAR, s->cw, s->ch, 0xff000000);
		return;
	}
	for (i = 0; i < y1; i++)
	{
		const uint32_t *p = s->p + (size_t)(i * s->h / y1) * s->w;

		if (y + i < 0 || y + i >= to_h)
			continue;
		d = to + (size_t)(y + i) * to_w + x;
		for (k = 0; k < x1; k++)
			if (x + k >= 0 && x + k < to_w)
				d[k] = 0xff000000u | p[k * s->w / x1];
	}
}

/*
 * Its programs go on drawing while another workspace is shown.  Which colours they have we
 * have seen before: what was on the display then, beside what was in memory
 */
static inline int dot(const uint8_t *line, int x, int planes)
{
	const uint8_t *p = line + (x >> 4) * 2 * planes + (x >> 3 & 1);
	int bit = 7 - (x & 7), v = 0, i;

	for (i = 0; i < planes; i++)
		v |= (p[i * 2] >> bit & 1) << i;
	return v;
}

static const uint8_t *st_screen(const SMALL *s)
{
	return s->st ? small_memory(s->st, (int64_t)(s->st_w / 8) * s->st_planes * s->st_h) : NULL;
}

static void learn(SMALL *s)
{
	const uint8_t *m = st_screen(s);
	int x, y, wrap = s->st_w / 8 * s->st_planes;
	bool blank = true;

	if (!m || !s->p || (s->learned++ > 40 && s->learned % 25))
		return;
	/* right after a change of the resolution there is nothing to be seen yet, whatever is in memory */
	for (y = 1; y < s->h && blank; y += 3)
		for (x = 1; x < s->w && blank; x += 3)
			blank = s->p[(size_t)y * s->w + x] == s->p[s->w + 1];
	if (blank)
	{
		s->learned = 0;
		return;
	}
	/* (not each: they are twice as large there, or it is the pointer) */
	for (y = 1; y < s->h; y += 3)
	{
		const uint8_t *line = m + (size_t)(y * s->st_h / s->h) * wrap;
		const uint32_t *p = s->p + (size_t)y * s->w;

		for (x = 1; x < s->w; x += 3)
		{
			int v = dot(line, x * s->st_w / s->w, s->st_planes);

			s->colour[v] = p[x];
			s->known[v] = true;
		}
	}
}

/* the colours that an ST begins with, for those that have not been seen yet */
static uint32_t usual(int v, int planes)
{
	static const uint32_t st[16] = {
		0xffffff, 0xff0000, 0x00ff00, 0xffff00, 0x0000ff, 0xff00ff, 0x00ffff, 0xbbbbbb,
		0x888888, 0xff8888, 0x88ff88, 0xffff88, 0x8888ff, 0xff88ff, 0x88ffff, 0x000000
	};

	return 0xff000000u | (planes == 1 ? v ? 0 : 0xffffff : planes == 2 && v == 3 ? 0 : st[v & 15]);
}

static void live(SMALL *s)
{
	const uint8_t *m = st_screen(s);
	int x, y, wrap = s->st_w / 8 * s->st_planes, last = -1;

	if (!m || s->front || s->tos)
		return;
	if (!s->p || !s->w)                     /* nobody has seen it yet */
	{
		free(s->p);
		s->p = malloc((size_t)s->st_w * s->st_h * 4);
		s->room = s->p ? s->st_w * s->st_h : 0;
		s->w = s->p ? s->st_w : 0;
		s->h = s->st_h;
		if (!s->p)
			return;
	}
	for (y = 0; y < s->h; y++)
	{
		int from = y * s->st_h / s->h;
		uint32_t *p = s->p + (size_t)y * s->w;

		if (from == last)
		{
			memcpy(p, p - s->w, (size_t)s->w * 4);
			continue;
		}
		last = from;
		for (x = 0; x < s->w; x++)
		{
			int v = dot(m + (size_t)from * wrap, x * s->st_w / s->w, s->st_planes);

			p[x] = s->known[v] ? s->colour[v] : usual(v, s->st_planes);
		}
	}
}

int small_staged(void)
{
	SMALL *s = staged ? find(staged) : NULL;

	return s && s->full && s->p && !s->front ? staged : 0;
}

/* those that go on working, before the picture is made */
void small_fresh(void)
{
	int i;

	for (i = 0; i < MOST; i++)
	{
		SMALL *s = &list[i];
		uint32_t *p;
		int w, h;

		if (s->number && !s->own && !s->front && (!s->full || s->number == staged))
			live(s);
		if (!s->number || s->full || s->front || !s->own)
			continue;
		if (!layer_screen(s->own, &(uint32_t){ 0 }, &w, &h) || !macvdi_other(s->own, w, h, 32, &p))
			continue;
		if (w * h > s->room)
		{
			free(s->p);
			s->p = malloc((size_t)w * h * 4);
			s->room = s->p ? w * h : 0;
		}
		if (s->p)
		{
			memcpy(s->p, p, (size_t)w * h * 4);
			s->w = w;
			s->h = h;
		}
	}
}

bool small_there(uint32_t base)
{
	int i;

	for (i = 0; i < MOST; i++)
		if (list[i].number && list[i].p && (list[i].base == base || list[i].full || list[i].front))
			return true;
	return false;
}

void small_under(uint32_t *d, int width, int height, uint32_t base)
{
	int i;

	to = d;
	to_w = width;
	to_h = height;
	to_s = 1;
	for (i = 0; i < MOST; i++)
	{
		SMALL *s = &list[i];

		if (!s->number || s->full || s->front || s->base != base || !s->p)
			continue;
		size(s);
		frame(s, false);
	}
}

/* for each of n pixels: the two of 'from' it lies between, and how much of the second */
static void between(int *at, int *part, int n, int from)
{
	double step = (double)from / n;
	int i;

	for (i = 0; i < n; i++)
	{
		double u = (i + 0.5) * step - 0.5, f;
		int k = (int)(u + 1) - 1;

		/* sharp: only the one at the edge is a mixture */
		f = (u - k - 0.5) / step + 0.5;
		f = f < 0 ? 0 : f > 1 ? 1 : f;
		if (k < 0)
		{
			k = 0;
			f = 0;
		}
		if (k >= from - 1)
		{
			k = from - 1;
			f = 0;
		}
		at[i] = k;
		part[i] = (int)(f * 256);
	}
}

static inline uint32_t mixed(uint32_t a, uint32_t b, int f)
{
	uint32_t rb = ((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8 & 0xff00ff;
	uint32_t g = ((a & 0xff00) * (256 - f) + (b & 0xff00) * f) >> 8 & 0xff00;

	return 0xff000000u | rb | g;
}

/* s fills the whole picture, which is as large as when the other workspace is shown */
bool small_same;                        /* the picture is the one of the last time */

static uint32_t *large(SMALL *s, int *width, int *height, int *scale, bool same)
{
	static uint32_t *d;
	static size_t room;
	static int xs[8192], xf[8192], ys[8192], yf[8192];
	int dots = macvdi_retina(), w = s->width * dots, h = s->height * dots, i, k, x0, y0, cw, ch;
	size_t n = (size_t)w * h;

	size(s);
	x0 = (s->x + EDGE) * dots;
	y0 = (s->y + BAR) * dots;
	cw = s->cw * dots;
	ch = s->ch * dots;
	if (cw > 8192 || ch > 8192 || x0 < 0 || y0 < 0 || x0 + cw > w || y0 + ch > h)
		return NULL;
	if (n > room)
	{
		free(d);
		d = malloc(n * 4);
		room = d ? n : 0;
		if (!d)
			return NULL;
	}
	big_w = s->width;
	big_h = s->height;
	*width = w;
	*height = h;
	*scale = dots;
	if (same)
	{
		small_same = true;
		return d;
	}
	between(xs, xf, cw, s->w);
	between(ys, yf, ch, s->h);
	for (i = 0; i < (int)n; i++)
		d[i] = 0xff000000u;
	for (i = 0; i < ch; i++)
	{
		uint32_t *t = d + (size_t)(y0 + i) * w + x0;
		const uint32_t *a = s->p + (size_t)ys[i] * s->w, *b = yf[i] ? a + s->w : a;

		if (i && !yf[i] && !yf[i - 1] && ys[i] == ys[i - 1])
		{
			memcpy(t, t - w, (size_t)cw * 4);
			continue;
		}
		for (k = 0; k < cw; k++)
		{
			uint32_t v = a[xs[k]], u;

			if (xf[k])
				v = mixed(v, a[xs[k] + 1], xf[k]);
			if (yf[i])
			{
				u = b[xs[k]];
				if (xf[k])
					u = mixed(u, b[xs[k] + 1], xf[k]);
				v = mixed(v, u, yf[i]);
			}
			t[k] = 0xff000000u | v;
		}
	}
	return d;
}

/* the windows that are for all workspaces, on top of it: d is as large as the display */
static uint32_t *every(SMALL *s, uint32_t *d, int *width, int *height, int *scale)
{
	static uint32_t *one, *was, *twin;
	static size_t room, room2;
	int dots = *scale, w = *width / dots, h = *height / dots, x, y, k, w2 = w, h2 = h, s2 = 1;
	size_t n = (size_t)w * h;
	uint32_t *fine;

	if (s->planes != 32 || w != s->width || h != s->height || !layer_every(s->base))
		return d;
	if (n > room)
	{
		gpu_drop(one);
		free(was);
		one = gpu_room(n * 4);
		was = malloc(n * 4);
		room = one && was ? n : 0;
		if (!room)
			return d;
	}
	if (n * dots * dots > room2)
	{
		free(twin);
		twin = malloc(n * dots * dots * 4);
		room2 = twin ? n * dots * dots : 0;
		if (!twin)
			return d;
	}
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			one[(size_t)y * w + x] = was[(size_t)y * w + x] = d[(size_t)y * dots * *width + x * dots];
	layer_compose_every(s->base, one, w, h);
	memcpy(twin, d, n * dots * dots * 4);
	/* only what is new: the rest has more dots already.  (The finer letters need 'one' as it is) */
	for (x = 0; x < (int)n; x++)
		was[x] ^= one[x];
	fine = macvdi_finer(one, &w2, &h2, &s2);
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			if (was[(size_t)y * w + x])
				for (k = 0; k < dots * dots; k++)
				{
					int px = x * dots + k % dots, py = y * dots + k / dots;

					twin[(size_t)py * *width + px] = 0xff000000u | (s2 == dots ? fine[(size_t)py * w2 + px]
					                                                            : fine[(size_t)(y * s2) * w2 + x * s2]);
				}
	small_same = false;
	return twin;
}

/*
 * ---- from its window to the whole picture, and back ----
 *
 * It grows a little too far and swings back.  Two fainter ones follow it, the workspace behind
 * it goes into the dark, and the frame of the window fades.  What the program draws goes on.
 */
#define TURN 560                        /* ms */

static double swing(double t)
{
	return t <= 0 ? 0 : t >= 1 ? 1 : 1 - exp(-6.5 * t) * cos(8.5 * t) * (1 - t * t);
}

typedef struct { double x, y, w, h; } PLACE;

/* s's picture there, 'part' of 256 of it */
static void put_there(const SMALL *s, uint32_t *d, int width, int height, const PLACE *r, int part)
{
	static int xs[8192], xf[8192], ys[8192], yf[8192];
	int x0 = (int)floor(r->x + 0.5), y0 = (int)floor(r->y + 0.5), w = (int)(r->w + 0.5), h = (int)(r->h + 0.5), x, y;

	if (w < 2 || h < 2 || w > 8192 || h > 8192 || part <= 0)
		return;
	between(xs, xf, w, s->w);
	between(ys, yf, h, s->h);
	for (y = y0 < 0 ? -y0 : 0; y < h && y0 + y < height; y++)
	{
		const uint32_t *a = s->p + (size_t)ys[y] * s->w, *b = yf[y] ? a + s->w : a;
		uint32_t *t = d + (size_t)(y0 + y) * width + x0;

		for (x = x0 < 0 ? -x0 : 0; x < w && x0 + x < width; x++)
		{
			uint32_t v = a[xs[x]], u;

			if (xf[x])
				v = mixed(v, a[xs[x] + 1], xf[x]);
			if (yf[y])
			{
				u = b[xs[x]];
				if (xf[x])
					u = mixed(u, b[xs[x] + 1], xf[x]);
				v = mixed(v, u, yf[y]);
			}
			t[x] = part >= 256 ? 0xff000000u | v : mixed(t[x], v, part);
		}
	}
}

/* its shadow: soft, and below it to the right */
static void put_shadow(uint32_t *d, int width, int height, const PLACE *r, int dots, double part)
{
	double reach = 26.0 * dots, x1 = r->x + 5 * dots, y1 = r->y + 9 * dots, x2 = x1 + r->w, y2 = y1 + r->h;
	int x, y, in1 = (int)r->x + 3, in2 = (int)(r->x + r->w) - 3, up = (int)r->y + 1, down = (int)(r->y + r->h) - 1;

	if (part <= 0.01)
		return;
	for (y = (int)(y1 - reach); y < y2 + reach; y++)
		for (x = (int)(x1 - reach); x < x2 + reach; x++)
		{
			double dx, dy, q;

			if (x == in1 && in2 > in1 && y >= up && y < down)
				x = in2;                /* (what is between will be covered) */
			if (x < 0 || y < 0 || x >= width || y >= height)
				continue;
			dx = x < x1 ? x1 - x : x > x2 ? x - x2 : 0;
			dy = y < y1 ? y1 - y : y > y2 ? y - y2 : 0;
			q = 1 - sqrt(dx * dx + dy * dy) / reach;
			if (q > 0)
				d[(size_t)y * width + x] = mixed(d[(size_t)y * width + x], 0, (int)(q * q * part * 150));
		}
}

/* d: the workspace behind it */
static void turning(SMALL *s, uint32_t *d, int width, int height, int dots)
{
	static uint32_t *twin;
	static size_t room;
	size_t i, n = (size_t)width * height;
	SMALL small = *s, all = *s;
	double t = (double)(now() - s->turned) / TURN, dark, seen;
	int k;

	small.full = small.pulled = all.pulled = false;
	all.full = true;
	if (s->full)
	{
		small.x = s->wx;
		small.y = s->wy;
	}
	size(&small);
	size(&all);
	dark = swing(t);
	dark = s->full ? dark : 1 - dark;
	dark = dark < 0 ? 0 : dark > 1 ? 1 : dark;
	/* how much of the window's frame is there */
	seen = s->full ? 1 - t * 4 : (t - 0.55) / 0.45;
	seen = seen < 0 ? 0 : seen;
	if (seen > 0 && n > room)
	{
		free(twin);
		twin = malloc(n * 4);
		room = twin ? n : 0;
	}
	if (seen > 0 && room >= n)
	{
		memcpy(twin, d, n * 4);
		small_canvas(twin, width, height, dots);
		frame(&small, true);
	}
	if (dark > 0)
		for (i = 0; i < n; i++)
			d[i] = mixed(d[i], 0, (int)(dark * 256));
	for (k = 2; k >= 0; k--)
	{
		double u = swing(t - k * 0.055);
		PLACE r;

		if (!s->full)
			u = 1 - u;
		r.w = (small.cw + (all.cw - small.cw) * u) * dots;
		r.h = (small.ch + (all.ch - small.ch) * u) * dots;
		/* the middle goes straight to the middle */
		r.x = (small.x + small.cw / 2.0 + (all.x + all.cw / 2.0 - small.x - small.cw / 2.0) * u + EDGE) * dots - r.w / 2;
		r.y = (small.y + small.ch / 2.0 + (all.y + all.ch / 2.0 - small.y - small.ch / 2.0) * u + BAR) * dots - r.h / 2;
		if (!k)
			put_shadow(d, width, height, &r, dots, 1 - dark * 0.6);
		put_there(s, d, width, height, &r, k ? (int)((1 - t) * 90 / k) : 256);
	}
	if (seen > 0 && room >= n)
	{
		int x, y, x1 = (small.x - 2) * dots, y1 = (small.y - 2) * dots;
		int x2 = x1 + (small.cw + 2 * EDGE + 6) * dots, y2 = y1 + (small.ch + BAR + EDGE + 6) * dots;

		for (y = y1 < 0 ? 0 : y1; y < y2 && y < height; y++)
			for (x = x1 < 0 ? 0 : x1; x < x2 && x < width; x++)
				d[(size_t)y * width + x] = mixed(d[(size_t)y * width + x], twin[(size_t)y * width + x], (int)(seen * 256));
	}
}

/* the pointer is that of the other workspace, whatever is shown */
static bool foreign(const SMALL *f)
{
	return f && f->full && layer_every_at(f->base, mouse.x, mouse.y);
}

uint32_t *small_picture(const uint32_t *p, int w, int h, int pitch, uint32_t base, int *width, int *height, int *scale)
{
	static SMALL *was;              /* the one that filled the picture last time */
	static int was_dots;
	SMALL *s = NULL;
	uint32_t *d;
	bool same;
	int i, y;

	small_same = false;
	small_fresh();
	for (i = 0; i < MOST; i++)
		if (list[i].number && list[i].front)
			s = &list[i];
	shown = base;
	if (base)
	{
		big_w = w;
		big_h = h;
	}
	if (s && base != s->base)
		leaving = 0;
	if ((!s && small_staged() && (s = find(staged))->base == base) || (s && s->number == leaving && s->full && s->p))
	{
		d = large(s, width, height, scale, false);
		was = NULL;
		if (!d)
			return NULL;
		d = every(s, d, width, height, scale);
		small_same = false;
		macvdi_arrow(d, *width, *height, *scale, mouse.x, mouse.y);
		return d;
	}
	if (!s || base == s->base || (s->own && s->own != base))
		return NULL;
	if (w * h > s->room)
	{
		free(s->p);
		s->p = malloc((size_t)w * h * 4);
		s->room = s->p ? w * h : 0;
	}
	if (!s->p)
		return NULL;
	same = s == was && s->w == w && s->h == h && was_dots == macvdi_retina();
	for (y = 0; y < h; y++)
	{
		const uint8_t *from = (const uint8_t *)p + (size_t)y * pitch;

		if (same && !memcmp(s->p + (size_t)y * w, from, (size_t)w * 4))
			continue;
		same = false;
		memcpy(s->p + (size_t)y * w, from, (size_t)w * 4);
	}
	s->w = w;
	s->h = h;
	was = NULL;
	learn(s);
	if (s->turned && now() - s->turned < TURN && !s->pulled)
	{
		if (macvdi_behind(s->base, s->width, s->height, s->planes, &d, width, height, scale))
		{
			big_w = *width / *scale;
			big_h = *height / *scale;
			turning(s, d, *width, *height, *scale);
			size(s);
			return d;
		}
	}
	s->turned = 0;
	place(s);
	if (s->pulled)
	{
		size(s);
		if (mouse.moves == s)
			macvdi_set_by(s->number, s->y + BAR);
	}
	if ((s->full || s->pulled) && macvdi_screens(s->width, s->height, &d, width, height, scale))
	{
		big_w = s->width;
		big_h = s->height;
		size(s);
		if (mouse.over != s || (s->pulled && mouse.y < s->y + BAR))
			macvdi_arrow(d, *width, *height, *scale, mouse.x, mouse.y);
		return d;
	}
	if (s->full)
	{
		if (s->own)
			return NULL;            /* that has finer letters of its own */
		if (small_corner(s->p, w, h))
			same = false;
		else
			was = s;
		was_dots = macvdi_retina();
		d = large(s, width, height, scale, same);
		if (d && !s->tos)
		{
			uint32_t *top = every(s, d, width, height, scale);

			if (top != d && foreign(s))
				macvdi_arrow(top, *width, *height, *scale, mouse.x, mouse.y);
			d = top;
		}
		return d;
	}
	if (!macvdi_behind(s->base, s->width, s->height, s->planes, &d, width, height, scale))
		return NULL;
	big_w = *width / *scale;
	big_h = *height / *scale;
	to = d;
	to_w = *width;
	to_h = *height;
	to_s = *scale;
	size(s);
	frame(s, true);
	if (mouse.over != s || mouse.y < s->y + BAR)
		macvdi_arrow(d, to_w, to_h, to_s, mouse.x, mouse.y);
	return d;
}

/* the one that has the whole picture and no menu bar with the gadget in it */
static SMALL *bare(void)
{
	int i;

	for (i = 0; i < MOST; i++)
		if (list[i].number && list[i].front && list[i].full && !list[i].gadget && shown != list[i].base)
			return &list[i];
	return NULL;
}

bool small_corner(uint32_t *d, int w, int h)
{
	int i, high, wide, tall, at;

	/* the mouse has to rest there: programs have things of their own at that edge */
	if (!bare() || mouse.fy > (mouse.rests > 30 ? 0.09 : 0.008))
		mouse.rests = 0;
	else if (mouse.rests <= 30)
		mouse.rests++;
	if (mouse.rests <= 30)
		return false;
	to = d;
	to_w = w;
	to_h = h;
	to_s = 1;
	/* as high as the AES makes its menu bar there: a font of 8 or of 16 lines, with a line below */
	high = h <= 256 ? 10 : h <= 512 ? 18 : 36;
	wide = h <= 256 ? (w >= 640 ? 20 : 12) : high;
	tall = high * 5 / 10;
	at = w - wide / 2;
	small_box(w - wide - 1, 0, wide + 1, high + 1, 0xff000000);
	small_box(w - wide, 0, wide, high, 0xffbbbbbb);
	for (i = 0; i <= tall; i++)
	{
		int k = i * (wide * 3 / 10) / tall;

		small_box(at - k, (high - tall) / 2 + i, i == tall ? 2 * k + 1 : 1, 1, 0xff000000);
		small_box(at + k, (high - tall) / 2 + i, 1, 1, 0xff000000);
	}
	return true;
}

/* ---- the mouse ---- */

static SMALL *front(void)
{
	int i;

	for (i = 0; i < MOST; i++)
		if (list[i].number && list[i].front && !(list[i].full && list[i].own) && shown != list[i].base && big_w)
			return &list[i];
	return NULL;
}

static bool inside(const SMALL *s, int x, int y)
{
	if (s->pulled && mouse.moves == s)
		return y >= s->y + BAR;
	if (s->full || s->pulled)
		return macvdi_ws_at(y, false) == s->number;
	return x >= s->x && y >= s->y && x < s->x + s->cw + 2 * EDGE && y < s->y + s->ch + BAR + EDGE;
}

bool small_pointer(double fx, double fy, int w, int h, int *x, int *y)
{
	SMALL *f = front(), *s = NULL;
	int i;

	spread_pointer(fx, fy);
	if (spread_on())
		return false;
	mouse.fx = fx;
	mouse.fy = fy;
	if (!big_w)
		return true;
	mouse.x = (int)(fx * big_w);
	mouse.y = (int)(fy * big_h);
	if (mouse.grab)
	{
		mouse.grab = false;
		mouse.dx = 0;
		mouse.dy = mouse.press_y - (mouse.moves ? mouse.moves->y : -BAR);       /* where the button went down */
	}
	if (mouse.moves)
	{
		mouse.moves->x = mouse.x - mouse.dx;
		mouse.moves->y = mouse.y - mouse.dy;
	}
	if (!f && small_staged() && shown == find(staged)->base)
	{
		/* only the windows that are for all are there; a button that is down belongs to them */
		if (!mouse.held)
			mouse.over = layer_every_at(shown, mouse.x, mouse.y) ? NULL : find(staged);
		return true;
	}
	if (f && inside(f, mouse.x, mouse.y) && !(foreign(f) && !f->tos))
		s = f;
	for (i = MOST - 1; i >= 0 && !s; i--)
		if (list[i].number && !list[i].full && list[i].p && list[i].base == (f ? f->base : shown) && inside(&list[i], mouse.x, mouse.y)
		    && !layer_covers(list[i].base, mouse.x, mouse.y))
			s = &list[i];
	if (!mouse.held)
		mouse.over = s;
	if (!f)
		return true;                    /* the large one: as always */
	i = mouse.x - f->x - EDGE;
	*x = i < 0 ? 0 : i >= f->cw ? w - 1 : i * w / f->cw;
	i = mouse.y - f->y - BAR;
	*y = i < 0 ? 0 : i >= f->ch ? h - 1 : i * h / f->ch;
	if (mouse.moves || s != f)
	{
		mouse.in_bar = mouse.force = false;
		return false;                   /* its program does not see that one */
	}
	if (f->full || f->pulled)
		return true;
	/* on the way to the title or to the desktop no menu comes down: it has to stop there */
	if (abs(mouse.x - mouse.last_x) + abs(mouse.y - mouse.last_y) > 1)
		mouse.still = 0;
	else
		mouse.still++;
	mouse.last_x = mouse.x;
	mouse.last_y = mouse.y;
	if (*y >= (h <= 256 ? 11 : 19))
		mouse.in_bar = false;
	else if (!mouse.in_bar)
	{
		if (mouse.still < 8 && !mouse.force)
			return false;
		mouse.in_bar = true;
	}
	mouse.force = false;
	return true;
}

int small_button(bool down)
{
	SMALL *f = front(), *s = mouse.over;

	spread_button(down);
	if (!down)
	{
		int was = mouse.held;

		if (mouse.moves && mouse.moves->pulled && mouse.moves->y < 8 - BAR)
		{
			set_full(mouse.moves, true);
		}
		mouse.held = 0;
		mouse.moves = NULL;
		return was;
	}
	mouse.click = 0;
	mouse.press_y = mouse.y;
	if (spread_on())
	{
		spread_click();
		return mouse.held = 1;
	}
	if (mouse.rests > 30 && bare() && mouse.fx > 0.94)
	{
		set_full(bare(), false);
		mouse.rests = 0;
		return mouse.held = 1;
	}
	if (!f && s && s->number == small_staged())
	{
		mouse.click = staged;           /* back to it */
		mouse.through = false;
		return mouse.held = 2;
	}
	if (!f && !s)
		return 0;
	if (f && !s && f->full && !f->tos)      /* a window that is for all: the other workspace has it */
		staged = f->number;
	if (s && s->full && s == f)
		return 0;
	if (s && mouse.y < s->y + BAR && mouse.x >= s->x + s->cw + 2 * EDGE - BAR)
		set_full(s, true);              /* the gadget (and to the front, if it is not) */
	else if (s && mouse.y < s->y + BAR)     /* the title: it is moved */
	{
		mouse.moves = s;
		mouse.dx = mouse.x - s->x;
		mouse.dy = mouse.y - s->y;
	}
	else if (s && s == f)
	{
		return 0;                       /* for its program */
	}
	mouse.held = 1;
	if (s != f)
	{
		int n = s ? s->number : f->full || f->pulled ? macvdi_ws_at(mouse.y, true) : f->behind;

		if (f && f->tos)
			mouse.want = n;
		else
		{
			mouse.click = n;
			mouse.held = 2;
		}
		mouse.through = s == NULL;
		mouse.from = f ? f->number : 0;
	}
	return mouse.held;
}

void small_toggle(void)
{
	int i;

	for (i = 0; i < MOST; i++)
		if (list[i].number && list[i].front && shown != list[i].base)
			set_full(&list[i], !list[i].full);
}

int small_wants(void)
{
	int n = mouse.want;

	mouse.want = 0;
	return n;
}

/* a click: is the pointer where the mouse is?  false: it goes there now, ask again */
bool small_ready(void)
{
	SMALL *f = front();

	if (!f || f->full || f->pulled || mouse.over != f || mouse.y < f->y + BAR || mouse.in_bar
	    || mouse.y >= f->y + BAR + f->ch / (f->h <= 256 ? 18 : 20))
		return true;
	mouse.force = true;
	return false;
}

/* the small one has gone to the back with a click on something below it */
bool small_through(bool take)
{
	bool was = mouse.through;

	if (take)
	{
		mouse.through = false;
		mouse.held = 0;
	}
	return was;
}

/* the one that the last click has gone away from is still there */
bool small_in_front(void)
{
	return front() && front()->number == mouse.from;
}

int small_clicked(void)
{
	int n = mouse.click;

	mouse.click = 0;
	return n;
}
