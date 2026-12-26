/*
 * gl.metal - 3D: host/shade.h for the GPU
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * It is translated when the program starts, behind shade.h.
 */
struct INSIDE
{
	float4 at [[position]];
	float3 eye, normal;
	float4 colour;
	float2 uv;
};

struct DOT
{
	float4 at [[position]];
	float size [[point_size]];
	float4 colour;
	float3 eye;
	float small [[flat]];
};

static float4 where(constant WORLD &w, device const CORNER3 &c)
{
	float4 p;

	p.x = s_all(&w, 0, c.x, c.y, c.z);
	p.y = s_all(&w, 1, c.x, c.y, c.z);
	p.z = s_all(&w, 2, c.x, c.y, c.z);
	p.w = s_all(&w, 3, c.x, c.y, c.z);
	p.z = (p.z + p.w) * 0.5;                /* OpenGL has -1 to 1, Metal 0 to 1 */
	return p;
}

vertex INSIDE gl_corner(uint i [[vertex_id]], device const CORNER3 *c [[buffer(0)]], constant WORLD &w [[buffer(1)]])
{
	INSIDE o;
	P3 e = s_eye(&w, c[i].x, c[i].y, c[i].z), n = s_normal(&w, c[i].nx, c[i].ny, c[i].nz);
	C4 k = s_colour(&w, c[i].colour);

	o.at = where(w, c[i]);
	o.eye = float3(e.x, e.y, e.z);
	o.normal = float3(n.x, n.y, n.z);
	o.colour = float4(k.r, k.g, k.b, k.a);
	o.uv = float2(c[i].u * w.tex[0] + w.tex[2], c[i].v * w.tex[1] + w.tex[3]);
	return o;
}

/* what is left of what is behind it: 1 - a. With the colour times a, one way of blending does for all */
fragment float4 gl_pixel(INSIDE in [[stage_in]], constant WORLD &w [[buffer(0)]], constant int &blend [[buffer(1)]],
                         texture2d<float> skin [[texture(0)]], sampler how [[sampler(0)]])
{
	P3 e, n;
	C4 c, t;
	float4 s = float4(1.0);

	if (w.flags & W_TEXTURE)
		s = skin.sample(how, in.uv);
	e.x = in.eye.x;
	e.y = in.eye.y;
	e.z = in.eye.z;
	n.x = in.normal.x;
	n.y = in.normal.y;
	n.z = in.normal.z;
	c.r = in.colour.r;
	c.g = in.colour.g;
	c.b = in.colour.b;
	c.a = in.colour.a;
	t.r = s.r;
	t.g = s.g;
	t.b = s.b;
	t.a = s.a;
	c = s_pixel(&w, e, n, c, t);
	if (blend == 0)
		return float4(c.r, c.g, c.b, 1.0);
	if (blend == 1)
		return float4(float3(c.r, c.g, c.b) * c.a, c.a);
	if (blend == 2)
		return float4(float3(c.r, c.g, c.b) * c.a, 0.0);
	return float4(c.r, c.g, c.b, 0.0);
}

vertex DOT gl_dot(uint i [[vertex_id]], device const CORNER3 *c [[buffer(0)]], constant WORLD &w [[buffer(1)]])
{
	DOT o;
	P3 e = s_eye(&w, c[i].x, c[i].y, c[i].z), n;
	C4 k = s_colour(&w, c[i].colour), one;

	n.x = 0.0;
	n.y = 0.0;
	n.z = 1.0;
	one.r = 1.0;
	one.g = 1.0;
	one.b = 1.0;
	one.a = 1.0;
	k = s_pixel(&w, e, n, k, one);
	o.at = where(w, c[i]);
	o.eye = float3(e.x, e.y, e.z);
	o.colour = float4(k.r, k.g, k.b, k.a);
	o.size = s_pointsize(&w, -e.z);
	o.small = s_pointlight(&w, -e.z);
	return o;
}

fragment float4 gl_round(DOT in [[stage_in]], float2 p [[point_coord]], constant int &blend [[buffer(1)]])
{
	float f = in.small > 0.0 ? in.small : s_point(p.x * 2.0 - 1.0, p.y * 2.0 - 1.0);
	float4 c = in.colour;

	if (blend == 0)
	{
		if (in.small <= 0.0 && f < 0.1)
			discard_fragment();
		return float4(c.rgb, 1.0);
	}
	if (blend == 1)
		return float4(c.rgb, 1.0) * (c.a * f);
	if (blend == 2)
		return float4(c.rgb * (c.a * f), 0.0);
	return float4(c.rgb * f, 0.0);
}
