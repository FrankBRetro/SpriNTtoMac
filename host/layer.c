/*
 * layer.c - the windows of the machine as layers, one above the other
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Every window of GEM has a picture of its own here. The AES says which windows there
 * are, from the lowest to the highest, whenever that changes; what a program draws
 * goes into its own window, also where another one is above it, and nobody has to draw
 * again when a window is moved or uncovered. Programs know nothing of that: they draw
 * on the screen as always, and layer_at() finds out what they mean.
 *
 * What stays on the screen itself is the desktop and the menu bar.
 */
#include <stdlib.h>
#include <string.h>
#include "main.h"
#include "configuration.h"
#include "stMemory.h"
#include "layer.h"

enum
{
	MV_LAYERS = 32,         /* base, list, count, desk (4 words): all of them; 1 if we can do it */
	MV_AIM,                 /* base, id: the AES draws there for the running program; -1 not any more */
	MV_WALK,                /* base, id: the program has asked for the visible parts of that window; -1 */
	MV_OVER,                /* base, id, rectangle: a menu or an alert, above all; no rectangle: gone */
	MV_HOLD,                /* base, on, desktop?: the program has the screen (BEG_UPDATE) */
	MV_RUNNING              /* from the kernel: where the pointer to the running process is, and */
};                              /* ... where in there its number is */

#define DIALOG 0x100            /* the numbers of windows are below that */
#define SCREENS 16
#define LAYERS 160
#define PIDS 1024
#define NONE (-1)
#define STRAY (-2)              /* as an id: the outlines */

typedef struct
{
	uint32_t base;
	int dx, dy, dw, dh;             /* the desk: without the menu bar */
	LAYER l[LAYERS];
	int n;
	LAYER over[4];                  /* menus and alerts; the last one is the highest */
	int overs;
	LAYER stray;
	bool stray_used;
	int shell;                      /* who the program with the number -1 is: the desktop */
	struct { short aim, walk; bool hold; } pid[PIDS];
} SCREEN;

static SCREEN *screen[SCREENS];
static uint32_t running, running_pid;

static uint8_t *memory(uint32_t addr, int64_t len)
{
	int64_t st = (int64_t)ConfigureParams.Memory.STRamSize_KB * 1024;
	int64_t tt = (int64_t)ConfigureParams.Memory.TTRamSize_KB * 1024;

	if (len < 0 || (addr >= 0x01000000 ? addr - 0x01000000LL + len > tt : addr + len > st))
		return NULL;
	return STMemory_STAddrToPointer(addr);
}

static int word(const uint8_t *p) { return (int16_t)(p[0] << 8 | p[1]); }

static int who(void)
{
	uint32_t p = running ? STMemory_ReadLong(running) : 0;
	int n = p ? (int16_t)STMemory_ReadWord(p + running_pid) : 0;

	return n < 0 || n >= PIDS ? 0 : n;
}

static SCREEN *find(uint32_t base)
{
	int i;

	for (i = 0; i < SCREENS; i++)
		if (screen[i] && screen[i]->base == base)
			return screen[i];
	return NULL;
}

static void drop(LAYER *l)
{
	free(l->p);
	memset(l, 0, sizeof(*l));
}

static void clear(LAYER *l, int x1, int y1, int x2, int y2)
{
	uint8_t *p;
	int x, y;

	for (y = y1; y < y2; y++)
	{
		p = l->p + ((int64_t)y * l->bw + x1) * 4;
		for (x = x1; x < x2; x++, p += 4)
		{
			p[0] = L_CLEAR;
			p[1] = p[2] = p[3] = 0;
		}
	}
}

