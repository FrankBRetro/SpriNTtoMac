/*
 * lights.h - northern lights over a loch
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
FN float3 stars(float2 p, float t, float many)
{
	float2 q = p * 46.0f, i = floor(q), f = q - i - 0.5f;
	float n = hash2(i), d;
	float2 o = float2(hash2(i + float2(57.0f, 3.0f)) - 0.5f, hash2(i + float2(9.0f, 81.0f)) - 0.5f) * 0.7f;

	if (n < 1.0f - many)
		return float3(0.0f);
	d = length(f - o);
	n = hash2(i + float2(13.0f, 29.0f));
	return mix(float3(0.75f, 0.85f, 1.0f), float3(1.0f, 0.90f, 0.75f), hash2(i + float2(2.0f, 7.0f)))
	       * (smoothstep(0.10f + 0.10f * n, 0.0f, d) * (0.35f + 0.65f * n * n) * (0.8f + 0.2f * sin(t * (1.0f + 3.0f * n) + n * 40.0f)));
}

/* curtains: a line on the ground that wanders, and light that rises from it, more and more pale */
FN float3 curtains(float2 p, float t, int quality)
{
	float3 sum = float3(0.0f), d = normalize(float3(p.x, p.y + 0.18f, 1.35f));
	int i, n = quality > 1 ? 44 : 26;
	float j = hash2(floor(p * 700.0f));

	if (d.y < 0.02f)
		return sum;
	for (i = 0; i < n; i++)
	{
		float k = ((float)i + j) / (float)n, high = 0.85f + 2.1f * k * k, a, b;
		float2 q = float2(d.x, d.z) * (high / (d.y * 1.15f + 0.24f));

		q = q + float2(0.7f * sin(q.y * 0.55f + t * 0.05f), 0.5f * sin(q.x * 0.7f - t * 0.04f));
		a = noise2(float2(q.x * 1.05f + q.y * 0.35f + t * 0.035f, q.y * 0.80f - t * 0.05f)) + 0.16f * noise2(q * 3.1f + float2(t * 0.09f, 2.0f));
		b = smoothstep(0.085f, 0.0f, abs(a - 0.58f));                    /* the line */
		b *= 0.20f + 1.05f * noise2(float2(q.x * 11.0f + t * 0.45f, q.y * 11.0f));   /* its folds */
		sum += mix(mix(float3(0.10f, 1.0f, 0.42f), float3(0.10f, 0.75f, 0.85f), smoothstep(0.10f, 0.55f, k)), float3(0.75f, 0.22f, 0.85f), smoothstep(0.45f, 1.0f, k))
		       * (b * exp(-k * 2.6f) * smoothstep(0.0f, 0.05f, k));
	}
	return sum * (7.5f / (float)n) * (0.65f + 0.35f * sin(t * 0.13f)) * smoothstep(0.02f, 0.22f, d.y);
}

FN float ridge(float x, float n, float high) { return high * (0.35f + 0.95f * cloud2(float2(x * 1.3f + n * 9.0f, n), 5)); }

FN float3 night(float2 p, float t, int quality)
{
	float y = p.y + 0.22f;
	float3 c = mix(float3(0.030f, 0.060f, 0.105f), float3(0.004f, 0.010f, 0.030f), smoothstep(0.0f, 1.0f, y));

	c += stars(p + float2(t * 0.0012f, 0.0f), t, 0.16f) * smoothstep(0.02f, 0.3f, y);
	c += curtains(float2(p.x, y), t, quality);
	/* three rows of hills, the last one with trees */
	c = mix(c, float3(0.018f, 0.036f, 0.055f), smoothstep(0.004f, -0.002f, y - ridge(p.x * 0.8f, 1.0f, 0.42f)));
	c = mix(c, float3(0.010f, 0.021f, 0.033f), smoothstep(0.004f, -0.002f, y - ridge(p.x * 1.2f + 3.0f, 2.0f, 0.23f)));
	return c;
}

FN float tree(float2 p, float x, float high)
{
	float y = p.y / high, w;

	if (y < 0.0f || y > 1.0f)
		return 0.0f;
	w = high * 0.21f * (1.0f - y) * (0.55f + 0.45f * fract(-y * 7.5f)) * (0.85f + 0.3f * noise2(p * 90.0f));
	return smoothstep(0.004f, -0.003f, abs(p.x - x) - max(w, 0.006f * (1.0f - y)));
}

float3 scene(float2 p, LIVE s)
{
	float t = s.time, aspect = (float)s.w / (float)s.h, shore = -0.22f, cover = 0.0f;
	float3 c;
	int i;

	if (p.y > shore)
		c = night(p, t, s.quality);
	else
	{
		/* the water: the same upside down, and small waves */
		float z = 0.10f / (shore - p.y + 0.012f);
		float2 w = float2(p.x * z * 5.0f, z * 11.0f + t * 0.35f);
		float a = cloud2(w, 3) - 0.44f, b = cloud2(w * 1.7f + float2(7.0f, t * 0.3f), 3) - 0.44f;
		float2 q = float2(p.x + b * 0.040f, 2.0f * shore - p.y + (a * 0.17f + 0.02f) * (0.3f + min(1.0f, (shore - p.y) * 2.4f)));

		c = night(q, t, s.quality) * float3(0.52f, 0.66f, 0.72f);
		c += float3(0.05f, 0.16f, 0.13f) * (0.55f * smoothstep(0.10f, 0.30f, a));
		c = c * (0.55f + 0.45f * smoothstep(0.0f, -0.05f, p.y - shore)) + float3(0.02f, 0.045f, 0.05f) * exp(-(shore - p.y) * 22.0f);
	}
	/* trees on both sides, near to us */
	for (i = 0; i < 12; i++)
	{
		float n = (float)i, side = i % 2 == 0 ? -1.0f : 1.0f, a = hash1(n + 60.0f);
		float x = side * (aspect * (0.99f - 0.50f * a * a)), low = -0.46f - 0.34f * abs(x) / aspect + 0.20f * a;

		cover = max(cover, tree(float2(p.x, p.y - low), x, (0.55f + 0.50f * hash1(n + 5.0f)) * (0.55f + 0.55f * abs(x) / aspect)));
	}
	cover = max(cover, smoothstep(0.006f, -0.006f, p.y + 1.02f - 0.52f * pow(abs(p.x) / aspect, 2.2f) - 0.09f * cloud2(float2(p.x * 9.0f, 1.0f), 4)));
	c = mix(c, float3(0.004f, 0.009f, 0.012f), cover);
	c = float3(1.0f) - float3(exp(-c.x * 1.7f), exp(-c.y * 1.7f), exp(-c.z * 1.7f));
	return powers(c, 0.62f);
}
