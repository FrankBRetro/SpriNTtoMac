/*
 * aes.c - native programs: the AES
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 */
#include <stdlib.h>
#include <string.h>
#include "nv.h"
#include "../include/gem.h"
#include "../include/mint/osbind.h"

short aes_global[15];

/* one call: what it gets and what it gives back, as this computer has them */
struct aes { short in[16], out[16]; const void *tree; uint32_t addr[4]; uint32_t addrout; };

/* between nv_begin() and nv_done() */
static short aes(struct aes *a, int op, int nin, int nout, int naddr, int naddrout)
{
	static uint8_t *global;
	uint8_t *m = nv_room(160), *pb = m, *c = m + 24, *in = m + 34, *out = m + 66, *ad = m + 100, d[8];
	int i;

	if (!global)
		global = (uint8_t *)Malloc(32);
	if (!global)
		return 0;
	for (i = 0; i < 15; i++)
		nv_w(global + 2 * i, aes_global[i]);
	nv_w(c, op); nv_w(c + 2, nin); nv_w(c + 4, nout); nv_w(c + 6, naddr); nv_w(c + 8, naddrout);
	for (i = 0; i < nin; i++)
		nv_w(in + 2 * i, a->in[i]);
	memset(out, 0, 32);
	for (i = 0; i < naddr; i++)
		nv_l(ad + 4 * i, a->addr[i]);
	nv_l(ad + 16, 0);
	nv_l(pb, nv_addr(c)); nv_l(pb + 4, nv_addr(global)); nv_l(pb + 8, nv_addr(in));
	nv_l(pb + 12, nv_addr(out)); nv_l(pb + 16, nv_addr(ad)); nv_l(pb + 20, nv_addr(ad + 16));
	nv_l(d, 200);
	nv_l(d + 4, nv_addr(pb));
	nv_send(nv_add(2, d, 8));
	for (i = 0; i < 15; i++)
		aes_global[i] = nv_gw(global + 2 * i);
	for (i = 0; i < nout; i++)
		a->out[i] = nv_gw(out + 2 * i);
	a->addrout = nv_gl(ad + 16);
	return a->out[0];
}

/* words only */
static short words(struct aes *a, int op, int nin, int nout)
{
	short r;

	nv_begin(0);
	r = aes(a, op, nin, nout, 0, 0);
	nv_done();
	return r;
}

/* with one address */
static short tree(struct aes *a, int op, int nin, int nout, const void *t)
{
	short r;

	nv_begin(0);
	a->addr[0] = nv_addr(t);
	r = a->addr[0] ? aes(a, op, nin, nout, 1, 0) : 0;
	nv_done();
	return r;
}

static void four(const struct aes *a, short *x, short *y, short *w, short *h)
{
	if (x) *x = a->out[1];
	if (y) *y = a->out[2];
	if (w) *w = a->out[3];
	if (h) *h = a->out[4];
}

int32_t ob_get(const OBJECT *t, int i, int f)
{
	const uint8_t *p = t[i].raw + f;

	return f == OB_SPEC ? (int32_t)nv_gl(p) : nv_gw(p);
}

void ob_set(OBJECT *t, int i, int f, int32_t v)
{
	if (f == OB_SPEC)
		nv_l(t[i].raw + f, (uint32_t)v);
	else
		nv_w(t[i].raw + f, v);
}

short appl_init(void)                   { struct aes a; short r = words(&a, 10, 0, 1); return aes_global[0] ? r : -1; }
short appl_exit(void)                   { struct aes a; return words(&a, 19, 0, 1); }

short appl_write(short id, short n, const void *msg)
{
	struct aes a = { .in = { id, n } };
	const short *m = msg;
	uint8_t *b;
	short r;
	int i;

	nv_begin((size_t)n + 8);
	b = nv_room((size_t)n + 2);
	for (i = 0; i < n / 2; i++)
		nv_w(b + 2 * i, m[i]);
	a.addr[0] = nv_addr(b);
	r = aes(&a, 12, 2, 1, 1, 0);
	nv_done();
	return r;
}

