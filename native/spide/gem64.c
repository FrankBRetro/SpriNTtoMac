/*
 * gem64.c - SpIDE's library in native programs: from lib/gem.c to the AES and the VDI of the machine
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * lib/gem.c calls gemtrap() with the arrays that it has on every computer, in this computer's order of
 * bytes and with its pointers.  Here they become a letter, see ../mail.h, and what an address points to
 * goes with it: texts, messages, object trees, pictures.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../lib/nv.h"
#include "../include/mint/osbind.h"
#include "spide64.h"

typedef struct { short next, head, tail; unsigned short type, flags, state; long spec; short x, y, w, h; } OBJECT;
typedef struct { char *text, *tmplt, *valid; short font, fontid, just, color, fontsize, thickness, txtlen, tmplen; } TEDINFO;
typedef struct { void *addr; short w, h, wdwidth, stand, nplanes, r1, r2, r3; } MFDB;
enum { LAST = 32, TEXT = 21, BOXTEXT = 22, PICTURE = 23, USERDEF = 24, BUTTON = 26, STRING = 28, FTEXT = 29, FBOXTEXT = 30, TITLE = 32 };

const MFDB *_gem_fdb[2];                /* lib/gem.c: control[7] to [10] have no room for these */

/* ---- what stays in the machine's memory: titles, a menu ------------------------------------- */

static struct keep { struct keep *next; int what, id; char *at; size_t n; } *kept;

static char *room_for(int what, int id, size_t n)
{
	struct keep *k;

	for (k = kept; k && (k->what != what || k->id != id); k = k->next)
		;
	if (!k)
	{
		if (!(k = calloc(1, sizeof(*k))))
			return NULL;
		k->what = what;
		k->id = id;
		k->next = kept;
		kept = k;
	}
	if (n > k->n)
	{
		if (k->at)
			Mfree(k->at);
		k->n = n < 200 ? 200 : n;
		if (!(k->at = Mxalloc((long)k->n, 0x23)))
			k->n = 0;
	}
	return k->at;
}

static uint32_t stays(int what, int id, const void *from, size_t n)
{
	char *to = room_for(what, id, n);

	if (!to)
		return 0;
	memcpy(to, from, n);
	return nv_addr(to);
}

/* ---- object trees --------------------------------------------------------------------------- */

static int objects(const OBJECT *t)
{
	int i;

	for (i = 0; i < 2000 && !(t[i].flags & LAST); i++)
		;
	return i + 1;
}

static size_t text_size(const char *s, int least)
{
	size_t n = s ? strlen(s) + 1 : 1;

	return (n > (size_t)least ? n : (size_t)least) + 2;
}

static bool is_ted(int type)    { type &= 255; return type == TEXT || type == BOXTEXT || type == FTEXT || type == FBOXTEXT; }
static bool is_text(int type)   { type &= 255; return type == BUTTON || type == STRING || type == TITLE; }

/* a BITBLK as the library has it: lib/desk.c */
typedef struct { void *data; short wb, hl, x, y, color; } PICTUREINFO;

static size_t picture_size(const PICTUREINFO *p)
{
	return !p->data || nv_addr(p->data) || p->wb < 0 || p->hl < 0 ? 0 : ((size_t)p->wb * (size_t)p->hl + 1) & ~(size_t)1;
}

static size_t tree_size(const OBJECT *t)
{
	int i, n = objects(t);
	size_t all = 24 * (size_t)n;

	for (i = 0; i < n; i++)
	{
		if (is_text(t[i].type) && t[i].spec)
			all += text_size((const char *)t[i].spec, 0);
		if (is_ted(t[i].type) && t[i].spec)
		{
			const TEDINFO *e = (const TEDINFO *)t[i].spec;

			all += 28 + text_size(e->text, e->txtlen) + text_size(e->tmplt, 0) + text_size(e->valid, 0);
		}
		if ((t[i].type & 255) == PICTURE && t[i].spec)
			all += 16 + picture_size((const PICTUREINFO *)t[i].spec);
	}
	return all + 8;
}

