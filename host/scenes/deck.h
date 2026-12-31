/*
 * deck.h - what the deck of workspaces (spread.c) stands on: the sea on a fine day
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * It is not in the list of the backgrounds.  turn: so many seconds ago the cards have moved; look: how much.
 * The horizon is a fifth of the picture below its upper edge: spread.c knows that, too.
 */
#define HORIZON 0.6f
#define SHORE   (-0.72f)                /* there the first card stands in the water */

FN float3 air(float2 p, float2 sun, float t, bool clouds)
{
	float up = saturate((p.y - HORIZON) / (1.0f - HORIZON)), r = length(p - sun), z = 1.0f / (up + 0.16f), n;
	float3 c = mix(float3(0.80f, 0.92f, 0.98f), float3(0.16f, 0.47f, 0.86f), pow(up, 0.6f));

	if (clouds)
	{
		n = cloud2(float2(p.x * z * 0.75f + t * 0.012f, z * 1.5f) + float2(3.0f, 1.0f), 5);
		c = mix(c, mix(float3(0.86f, 0.90f, 0.95f), float3(1.0f), saturate((n - 0.45f) * 4.0f)), 0.9f * smoothstep(0.46f, 0.66f, n) * smoothstep(0.02f, 0.22f, up));
		c += float3(1.0f, 0.96f, 0.80f) * smoothstep(0.050f, 0.042f, r);
	}
	return c + float3(1.0f, 0.88f, 0.62f) * (0.30f * exp(-r * 4.5f));
}

FN float3 scene(float2 p, LIVE s)
{
	float t = s.time, wide = (float)s.w / (float)s.h, v, z, f = 2.1f, m = 0.55f, k, clear;
	float2 sun = float2(wide * 0.56f, 0.83f), w, n = float2(0.0f), d = float2(0.35f, 1.0f);
	float3 c, deep, mirror;
	int i;

	if (p.y >= HORIZON)
		return air(p, sun, t, true);
	v = (HORIZON - p.y) / (1.0f + HORIZON);                 /* 0: far away, 1: at our feet */
	z = 1.0f / (v + 0.045f);
	w = float2(p.x * 1.1f * z, z * 2.6f);
	for (i = 0; i < 7; i++)
	{
		n += d * (cos(dot(d, w) * f + t * (0.9f + 0.33f * (float)i)) * m);
		d = float2(0.76f * d.x + 0.65f * d.y, -0.65f * d.x + 0.76f * d.y);
		f *= 1.62f;
		m *= 0.80f;
	}
	n *= 0.55f / (1.0f + z * 0.28f);
	if (s.look > 0.004f)            /* rings from the edge of the first card */
	{
		float vb = (HORIZON - SHORE) / (1.0f + HORIZON), zb = 1.0f / (vb + 0.045f), r;
		float2 q = w - float2(0.0f, zb * 2.6f);

		q = float2((q.x < 0.0f ? -1.0f : 1.0f) * max(abs(q.x) - wide * 0.67f * zb, 0.0f), q.y * 1.6f);
		r = length(q) + 0.0001f;
		k = r - s.turn * 1.5f;
		n += q * (1.0f / r) * (sin(r * 9.0f - t * 9.0f) * exp(-r * 1.1f) * s.look * 0.62f * (0.6f + exp(-k * k * 6.0f)));
	}
	mirror = air(float2(p.x + n.x * 0.05f, HORIZON + (HORIZON - p.y) * 0.24f + abs(n.y) * 0.10f), sun, t, false);
	clear = saturate(v * 1.15f);
	deep = mix(float3(0.10f, 0.45f, 0.64f), float3(0.01f, 0.36f, 0.50f), clear) + float3(0.03f, 0.20f, 0.19f) * saturate(0.45f + n.y * 0.6f);
	k = clamp(0.20f + 0.62f * pow(1.0f - v, 3.0f) + n.y * 0.17f, 0.0f, 1.0f);
	c = mix(deep, mirror, k);
	/* the sun on the waves */
	k = (p.x - sun.x + n.x * 0.16f) / (0.10f + 0.34f * v);
	c += float3(1.0f, 0.95f, 0.80f) * (exp(-k * k) * pow(saturate(n.y * 0.9f + 0.36f), 5.0f) * 1.1f);
	c += float3(0.16f) * smoothstep(0.78f, 1.10f, n.y + 0.4f * v);
	return mix(c, float3(0.80f, 0.92f, 0.98f), 0.55f * exp(-v * 26.0f));
}