/* with one text */
static short text(struct aes *a, int op, int nin, const char *s)
{
	short r;

	nv_begin(strlen(s) + 8);
	a->addr[0] = nv_text(s);
	r = aes(a, op, nin, 1, 1, 0);
	nv_done();
	return r;
}

short appl_find(const char *name)
{
	struct aes a;
	char s[9];

	snprintf(s, sizeof(s), "%-8.8s", name);
	return text(&a, 13, 0, s);
}

short appl_getinfo(short type, short *w, short *x, short *y, short *z)
{
	struct aes a = { .in = { type } };
	short r = words(&a, 130, 1, 5);

	four(&a, w, x, y, z);
	return r;
}

/* ---- events ---------------------------------------------------------------- */

short evnt_keybd(void)                  { struct aes a; return words(&a, 20, 0, 1); }
short evnt_timer(unsigned long ms)      { struct aes a = { .in = { (short)ms, (short)(ms >> 16) } }; return words(&a, 24, 2, 1); }

short evnt_button(short clicks, short mask, short state, short *x, short *y, short *b, short *k)
{
	struct aes a = { .in = { clicks, mask, state } };
	short r = words(&a, 21, 3, 5);

	four(&a, x, y, b, k);
	return r;
}

short evnt_mesag(short msg[8])
{
	struct aes a;
	uint8_t *b;
	short r;
	int i;

	nv_begin(32);
	b = nv_room(16);
	a.addr[0] = nv_addr(b);
	r = aes(&a, 23, 0, 1, 1, 0);
	for (i = 0; i < 8; i++)
		msg[i] = nv_gw(b + 2 * i);
	nv_done();
	return r;
}

short evnt_multi(short type, short clicks, short mask, short state,
                 short m1, short m1x, short m1y, short m1w, short m1h,
                 short m2, short m2x, short m2y, short m2w, short m2h,
                 short msg[8], unsigned long ms,
                 short *x, short *y, short *button, short *keys, short *key, short *times)
{
	struct aes a = { .in = { type, clicks, mask, state, m1, m1x, m1y, m1w, m1h, m2, m2x, m2y, m2w, m2h,
	                         (short)ms, (short)(ms >> 16) } };
	uint8_t *b;
	short r;
	int i;

	nv_begin(32);
	b = nv_room(16);
	a.addr[0] = nv_addr(b);
	r = aes(&a, 25, 16, 7, 1, 0);
	if (msg && r & MU_MESAG)
		for (i = 0; i < 8; i++)
			msg[i] = nv_gw(b + 2 * i);
	nv_done();
	four(&a, x, y, button, keys);
	if (key) *key = a.out[5];
	if (times) *times = a.out[6];
	return r;
}

/* ---- menus, objects, forms -------------------------------------------------- */

short menu_bar(OBJECT *t, short show)                   { struct aes a = { .in = { show } }; return tree(&a, 30, 1, 1, t); }
short menu_icheck(OBJECT *t, short i, short on)         { struct aes a = { .in = { i, on } }; return tree(&a, 31, 2, 1, t); }
short menu_ienable(OBJECT *t, short i, short on)        { struct aes a = { .in = { i, on } }; return tree(&a, 32, 2, 1, t); }
short menu_tnormal(OBJECT *t, short i, short on)        { struct aes a = { .in = { i, on } }; return tree(&a, 33, 2, 1, t); }

/* the AES keeps the address of these: so they get a place that stays */
static uint32_t keep(char **place, const char *s, size_t most)
{
	if (!*place)
		*place = (char *)Malloc((long)most);
	if (!*place)
		return 0;
	snprintf(*place, most, "%s", s);
	return nv_addr(*place);
}

short menu_register(short id, const char *name)
{
	static char *place;
	struct aes a = { .in = { id } };
	short r;

	nv_begin(0);
	a.addr[0] = keep(&place, name, 64);
	r = aes(&a, 35, 1, 1, 1, 0);
	nv_done();
	return r;
}

