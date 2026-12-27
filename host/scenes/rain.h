/*
 * rain.h - rain on the window, at night, above a town
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

/* the town, out of focus: round spots of light.  sharp 0 to 1: how much a drop brings it into focus */
FN float3 town(float2 p, float t, float sharp)
{
	float3 c = mix(float3(0.075f, 0.060f, 0.095f), float3(0.010f, 0.016f, 0.045f), smoothstep(-0.5f, 0.9f, p.y));
	int layer, i, j;

	for (layer = 0; layer < 3; layer++)
	{
		float k = 2.2f + 1.5f * (float)layer, r = mix(0.36f, 0.22f, sharp);
		float2 q = (p + float2((float)layer * 3.7f + t * 0.006f * (float)(layer + 1), 0.0f)) * k, v = floor(q);

		for (j = -1; j <= 1; j++)
			for (i = -1; i <= 1; i++)
			{
				float2 e = v + float2((float)i, (float)j), o;
				float n = hash2(e + float2((float)layer * 31.0f, 7.0f)), a = hash2(e + float2(3.0f, (float)layer * 11.0f)), d, y;
				float3 l;

				y = (e.y + 0.5f) / k;
				if (n < 0.30f + 0.55f * smoothstep(-0.35f, 0.55f, y))
					continue;
				o = e + float2(0.25f + 0.5f * a, 0.25f + 0.5f * fract(a * 17.0f));
				d = length(q - o);
				l = a < 0.42f ? float3(1.0f, 0.62f, 0.24f) : a < 0.62f ? float3(1.0f, 0.88f, 0.66f) : a < 0.76f ? float3(0.95f, 0.18f, 0.14f) : a < 0.90f ? float3(0.35f, 0.62f, 1.0f) : float3(0.25f, 0.95f, 0.55f);
				/* some are cars, some go on and off */
				if (n > 0.93f)
					l = l * (0.35f + 0.65f * smoothstep(-0.2f, 0.2f, sin(t * 1.7f + a * 30.0f)));
				c += l * ((0.20f + 0.35f * fract(n * 29.0f)) * smoothstep(r, r * 0.86f, d) * (0.75f + 0.35f * smoothstep(r * 0.55f, r * 0.9f, d)) * mix(1.0f, 2.4f, sharp));
			}
	}
	return c;
}

/* drops: x, y how the glass bends the light, z how wet: 1 is a drop, less is where the mist is wiped away */
FN float3 sliding(float2 p, float t, float n)
{
	float2 a = float2(6.0f, 1.0f) * 1.35f, q = float2(p.x, p.y + t * 0.13f), v, f, w;
	float x, y, k, drop, trail, small;

	v = floor(q * a);
	q.y += hash1(v.x + n * 57.0f) * 3.0f;
	v = floor(q * a);
	k = hash2(v + float2(n * 13.0f, 5.0f));
	f = fract(q * a) - float2(0.5f, 0.0f);
	x = (hash1(k * 919.0f) - 0.5f) * 0.70f;
	y = p.y * 9.0f;
	x += sin(y + sin(y * 0.7f + k * 9.0f)) * (0.42f - abs(x)) * (k - 0.5f) * 0.9f;
	y = fract(t * 0.11f + k);
	y = (smoothstep(0.0f, 0.82f, y) * smoothstep(1.0f, 0.82f, y) - 0.5f) * 0.86f + 0.5f;     /* it waits, then slides */
	w = float2(f.x - x, f.y - y) * float2(1.0f, 6.0f);
	k = length(w);
	drop = smoothstep(0.30f, 0.0f, k * (0.8f + 0.5f * hash1(v.y + v.x * 7.0f)));
	trail = smoothstep(-0.02f, 0.02f, f.y - y) * sqrt(saturate((1.0f - f.y) / max(1.0f - y, 0.05f)));
	small = max(0.0f, sin(p.y * 105.0f)) * trail * smoothstep(0.13f, 0.02f, abs(f.x - x)) * 0.5f;
	trail *= smoothstep(0.21f, 0.10f, abs(f.x - x));
	return float3(w.x * drop, w.y * drop * 0.6f, max(drop > 0.12f ? 1.0f : drop * 4.0f, max(small, trail * 0.55f)));
}

FN float3 still(float2 p, float t)
{
	float2 q = p * 17.0f, v = floor(q), f = fract(q) - 0.5f, o;
	float n = hash2(v), life, d;

	o = float2(hash2(v + float2(11.0f, 2.0f)) - 0.5f, hash2(v + float2(5.0f, 23.0f)) - 0.5f) * 0.6f;
	life = fract(t * 0.035f + n);
	d = smoothstep(0.26f, 0.05f, length(f - o)) * fract(n * 10.0f) * smoothstep(0.0f, 0.03f, life) * smoothstep(1.0f, 0.4f, life);
	return float3((f.x - o.x) * d, (f.y - o.y) * d, d > 0.12f ? 1.0f : 0.0f);
}

float3 scene(float2 p, LIVE s)
{
	float t = s.time, aspect = (float)s.w / (float)s.h, wet, e;
	float3 a = sliding(p, t, 1.0f), b = sliding(p * 1.63f + float2(4.0f, 1.0f), t * 1.1f, 2.0f), d = still(p, t), c, blur;
	float2 bend = float2(a.x + b.x + d.x * 1.4f, a.y + b.y + d.y * 1.4f), q;

	wet = saturate(max(max(a.z, b.z), d.z));
	/* a drop shows what is behind it, small and upside down */
	c = town(p - bend * 4.5f, t, smoothstep(0.50f, 1.0f, wet));
	blur = town(p, t, 0.0f);
	/* the pane is misted; where water has been one sees better */
	blur = blur * 0.72f + float3(0.035f, 0.042f, 0.058f) * (1.0f + 0.5f * noise2(p * 3.0f));
	c = mix(blur, c, smoothstep(0.10f, 0.75f, wet));
	/* water gathers light from everywhere */
	c += (town(p * 0.25f + float2(0.3f, -0.5f), t, 0.0f) * 0.45f + float3(0.05f, 0.06f, 0.09f)) * smoothstep(0.5f, 1.0f, wet);
	e = length(bend);
	c += float3(0.55f, 0.65f, 0.80f) * (0.28f * smoothstep(0.03f, 0.14f, bend.y) * smoothstep(0.6f, 1.0f, wet));
	c = c * (1.0f - 0.35f * smoothstep(0.05f, 0.20f, e) * smoothstep(0.6f, 1.0f, wet) * step(bend.y, 0.0f));
	/* lightning, far away and seldom */
	q = float2(floor(t / 17.0f), fract(t / 17.0f) * 17.0f);
	if (hash1(q.x) > 0.55f)
		c += float3(0.30f, 0.36f, 0.55f) * (exp(-q.y * 5.0f) * (0.6f + 0.4f * sin(q.y * 60.0f)) * 0.8f * smoothstep(-0.6f, 0.9f, p.y));
	c = c * (1.0f - 0.30f * dot(p, p) / (1.0f + aspect * aspect));
	c = float3(1.0f) - float3(exp(-c.x * 1.6f), exp(-c.y * 1.6f), exp(-c.z * 1.6f));
	return powers(c, 0.80f);
}
