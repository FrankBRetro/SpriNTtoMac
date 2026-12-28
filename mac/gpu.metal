/*
 * gpu.metal - host/pixel.h for the GPU, and the finished picture in the window
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * It is translated when the program starts, behind pixel.h: no Xcode is needed for it.
 */
#define AT uint2 g [[thread_position_in_grid]], constant STEP &o [[buffer(0)]]
#define X (int(g.x) + o.x1)
#define Y (int(g.y) + o.y1)

kernel void plain(AT, device uint *out [[buffer(1)]], device const uint *p [[buffer(2)]],
                  device const FINECELL *f [[buffer(3)]], device uint *note [[buffer(4)]])
{
	px_plain(X, Y, &o, out, p, f, note);
}

kernel void smaller(AT, device const uint *out [[buffer(1)]], device uint *to [[buffer(2)]])
{
	px_small(X, Y, &o, out, to);
}

kernel void across(AT, device const uint *from [[buffer(1)]], device uint *to [[buffer(2)]])
{
	px_across(X, Y, &o, from, to);
}

kernel void downwards(AT, device const uint *from [[buffer(1)]], device uint *to [[buffer(2)]])
{
	px_downwards(X, Y, &o, from, to);
}

kernel void glass(AT, device uint *out [[buffer(1)]], device const uint *p [[buffer(2)]],
                  device const FINECELL *f [[buffer(3)]], device uint *note [[buffer(4)]],
                  device const SEEPART *part [[buffer(5)]], device const uint *blur [[buffer(6)]])
{
	px_glass(X, Y, &o, out, p, f, note, part, blur);
}

kernel void bar(AT, device uint *out [[buffer(1)]], device const uint *p [[buffer(2)]],
                device const FINECELL *f [[buffer(3)]], device uint *note [[buffer(4)]],
                device const uint *pic [[buffer(5)]], device const uchar *text [[buffer(6)]])
{
	px_bar(X, Y, &o, out, p, f, note, pic, text);
}

kernel void twice(AT, device const uint *out [[buffer(1)]], device const uint *note [[buffer(2)]],
                  device uint *big [[buffer(3)]])
{
	px_twice(X, Y, &o, out, note, big);
}

kernel void once(AT, device uint *out [[buffer(1)]], device const uint *note [[buffer(2)]])
{
	px_once(X, Y, &o, out, note);
}

kernel void fly(AT, device uint *out [[buffer(1)]], device const uint *pic [[buffer(2)]])
{
	px_fly(X, Y, &o, out, pic);
}

kernel void keep(AT, device const uint *out [[buffer(1)]], device uint *to [[buffer(2)]])
{
	px_keep(X, Y, &o, out, to);
}

kernel void live(AT, device uint *out [[buffer(1)]], device const uint *p [[buffer(2)]], device uint *note [[buffer(3)]])
{
	px_live(X, Y, &o, out, p, note);
}

kernel void water(AT, device uint *out [[buffer(1)]], device const uint *from [[buffer(2)]],
                  device const WAVES *wave [[buffer(3)]])
{
	px_water(X, Y, &o, out, from, wave);
}

kernel void finer(AT, device const uint *out [[buffer(1)]], device const uint *note [[buffer(2)]], device uint *to [[buffer(3)]])
{
	px_finer(X, Y, &o, out, note, to);
}

kernel void lens(AT, device uint *out [[buffer(1)]], device const uint *p [[buffer(2)]], device uint *note [[buffer(3)]])
{
	px_lens(X, Y, &o, out, p, note);
}

/* ---- the picture in the window ---- */

struct SHOW
{
	int w, h;                       /* the picture */
	float sx, sy;                   /* its pixels for one of the display's */
	int soft;                       /* mix the ones next to each other */
};

struct CORNER
{
	float4 at [[position]];
};

vertex CORNER show_corner(uint i [[vertex_id]])
{
	CORNER c;

	c.at = float4(i == 1 ? 3.0 : -1.0, i == 2 ? 3.0 : -1.0, 0.0, 1.0);
	return c;
}

static inline float4 one_of(device const uint *p, constant SHOW &s, int x, int y)
{
	uint v = p[clamp(y, 0, s.h - 1) * s.w + clamp(x, 0, s.w - 1)];

	return float4(float(v >> 16 & 255u), float(v >> 8 & 255u), float(v & 255u), 255.0) / 255.0;
}

fragment float4 show_pixel(CORNER c [[stage_in]], constant SHOW &s [[buffer(0)]], device const uint *p [[buffer(1)]])
{
	float2 u = c.at.xy * float2(s.sx, s.sy);
	float2 f;
	int2 i;

	if (!s.soft)
		return one_of(p, s, int(u.x), int(u.y));
	u -= 0.5;
	i = int2(floor(u));
	f = u - floor(u);
	return mix(mix(one_of(p, s, i.x, i.y), one_of(p, s, i.x + 1, i.y), f.x),
	           mix(one_of(p, s, i.x, i.y + 1), one_of(p, s, i.x + 1, i.y + 1), f.x), f.y);
}
