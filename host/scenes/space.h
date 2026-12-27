/*
 * space.h - past planets, one after the other
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#define GAP 46.0f               /* from one planet to the next */

FN float3 sky(float3 d, float t)
{
	float3 c = float3(0.0f), q;
	float n = cloud3(d * 2.3f + float3(3.0f, 1.0f, 7.0f), 5), m = cloud3(d * 3.1f + float3(9.0f, 4.0f, 2.0f), 4);
	int i;

	/* clouds of gas, and stars in three sizes */
	c += float3(0.30f, 0.09f, 0.34f) * (pow(smoothstep(0.42f, 0.80f, n), 1.6f) * 0.55f);
	c += float3(0.05f, 0.22f, 0.36f) * (pow(smoothstep(0.44f, 0.82f, m), 1.6f) * 0.60f);
	for (i = 0; i < 3; i++)
	{
		float size = 60.0f + 55.0f * (float)i, k, r;

		q = d * size;
		k = hash3(floor(q) + float3((float)i * 19.0f));
		if (k < 0.972f)
			continue;
		r = length(fract(q) - 0.5f);
		c += mix(float3(0.70f, 0.82f, 1.0f), float3(1.0f, 0.86f, 0.66f), fract(k * 911.0f)) * (smoothstep(0.30f, 0.0f, r) * (0.35f + 24.0f * (k - 0.972f)));
	}
	return c;
}

FN float3 land(float3 n, float which, float t, float up)
{
	float kind = floor(hash1(which * 3.0f + 2.0f) * 4.999f), a, b;
	float3 c, q = n * (1.6f + hash1(which)) + float3(which * 7.0f, which * 3.0f, which);

	if (kind < 1.0f)                /* bands of clouds, with a storm */
	{
		a = n.y * 5.5f + 0.8f * (cloud3(float3(q.x * 1.4f, q.y * 5.0f, q.z * 1.4f), 5) - 0.5f);
		b = noise2(float2(a * 1.7f, which)) ;
		c = mix(float3(0.80f, 0.62f, 0.42f), float3(0.96f, 0.88f, 0.74f), b);
		c = mix(c, float3(0.58f, 0.30f, 0.18f), smoothstep(0.55f, 0.85f, noise2(float2(a * 2.9f, which + 4.0f))) * 0.8f);
		a = length(float2((n.x - 0.25f) * 1.0f, (n.y + 0.33f) * 2.0f)) + 0.05f * noise3(q * 6.0f);
		return n.z < 0.0f ? mix(c, float3(0.78f, 0.27f, 0.15f), smoothstep(0.24f, 0.17f, a)) : c;
	}
	a = cloud3(q * 1.5f, 6);
	if (kind < 2.0f)                /* like ours */
	{
		c = mix(float3(0.02f, 0.10f, 0.32f), float3(0.05f, 0.30f, 0.45f), smoothstep(0.36f, 0.50f, a));
		c = mix(c, mix(float3(0.13f, 0.33f, 0.10f), float3(0.52f, 0.43f, 0.24f), smoothstep(0.52f, 0.66f, a)), smoothstep(0.495f, 0.505f, a));
		c = mix(c, float3(0.93f, 0.96f, 1.0f), smoothstep(0.72f, 0.82f, abs(n.y) + 0.25f * (a - 0.5f)));
		b = cloud3(q * 2.1f + float3(t * 0.02f, 5.0f, 0.0f), 5);
		return mix(c, float3(0.96f), 0.85f * smoothstep(0.50f, 0.68f, b));
	}
	if (kind < 3.0f)                /* red sand */
		return mix(mix(float3(0.42f, 0.15f, 0.07f), float3(0.85f, 0.45f, 0.22f), smoothstep(0.30f, 0.65f, a)), float3(0.95f, 0.90f, 0.86f), smoothstep(0.88f, 0.93f, abs(n.y) + 0.12f * (a - 0.5f)));
	if (kind < 4.0f)                /* ice with cracks */
	{
		b = abs(cloud3(q * 2.6f, 4) - 0.47f);
		return mix(float3(0.24f, 0.42f, 0.56f), mix(float3(0.66f, 0.83f, 0.92f), float3(0.95f, 0.98f, 1.0f), a), smoothstep(0.0f, 0.035f, b));
	}
	/* rock, with fire in the cracks: that shines by itself (more than 1) */
	b = abs(cloud3(q * 2.2f, 5) - 0.47f);
	return mix(float3(2.6f, 0.75f, 0.12f), mix(float3(0.10f, 0.08f, 0.09f), float3(0.27f, 0.23f, 0.22f), a), smoothstep(0.004f, 0.040f, b));
}