static uint32_t put_text(uint8_t **at, const char *s, int least)
{
	uint8_t *p = *at;

	strcpy((char *)p, s ? s : "");
	*at += text_size(s, least) & ~(size_t)1;
	return nv_addr(p);
}

/* the tree as the machine has it, at m */
static void tree_to(uint8_t *m, const OBJECT *t)
{
	int i, n = objects(t);
	uint8_t *o = m, *more = m + 24 * (size_t)n;

	for (i = 0; i < n; i++, o += 24)
	{
		const OBJECT *q = &t[i];
		uint32_t spec = (uint32_t)q->spec;
		int type = q->type;

		if (is_text(type) && q->spec)
			spec = put_text(&more, (const char *)q->spec, 0);
		else if (is_ted(type) && q->spec)
		{
			const TEDINFO *e = (const TEDINFO *)q->spec;
			uint8_t *d = more;

			more += 28;
			spec = nv_addr(d);
			nv_l(d, put_text(&more, e->text, e->txtlen));
			nv_l(d + 4, put_text(&more, e->tmplt, 0));
			nv_l(d + 8, put_text(&more, e->valid, 0));
			nv_w(d + 12, e->font); nv_w(d + 14, e->fontid); nv_w(d + 16, e->just); nv_w(d + 18, e->color);
			nv_w(d + 20, e->fontsize); nv_w(d + 22, e->thickness); nv_w(d + 24, e->txtlen); nv_w(d + 26, e->tmplen);
		}
		else if ((type & 255) == PICTURE && q->spec)
		{
			const PICTUREINFO *e = (const PICTUREINFO *)q->spec;
			size_t n = picture_size(e);
			uint8_t *d = more;

			more += 16 + n;
			spec = nv_addr(d);
			nv_l(d, n ? nv_addr(d + 16) : nv_addr(e->data));
			if (n)
				memcpy(d + 16, e->data, n);
			nv_w(d + 4, e->wb); nv_w(d + 6, e->hl); nv_w(d + 8, e->x); nv_w(d + 10, e->y); nv_w(d + 12, e->color);
		}
		else if ((type & 255) == USERDEF)       /* the AES cannot call us: the program draws it itself */
			type = (type & ~255) | 25, spec = 0;
		nv_w(o, q->next); nv_w(o + 2, q->head); nv_w(o + 4, q->tail); nv_w(o + 6, type); nv_w(o + 8, q->flags); nv_w(o + 10, q->state);
		nv_l(o + 12, spec);
		nv_w(o + 16, q->x); nv_w(o + 18, q->y); nv_w(o + 20, q->w); nv_w(o + 22, q->h);
	}
}

/* what the AES may have changed */
static void tree_back(OBJECT *t, const uint8_t *m)
{
	int i, n = objects(t);

	for (i = 0; i < n; i++, m += 24)
	{
		t[i].state = (unsigned short)nv_gw(m + 10);
		t[i].x = nv_gw(m + 16); t[i].y = nv_gw(m + 18); t[i].w = nv_gw(m + 20); t[i].h = nv_gw(m + 22);
		if (is_ted(t[i].type) && t[i].spec && t[i].flags & 8)
		{
			TEDINFO *e = (TEDINFO *)t[i].spec;
			const char *s = nv_ptr(nv_gl(nv_ptr(nv_gl(m + 12))));

			if (e->text && s && strcmp(e->text, s))
				strcpy(e->text, s);
		}
	}
}

/* ---- the AES -------------------------------------------------------------------------------- */

static OBJECT *menu;                    /* the one that the AES has, and its copy */
static uint8_t *menu_at;
static OBJECT *desk;                    /* the same for the tree of the background */
static uint8_t *desk_at;

enum { NONE, WORDS_IN, MESSAGE, TEXT_IN, TREE, PATH, REPLY };

