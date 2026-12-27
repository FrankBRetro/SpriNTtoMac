/*
 * sea.h - at the bottom of the sea: the wreck of a pirate ship, sharks, a shoal of fish
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Everything has a distance to each place (map()); a ray goes on by as much as is free around
 * it.  Water takes the red out of the light first, and after some 25 metres all of it.
 */
#define SURFACE 11.0f
#define SEE 34.0f

#define M_GROUND 0.0f
#define M_WOOD   1.0f
#define M_SHARK  2.0f
#define M_FISH   3.0f
#define M_WEED   4.0f
#define M_CLOTH  5.0f
#define M_LETTER 7.0f

FN float2 nearer(float2 a, float2 b) { return a.x < b.x ? a : b; }
FN float round_min(float a, float b, float k) { float h = saturate(0.5f + 0.5f * (b - a) / k); return mix(b, a, h) - k * h * (1.0f - h); }

FN float rod(float3 p, float3 a, float3 b, float r)
{
	float3 q = p - a, d = b - a;

	return length(q - d * saturate(dot(q, d) / dot(d, d))) - r;
}

FN float block(float3 p, float3 r)
{
	float3 q = float3(abs(p.x), abs(p.y), abs(p.z)) - r;

	return length(float3(max(q.x, 0.0f), max(q.y, 0.0f), max(q.z, 0.0f))) + min(max(q.x, max(q.y, q.z)), 0.0f);
}

/* a flat triangle, its corners in any order; below 0 inside */
FN float cut(float2 p, float2 a, float2 b) { float2 d = b - a, q = p - a; return (d.x * q.y - d.y * q.x) / length(d); }
FN float corner3(float2 p, float2 a, float2 b, float2 c)
{
	float way = cut(c, a, b) > 0.0f ? -1.0f : 1.0f;

	return max(max(cut(p, a, b) * way, cut(p, b, c) * way), cut(p, c, a) * way);
}

/* ---- the ground: sand in ripples, rocks at both sides ---- */

FN float bottom(float2 p, int fine)
{
	float h = 0.55f * noise2(p * 0.16f) + 0.16f * noise2(p * 0.55f), side = abs(p.x + 1.2f * sin(p.y * 0.23f)), rock;

	rock = smoothstep(4.2f, 9.5f, side + 2.6f * (noise2(p * 0.30f + float2(3.0f, 8.0f)) - 0.5f));
	rock *= 0.5f + 3.6f * cloud2(p * 0.42f + float2(11.0f, 2.0f), fine);
	return h - 0.5f + rock * 1.25f;
}

FN float ripples(float2 p) { return 0.018f * sin(p.y * 9.0f + 2.2f * noise2(p * 1.1f) * 3.0f + p.x * 1.4f); }

/* ---- the ship: bow to +x, about 9 long; it lies on its side a little ---- */

FN float3 to_ship(float3 p)
{
	float2 q;

	p = p - float3(1.3f, 0.75f, 13.6f);
	q = spin(float2(p.x, p.z), 0.52f);
	p = float3(q.x, p.y, q.y);
	q = spin(float2(p.y, p.z), -0.30f);
	p = float3(p.x, q.x, q.y);
	q = spin(float2(p.x, p.y), 0.13f);
	return float3(q.x, q.y, p.z);
}

FN float hull_wide(float x, float y)
{
	/* narrow at the bow, flat at the stern, round below */
	float a = saturate((4.6f - x) / 3.6f), b = saturate((x + 4.5f) * 0.9f + 0.55f), deep = saturate((y + 1.35f) / 1.9f);

	return 1.42f * sqrt(a) * min(b, 1.0f) * pow(deep, 0.42f);
}