float3 scene(float2 p, LIVE s)
{
	float t = s.time, way = t * 1.05f, first = floor(way / GAP), sway = t * 0.07f;
	float3 o = float3(1.2f * sin(sway), 0.9f * sin(sway * 1.7f), way), d = normalize(float3(p.x + 0.4f * s.turn, p.y + 0.4f * s.look, 1.55f)), to, c;
	float2 q = spin(float2(d.x, d.y), 0.16f * sin(sway * 1.3f));
	int i;

	d = float3(q.x, q.y, d.z);
	d = normalize(float3(d.x + 0.10f * sin(sway * 0.8f), d.y, d.z));
	to = normalize(float3(-0.72f, 0.42f, -0.35f));                  /* where the light comes from */
	c = sky(d, t);
	for (i = 4; i >= 0; i--)
	{
		float n = first + (float)i, a = hash1(n * 5.0f + 1.0f), r = 5.0f + 5.5f * hash1(n * 7.0f + 2.0f), side = fract(n * 0.5f) < 0.25f ? -1.0f : 1.0f;
		float3 at = float3(side * (r + 2.2f + 3.0f * a), (hash1(n * 11.0f) - 0.5f) * 7.0f, n * GAP + 24.0f) - o, m, x;
		float b = dot(at, d), h = b * b - dot(at, at) + r * r, low = length(at - d * max(b, 0.0f)) / r, ring = -1.0f, k, l;
		float3 glow = mix(float3(0.30f, 0.55f, 1.0f), float3(1.0f, 0.60f, 0.35f), hash1(n * 3.0f + 8.0f));

		if (at.z < -r * 2.4f)
			continue;
		/* rings: a plane through its middle that leans */
		m = normalize(float3(0.32f * (a - 0.5f), 1.0f, 0.42f));
		if (hash1(n * 17.0f + 6.0f) > 0.45f)
		{
			l = dot(at, m) / dot(d, m);
			k = length(d * l - at) / r;
			if (l > 0.0f && k > 1.28f && k < 2.25f)
				ring = l;
		}
		/* the air around it */
		if (b > 0.0f && low < 1.35f)
			c += glow * (0.55f * pow(saturate((1.35f - low) / 0.35f), 4.0f) * saturate(dot(normalize(d * b - at), to) + 0.35f) * step(1.0f, low));
		if (h > 0.0f && b > 0.0f)
		{
			float hit = b - sqrt(h), day, spinning = t * (0.03f + 0.05f * a);

			x = (d * hit - at) / r;
			q = spin(float2(x.x, x.z), spinning);
			day = dot(x, to);
			/* the shadow of the rings */
			k = 1.0f;
			if (hash1(n * 17.0f + 6.0f) > 0.45f && dot(x, m) * dot(to, m) < 0.0f)
			{
				l = -dot(x, m) / dot(to, m);
				l = length(x + to * l);
				k = l > 1.28f && l < 2.25f ? 0.45f + 0.4f * noise2(float2(l * 21.0f, n)) : 1.0f;
			}
			{
				float3 e = land(float3(q.x, x.y, q.y), n, t, x.y), lit = e * (1.35f * k * smoothstep(-0.04f, 0.75f, day) + 0.012f);

				if (e.x > 1.0f)
					lit = max(lit.x, 1.0f) > 0.0f ? e * (0.30f + 0.70f * smoothstep(0.35f, -0.1f, day)) : lit;
				k = pow(1.0f - saturate(-dot(d, x)), 3.0f);
				c = lit + glow * (k * 0.85f * smoothstep(-0.25f, 0.5f, day));
			}
			if (ring > hit)
				ring = -1.0f;
		}
		if (ring > 0.0f)
		{
			x = (d * ring - at) / r;
			k = length(x);
			l = noise2(float2(k * 19.0f, n)) * 0.65f + noise2(float2(k * 63.0f, n + 3.0f)) * 0.35f;
			l = smoothstep(0.22f, 0.62f, l) * smoothstep(1.28f, 1.34f, k) * smoothstep(2.25f, 2.12f, k);
			/* the planet's shadow on them */
			b = dot(x, to);
			h = b < 0.0f && length(x - to * b) < 1.0f ? 0.06f : 1.0f;
			c = mix(c, float3(0.93f, 0.84f, 0.70f) * h, l * 0.82f);
		}
	}
	/* dust that goes past */
	for (i = 0; i < 3; i++)
	{
		float z = fract(t * 0.16f + (float)i / 3.0f), f = 1.0f / (0.15f + 3.0f * (1.0f - z));
		float2 g = p * (9.0f / f) + float2((float)i * 17.0f, (float)i * 5.0f), v = floor(g);

		if (hash2(v) > 0.93f)
			c += float3(0.55f, 0.65f, 0.80f) * (smoothstep(0.09f, 0.0f, length(fract(g) - 0.5f)) * z * (1.0f - z) * 2.0f);
	}
	c = float3(1.0f) - float3(exp(-c.x * 1.5f), exp(-c.y * 1.5f), exp(-c.z * 1.5f));
	return powers(c, 0.62f);
}