static int kind_of(int op, int k)
{
	switch (op)
	{
	case 12:                        return WORDS_IN;
	case 23: case 25:               return MESSAGE;
	case 13: case 52: case 81: case 121: case 35:   return TEXT_IN;
	case 30: case 31: case 32: case 33: case 42: case 43: case 44: case 46: case 47: case 50: case 54: case 55: case 56: case 114:  return TREE;
	case 34:                        return k ? TEXT_IN : TREE;
	case 80: case 120: case 124:    return PATH;
	case 90: case 91:               return k < 2 ? PATH : TEXT_IN;
	case 125:                       return k ? TEXT_IN : NONE;
	}
	return NONE;
}

static int aes(short *c, short *global, const short *in, short *out, void **addr, void **addrout)
{
	static uint8_t *glob;
	int op = c[0], nin = c[1], nout = c[2], na = c[3], i, k;
	uint8_t *m, *pb, *ct, *i0, *o0, *a0, *data[4] = { NULL, NULL, NULL, NULL }, d[8];
	uint32_t a[4] = { 0, 0, 0, 0 };
	size_t want = 1000, bytes = 0;

	int kinds[4], answer = 0;

	(void)addrout;
	if (na > 4)
		na = 4;
	for (k = 0; k < na; k++)
		kinds[k] = kind_of(op, k);
	if (op == 121 && in[0] == 0x57 && in[1] == 20 && na > 1 && addr[1])    /* to the AES itself: it answers in the second text, which begins with its size */
		kinds[1] = REPLY;
	if (!glob && !(glob = Malloc(32)))
		return 0;
	if (op == 105 && in[1] == 14)           /* WF_NEWDESK: a tree, or none */
	{
		static int turn;                /* the AES may be drawing the last one */

		desk = na ? addr[0] : NULL;
		desk_at = desk ? (uint8_t *)room_for(0x3131, turn ^= 1, tree_size(desk)) : NULL;
		if (desk && !desk_at)
			return desk = NULL, 0;
		if (desk)
			tree_to(desk_at, desk);
		a[0] = nv_addr(desk_at);
		na = 0;
	}
	else if (op == 105 && na)               /* a title, or a list of eight words each: both stay with the window */
	{
		if (in[1] == 0x5754)            /* (what is see-through, lib/glass.c) */
		{
			uint8_t *to = (uint8_t *)room_for(in[1], in[0], 60 * 16);

			for (i = 0; to && i < in[4] * 8 && i < 480; i++)
				nv_w(to + 2 * i, ((short *)addr[0])[i]);
			a[0] = nv_addr(to);
		}
		else
			a[0] = stays(in[1], in[0], addr[0], strlen(addr[0]) + 1);
		na = 0;
	}
	else if (op == 35 && addr[0])
	{
		a[0] = stays(0x3535, 0, addr[0], strlen(addr[0]) + 1);
	}
	else if (op == 30 && in[0] && addr[0])
	{
		menu = addr[0];
		menu_at = (uint8_t *)room_for(0x3030, 0, tree_size(menu));
		if (!menu_at)
			return 0;
		tree_to(menu_at, menu);
	}
	for (k = 0; k < na; k++)
		switch (addr[k] && !a[k] ? kinds[k] : NONE)
		{
		case REPLY:     answer = *(int32_t *)addr[k]; want += (size_t)answer + 8; break;
		case WORDS_IN:  bytes = (size_t)in[1]; want += bytes; break;
		case MESSAGE:   want += 20; break;
		case TEXT_IN:   want += strlen(addr[k]) + 8; break;
		case PATH:      want += 400; break;
		case TREE:      want += addr[k] == (void *)menu || addr[k] == (void *)desk ? 0 : tree_size(addr[k]); break;
		default:        if (op == 78) want += 80;
		}
	nv_begin(want);
	for (k = 0; k < na; k++)
	{
		if (!addr[k] || a[k])
			continue;
		switch (kinds[k])
		{
		case REPLY:
			data[k] = nv_room((size_t)answer + 4);
			nv_l(data[k], (uint32_t)answer);
			break;
		case WORDS_IN:
			data[k] = nv_room(bytes + 2);
			for (i = 0; i < (int)bytes / 2; i++)
				nv_w(data[k] + 2 * i, ((const short *)addr[k])[i]);
			break;
		case MESSAGE:
			data[k] = nv_room(20);
			memset(data[k], 0, 16);
			break;
		case TEXT_IN:
			a[k] = nv_text(addr[k]);
			break;
		case PATH:
			data[k] = nv_room(400);
			memset(data[k], 0, 400);
			if (op != 80 && op != 120)
				strncpy((char *)data[k], addr[k], 399);
			break;
		case TREE:
			if (addr[k] == (void *)menu)
				a[k] = nv_addr(menu_at);
			else if (addr[k] == (void *)desk)
				a[k] = nv_addr(desk_at);
			else
				tree_to(data[k] = nv_room(tree_size(addr[k])), addr[k]);
			break;
		default:
			if (op == 78)
			{
				data[k] = nv_room(74);
				for (i = 0; i < 37; i++)
					nv_w(data[k] + 2 * i, ((const short *)addr[k])[i]);
			}
			else if (op == 125)
				data[k] = nv_room(4);
			else
				a[k] = nv_addr(addr[k]);
		}
		if (data[k])
			a[k] = nv_addr(data[k]);
	}
	m = nv_room(24 + 10 + 2 * (size_t)nin + 16 + 80 + 16 + 8);
	pb = m; ct = m + 24; a0 = m + 36; i0 = a0 + 24; o0 = i0 + 2 * nin + 8;
	for (i = 0; i < 15; i++)
		nv_w(glob + 2 * i, global[i]);
	nv_w(ct, op); nv_w(ct + 2, nin); nv_w(ct + 4, nout); nv_w(ct + 6, na); nv_w(ct + 8, 0);
	for (i = 0; i < nin; i++)
		nv_w(i0 + 2 * i, in[i]);
	if (op == 105 && a[0])
		nv_l(i0 + 4, a[0]);
	memset(o0, 0, 80);
	for (i = 0; i < 4; i++)
		nv_l(a0 + 4 * i, a[i]);
	nv_l(a0 + 16, 0);
	nv_l(pb, nv_addr(ct)); nv_l(pb + 4, nv_addr(glob)); nv_l(pb + 8, nv_addr(i0)); nv_l(pb + 12, nv_addr(o0)); nv_l(pb + 16, nv_addr(a0));
	nv_l(pb + 20, nv_addr(a0 + 16));
	nv_l(d, 200);
	nv_l(d + 4, nv_addr(pb));
	nv_send(nv_add(2, d, 8));
	for (i = 0; i < 15; i++)
		global[i] = nv_gw(glob + 2 * i);
	for (i = 0; i < nout && i < 34; i++)
		out[i] = nv_gw(o0 + 2 * i);
	for (k = 0; k < na; k++)
		switch (addr[k] ? kinds[k] : NONE)
		{
		case REPLY:
			data[k][answer - 1] = 0;
			strcpy(addr[k], (char *)data[k]);
			break;
		case MESSAGE:
			for (i = 0; i < 8; i++)
				((short *)addr[k])[i] = nv_gw(data[k] + 2 * i);
			break;
		case PATH:
			strcpy(addr[k], (char *)data[k]);
			break;
		case TREE:
			if (op != 42 && op != 43)
				tree_back(addr[k], addr[k] == (void *)menu ? menu_at : addr[k] == (void *)desk ? desk_at : data[k]);
			break;
		default:
			if (op == 125 && !k)
				*(char **)addr[0] = nv_ptr(nv_gl(data[0]));
		}
	if (op == 30 && !in[0])
		menu = NULL;
	nv_done();
	return out[0];
}