FN float2 ship(float3 q)
{
	float top, w, d, hole, inside, a, x;
	float2 r;

	d = block(q - float3(0.6f, 1.6f, 0.0f), float3(5.4f, 3.6f, 1.9f));
	if (d > 1.2f)
		return float2(d, M_WOOD);
	top = 0.62f + 1.25f * smoothstep(-2.0f, -2.5f, q.x) + 0.55f * smoothstep(2.4f, 4.4f, q.x);
	w = hull_wide(q.x, q.y);
	d = max(max(abs(q.z) - w, q.y - top), max(-1.35f - q.y, -4.4f - q.x)) * 0.72f;
	inside = max(max(abs(q.z) - w + 0.10f, q.y - top - 0.3f), -4.25f - q.x) * 0.72f;
	/* open above, but for some planks of the deck; torn open where the rock was */
	a = max(q.y - 0.35f, 0.24f - q.y);
	a = max(a, 0.36f - noise2(float2(q.x * 1.9f, floor(q.z * 5.0f) * 3.1f)));
	if (q.x < -2.35f)
		a = min(a, max(q.y - 1.62f, 1.54f - q.y));
	d = max(d, -max(inside, -a * 0.6f));
	hole = length(float2(q.x - 1.35f, (q.y + 0.35f) * 1.25f)) - 0.95f - 0.75f * (noise2(float2(q.x * 3.1f, q.y * 3.1f)) - 0.4f);
	hole = min(hole, length(float2(q.x + 1.25f, (q.y - 0.55f) * 1.3f)) - 0.42f - 0.5f * noise2(float2(q.x * 5.0f, q.y * 5.0f)));
	d = max(d, -max(hole, q.z - 0.1f) * 0.7f);
	/* its ribs are still there */
	x = (fract(q.x * 1.55f) - 0.5f) / 1.55f;
	a = max(max(abs(x) - 0.055f, abs(abs(q.z) - w + 0.13f) - 0.055f), max(q.y - top + 0.15f, -4.2f - q.x));
	d = min(d, max(a, q.x - 4.0f) * 0.7f);
	/* gun ports */
	if (q.x > -2.2f && q.x < 3.0f)
	{
		x = (fract(q.x * 0.95f + 0.2f) - 0.5f) / 0.95f;
		d = max(d, -max(max(abs(x) - 0.15f, abs(q.y - 0.05f) - 0.13f), 0.6f - abs(q.z)));
	}
	/* the rail, the masts: one broken, one long, one that has lost its top; what hangs from them */
	d = min(d, max(max(abs(q.y - top - 0.26f) - 0.035f, abs(abs(q.z) - w) - 0.045f), max(-q.x - 4.3f, 0.30f - noise2(float2(q.x * 1.3f, 9.0f)))) * 0.8f);
	d = min(d, rod(q, float3(-0.9f, -0.8f, 0.0f), float3(-1.15f, 5.1f, 0.12f), 0.105f));
	d = min(d, rod(q, float3(2.3f, -0.6f, 0.0f), float3(2.42f, 3.0f, -0.10f), 0.090f));
	d = min(d, rod(q, float3(2.42f, 3.0f, -0.10f), float3(3.75f, 1.9f, -1.05f), 0.070f));
	d = min(d, rod(q, float3(-3.3f, 1.0f, 0.0f), float3(-3.5f, 3.5f, 0.05f), 0.075f));
	d = min(d, rod(q, float3(4.1f, 1.05f, 0.0f), float3(6.0f, 1.95f, 0.05f), 0.070f));
	d = min(d, rod(q, float3(-1.08f, 3.65f, -1.75f), float3(-1.02f, 3.35f, 1.65f), 0.055f));
	d = min(d, rod(q, float3(2.36f, 2.15f, -1.25f), float3(2.40f, 2.30f, 1.15f), 0.045f));
	/* the lookout, ropes */
	a = length(float2(q.x + 1.12f, q.z - 0.1f));
	d = min(d, max(abs(a - 0.27f - 0.07f * (q.y - 4.3f)) - 0.025f, abs(q.y - 4.32f) - 0.17f));
	d = min(d, max(a - 0.27f, abs(q.y - 4.16f) - 0.025f));
	d = min(d, min(rod(q, float3(-1.12f, 4.5f, 0.1f), float3(-0.4f, 0.8f, -1.35f), 0.016f), rod(q, float3(-1.12f, 4.5f, 0.1f), float3(-1.7f, 0.8f, -1.35f), 0.016f)));
	d = min(d, rod(q, float3(-1.12f, 4.5f, 0.1f), float3(2.40f, 2.9f, -0.1f), 0.016f));
	r = float2(d, M_WOOD);

	/* sails: rags; the flag */
	a = q.x + 1.05f + 0.16f * sin(q.z * 2.0f + 1.0f) * saturate(3.6f - q.y);
	x = (3.50f - q.y) / 1.9f;
	w = max(max(abs(a) - 0.018f, abs(q.z) - 1.35f + 0.25f * x), max(-x, x - 0.45f - 0.75f * noise2(float2(q.z * 2.7f, 4.0f))));
	w = max(w, 0.34f - noise2(float2(q.z * 2.4f + 3.0f, q.y * 2.4f)));
	r = nearer(r, float2(w * 0.55f, M_CLOTH));
	r = nearer(r, float2(block(q - float3(-1.72f, 4.88f, 0.12f + 0.07f * sin(q.x * 5.0f)), float3(0.52f, 0.30f, 0.010f)) * 0.7f, M_CLOTH + 0.5f));
	return r;
}

/* ---- the name: eleven letters of heavy wood, one behind the other, that sink into the sand ---- */

#define PITCH 0.90f
#define LARGE 1.18f
#define WORD_AT float2(-3.75f, 4.70f)
#define WORD_TO float2(0.790f, 0.613f)

FN float hoop(float2 p, float2 at, float r) { return abs(length(p - at) - r); }
FN float bar(float2 p, float2 a, float2 b) { float2 q = p - a, d = b - a; return length(q - d * saturate(dot(q, d) / dot(d, d))); }

