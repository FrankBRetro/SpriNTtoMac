/*
 * glen.h - a glen in the Highlands: hills, a loch, mist and clouds, from dawn to dusk
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The ground is a height for each place; a ray goes along until it is below that.  The loch is
 * at height 0, and one looks along the glen.
 */
#define FAR_AWAY 62.0f

/* the bottom of the glen winds a little */
FN float winding(float z) { return 1.6f * sin(z * 0.11f + 0.4f) + 0.7f * sin(z * 0.23f + 2.0f); }

FN float ground(float2 p, int fine)
{
	float a = abs(p.x - winding(p.y)), side = p.x < winding(p.y) ? 0.0f : 31.0f, h, amp = 1.0f, sum = 0.0f;
	float2 q = float2(p.x * 0.17f + side, p.y * 0.17f), d = float2(0.0f);
	int i;

	/* hills that are smoother where they are steep, as if water had run down there */
	for (i = 0; i < fine; i++)
	{
		float3 n = slope2(q);
		float2 g = float2(n.y, n.z);

		d += g;
		sum += amp * n.x / (1.0f + dot(d, d) * 0.75f);
		q = float2(1.62f * q.x + 1.18f * q.y, -1.18f * q.x + 1.62f * q.y) + float2(5.1f, 2.7f);
		amp *= 0.48f;
	}
	h = smoothstep(1.7f + 0.8f * sin(p.y * 0.31f + side), 9.0f, a);
	/* the end of the loch, and the big hill behind it */
	h = max(h, smoothstep(25.0f, 44.0f, p.y) * 0.95f);
	return -0.35f + h * (0.6f + 6.4f * sum) + 0.35f * smoothstep(1.0f, 3.2f, a) + 0.12f * sum;
}

typedef struct { float3 to, light, sky, low; float up; } SUN;

FN SUN sun_at(LIVE s)
{
	SUN u;
	float day = s.day < 0.0f ? fract(s.time / 240.0f + 0.12f) : s.day, a = (day - 0.5f) * 2.0f, high;

	/* it rises at the left, behind the hills, and sets at the right */
	high = 0.62f * (1.0f - a * a) - 0.045f;
	u.to = normalize(float3(a * 1.15f, high, 1.0f - 0.55f * abs(a)));
	u.up = smoothstep(-0.05f, 0.42f, high);
	u.light = mix(float3(1.0f, 0.42f, 0.16f), float3(1.0f, 0.95f, 0.84f), smoothstep(0.02f, 0.38f, high)) * (0.25f + 1.15f * smoothstep(-0.06f, 0.20f, high));
	u.sky = mix(float3(0.10f, 0.14f, 0.32f), float3(0.17f, 0.36f, 0.68f), u.up);
	u.low = mix(float3(0.88f, 0.44f, 0.26f), float3(0.66f, 0.79f, 0.90f), u.up) * (0.55f + 0.45f * smoothstep(-0.05f, 0.1f, high));
	return u;
}

FN float3 heaven(float3 d, SUN u, float t, int fine)
{
	float y = max(d.y, 0.0f), k = max(dot(d, u.to), 0.0f), cover, thin;
	float3 c = mix(u.low, u.sky, pow(y, 0.48f)), lit;
	float2 q;

	c += u.light * (0.30f * pow(k, 8.0f) + 0.45f * pow(k, 60.0f) + 1.8f * smoothstep(0.99935f, 0.9998f, k));
	if (d.y > 0.01f)
	{
		/* clouds at one height; a second look nearer to the sun says how much light comes through */
		q = float2(d.x, d.z) / (d.y + 0.10f) * 0.85f + float2(t * 0.012f, t * 0.005f);
		cover = cloud2(q * 1.15f, fine);
		cover = smoothstep(0.42f, 0.80f, cover);
		thin = smoothstep(0.40f, 0.85f, cloud2((q + float2(u.to.x, u.to.z) * 0.16f) * 1.15f, 3));
		lit = mix(u.light * 0.95f + u.low * 0.18f, u.sky * 0.55f + u.low * 0.28f, thin * 0.80f);
		lit += u.light * (0.55f * pow(k, 6.0f) * (1.0f - cover));
		c = mix(c, lit, cover * 0.92f * smoothstep(0.01f, 0.13f, d.y));
	}
	return c;
}