/*
 * While the first thread waits for something to happen no other one can call the system.  So with threads it
 * only waits for a moment, and then again: see tos64.c.
 */
static int multi(short *c, short *global, short *in, short *out, void **addr, void **ao)
{
	short had[16], *msg = addr[0];
	long ms = (unsigned short)in[14] | (long)in[15] << 16, done = 0;

	if (!_nv_others())
		return aes(c, global, in, out, addr, ao);
	memcpy(had, in, sizeof(had));
	for (;;)
	{
		long now = had[0] & 32 && ms - done < 8 ? ms - done : 8;

		if (had[0] & 16 && _nv_message(msg))
		{
			short state[5] = { 79, 0, 5, 0, 0 };

			aes(state, global, in, out, addr, ao);          /* where the mouse is */
			out[5] = out[6] = 0;
			return out[0] = 16;
		}
		in[0] = had[0] | 32;
		in[14] = (short)now;
		in[15] = 0;
		aes(c, global, in, out, addr, ao);
		if (out[0] & ~32 || (had[0] & 32 && (done += now) >= ms))
			break;
		if (!_nv_others())              /* the last one has ended, and we have read what it said */
		{
			in[0] = had[0];
			in[14] = (short)(ms - done);
			in[15] = (short)((ms - done) >> 16);
			aes(c, global, in, out, addr, ao);
			break;
		}
		_nv_let_others();
	}
	if (!(had[0] & 32))
		out[0] &= ~32;
	memcpy(in, had, sizeof(had));
	return out[0];
}