/* a place and a size; what is in it stays */
static bool set(LAYER *l, int x, int y, int w, int h)
{
	uint8_t *p, *old = l->p;
	int i, ow = l->w, oh = l->h, bw = l->bw;

	if (w <= 0 || h <= 0 || w > 8192 || h > 8192)
		return false;
	if (!old || w > l->bw || h > l->bh)
	{
		l->bw = w > l->bw ? w : l->bw;
		l->bh = h > l->bh ? h : l->bh;
		p = malloc((size_t)l->bw * l->bh * 4);
		if (!p)
		{
			drop(l);
			return false;
		}
		l->p = p;
		clear(l, 0, 0, l->bw, l->bh);
		for (i = 0; old && i < oh; i++)
			memcpy(p + (size_t)i * l->bw * 4, old + (size_t)i * bw * 4, (size_t)ow * 4);
		free(old);
	}
	else
	{
		/* what is new must not show what was there long ago */
		if (w > ow)
			clear(l, ow, 0, w, h);
		if (h > oh)
			clear(l, 0, oh, w, h);
	}
	l->x = x;
	l->y = y;
	l->w = w;
	l->h = h;
	return true;
}

#define ENTRY 14                /* words for a window */

/*
 * each window: its number, its program, x, y, w, h; how opaque, flags, 0x00RR, 0xGGBB;
 * x, y, w, h of its work area, for these. The lowest one first
 */
static uint32_t all(uint32_t base, uint32_t list, int count, uint32_t desk)
{
	const uint8_t *p = memory(list, (int64_t)count * ENTRY * 2), *d = memory(desk, 8);
	SCREEN *s = find(base);
	LAYER now[LAYERS];
	int i, k, n = 0;

	if (count < 0)                          /* the workspace is gone */
	{
		for (i = 0; s && i < SCREENS; i++)
		{
			if (screen[i] != s)
				continue;
			for (k = 0; k < s->n; k++)
				drop(&s->l[k]);
			for (k = 0; k < s->overs; k++)
				drop(&s->over[k]);
			drop(&s->stray);
			free(s);
			screen[i] = NULL;
		}
		return 0;
	}
	if (!running || !p || !d || count > LAYERS)
		return 0;
	if (!s)
	{
		for (i = 0; i < SCREENS && screen[i]; i++)
			;
		if (i == SCREENS || !(s = calloc(1, sizeof(*s))))
			return 0;
		s->base = base;
		for (k = 0; k < PIDS; k++)
			s->pid[k].aim = s->pid[k].walk = NONE;
		screen[i] = s;
	}
	s->dx = word(d);
	s->dy = word(d + 2);
	s->dw = word(d + 4);
	s->dh = word(d + 6);
	for (i = 0; i < count; i++, p += ENTRY * 2)
	{
		LAYER l;

		memset(&l, 0, sizeof(l));
		for (k = 0; k < s->n; k++)
		{
			if (s->l[k].id == word(p))
			{
				l = s->l[k];
				s->l[k].p = NULL;
				s->l[k].id = 0;
				break;
			}
		}
		l.id = word(p);
		l.pid = word(p + 2);
		l.opaque = word(p + 12);
		l.flags = word(p + 14);
		l.key[0] = p[17];
		l.key[1] = p[18];
		l.key[2] = p[19];
		l.gx = word(p + 20);
		l.gy = word(p + 22);
		l.gw = word(p + 24);
		l.gh = word(p + 26);
		if (set(&l, word(p + 4), word(p + 6), word(p + 8), word(p + 10)))
			now[n++] = l;
		else
			drop(&l);
	}
	for (k = 0; k < s->n; k++)
		drop(&s->l[k]);
	memcpy(s->l, now, n * sizeof(LAYER));
	s->n = n;
	return 1;
}

static void over(SCREEN *s, int id, int x, int y, int w, int h)
{
	int i;

	for (i = 0; i < s->overs && s->over[i].id != id; i++)
		;
	if (w <= 0 || h <= 0)
	{
		if (i == s->overs)
			return;
		drop(&s->over[i]);
		s->overs--;
		for ( ; i < s->overs; i++)
			s->over[i] = s->over[i + 1];
		memset(&s->over[s->overs], 0, sizeof(LAYER));
		return;
	}
	if (i == 4)
		return;
	if (i == s->overs)
	{
		s->overs++;
		s->over[i].id = id;
	}
	s->over[i].pid = who();
	set(&s->over[i], x, y, w, h);
}

