/*
 * vdi.c - native programs: the VDI
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * What only draws or sets something is not sent at once: it goes with the next call that has
 * a result, as most AES calls do, so a picture of a hundred lines is one letter.
 */
#include <string.h>
#include "nv.h"
#include "../include/gem.h"
#include "../include/mint/osbind.h"

struct vdi { short pts[256], ints[1024]; short c[15]; };

/*
 * xy: n points; in: words.  out NULL: it waits.  more: what belongs into contrl[7] to [10].
 * In ->c[2] and [4] is how many came back.
 */
static void vdi(struct vdi *out, short h, int op, int sub, const short *xy, int n, const short *in, int nin,
                const uint32_t *more)
{
	size_t ps = out ? 256 : 64, is = out ? 1024 : 64;
	uint8_t *m, *pb, *c, *i0, *p0, *i1, *p1, d[8];
	int i;

	nv_begin(80 + 4 * (size_t)n + 2 * (size_t)nin + ps + is);
	m = nv_room(20 + 30 + 4 * (size_t)n + 2 * (size_t)nin + ps + is);
	pb = m; c = m + 20; i0 = c + 30; p0 = i0 + 2 * nin; i1 = p0 + 4 * n; p1 = i1 + is;
	memset(c, 0, 30);
	nv_w(c, op); nv_w(c + 2, n); nv_w(c + 6, nin); nv_w(c + 10, sub); nv_w(c + 12, h);
	for (i = 0; more && i < 2; i++)
		nv_l(c + 14 + 4 * i, more[i]);
	for (i = 0; i < nin; i++)
		nv_w(i0 + 2 * i, in[i]);
	for (i = 0; i < 2 * n; i++)
		nv_w(p0 + 2 * i, xy[i]);
	nv_l(pb, nv_addr(c)); nv_l(pb + 4, nv_addr(i0)); nv_l(pb + 8, nv_addr(p0)); nv_l(pb + 12, nv_addr(i1)); nv_l(pb + 16, nv_addr(p1));
	nv_l(d, 115);
	nv_l(d + 4, nv_addr(pb));
	if (out)
	{
		memset(i1, 0, is + ps);
		nv_send(nv_add(2, d, 8));
		for (i = 0; i < 15; i++)
			out->c[i] = nv_gw(c + 2 * i);
		for (i = 0; i < 128; i++)
			out->pts[i] = nv_gw(p1 + 2 * i);
		for (i = 0; i < 512; i++)
			out->ints[i] = nv_gw(i1 + 2 * i);
	}
	else
		nv_add(2, d, 8);
	nv_done();
}

static void set(short h, int op, short v)               { vdi(NULL, h, op, 0, NULL, 0, &v, 1, NULL); }

void v_opnvwk(short in[11], short *handle, short out[57])
{
	struct vdi o;

	vdi(&o, *handle, 100, 0, NULL, 0, in, 11, NULL);
	*handle = o.c[6];
	memcpy(out, o.ints, 90);
	memcpy(out + 45, o.pts, 24);
}

void v_clsvwk(short h)                                  { struct vdi o; vdi(&o, h, 101, 0, NULL, 0, NULL, 0, NULL); }

void vq_extnd(short h, short flag, short out[57])
{
	struct vdi o;

	vdi(&o, h, 102, 0, NULL, 0, &flag, 1, NULL);
	memcpy(out, o.ints, 90);
	memcpy(out + 45, o.pts, 24);
}

void vs_clip(short h, short on, const short xy[4])      { vdi(NULL, h, 129, 0, xy, 2, &on, 1, NULL); }
short vswr_mode(short h, short m)                       { set(h, 32, m); return m; }

void vs_color(short h, short i, const short rgb[3])
{
	short in[4] = { i, rgb[0], rgb[1], rgb[2] };

	vdi(NULL, h, 14, 0, NULL, 0, in, 4, NULL);
}

short vq_color(short h, short i, short flag, short rgb[3])
{
	short in[2] = { i, flag };
	struct vdi o;

	vdi(&o, h, 26, 0, NULL, 0, in, 2, NULL);
	memcpy(rgb, o.ints + 1, 6);
	return o.ints[0];
}

/* lines and areas with more points than a letter should have are the program's to divide */
void v_pline(short h, short n, const short *xy)         { vdi(NULL, h, 6, 0, xy, n, NULL, 0, NULL); }
void v_fillarea(short h, short n, const short *xy)      { vdi(NULL, h, 9, 0, xy, n, NULL, 0, NULL); }
void v_bar(short h, const short xy[4])                  { vdi(NULL, h, 11, 1, xy, 2, NULL, 0, NULL); }
void vr_recfl(short h, const short xy[4])               { vdi(NULL, h, 114, 0, xy, 2, NULL, 0, NULL); }

void v_circle(short h, short x, short y, short r)
{
	short p[6] = { x, y, 0, 0, r, 0 };

	vdi(NULL, h, 11, 4, p, 3, NULL, 0, NULL);
}

void v_ellipse(short h, short x, short y, short rx, short ry)
{
	short p[4] = { x, y, rx, ry };

	vdi(NULL, h, 11, 5, p, 2, NULL, 0, NULL);
}

static int codes(const char *s, short *to, int most)
{
	int n;

	for (n = 0; s[n] && n < most; n++)
		to[n] = (unsigned char)s[n];
	return n;
}