/* ---- the VDI -------------------------------------------------------------------------------- */

/* nothing comes back from these, or only what was asked for: they wait for the next call that has an answer */
static bool only_sets(int op, int sub)
{
	switch (op)
	{
	case 4: case 6: case 7: case 8: case 9: case 10: case 14: case 15: case 17: case 18: case 20: case 22: case 23: case 24: case 25: case 32:
	case 39: case 104: case 106: case 108: case 112: case 113: case 114: case 122: case 123: case 129: case 16: case 19:
		return true;
	case 11:
		return sub < 20;
	}
	return false;
}

static size_t size_of(const MFDB *f)
{
	return (size_t)f->wdwidth * 2 * (size_t)f->h * (size_t)f->nplanes;
}

/* the block f as the machine has it; what it points to is copied if it is ours */
static uint32_t fdb(const MFDB *f, bool with, uint8_t **data)
{
	uint8_t *b = nv_room(20);
	uint32_t a = f->addr ? nv_addr(f->addr) : 0;

	*data = NULL;
	if (f->addr && !a)
	{
		*data = nv_room(size_of(f));
		if (with)
			memcpy(*data, f->addr, size_of(f));
		a = nv_addr(*data);
	}
	nv_l(b, a); nv_w(b + 4, f->w); nv_w(b + 6, f->h); nv_w(b + 8, f->wdwidth); nv_w(b + 10, f->stand); nv_w(b + 12, f->nplanes);
	nv_w(b + 14, 0); nv_w(b + 16, 0); nv_w(b + 18, 0);
	return nv_addr(b);
}

