/*
 * example.c - SHAPES.APP: the same controls with the VDI's boxes, and as shapes
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <gem.h>
#include <string.h>
#include "sprshape.h"

static short work, there;
static SHAPES s;

static const char leaf[] = "<svg viewBox='0 0 48 48'><defs><linearGradient id='g' x1='0' y1='0' x2='0' y2='1'>"
	"<stop offset='0' stop-color='#ffe9a0'/><stop offset='1' stop-color='#e0a020'/></linearGradient></defs>"
	"<path d='M4 12a4 4 0 0 1 4-4h10l4 5h18a4 4 0 0 1 4 4v20a4 4 0 0 1-4 4H8a4 4 0 0 1-4-4z' fill='#b07810'/>"
	"<path d='M4 20h40v17a4 4 0 0 1-4 4H8a4 4 0 0 1-4-4z' fill='url(#g)' stroke='#805000' stroke-width='1'/></svg>";

static void box(short x, short y, short w, short h, short pen)
{
	short p[4] = { x, y, x + w - 1, y + h - 1 };

	vsf_color(work, pen);
	vr_recfl(work, p);
}

static void old_ones(short x, short y)
{
	box(x, y, 90, 24, G_BLACK);
	box(x + 1, y + 1, 88, 22, G_LWHITE);
	box(x + 104, y + 5, 13, 13, G_BLACK);
	box(x + 105, y + 6, 11, 11, G_WHITE);
	vsf_color(work, G_BLACK);
	v_ellipse(work, x + 140, y + 11, 7, 7);
	vsf_color(work, G_WHITE);
	v_ellipse(work, x + 140, y + 11, 6, 6);
	vsf_color(work, G_BLACK);
	v_ellipse(work, x + 140, y + 11, 3, 3);
}

static int new_ones(short x, short y)
{
	shp_begin(&s, x, y);
	/* a button: its shadow, the slab, a fine line around it, and the light at the upper edge */
	shp_alpha(&s, 80);
	shp_rgb(&s, 0);
	shp_shadow(&s, SHP(0), SHP(1), SHP(90), SHP(24), SHP(6), SHP(3));
	shp_alpha(&s, 256);
	shp_linear(&s, 0, 0, 0, SHP(24));
	shp_stop(&s, 0, 256, 0xffffffL);
	shp_stop(&s, 256, 256, 0xd4dae6L);
	shp_round(&s, 0, 0, SHP(90), SHP(24), SHP(6));
	shp_stroke(&s, SHP(1), SHP_ROUND);
	shp_rgb(&s, 0x7080a0L);
	shp_round(&s, SHP(0.5), SHP(0.5), SHP(89), SHP(23), SHP(5.5));
	/* a tick */
	shp_fill(&s);
	shp_rgb(&s, 0x2070e0L);
	shp_round(&s, SHP(104), SHP(5), SHP(14), SHP(14), SHP(3.5));
	shp_stroke(&s, SHP(2), SHP_ROUND);
	shp_pen(&s, G_WHITE);
	shp_path(&s);
	shp_to(&s, SHP(107.5), SHP(12));
	shp_line(&s, SHP(110), SHP(15));
	shp_line(&s, SHP(114.5), SHP(9));
	shp_done(&s);
	/* one of several */
	shp_fill(&s);
	shp_rgb(&s, 0x2070e0L);
	shp_ellipse(&s, SHP(133), SHP(4), SHP(15), SHP(15));
	shp_pen(&s, G_WHITE);
	shp_ellipse(&s, SHP(137.5), SHP(8.5), SHP(6), SHP(6));
	shp_svg(&s, SHP(160), SHP(-4), SHP(32), SHP(32), leaf, sizeof(leaf) - 1);
	shp_svg(&s, SHP(200), SHP(-30), SHP(80), SHP(80), leaf, sizeof(leaf) - 1);

	return shp_draw(work, &s);
}

static void draw(short win, GRECT *all)
{
	GRECT r, w;
	short p[4];

	wind_update(BEG_UPDATE);
	v_hide_c(work);
	wind_get_grect(win, WF_WORKXYWH, &w);
	wind_get_grect(win, WF_FIRSTXYWH, &r);
	while (r.g_w && r.g_h)
	{
		if (rc_intersect(all, &r))
		{
			p[0] = r.g_x;
			p[1] = r.g_y;
			p[2] = r.g_x + r.g_w - 1;
			p[3] = r.g_y + r.g_h - 1;
			vs_clip(work, 1, p);
			box(w.g_x, w.g_y, w.g_w, w.g_h, G_WHITE);
			old_ones(w.g_x + 20, w.g_y + 20);
			if (!there || !new_ones(w.g_x + 20, w.g_y + 80))
				old_ones(w.g_x + 20, w.g_y + 80);
			vs_clip(work, 0, p);
			v_gtext(work, w.g_x + 48, w.g_y + 36, "Atari");
			v_gtext(work, w.g_x + 52, w.g_y + 96, there ? "Mac" : "no");
		}
		wind_get_grect(win, WF_NEXTXYWH, &r);
	}
	v_show_c(work, 1);
	wind_update(END_UPDATE);
}

int main(void)
{
	short in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, out[57], d, win, msg[8];
	GRECT r = { 60, 60, 340, 190 };

	appl_init();
	graf_mouse(ARROW, NULL);
	work = graf_handle(&d, &d, &d, &d);
	v_opnvwk(in, &work, out);
	vsf_interior(work, 1);
	vsf_perimeter(work, 0);
	vswr_mode(work, MD_TRANS);
	there = shp_there(work);
	win = wind_create_grect(NAME | CLOSER | MOVER, &r);
	wind_set_str(win, WF_NAME, "Shapes");
	wind_open_grect(win, &r);
	for (;;)
	{
		evnt_mesag(msg);
		if (msg[0] == WM_REDRAW)
			draw(msg[3], (GRECT *)&msg[4]);
		else if (msg[0] == WM_MOVED)
			wind_set_grect(win, WF_CURRXYWH, (GRECT *)&msg[4]);
		else if (msg[0] == WM_TOPPED)
			wind_set(win, WF_TOP, 0, 0, 0, 0);
		else if (msg[0] == WM_CLOSED || msg[0] == AP_TERM)
			break;
	}
	wind_close(win);
	wind_delete(win);
	v_clsvwk(work);
	appl_exit();

	return 0;
}