void v_gtext(short h, short x, short y, const char *s)
{
	short in[512], p[2] = { x, y };

	vdi(NULL, h, 8, 0, p, 1, in, codes(s, in, 512), NULL);
}

void vqt_extent(short h, const char *s, short xy[8])
{
	short in[512];
	struct vdi o;

	vdi(&o, h, 116, 0, NULL, 0, in, codes(s, in, 512), NULL);
	memcpy(xy, o.pts, 16);
}

void vsl_type(short h, short v)                         { set(h, 15, v); }
void vsl_width(short h, short w)                        { short p[2] = { w, 0 }; vdi(NULL, h, 16, 0, p, 1, NULL, 0, NULL); }
void vsl_color(short h, short v)                        { set(h, 17, v); }
void vst_color(short h, short v)                        { set(h, 22, v); }
void vsf_interior(short h, short v)                     { set(h, 23, v); }
void vsf_style(short h, short v)                        { set(h, 24, v); }
void vsf_color(short h, short v)                        { set(h, 25, v); }
void vsf_perimeter(short h, short v)                    { set(h, 104, v); }
void vst_effects(short h, short v)                      { set(h, 106, v); }

static short ask(short h, int op, short v)
{
	struct vdi o;

	vdi(&o, h, op, 0, NULL, 0, &v, 1, NULL);
	return o.ints[0];
}

short vst_font(short h, short id)                       { return ask(h, 21, id); }
short vst_load_fonts(short h, short z)                  { return ask(h, 119, z); }
void vst_unload_fonts(short h, short z)                 { ask(h, 120, z); }

static void sizes(const struct vdi *o, short *cw, short *ch, short *bw, short *bh)
{
	if (cw) *cw = o->pts[0];
	if (ch) *ch = o->pts[1];
	if (bw) *bw = o->pts[2];
	if (bh) *bh = o->pts[3];
}

void vst_height(short h, short height, short *cw, short *ch, short *bw, short *bh)
{
	short p[2] = { 0, height };
	struct vdi o;

	vdi(&o, h, 12, 0, p, 1, NULL, 0, NULL);
	sizes(&o, cw, ch, bw, bh);
}

short vst_point(short h, short points, short *cw, short *ch, short *bw, short *bh)
{
	struct vdi o;

	vdi(&o, h, 107, 0, NULL, 0, &points, 1, NULL);
	sizes(&o, cw, ch, bw, bh);
	return o.ints[0];
}

void vst_alignment(short h, short hor, short ver, short *oh, short *ov)
{
	short in[2] = { hor, ver };

	vdi(NULL, h, 39, 0, NULL, 0, in, 2, NULL);
	if (oh) *oh = hor;
	if (ov) *ov = ver;
}

void v_hide_c(short h)                                  { vdi(NULL, h, 123, 0, NULL, 0, NULL, 0, NULL); }
void v_show_c(short h, short reset)                     { set(h, 122, reset); }

/* ---- rasters ------------------------------------------------------------------ */

static uint32_t mfdb(const MFDB *f, int source)
{
	static uint8_t *copy;
	static long copies;
	uint8_t *m = nv_room(20);
	uint32_t at = 0;
	long n;

	if (f->fd_addr && !(at = nv_addr(f->fd_addr)))
	{
		n = (long)f->fd_wdwidth * 2 * f->fd_h * f->fd_nplanes;
		if (!source)
			return 0;
		if (n > copies)
		{
			if (copy)
				Mfree(copy);
			copy = Malloc(n);
			copies = copy ? n : 0;
			if (!copy)
				return 0;
		}
		memcpy(copy, f->fd_addr, (size_t)n);
		at = nv_addr(copy);
	}
	nv_l(m, at);
	nv_w(m + 4, f->fd_w); nv_w(m + 6, f->fd_h); nv_w(m + 8, f->fd_wdwidth); nv_w(m + 10, f->fd_stand); nv_w(m + 12, f->fd_nplanes);
	nv_l(m + 14, 0);
	nv_w(m + 18, 0);
	return nv_addr(m);
}

static void copy(short h, int op, const short xy[8], const MFDB *from, const MFDB *to, const short *in, int nin)
{
	uint32_t more[2];
	struct vdi o;

	nv_flush();                             /* (Malloc() in mfdb() sends, and a letter ends with that) */
	nv_begin(4096);
	more[0] = mfdb(from, 1);
	more[1] = mfdb(to, 0);
	if (more[0] && more[1])
		vdi(&o, h, op, 0, xy, 4, in, nin, more);
	nv_done();
}

void vro_cpyfm(short h, short mode, const short xy[8], const MFDB *from, const MFDB *to)
{
	copy(h, 109, xy, from, to, &mode, 1);
}

void vrt_cpyfm(short h, short mode, const short xy[8], const MFDB *from, const MFDB *to, const short c[2])
{
	short in[3] = { mode, c[0], c[1] };

	copy(h, 121, xy, from, to, in, 3);
}

void vr_trnfm(short h, const MFDB *from, const MFDB *to)
{
	uint32_t more[2];
	struct vdi o;

	nv_begin(4096);
	more[0] = mfdb(from, 0);
	more[1] = mfdb(to, 0);
	if (nv_gl(nv_ptr(more[0])) && nv_gl(nv_ptr(more[1])))
		vdi(&o, h, 110, 0, NULL, 0, NULL, 0, more);
	nv_done();
}