bool layer_native(uint32_t what, uint32_t stack, uint32_t *ret)
{
	uint32_t a[6];
	SCREEN *s;
	int i, n;

	if (what < MV_LAYERS || what > MV_RUNNING)
		return false;
	for (i = 0; i < 6; i++)
		a[i] = STMemory_ReadLong(stack + i * 4);
	if (what == MV_RUNNING)
	{
		running = a[0];
		running_pid = a[1];
		return true;
	}
	if (what == MV_LAYERS)
	{
		*ret = all(a[0], a[1], (int)a[2], a[3]);
		return true;
	}
	s = find(a[0]);
	if (!s)
		return true;
	n = who();
	switch (what)
	{
	case MV_AIM:
		*ret = (uint32_t)s->pid[n].aim;
		s->pid[n].aim = (short)a[1];
		break;
	case MV_WALK:
		s->pid[n].walk = (short)a[1];
		break;
	case MV_OVER:
		over(s, (int)a[1], (int16_t)(a[2] >> 16), (int16_t)a[2], (int16_t)(a[3] >> 16), (int16_t)a[3]);
		break;
	case MV_HOLD:
		s->pid[n].hold = a[1] != 0;
		if (a[2])
			s->shell = n;
		if (!a[1])
		{
			s->pid[n].walk = NONE;
			if (s->stray_used && s->stray.pid == n)
			{
				clear(&s->stray, 0, 0, s->stray.w, s->stray.h);
				s->stray_used = false;
			}
		}
		break;
	}
	return true;
}

static bool touches(const LAYER *l, int x1, int y1, int x2, int y2)
{
	return l->p && x1 < l->x + l->w && x2 >= l->x && y1 < l->y + l->h && y2 >= l->y;
}

static LAYER *stray(SCREEN *s, int n)
{
	if (!s->stray.p)
	{
		if (!set(&s->stray, s->dx, s->dy, s->dw, s->dh))
			return NULL;
		s->stray.stray = true;
	}
	s->stray.pid = n;
	s->stray_used = true;
	return &s->stray;
}

LAYER *layer_at(uint32_t base, int x1, int y1, int x2, int y2)
{
	SCREEN *s = find(base);
	int n, i, aim, mx = (x1 + x2) / 2, my = (y1 + y2) / 2;
	LAYER *some = NULL;

	if (!s || (!s->n && !s->overs && !s->stray.p && !running))
		return NULL;
	n = who();
	aim = s->pid[n].aim;
	if (aim == STRAY)
		return stray(s, n);
	/* an open menu or alert has what is drawn at its place */
	for (i = s->overs - 1; i >= 0; i--)
		if (s->over[i].pid == n && touches(&s->over[i], x1, y1, x2, y2))
			return &s->over[i];
	if (aim == NONE)
		aim = s->pid[n].walk;
	if (aim == 0)                           /* the desktop */
		return NULL;
	if (y2 < s->dy)                         /* the menu bar, if no dialog has the whole screen */
	{
		for (i = s->n - 1; i >= 0; i--)
			if (s->l[i].id >= DIALOG && s->l[i].pid == (n == s->shell ? -1 : n) && touches(&s->l[i], x1, y1, x2, y2))
				return &s->l[i];
		return NULL;
	}
	if (aim > 0)
	{
		for (i = 0; i < s->n; i++)
			if (s->l[i].id == aim && touches(&s->l[i], x1, y1, x2, y2))
				return &s->l[i];
	}
	/* its highest window there: rather one with the middle of it inside */
	for (i = s->n - 1; i >= 0; i--)
	{
		if (s->l[i].pid != (n == s->shell ? -1 : n) || !touches(&s->l[i], x1, y1, x2, y2))
			continue;
		if (touches(&s->l[i], mx, my, mx, my))
			return &s->l[i];
		if (!some)
			some = &s->l[i];
	}
	if (some)
		return some;
	return s->pid[n].hold ? stray(s, n) : NULL;
}