short objc_draw(OBJECT *t, short s, short d, short x, short y, short w, short h)
{ struct aes a = { .in = { s, d, x, y, w, h } }; return tree(&a, 42, 6, 1, t); }
short objc_find(OBJECT *t, short s, short d, short x, short y)
{ struct aes a = { .in = { s, d, x, y } }; return tree(&a, 43, 4, 1, t); }
short objc_offset(OBJECT *t, short o, short *x, short *y)
{ struct aes a = { .in = { o } }; short r = tree(&a, 44, 1, 3, t); four(&a, x, y, NULL, NULL); return r; }
short objc_change(OBJECT *t, short o, short z, short x, short y, short w, short h, short s, short r)
{ struct aes a = { .in = { o, z, x, y, w, h, s, r } }; return tree(&a, 47, 8, 1, t); }
short form_do(OBJECT *t, short e)                       { struct aes a = { .in = { e } }; return tree(&a, 50, 1, 1, t); }
short form_dial(short f, short x, short y, short w, short h, short bx, short by, short bw, short bh)
{ struct aes a = { .in = { f, x, y, w, h, bx, by, bw, bh } }; return words(&a, 51, 9, 1); }
short form_alert(short b, const char *s)                { struct aes a = { .in = { b } }; return text(&a, 52, 1, s); }
short form_center(OBJECT *t, short *x, short *y, short *w, short *h)
{ struct aes a; short r = tree(&a, 54, 0, 5, t); four(&a, x, y, w, h); return r; }

/* ---- mouse, file selector --------------------------------------------------- */

short graf_handle(short *cw, short *ch, short *bw, short *bh)
{ struct aes a; short r = words(&a, 77, 0, 5); four(&a, cw, ch, bw, bh); return r; }
short graf_mkstate(short *x, short *y, short *b, short *k)
{ struct aes a; short r = words(&a, 79, 0, 5); four(&a, x, y, b, k); return r; }
short graf_dragbox(short w, short h, short x, short y, short bx, short by, short bw, short bh, short *ex, short *ey)
{ struct aes a = { .in = { w, h, x, y, bx, by, bw, bh } }; short r = words(&a, 71, 8, 3); four(&a, ex, ey, NULL, NULL); return r; }
short graf_rubbox(short x, short y, short mw, short mh, short *w, short *h)
{ struct aes a = { .in = { x, y, mw, mh } }; short r = words(&a, 70, 4, 3); four(&a, w, h, NULL, NULL); return r; }

short graf_mouse(short n, const void *form)             /* form: 37 words */
{
	struct aes a = { .in = { n }, .addr = { 0 } };
	const short *f = form;
	uint8_t *b;
	short r;
	int i;

	nv_begin(80);
	if (f)
	{
		b = nv_room(74);
		for (i = 0; i < 37; i++)
			nv_w(b + 2 * i, f[i]);
		a.addr[0] = nv_addr(b);
	}
	r = aes(&a, 78, 1, 1, 1, 0);
	nv_done();
	return r;
}

short fsel_exinput(char *path, char *file, short *button, const char *title)
{
	struct aes a = { .out = { 0 } };
	char *p, *f;
	short r;

	nv_begin(1100 + strlen(title));
	p = nv_room(512);
	f = nv_room(512);
	snprintf(p, 512, "%s", path);
	snprintf(f, 512, "%s", file);
	a.addr[0] = nv_addr(p);
	a.addr[1] = nv_addr(f);
	a.addr[2] = nv_text(title);
	r = aes(&a, 91, 0, 2, 3, 0);
	snprintf(path, 256, "%.255s", p);
	snprintf(file, 256, "%.255s", f);
	nv_done();
	*button = a.out[1];
	return r;
}

/* ---- windows ----------------------------------------------------------------- */

#define WINDOWS 256
static struct { char *name, *info; } own[WINDOWS];