/* where the ray comes to the ground, or -1 */
FN float walk(float3 o, float3 d, int steps, int fine, float from)
{
	float t = from, was = from, h = 0.0f, before = 1.0f;
	int i;

	for (i = 0; i < steps && t < FAR_AWAY; i++)
	{
		float3 p = o + d * t;

		if (p.y > 7.8f && d.y > 0.0f)
			return -1.0f;
		h = p.y - ground(float2(p.x, p.z), fine);
		if (h < 0.0012f * t)
		{
			/* between the last two places */
			return mix(was, t, saturate(before / max(before - h, 0.0001f)));
		}
		was = t;
		before = h;
		t += max(0.030f + 0.004f * t, h * 0.42f);
	}
	return -1.0f;
}

FN float3 hill(float3 p, float3 d, float t, SUN u, int quality)
{
	int fine = quality > 1 ? 7 : 6;
	float e = 0.004f + 0.0016f * t, h = ground(float2(p.x, p.z), fine), shade = 1.0f, sky, k, n;
	float3 up, c, grass;
	int i;

	up = normalize(float3(h - ground(float2(p.x + e, p.z), fine), e, h - ground(float2(p.x, p.z + e), fine)));
	n = cloud2(float2(p.x, p.z) * 1.7f, 4);
	/* grass and heather below, bracken, then rock, and a little snow on the tops */
	grass = mix(float3(0.105f, 0.135f, 0.045f), float3(0.24f, 0.195f, 0.085f), smoothstep(0.35f, 0.65f, n));
	grass = mix(grass, float3(0.24f, 0.13f, 0.18f), 0.65f * smoothstep(0.52f, 0.70f, cloud2(float2(p.x, p.z) * 0.9f + float2(7.0f, 3.0f), 4)) * smoothstep(0.1f, 0.8f, p.y));
	c = mix(float3(0.17f, 0.155f, 0.145f), grass, smoothstep(0.60f, 0.80f, up.y + 0.12f * (n - 0.5f) - 0.018f * p.y));
	c = mix(c, float3(0.80f, 0.84f, 0.90f), smoothstep(3.9f, 4.9f, p.y + 1.5f * n) * smoothstep(0.55f, 0.78f, up.y));
	c = mix(float3(0.20f, 0.18f, 0.14f), c, smoothstep(0.015f, 0.09f, p.y));        /* the shore */
	c = c * (0.80f + 0.40f * noise2(float2(p.x, p.z) * 23.0f));
	/* does another hill keep the sun away? */
	k = max(dot(up, u.to), 0.0f);
	if (k > 0.0f && t < 45.0f)
	{
		float w = 0.10f + 0.02f * t;

		for (i = 0; i < (quality > 2 ? 22 : 11); i++)
		{
			float3 q = p + u.to * w;
			float a = q.y - ground(float2(q.x, q.z), 4);

			shade = min(shade, 9.0f * a / w + 0.4f);
			if (shade < 0.02f || q.y > 7.0f)
				break;
			w += max(0.12f, a * 0.7f);
		}
		shade = saturate(shade);
	}
	/* clouds have shadows that wander */
	shade *= 0.45f + 0.55f * smoothstep(0.62f, 0.42f, cloud2(float2(p.x, p.z) * 0.11f + float2(0.0f, 0.0f), 3));
	sky = 0.5f + 0.5f * up.y;
	return c * (u.light * (2.5f * k * shade) + (u.sky * 0.55f + u.low * 0.35f) * sky + u.light * (0.12f * saturate(-dot(up, float3(u.to.x, 0.0f, u.to.z)))));
}

/* the air between: blue far away, warm near the sun, and mist that lies on the water */
FN float3 haze(float3 c, float3 o, float3 d, float t, SUN u, float time)
{
	float f = 1.0f - exp(-0.00050f * t * t - 0.0045f * t), k = pow(max(dot(d, u.to), 0.0f), 7.0f), m = 0.0f;
	float3 far = mix(mix(u.low, u.sky, 0.30f), u.light, 0.45f * k);
	int i;

	c = mix(c, far, saturate(f) * 0.92f);
	for (i = 0; i < 5; i++)
	{
		float w = t * ((float)i + 0.5f) / 5.0f;
		float3 p = o + d * w;

		m += exp(-max(p.y, 0.0f) * 4.2f) * smoothstep(0.38f, 0.72f, cloud2(float2(p.x * 0.35f + time * 0.03f, p.z * 0.22f), 3)) * smoothstep(3.0f, 16.0f, w);
	}
	m = 1.0f - exp(-m * min(t, 40.0f) * 0.016f);
	return mix(c, mix(u.low, float3(1.0f), 0.25f) * 0.80f + u.light * (0.25f * k), m * (0.80f - 0.45f * u.up));
}