static int vdi(short *c, const short *in, const short *pts, short *out, short *ptsout)
{
	int op = c[0], np = c[1], ni = c[3], i, n;
	const MFDB *f = _gem_fdb[0], *t = _gem_fdb[1];
	bool raster = op == 109 || op == 121 || op == 110, sets = only_sets(op, c[5]) || (op == 5 && c[5] == 0x5348 && ni);
	uint8_t *m, *pb, *ct, *i0, *p0, *i1, *p1, d[8], *from = NULL, *to = NULL;
	uint32_t a[2] = { 0, 0 };
	size_t want = 1200 + 4 * (size_t)np + 2 * (size_t)ni;
	static const MFDB screen;
	MFDB part;
	short pt[8];

	if (raster)
	{
		f = f ? f : &screen;
		t = t ? t : &screen;
		if (f->addr && !nv_addr(f->addr) && size_of(f) > 400000)
		{
			/* more than a letter holds: one part of its lines after the other */
			size_t line = (size_t)f->wdwidth * 2 * (size_t)(op == 110 || f->stand ? 1 : f->nplanes);
			int y, rows = (int)(300000 / (line ? line : 1));

			if (op == 109 && f->nplanes > 8 && !t->addr && rows > 0)
			{
				memcpy(pt, pts, sizeof(pt));
				for (y = pts[1]; y <= pts[3]; y += rows)
				{
					n = pts[3] - y + 1 < rows ? pts[3] - y + 1 : rows;
					part = *f;
					part.addr = (char *)f->addr + (size_t)y * (size_t)f->wdwidth * 2 * (size_t)f->nplanes;
					part.h = (short)n;
					pt[1] = 0;
					pt[3] = (short)(n - 1);
					pt[5] = (short)(pts[5] + y - pts[1]);
					pt[7] = (short)(pt[5] + n - 1);
					_gem_fdb[0] = &part;
					vdi(c, in, pt, out, ptsout);
				}
				_gem_fdb[0] = f;
				return c[6];
			}
		}
		want += 60 + (f->addr && !nv_addr(f->addr) ? size_of(f) : 0) + (t->addr && !nv_addr(t->addr) ? size_of(t) : 0);
		sets = !t->addr || nv_addr(t->addr);
	}
	nv_begin(want);
	if (raster)
	{
		a[0] = fdb(f, true, &from);
		a[1] = f == t || (f->addr && f->addr == t->addr) ? 0 : fdb(t, true, &to);
		if (!a[1])                      /* the same place */
		{
			uint8_t *b = nv_room(20);

			memcpy(b, nv_ptr(a[0]), 20);
			nv_w(b + 10, t->stand);
			a[1] = nv_addr(b);
			to = from;
		}
	}
	m = nv_room(20 + 30 + 2 + 4 * (size_t)np + 2 * (size_t)ni + (sets ? 64 : 944));
	pb = m; ct = m + 20; i0 = ct + 30; p0 = i0 + 2 * ni; i1 = p0 + 4 * np; p1 = i1 + (sets ? 32 : 800);
	memset(ct, 0, 30);
	nv_w(ct, op); nv_w(ct + 2, np); nv_w(ct + 6, ni); nv_w(ct + 10, c[5]); nv_w(ct + 12, c[6]);
	if (raster)
		nv_l(ct + 14, a[0]), nv_l(ct + 18, a[1]);
	for (i = 0; i < ni; i++)
		nv_w(i0 + 2 * i, in[i]);
	for (i = 0; i < 2 * np; i++)
		nv_w(p0 + 2 * i, pts[i]);
	nv_l(pb, nv_addr(ct)); nv_l(pb + 4, nv_addr(i0)); nv_l(pb + 8, nv_addr(p0)); nv_l(pb + 12, nv_addr(i1)); nv_l(pb + 16, nv_addr(p1));
	nv_l(d, 115);
	nv_l(d + 4, nv_addr(pb));
	if (sets)
	{
		nv_add(2, d, 8);
		for (i = 0; i < ni && i < 4; i++)
			out[i] = in[i];
		if (op == 5)
			out[0] = 1;
		c[2] = 0;
		c[4] = 1;
	}
	else
	{
		memset(i1, 0, 940);
		for (i = 0; i < 5; i++)         /* a call that does not know its number leaves what was there */
			nv_w(i1 + 2 * i, out[i]);
		nv_send(nv_add(2, d, 8));
		c[2] = nv_gw(ct + 4);
		c[4] = nv_gw(ct + 8);
		c[6] = nv_gw(ct + 12);
		n = op == 102 && c[5] == 1 ? 272 : c[4] > 132 || op == 130 ? 132 : c[4] < 5 ? 5 : c[4];
		for (i = 0; i < n; i++)
			out[i] = nv_gw(i1 + 2 * i);
		n = c[2] > 12 ? 12 : c[2] < 5 ? 5 : c[2];
		for (i = 0; i < 2 * n; i++)
			ptsout[i] = nv_gw(p1 + 2 * i);
		if (raster && to)
			memcpy(t->addr, to, size_of(t));
	}
	nv_done();
	return c[6];
}