bool layer_screen(uint32_t addr, uint32_t *base, int *width, int *height)
{
	int i;

	for (i = 0; i < SCREENS; i++)
	{
		if (!screen[i] || addr < screen[i]->base)
			continue;
		*base = screen[i]->base;
		*width = screen[i]->dx + screen[i]->dw;
		*height = screen[i]->dy + screen[i]->dh;
		if (addr - *base < (uint32_t)(*width * *height * 4))
			return true;
	}
	return false;
}

bool layer_there(uint32_t base)
{
	return find(base) != NULL;
}

/*
 * What is below a window, blurred: a quarter of the size, each dot the mean of 7x7,
 * twice. glass() gives the dots between them.
 */
static struct
{
	uint8_t *p, *q;
	size_t size;
	int x, y, w, h;
} blur;

static void smooth(const uint8_t *from, uint8_t *to, int n, int step, int lines, int next)
{
	int i, k, c, sum;

	for (i = 0; i < lines; i++, from += next, to += next)
	{
		for (c = 0; c < 3; c++)
		{
			sum = 0;
			for (k = -3; k <= 3; k++)
				sum += from[(k < 0 ? 0 : k >= n ? n - 1 : k) * step + c];
			for (k = 0; k < n; k++)
			{
				to[k * step + c] = sum / 7;
				sum += from[(k + 4 >= n ? n - 1 : k + 4) * step + c];
				sum -= from[(k - 3 < 0 ? 0 : k - 3) * step + c];
			}
		}
	}
}

static bool blurred(const uint32_t *out, int width, int height, int x1, int y1, int x2, int y2)
{
	int x, y, w = (x2 - x1 + 3) / 4 + 1, h = (y2 - y1 + 3) / 4 + 1, i;
	size_t n = (size_t)w * h * 3;
	uint8_t *d;

	if (n > blur.size)
	{
		free(blur.p);
		free(blur.q);
		blur.p = malloc(n);
		blur.q = malloc(n);
		blur.size = blur.p && blur.q ? n : 0;
		if (!blur.size)
			return false;
	}
	blur.x = x1;
	blur.y = y1;
	blur.w = w;
	blur.h = h;
	d = blur.p;
	for (y = 0; y < h; y++)
	{
		for (x = 0; x < w; x++, d += 3)
		{
			int px = x1 + x * 4, py = y1 + y * 4, k;
			uint32_t rb = 0, g = 0, v;

			/* all 16 dots: with some of them only, a pattern would be one colour */
			if (px > width - 4)
				px = width - 4;
			if (py > height - 4)
				py = height - 4;
			for (k = 0; k < 16; k++)
			{
				v = out[(size_t)(py + (k >> 2)) * width + px + (k & 3)];
				rb += v & 0xff00ff;
				g += v >> 8 & 0xff;
			}
			d[0] = rb >> 20;
			d[1] = g >> 4;
			d[2] = rb >> 4 & 0xff;
		}
	}
	for (i = 0; i < 2; i++)
	{
		smooth(blur.p, blur.q, w, 3, h, w * 3);
		smooth(blur.q, blur.p, h, w * 3, w, 3);
	}
	return true;
}

static uint32_t blur_at(int x, int y)
{
	int fx = (x - blur.x) & 3, fy = (y - blur.y) & 3, c;
	const uint8_t *a = blur.p + ((size_t)((y - blur.y) >> 2) * blur.w + ((x - blur.x) >> 2)) * 3;
	const uint8_t *b = a + blur.w * 3;
	uint32_t v = 0;

	for (c = 0; c < 3; c++)
		v = v << 8 | ((a[c] * (4 - fx) + a[c + 3] * fx) * (4 - fy) + (b[c] * (4 - fx) + b[c + 3] * fx) * fy) / 16;
	return v;
}

static inline uint32_t mix(uint32_t below, uint32_t above, int part)
{
	uint32_t rb = ((below & 0xff00ff) * (256 - part) + (above & 0xff00ff) * part) >> 8 & 0xff00ff;
	uint32_t g = ((below & 0x00ff00) * (256 - part) + (above & 0x00ff00) * part) >> 8 & 0x00ff00;

	return rb | g;
}