FN float3 view(float3 o, float3 d, SUN u, LIVE s, int depth)
{
	int fine = s.quality > 2 ? 7 : 5;
	float t = walk(o, d, s.quality > 2 ? 260 : s.quality > 1 ? 170 : 110, fine, 0.02f);

	if (t < 0.0f)
	{
		float3 c = heaven(d, u, s.time, s.quality > 1 ? 6 : 5);

		return d.y < 0.12f ? haze(c, o, d, FAR_AWAY * (1.0f - 5.0f * max(d.y, 0.0f)), u, s.time) : c;
	}
	return haze(hill(o + d * t, d, t, u, s.quality), o, d, t, u, s.time);
}

float3 scene(float2 p, LIVE s)
{
	SUN u = sun_at(s);
	float along = s.time * 0.05f, z = 1.5f + 2.0f * sin(along * 0.7f), water, t, fall;
	float3 o = float3(winding(z) * 0.8f + 0.25f * sin(along) + s.turn * 0.5f, 0.42f + 0.05f * sin(along * 1.3f), z), d, c;
	float a = 0.10f * sin(along * 0.9f) + s.turn * 0.5f;

	d = normalize(float3(p.x * 0.62f, p.y * 0.62f + 0.13f + s.look * 0.25f, 1.0f));
	d = float3(d.x * cos(a) + d.z * sin(a), d.y, d.z * cos(a) - d.x * sin(a));
	water = d.y < -0.0005f ? -o.y / d.y : FAR_AWAY * 2.0f;
	t = water < FAR_AWAY ? walk(o, d, s.quality > 1 ? 150 : 100, 5, 0.02f) : -1.0f;
	if (water < FAR_AWAY && (t < 0.0f || t > water))
	{
		/* the loch: small waves, and the picture of all of it in them */
		float3 w = o + d * water, n, r;
		float k = 1.0f / (1.0f + water * water * 0.02f), e = 0.02f + 0.004f * water;
		float2 q = float2(w.x * 3.0f, w.z * 1.1f) + float2(s.time * 0.10f, s.time * 0.16f);
		float wind = 0.35f + 0.9f * smoothstep(0.40f, 0.65f, cloud2(float2(w.x, w.z) * 0.22f + float2(s.time * 0.02f, 0.0f), 3));
		float m = cloud2(q * 2.0f, 4);

		n = normalize(float3((m - cloud2((q + float2(e, 0.0f)) * 2.0f, 4)) * 0.045f * wind * k / e, 1.0f,
		                     (m - cloud2((q + float2(0.0f, e)) * 2.0f, 4)) * 0.045f * wind * k / e));
		r = reflect(d, n);
		r.y = abs(r.y) + 0.002f;
		c = view(float3(w.x, 0.002f, w.z), normalize(r), u, s, 1);
		fall = 0.03f + 0.97f * pow(1.0f - saturate(-dot(d, n)), 4.0f);
		c = mix(float3(0.012f, 0.040f, 0.045f) * (0.5f + u.up), c, 0.25f + 0.72f * fall);
		c += u.light * (1.6f * pow(max(dot(normalize(r), u.to), 0.0f), 900.0f));
		c = haze(c, o, d, water, u, s.time);
	}
	else if (t > 0.0f)
		c = haze(hill(o + d * t, d, t, u, s.quality), o, d, t, u, s.time);
	else
		c = view(o, d, u, s, 0);
	/* as film does: light parts do not end at once */
	c = c * 0.80f;
	c = (c * (2.51f * c + 0.03f)) / (c * (2.43f * c + 0.59f) + 0.14f);
	c = powers(c, 0.4545f);
	return c * (1.0f - 0.10f * dot(p, p) * 0.4f);
}