/* v_opnbm(): the MFDB goes along, and comes back with the address of a bitmap that the VDI has made */
static int bitmap(short *c, const short *in, short *out, short *ptsout)
{
	MFDB *f = (MFDB *)_gem_fdb[0];
	uint8_t *m, *pb, *ct, *i0, *i1, *p1, *b, d[8];
	uint32_t a = f->addr ? nv_addr(f->addr) : 0;
	int i;

	nv_begin(1200);
	m = nv_room(1100);
	memset(m, 0, 1100);
	pb = m; ct = m + 20; b = ct + 30; i0 = b + 20; i1 = i0 + 60; p1 = i1 + 800;
	nv_l(b, a); nv_w(b + 4, f->w); nv_w(b + 6, f->h); nv_w(b + 8, f->wdwidth); nv_w(b + 10, f->stand); nv_w(b + 12, f->nplanes);
	nv_w(ct, 100); nv_w(ct + 6, c[3]); nv_w(ct + 10, 1); nv_w(ct + 12, c[6]);
	nv_l(ct + 14, nv_addr(b));
	for (i = 0; i < c[3]; i++)
		nv_w(i0 + 2 * i, in[i]);
	nv_l(pb, nv_addr(ct)); nv_l(pb + 4, nv_addr(i0)); nv_l(pb + 8, nv_addr(p1)); nv_l(pb + 12, nv_addr(i1)); nv_l(pb + 16, nv_addr(p1));
	nv_l(d, 115);
	nv_l(d + 4, nv_addr(pb));
	nv_send(nv_add(2, d, 8));
	c[6] = nv_gw(ct + 12);
	for (i = 0; i < 45; i++)
		out[i] = nv_gw(i1 + 2 * i);
	for (i = 0; i < 12; i++)
		ptsout[i] = nv_gw(p1 + 2 * i);
	if (c[6])
	{
		f->addr = nv_ptr(nv_gl(b));
		f->w = nv_gw(b + 4); f->h = nv_gw(b + 6); f->wdwidth = nv_gw(b + 8); f->stand = nv_gw(b + 10); f->nplanes = nv_gw(b + 12);
		if (!a && f->addr)
			nv_writable(f->addr, size_of(f), 1);
	}
	nv_done();
	return c[6];
}

int gemtrap(void *block, int which)
{
	void **p = block;
	int r;

#ifdef SPIDE_TRACE
	dprintf(2, "%s %d n %d,%d\n", which == 200 ? "aes" : "vdi", ((short *)p[0])[0], ((short *)p[0])[1], ((short *)p[0])[3]);
#endif

	if (which != 200 && ((short *)p[0])[0] == 100 && ((short *)p[0])[5] == 1)
		return bitmap(p[0], p[1], p[3], p[4]);
	if (which != 200)
		return vdi(p[0], p[1], p[2], p[3], p[4]);
	r = ((short *)p[0])[0] == 25 ? multi(p[0], p[1], p[2], p[3], p[4], p[5]) : aes(p[0], p[1], p[2], p[3], p[4], p[5]);
	return r;
}

/* what somebody draws that asks for the time only is not waited for: see nv_flush() */
int vq_gdos(void)                       { return nv_call(2, "ll", -2, 0) != -2; }
long vq_vgdos(void)                     { return nv_call(2, "ll", -2, 0); }

/* pieces of memory that the machine reads later: a picture's text for shapes.c */
uint32_t _gem_copy(const void *p, long n)
{
	static struct { const void *p; long n; uint32_t at; } had[64];
	static int next;
	uint8_t *to;
	int i;

	if (nv_addr(p))
		return nv_addr(p);
	for (i = 0; i < 64; i++)
		if (had[i].p == p && had[i].n == n && !memcmp(nv_ptr(had[i].at), p, (size_t)n))
			return had[i].at;
	if (had[next].at)
	{
		nv_flush();
		Mfree(nv_ptr(had[next].at));
	}
	had[next].at = 0;
	if (!(to = Malloc(n + 1)))
		return 0;
	memcpy(to, p, (size_t)n);
	to[n] = 0;
	had[next].p = p;
	had[next].n = n;
	had[next].at = nv_addr(to);
	next = (next + 1) & 63;
	return nv_addr(to);
}