/* the middle of the strokes: x to the right, 0 is the middle of the letter, y up from the line */
FN float letter(int n, float2 p)
{
	float d;

	if (n == 0)                     /* S */
		return min(max(hoop(p, float2(0.0f, 0.67f), 0.205f), min(p.x + 0.02f, 0.80f - p.y)), max(hoop(p, float2(0.0f, 0.26f), 0.205f), min(0.02f - p.x, p.y - 0.13f)));
	if (n == 1)                     /* p */
		return min(bar(p, float2(-0.20f, -0.40f), float2(-0.20f, 0.52f)), hoop(p, float2(0.0f, 0.29f), 0.205f));
	if (n == 2)                     /* r */
		return min(bar(p, float2(-0.14f, -0.2f), float2(-0.14f, 0.52f)), max(hoop(p, float2(0.08f, 0.29f), 0.22f), 0.36f - p.y));
	if (n == 3)                     /* i */
		return min(bar(p, float2(0.0f, -0.2f), float2(0.0f, 0.50f)), length(p - float2(0.0f, 0.77f)) - 0.015f);
	if (n == 4)                     /* N */
		return min(min(bar(p, float2(-0.23f, -0.2f), float2(-0.23f, 0.88f)), bar(p, float2(0.23f, -0.2f), float2(0.23f, 0.88f))), bar(p, float2(-0.23f, 0.86f), float2(0.23f, 0.04f)));
	if (n == 5)                     /* T */
		return min(bar(p, float2(-0.29f, 0.86f), float2(0.29f, 0.86f)), bar(p, float2(0.0f, -0.2f), float2(0.0f, 0.86f)));
	if (n == 6)                     /* t */
		return min(min(bar(p, float2(-0.03f, 0.06f), float2(-0.03f, 0.78f)), bar(p, float2(-0.19f, 0.52f), float2(0.17f, 0.52f))), bar(p, float2(-0.03f, 0.06f), float2(0.15f, 0.05f)));
	if (n == 7)                     /* o */
		return hoop(p, float2(0.0f, 0.28f), 0.215f);
	if (n == 8)                     /* M */
	{
		d = min(bar(p, float2(-0.28f, -0.2f), float2(-0.28f, 0.88f)), bar(p, float2(0.28f, -0.2f), float2(0.28f, 0.88f)));
		return min(d, bar(float2(abs(p.x), p.y), float2(0.28f, 0.86f), float2(0.0f, 0.34f)));
	}
	if (n == 9)                     /* a */
		return min(hoop(p, float2(-0.02f, 0.27f), 0.20f), bar(p, float2(0.19f, -0.2f), float2(0.19f, 0.49f)));
	return max(hoop(p, float2(0.02f, 0.28f), 0.215f), min(p.x - 0.02f, 0.20f - abs(p.y - 0.28f)));     /* c */
}

/* x along the word, y up, z towards us; w is the number of the letter */
FN float3 to_word(float3 p)
{
	float2 q = float2(p.x, p.z) - WORD_AT, d = WORD_TO;

	return float3(dot(q, d), p.y, q.x * d.y - q.y * d.x);
}

FN float3 to_letter(float3 q, float n)
{
	float a = hash1(n * 7.0f + 3.0f) - 0.5f, b = hash1(n * 11.0f + 5.0f) - 0.5f, u = (n + 0.5f) * PITCH, side, c = hash1(n * 5.0f + 9.0f) - 0.5f;
	float2 g, d = WORD_TO;

	/* they have gone down one by one: each lies a little beside the line, before it or behind, and turned */
	side = (fract(n * 0.5f) < 0.25f ? -0.24f : 0.24f) + 0.62f * c;
	side *= 1.0f - 0.075f * n;                              /* far away they would hide each other */
	u += 0.13f * a;
	q = float3(q.x - u, q.y - bottom(WORD_AT + d * u + float2(d.y, -d.x) * side, 3) + 0.09f + 0.14f * b, q.z - side) / LARGE;
	g = spin(float2(q.x, q.z), 0.55f * a + 0.22f * c);
	q = float3(g.x, q.y, g.y);
	g = spin(float2(q.x, q.y), a * 0.26f);                  /* none of them stands straight any more */
	q = float3(g.x, g.y, q.z);
	g = spin(float2(q.y, q.z), b * 0.36f);
	return float3(q.x, g.x, g.y);
}

FN float crust(float3 q) { return smoothstep(0.44f, 0.60f, cloud3(q * 3.1f + float3(5.0f), 3)); }

FN float word(float3 p)
{
	float3 q = to_word(p), l;
	float n = floor(q.x / PITCH), d, wall, c;

	d = block(q - float3(5.5f * PITCH, 0.3f, 0.0f), float3(5.5f * PITCH + 0.1f, 1.6f, 1.05f));
	if (d > 0.4f)
		return d;
	n = clamp(n, 0.0f, 10.0f);
	/* not further than a little into the place of the next one */
	wall = PITCH * 0.5f - abs(q.x - (n + 0.5f) * PITCH) + 0.05f;
	wall = q.x < 0.0f || q.x > 11.0f * PITCH ? 1.0f : max(wall, 0.05f);
	l = to_letter(q, n);
	d = letter((int)(n + 0.5f), float2(l.x, l.y)) - 0.078f - 0.012f * noise3(l * 5.0f);
	c = abs(l.z) - 0.115f;
	d = length(float2(max(d + 0.02f, 0.0f), max(c + 0.02f, 0.0f))) + min(max(d, c) + 0.02f, 0.0f) - 0.02f;
	/* barnacles: lumps that sit close together */
	if (d < 0.08f)
	{
		float3 g = l * 15.0f, f = fract(g) - 0.5f;

		d -= crust(l) * (0.010f + 0.026f * smoothstep(0.52f, 0.10f, length(f + (hash3(floor(g)) - 0.5f) * 0.3f)));
	}
	return min(d * 0.62f * LARGE, wall);
}