short wind_create(short k, short x, short y, short w, short h)
{ struct aes a = { .in = { k, x, y, w, h } }; return words(&a, 100, 5, 1); }
short wind_open(short i, short x, short y, short w, short h)
{ struct aes a = { .in = { i, x, y, w, h } }; return words(&a, 101, 5, 1); }
short wind_close(short i)                               { struct aes a = { .in = { i } }; return words(&a, 102, 1, 1); }
short wind_delete(short i)                              { struct aes a = { .in = { i } }; return words(&a, 103, 1, 1); }
short wind_get(short i, short f, short *x, short *y, short *w, short *h)
{ struct aes a = { .in = { i, f } }; short r = words(&a, 104, 2, 5); four(&a, x, y, w, h); return r; }
short wind_set(short i, short f, short x, short y, short w, short h)
{ struct aes a = { .in = { i, f, x, y, w, h } }; return words(&a, 105, 6, 1); }
short wind_get_grect(short i, short f, GRECT *r)        { return wind_get(i, f, &r->g_x, &r->g_y, &r->g_w, &r->g_h); }
short wind_set_grect(short i, short f, const GRECT *r)  { return wind_set(i, f, r->g_x, r->g_y, r->g_w, r->g_h); }
short wind_find(short x, short y)                       { struct aes a = { .in = { x, y } }; return words(&a, 106, 2, 1); }
short wind_update(short u)                              { struct aes a = { .in = { u } }; return words(&a, 107, 1, 1); }
short wind_calc(short t, short k, short x, short y, short w, short h, short *ox, short *oy, short *ow, short *oh)
{ struct aes a = { .in = { t, k, x, y, w, h } }; short r = words(&a, 108, 6, 5); four(&a, ox, oy, ow, oh); return r; }

short wind_set_str(short i, short f, const char *s)
{
	struct aes a = { .in = { i, f } };
	uint32_t at;
	short r;

	nv_begin(0);
	at = keep(f == WF_INFO ? &own[i & (WINDOWS - 1)].info : &own[i & (WINDOWS - 1)].name, s, 256);
	a.in[2] = (short)(at >> 16);
	a.in[3] = (short)at;
	r = at ? aes(&a, 105, 6, 1, 0, 0) : 0;
	nv_done();
	return r;
}

short rc_intersect(const GRECT *a, GRECT *b)
{
	short x = a->g_x > b->g_x ? a->g_x : b->g_x, y = a->g_y > b->g_y ? a->g_y : b->g_y;
	int r = a->g_x + a->g_w, t = a->g_y + a->g_h;

	if (b->g_x + b->g_w < r) r = b->g_x + b->g_w;
	if (b->g_y + b->g_h < t) t = b->g_y + b->g_h;
	b->g_x = x; b->g_y = y; b->g_w = (short)(r - x); b->g_h = (short)(t - y);
	return r > x && t > y;
}

/* ---- resources and the rest --------------------------------------------------- */

short rsrc_load(const char *name)                       { struct aes a; return text(&a, 110, 0, name); }
short rsrc_free(void)                                   { struct aes a; return words(&a, 111, 0, 1); }

short rsrc_gaddr(short t, short i, void *to)
{
	struct aes a = { .in = { t, i } };
	short r;

	nv_begin(0);
	r = aes(&a, 112, 2, 1, 0, 1);
	nv_done();
	*(void **)to = nv_ptr(a.addrout);
	/* the trees are the program's own: it may change them (where the resource is, and how long, tells the AES) */
	if (r && aes_global[7] | aes_global[8])
		nv_writable(nv_ptr((uint32_t)aes_global[7] << 16 | (uint16_t)aes_global[8]), (uint16_t)aes_global[9], 1);
	return r;
}

short shel_write(short doex, short gem, short cr, const char *name, const char *tail)
{
	struct aes a = { .in = { doex, gem, cr } };
	short r;

	nv_begin((name ? strlen(name) : 0) + (tail ? strlen(tail) : 0) + 16);
	a.addr[0] = nv_text(name);
	a.addr[1] = nv_text(tail);
	r = aes(&a, 121, 3, 1, 2, 0);
	nv_done();
	return r;
}

short scrp_read(char *path)
{
	struct aes a;
	char *b;
	short r;

	nv_begin(520);
	b = nv_room(512);
	*b = 0;
	a.addr[0] = nv_addr(b);
	r = aes(&a, 80, 0, 1, 1, 0);
	snprintf(path, 256, "%.255s", b);
	nv_done();
	return r;
}