/* the part of a window that one sees through */
static void glass(const LAYER *l, uint32_t *out, int width, int height, int x1, int y1, int x2, int y2)
{
	int x, y, part = l->opaque * 256 / 100;
	bool soft = l->flags & GLASS_BLUR && x2 - x1 >= 8 && y2 - y1 >= 8 && blurred(out, width, height, x1, y1, x2, y2);
	const uint8_t *p;
	uint32_t *d, v;

	for (y = y1; y < y2; y++)
	{
		p = layer_pixel(l, x1, y);
		d = out + (size_t)y * width + x1;
		for (x = x1; x < x2; x++, p += 4, d++)
		{
			if (p[0] == L_CLEAR)
				continue;
			if (p[0] == L_INVERT)
			{
				*d ^= 0x00ffffff;
				continue;
			}
			v = (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
			/* (a program may have the colour from vq_color(), which rounds) */
			if (l->flags & GLASS_ALL || (abs(p[1] - l->key[0]) < 3 && abs(p[2] - l->key[1]) < 3
			                             && abs(p[3] - l->key[2]) < 3))
				v = mix(soft ? blur_at(x, y) : *d, v, part);
			*d = 0xff000000u | v;
		}
	}
}

static void one(const SCREEN *s, const LAYER *l, uint32_t *out, int width, int height, bool all_of_it)
{
	int x1 = l->x, y1 = l->y, x2 = l->x + l->w, y2 = l->y + l->h, x, y;
	int gx1, gy1, gx2, gy2;
	const uint8_t *p;
	uint32_t *d;

	if (!l->p)
		return;
	if (!all_of_it && y1 < s->dy)
		y1 = s->dy;                     /* windows stay below the menu bar */
	if (x1 < 0) x1 = 0;
	if (y1 < 0) y1 = 0;
	if (x2 > width) x2 = width;
	if (y2 > height) y2 = height;
	gx1 = gx2 = x2;
	gy1 = gy2 = y2;
	if (l->opaque < 100 && l->gw > 0 && l->gh > 0 && l->id > 0 && l->id < 0x100)
	{
		gx1 = l->gx > x1 ? l->gx : x1;
		gy1 = l->gy > y1 ? l->gy : y1;
		gx2 = l->gx + l->gw < x2 ? l->gx + l->gw : x2;
		gy2 = l->gy + l->gh < y2 ? l->gy + l->gh : y2;
		if (gx1 < gx2 && gy1 < gy2)
			glass(l, out, width, height, gx1, gy1, gx2, gy2);
		else
			gy1 = gy2 = y2;
	}
	for (y = y1; y < y2; y++)
	{
		p = layer_pixel(l, x1, y);
		d = out + (size_t)y * width + x1;
		for (x = x1; x < x2; x++, p += 4, d++)
		{
			if (y >= gy1 && y < gy2 && x == gx1)
			{
				p += (gx2 - x) * 4;
				d += gx2 - x;
				x = gx2;
				if (x >= x2)
					break;
			}
			if (p[0] < L_INVERT)
				*d = 0xff000000u | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
			else if (p[0] == L_INVERT)
				*d ^= 0x00ffffff;
		}
	}
}

void layer_compose(uint32_t base, uint32_t *out, int width, int height)
{
	SCREEN *s = find(base);
	int i;

	if (!s)
		return;
	for (i = 0; i < s->n; i++)
		one(s, &s->l[i], out, width, height, s->l[i].id >= DIALOG);
	for (i = 0; i < s->overs; i++)
		one(s, &s->over[i], out, width, height, true);
	if (s->stray_used)
		one(s, &s->stray, out, width, height, true);
}

void layer_reset(void)
{
	int i;

	for (i = 0; i < SCREENS; i++)
		if (screen[i])
			all(screen[i]->base, 0, -1, 0);
	running = 0;
}