/* ---- sharks: they circle around the wreck ---- */

FN float3 to_shark(float3 p, float t, float n)
{
	float a = t * (0.085f + 0.014f * n) * (n > 1.5f ? -1.0f : 1.0f) + n * 2.35f, r = 4.6f + 1.5f * n;
	float3 q = p - float3(0.6f + r * 1.25f * cos(a), 3.1f + 1.25f * n + 0.5f * sin(a * 1.7f + n), 10.8f + r * 0.85f * sin(a));
	float2 d = float2(-1.25f * sin(a), 0.85f * cos(a)) * (n > 1.5f ? -1.0f : 1.0f), g;

	d = d / length(d);
	/* x along the way it goes, z to its side; it leans into the turn */
	q = float3(q.x * d.x + q.z * d.y, q.y, -q.x * d.y + q.z * d.x);
	g = spin(float2(q.y, q.z), n > 1.5f ? 0.16f : -0.16f);
	q = float3(q.x, g.x, g.y);
	q.z += 0.16f * sin(q.x * 1.5f + t * 2.3f + n * 2.0f) * smoothstep(0.7f, -1.5f, q.x);
	return q;
}

FN float shark(float3 q)
{
	float d = length(q) - 1.9f, x, r, y, s;

	if (d > 0.5f)
		return d;
	/* the body: a point in front, thickest behind the head, thin before the tail */
	x = saturate((q.x + 1.45f) / 2.95f);
	r = 0.40f * pow(x, 0.70f) * pow(1.0f - x, 0.50f) * 1.52f + 0.018f;
	y = q.y + 0.05f * smoothstep(0.9f, 1.5f, q.x);
	d = length(float2(y * (y > 0.0f ? 0.98f : 1.12f), q.z * 1.12f)) - r;
	d = max(d, abs(q.x - 0.02f) - 1.50f);
	/* fins, thinner to their ends */
	s = abs(q.z) - 0.030f + 0.05f * saturate(q.y - 0.3f);
	d = round_min(d, max(corner3(float2(q.x + 0.30f * max(q.y - 0.3f, 0.0f), q.y), float2(-0.16f, 0.22f), float2(-0.10f, 0.82f), float2(0.50f, 0.22f)), s), 0.05f);
	d = min(d, max(corner3(float2(q.x, q.y), float2(-1.02f, 0.08f), float2(-1.10f, 0.26f), float2(-0.86f, 0.08f)), abs(q.z) - 0.012f));
	d = min(d, max(corner3(float2(q.x, q.y), float2(-0.95f, -0.07f), float2(-1.03f, -0.24f), float2(-0.76f, -0.08f)), abs(q.z) - 0.012f));
	d = round_min(d, max(corner3(float2(q.x, q.y), float2(-1.52f, 0.02f), float2(-2.02f, 0.78f), float2(-1.24f, 0.05f)), abs(q.z) - 0.022f), 0.03f);
	d = round_min(d, max(corner3(float2(q.x, q.y), float2(-1.50f, 0.04f), float2(-1.78f, -0.42f), float2(-1.22f, 0.00f)), abs(q.z) - 0.020f), 0.03f);
	/* the two at the sides hang down */
	y = abs(q.z);
	d = round_min(d, max(corner3(float2(q.x, y), float2(0.62f, 0.15f), float2(-0.02f, 1.02f), float2(0.14f, 0.15f)), abs(q.y + 0.12f + 0.32f * (y - 0.2f)) - 0.028f), 0.04f);
	return d * 0.72f;
}

/* ---- a shoal: the same fish in each cell of a grid, in a cloud that changes its shape ---- */

FN float shoal(float3 p, float t)
{
	float a = -t * 0.11f, d, n, x;
	float3 at = float3(-1.6f + 5.0f * cos(a), 3.3f + 0.8f * sin(t * 0.17f), 9.6f + 3.2f * sin(a)), q = p - at, v, f;
	float2 way = float2(5.0f * sin(a), -3.2f * cos(a)), g;

	d = length(q * float3(0.50f, 1.15f, 0.62f)) - 1.35f - 0.40f * sin(q.x * 1.3f + t * 0.5f) * cos(q.z * 1.7f - t * 0.3f);
	if (d > 0.35f)
		return d;
	way = way / length(way);
	q = float3(q.x * way.x + q.z * way.y, q.y, -q.x * way.y + q.z * way.x);
	q = q + float3(0.07f * sin(t * 1.1f + q.z * 2.0f), 0.06f * sin(q.x * 2.1f + t * 1.4f), 0.0f);
	v = floor(q / float3(0.40f, 0.21f, 0.28f));
	f = q - (v + 0.5f) * float3(0.40f, 0.21f, 0.28f);
	/* never further than a little into the next cell */
	x = min(0.20f - abs(f.x), min(0.105f - abs(f.y), 0.14f - abs(f.z))) + 0.030f;
	n = hash3(v);
	if (n < 0.45f)
		return max(x, d);
	f = f - float3((n - 0.72f) * 0.40f, (fract(n * 17.0f) - 0.5f) * 0.10f, (fract(n * 61.0f) - 0.5f) * 0.15f);
	f = f / (0.62f + 0.30f * fract(n * 37.0f));
	f.z += 0.014f * sin(f.x * 18.0f + t * 11.0f + n * 40.0f) * smoothstep(0.08f, -0.14f, f.x);
	way.x = saturate((f.x + 0.115f) / 0.225f);
	n = length(float2(f.y * 0.60f, f.z)) - 0.026f * pow(way.x, 0.75f) * sqrt(1.0f - way.x) * 1.45f - 0.002f;
	n = max(n, abs(f.x) - 0.112f);
	g = float2(f.x + 0.112f, abs(f.y));
	n = min(n, max(max(g.y - 0.012f + 0.85f * g.x, -(g.x + 0.052f - g.y * 0.35f)), max(abs(f.z) - 0.004f, g.x - 0.03f)));
	return max(min(n * 0.50f, x), d);
}

/* weed: tall leaves near the rocks, that lean with the water */
FN float weeds(float3 p, float t)
{
	float2 g = float2(p.x, p.z) / 0.74f, v = floor(g), f = (g - v - 0.5f) * 0.74f;
	float n = hash2(v + float2(5.0f, 77.0f)), h, y, d, wall = 0.37f - max(abs(f.x), abs(f.y)) + 0.060f, side = abs(p.x + 1.2f * sin(p.z * 0.23f));

	if (side < 2.6f)
		return 2.95f - side;                    /* (not less than a good step, or a ray along the edge never ends) */
	if (p.y > 5.9f)
		return p.y - 5.6f;
	if (n < 0.66f + 0.25f * noise2(v * 0.35f))
		return wall;
	{
		/* none in front of the letters */
		float3 w = to_word(float3((v.x + 0.5f) * 0.74f, 0.0f, (v.y + 0.5f) * 0.74f));

		if (w.x > -1.2f && w.x < 11.6f * PITCH && w.z > -0.9f && w.z < 6.0f)
			return wall;
	}
	y = p.y - bottom((v + 0.5f) * 0.74f, 3);
	h = 0.8f + 3.6f * fract(n * 23.0f) * fract(n * 91.0f);
	f = f + float2(0.17f * sin(y * 0.8f + t * 0.8f + n * 30.0f), 0.12f * sin(y * 0.6f + t * 0.6f + n * 50.0f)) * saturate(y * 0.45f);
	/* a thin stem, and leaves one after the other, each to another side */
	d = length(f) - 0.007f;
	{
		float k = y / 0.17f, i = floor(k), w = 0.25f * saturate((h - y) * 0.9f + 0.25f);
		float2 l = spin(f, i * 2.4f + n * 9.0f);
		float u = (l.x - 0.012f) / (w + 0.02f), rise = (k - i - 0.5f) * 0.17f - 0.55f * l.x + 0.055f + 1.3f * l.x * l.x;

		if (u > 0.0f && u < 1.0f)
			d = min(d, max(abs(rise) - 0.036f * sqrt(u * (1.0f - u)) * 2.0f, abs(l.y + 0.10f * l.x * sin(i + t)) - 0.005f));
	}
	return min(max(d, y - h) * 0.55f, wall);
}

/* thin 0: without the small things, for shadows */
FN float2 map(float3 p, float t, int fine, int thin)
{
	float2 r = float2((p.y - bottom(float2(p.x, p.z), fine)) * 0.62f, M_GROUND);
	int i;

	r = nearer(r, ship(to_ship(p)));
	r = nearer(r, float2(word(p), M_LETTER));
	for (i = 0; i < 3; i++)
		r = nearer(r, float2(shark(to_shark(p, t, (float)i)), M_SHARK + 0.1f * (float)i));
	if (thin == 0)
		return r;
	r = nearer(r, float2(shoal(p, t), M_FISH));
	r = nearer(r, float2(weeds(p, t), M_WEED));
	return r;
}

/* the net of light that the waves throw down: q is where a ray of the sun comes through the surface */
FN float net(float2 p, float t)
{
	float2 a = p * 0.85f + float2(t * 0.10f, t * 0.06f), b;
	float n, m;

	a = a + float2(0.5f * noise2(p * 0.7f + float2(0.0f, t * 0.17f)), 0.5f * noise2(p * 0.7f + float2(9.0f, -t * 0.15f)));
	b = spin(a, 1.1f) * 1.7f + float2(3.0f, t * 0.09f);
	n = 1.0f - abs(2.0f * noise2(a) - 1.0f);
	m = 1.0f - abs(2.0f * noise2(b) - 1.0f);
	return pow(n, 5.0f) * 0.9f + pow(m, 6.0f) * 0.7f + pow(n * m, 3.0f) * 1.3f;
}

FN float3 deep_water(float3 d)
{
	float up = saturate(d.y * 0.75f + 0.36f);

	return mix(float3(0.001f, 0.013f, 0.050f), float3(0.010f, 0.098f, 0.262f), up * up * (1.4f - 0.4f * up));
}

float3 scene(float2 p, LIVE s)
{
	float t = s.time, a = 0.07f * sin(t * 0.045f) + 0.5f * s.turn, w = 0.0f, h = 1.0f, shaft = 0.0f, far, k;
	float3 o = float3(-0.8f + 0.7f * sin(t * 0.031f), 1.75f + 0.22f * sin(t * 0.23f), 1.2f * sin(t * 0.027f)), d, c, sun = normalize(float3(-0.30f, 1.0f, 0.20f)), water;
	float2 r = float2(0.0f), q;
	int i, steps = s.quality > 2 ? 170 : s.quality > 1 ? 130 : 100, fine = s.quality > 1 ? 5 : 4, hit = 0;

	q = spin(p, 0.02f * sin(t * 0.19f));
	/* as much to the left and right on each kind of screen: the whole name */
	k = max(0.70f, 1.22f * (float)s.h / (float)s.w);
	d = normalize(float3(q.x * k, q.y * k + 0.07f + 0.4f * s.look, 1.0f));
	d = float3(d.x * cos(a) + d.z * sin(a), d.y, d.z * cos(a) - d.x * sin(a));
	water = deep_water(d);
	w = 0.10f;
	for (i = 0; i < steps; i++)
	{
		r = map(o + d * w, t, fine, 1);
		h = r.x;
		if (h < 0.0016f * w + 0.001f)
		{
			hit = 1;
			break;
		}
		w += h;
		if (w > SEE)
			break;
	}
	far = d.y > 0.01f ? (SURFACE - o.y) / d.y : 1000.0f;
	if (hit == 1 && w < far)
	{
		float3 x = o + d * w, n, m, e;
		float f = 0.0025f + 0.0011f * w, light, sky, shine = 0.0f;

		n = normalize(float3(map(x + float3(f, 0.0f, 0.0f), t, fine, 1).x - map(x - float3(f, 0.0f, 0.0f), t, fine, 1).x,
		                     map(x + float3(0.0f, f, 0.0f), t, fine, 1).x - map(x - float3(0.0f, f, 0.0f), t, fine, 1).x,
		                     map(x + float3(0.0f, 0.0f, f), t, fine, 1).x - map(x - float3(0.0f, 0.0f, f), t, fine, 1).x));
		if (r.y < 0.5f)                         /* sand, rock, and what grows on it */
		{
			float2 g = float2(x.x, x.z);
			float rock = smoothstep(3.6f, 5.6f, abs(x.x + 1.2f * sin(x.z * 0.23f)) + 2.6f * (noise2(g * 0.30f + float2(3.0f, 8.0f)) - 0.5f)), grain = noise2(g * 31.0f);

			k = ripples(g + float2(0.0f, 0.02f)) - ripples(g);
			n = normalize(n + float3(0.0f, 0.0f, -k * 26.0f * (1.0f - rock)));
			e = mix(float3(0.60f, 0.53f, 0.39f), float3(0.76f, 0.69f, 0.53f), grain) * (0.85f + 0.25f * noise2(g * 3.0f));
			m = mix(float3(0.15f, 0.14f, 0.13f), float3(0.31f, 0.28f, 0.22f), cloud3(x * 2.3f, 4));
			k = cloud3(x * 2.7f + float3(7.0f), 4);
			m = mix(m, float3(0.50f, 0.13f, 0.17f), smoothstep(0.52f, 0.60f, k) * smoothstep(0.25f, 0.6f, n.y));
			m = mix(m, float3(0.52f, 0.36f, 0.10f), smoothstep(0.54f, 0.62f, cloud3(x * 3.9f + float3(3.0f), 3)));
			m = mix(m, float3(0.13f, 0.25f, 0.11f), smoothstep(0.50f, 0.64f, cloud3(x * 5.3f, 3)) * smoothstep(0.1f, 0.6f, n.y));
			/* small lumps, as coral has them */
			m = m * (0.55f + 0.75f * noise3(x * 13.0f));
			n = normalize(n + (float3(noise3(x * 6.0f), noise3(x * 6.0f + float3(9.0f)), noise3(x * 6.0f + float3(4.0f))) - 0.5f) * (0.9f * rock));
			e = mix(e, m, rock);
		}
		else if (r.y < 1.5f)                    /* wood: planks, worms, weed */
		{
			float3 g = to_ship(x);

			k = fract(g.y * 5.2f);
			e = mix(float3(0.13f, 0.095f, 0.065f), float3(0.31f, 0.24f, 0.165f), noise3(float3(g.x * 1.6f, floor(g.y * 5.2f) * 3.7f, g.z * 9.0f)));
			e = e * (0.42f + 0.58f * smoothstep(0.0f, 0.12f, k) * smoothstep(1.0f, 0.92f, k)) * (0.70f + 0.60f * noise3(float3(g.x * 3.0f, g.y * 26.0f, g.z * 3.0f)));
			e = mix(e, float3(0.12f, 0.19f, 0.085f), 0.85f * smoothstep(0.46f, 0.62f, cloud3(x * 1.9f, 4) + 0.20f * max(n.y, 0.0f)));
			e = mix(e, float3(0.40f, 0.33f, 0.26f), 0.7f * smoothstep(0.64f, 0.70f, noise3(x * 11.0f)));
			n = normalize(n + (float3(noise3(x * 9.0f), noise3(x * 9.0f + float3(9.0f)), noise3(x * 9.0f + float3(4.0f))) - 0.5f) * 0.7f);
		}
		else if (r.y < 2.5f)                    /* grey above, white below */
		{
			float3 g = to_shark(x, t, floor((r.y - 2.0f) * 10.0f + 0.5f));

			k = g.y + 0.07f + 0.035f * sin(g.x * 5.0f) + 0.03f * noise3(g * 7.0f);
			e = mix(float3(0.60f, 0.63f, 0.62f), float3(0.165f, 0.185f, 0.20f), smoothstep(-0.05f, 0.05f, k));
			e = e * (0.86f + 0.22f * cloud3(g * 5.0f, 3));
			if (g.x > 0.48f && g.x < 0.88f && abs(g.y - 0.02f) < 0.17f)
				e = e * (1.0f - 0.72f * smoothstep(0.17f, 0.08f, abs(fract((g.x + g.y * 0.25f) * 12.5f) - 0.5f)));
			k = length(float3(g.x - 1.17f, g.y - 0.055f, 0.0f));
			e = mix(e, float3(0.008f), smoothstep(0.036f, 0.028f, k));
			/* the mouth is below */
			k = abs(length(float2(g.x - 0.90f, g.z * 1.05f)) - 0.27f);
			if (g.y < -0.09f && g.x > 0.92f)
				e = mix(e, float3(0.05f, 0.02f, 0.025f), smoothstep(0.022f, 0.010f, k));
			shine = 0.25f;
		}
		else if (r.y < 3.5f)
		{
			e = mix(float3(0.62f, 0.66f, 0.66f), float3(0.16f, 0.24f, 0.28f), smoothstep(-0.2f, 0.7f, n.y));
			shine = 1.1f;
		}
		else if (r.y < 4.5f)
			e = float3(0.21f, 0.23f, 0.060f) * (0.8f + 0.5f * noise2(float2(x.y * 7.0f, x.x * 3.0f)));
		else if (r.y < 5.3f)
			e = float3(0.33f, 0.31f, 0.24f) * (0.5f + 0.7f * cloud3(x * 3.0f, 4));
		else if (r.y > 6.5f)                    /* the letters: old beams, and what has settled there */
		{
			float3 g = to_word(x), v;

			g = to_letter(g, clamp(floor(g.x / PITCH), 0.0f, 10.0f));
			k = fract(g.y * 7.0f);
			e = mix(float3(0.16f, 0.110f, 0.070f), float3(0.42f, 0.315f, 0.205f), noise3(float3(g.x * 3.0f, floor(g.y * 7.0f) * 5.3f, g.z * 4.0f)));
			e = e * (0.50f + 0.50f * smoothstep(0.0f, 0.13f, k)) * (0.65f + 0.70f * noise3(float3(g.x * 5.0f, g.y * 55.0f, g.z * 5.0f)));
			e = mix(e, float3(0.13f, 0.21f, 0.085f), 0.65f * smoothstep(0.50f, 0.64f, cloud3(x * 2.7f, 3)));
			v = g * 15.0f;
			k = length(fract(v) - 0.5f + (hash3(floor(v)) - 0.5f) * 0.3f);
			/* pale cones with a dark mouth */
			e = mix(e, mix(float3(0.10f, 0.095f, 0.085f), float3(0.74f, 0.71f, 0.62f), smoothstep(0.08f, 0.20f, k)) * (0.70f + 0.35f * hash3(floor(v) + float3(3.0f))) * smoothstep(0.75f, 0.42f, k), 0.92f * smoothstep(0.35f, 0.75f, crust(g)));
			n = normalize(n + (float3(noise3(x * 13.0f), noise3(x * 13.0f + float3(9.0f)), noise3(x * 13.0f + float3(4.0f))) - 0.5f) * 0.6f);
		}
		else                                    /* the flag */
		{
			float3 g = to_ship(x);
			float2 v = float2((g.x + 1.72f) / 0.30f, (g.y - 4.88f) / 0.30f), u = v + float2(0.0f, 0.38f);

			e = float3(0.022f, 0.022f, 0.026f);
			k = min(length(v - float2(0.0f, 0.10f)) - 0.36f, max(abs(v.x) - 0.19f, abs(v.y + 0.28f) - 0.13f));
			k = max(k, -min(length(float2(abs(v.x) - 0.15f, v.y - 0.08f)) - 0.10f, length(v + float2(0.0f, 0.10f)) - 0.045f));
			k = min(k, max(min(abs(u.x * 0.38f - u.y), abs(u.x * 0.38f + u.y)) - 0.062f, abs(u.x) - 0.66f));
			e = mix(e, float3(0.52f, 0.53f, 0.46f), smoothstep(0.04f, -0.02f, k)) * (0.7f + 0.5f * noise3(x * 8.0f));
		}

		/* the sun through the waves, the light of all the water, and what is near keeps it away */
		q = float2(x.x, x.z) - float2(sun.x, sun.z) * ((SURFACE - x.y) / sun.y);
		light = saturate(dot(n, sun));
		if (light > 0.0f)
		{
			float g = 0.12f;

			for (i = 0; i < (s.quality > 1 ? 12 : 7); i++)
			{
				float v = map(x + n * 0.02f + sun * g, t, 3, 0).x;

				light = min(light, light * saturate(0.25f + 7.0f * v / g));
				g += clamp(v, 0.10f, 0.9f);
			}
		}
		sky = 0.40f + 0.60f * saturate(0.5f + 0.5f * n.y);
		sky *= saturate(0.30f + 1.8f * map(x + n * 0.38f, t, 3, 0).x);
		c = e * (float3(1.05f, 1.20f, 1.42f) * (light * (0.50f + 1.10f * net(q, t))) + float3(0.06f, 0.18f, 0.38f) * sky + float3(0.03f, 0.06f, 0.10f));
		c += float3(0.55f, 0.82f, 1.1f) * (shine * pow(saturate(dot(reflect(d, n), sun)), 14.0f) * (0.3f + net(q, t)));
		/* the way to the eye, red goes first */
		c = float3(c.x * exp(-w * 0.165f), c.y * exp(-w * 0.100f), c.z * exp(-w * 0.062f));
		k = 1.0f - exp(-w * 0.090f);
		c += water * k;
	}
	else
	{
		c = water;
		if (d.y > 0.02f && far < SEE * 1.3f)
		{
			/* the surface from below: the sky through a round window, waves around it */
			float3 x = o + d * far;
			float2 g = float2(x.x, x.z);
			float m = cloud2(g * 0.55f + float2(t * 0.16f, t * 0.11f), 4), l = net(g, t);

			k = smoothstep(0.50f, 0.86f, d.y + (m - 0.47f) * 0.55f);
			c = mix(c, float3(0.24f, 0.47f, 0.84f) * (0.60f + 0.9f * l) + float3(1.4f, 1.5f, 1.6f) * pow(saturate(dot(d, sun)), 26.0f), (0.12f + 0.75f * k + 0.18f * l) * exp(-far * 0.055f));
		}
	}

	/* shafts of light between the eye and there */
	far = min(w, 20.0f);
	k = hash2(floor(p * 531.0f));
	for (i = 0; i < (s.quality > 1 ? 14 : 9); i++)
	{
		float g = far * ((float)i + k) / (s.quality > 1 ? 14.0f : 9.0f);
		float3 x = o + d * g;

		q = float2(x.x, x.z) - float2(sun.x, sun.z) * ((SURFACE - x.y) / sun.y);
		h = noise2(q * 0.62f + float2(t * 0.07f, 0.0f)) * noise2(q * 1.45f - float2(0.0f, t * 0.10f));
		shaft += smoothstep(0.20f, 0.62f, h) * exp(-g * 0.075f) * (0.30f + 0.70f * saturate(x.y / SURFACE));
	}
	c += float3(0.11f, 0.33f, 0.68f) * (shaft * far / (s.quality > 1 ? 14.0f : 9.0f) * 0.115f * (0.35f + 0.65f * pow(saturate(dot(d, sun) * 0.5f + 0.5f), 2.0f)));

	/* dust in the water, near */
	for (i = 0; i < 2; i++)
	{
		q = p * (13.0f + 9.0f * (float)i) + float2(t * 0.10f * (float)(i + 1) + 5.0f * (float)i, t * 0.05f);
		h = hash2(floor(q));
		if (h > 0.90f)
			c += float3(0.17f, 0.25f, 0.36f) * (0.45f * smoothstep(0.13f, 0.0f, length(fract(q) - float2(0.3f + 0.4f * fract(h * 77.0f), 0.3f + 0.4f * fract(h * 333.0f)))));
	}
	c = c * 1.05f;
	c = (c * (2.51f * c + 0.03f)) / (c * (2.43f * c + 0.59f) + 0.14f);
	c = powers(c, 0.4545f);
	return c * (1.0f - 0.07f * dot(p, p));
}
