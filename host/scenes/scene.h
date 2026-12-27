/*
 * scene.h - live pictures: a function of a place and a time gives a colour
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each scene is a small file next to this one, with one function:
 *
 *     float3 scene(float2 p, LIVE s)
 *
 * p.x goes from -aspect to aspect and p.y from -1 at the bottom to 1 at the top; the colour
 * is 0 to 1 for red, green and blue.  The same text is Metal (mac/gpu.m has the GPU do it) and
 * C++ (host/live.cpp: for the still picture, and for the tests).  So: only what is below, no
 * swizzles but .x .y .z, everything by value, and an f behind each number that is not whole.
 */
#ifndef SCENE_H
#define SCENE_H

#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
/* (Metal only says what this gives if a is less than b) */
static inline float smooth_(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }
#define smoothstep(a, b, x) smooth_(a, b, x)
#define FN static inline
#else
#include <cmath>
#include <cstdint>
#define FN static inline
typedef uint32_t uint;
struct float2 { float x, y; float2() : x(0), y(0) {} float2(float a) : x(a), y(a) {} float2(float a, float b) : x(a), y(b) {} };
struct float3 { float x, y, z; float3() : x(0), y(0), z(0) {} float3(float a) : x(a), y(a), z(a) {} float3(float a, float b, float c) : x(a), y(b), z(c) {} };
#define V2(OP) FN float2 operator OP(float2 a, float2 b) { return float2(a.x OP b.x, a.y OP b.y); } \
               FN float2 operator OP(float2 a, float b) { return float2(a.x OP b, a.y OP b); } \
               FN float2 operator OP(float a, float2 b) { return float2(a OP b.x, a OP b.y); }
#define V3(OP) FN float3 operator OP(float3 a, float3 b) { return float3(a.x OP b.x, a.y OP b.y, a.z OP b.z); } \
               FN float3 operator OP(float3 a, float b) { return float3(a.x OP b, a.y OP b, a.z OP b); } \
               FN float3 operator OP(float a, float3 b) { return float3(a OP b.x, a OP b.y, a OP b.z); }
V2(+) V2(-) V2(*) V2(/) V3(+) V3(-) V3(*) V3(/)
FN float2 operator-(float2 a) { return float2(-a.x, -a.y); }
FN float3 operator-(float3 a) { return float3(-a.x, -a.y, -a.z); }
template <class T> static inline T &operator+=(T &a, T b) { a = a + b; return a; }
FN float3 &operator*=(float3 &a, float3 b) { a = a * b; return a; }
FN float3 &operator*=(float3 &a, float b) { a = a * b; return a; }
FN float2 &operator*=(float2 &a, float b) { a = a * b; return a; }
FN float sin(float a, int) { return sinf(a); }
#define sin(a) sinf(a)
#define cos(a) cosf(a)
#define exp(a) expf(a)
#define pow(a, b) powf(a, b)
#define sqrt(a) sqrtf(a)
#define atan2(a, b) atan2f(a, b)
FN float floor_(float a) { return floorf(a); }
FN float2 floor_(float2 a) { return float2(floorf(a.x), floorf(a.y)); }
FN float3 floor_(float3 a) { return float3(floorf(a.x), floorf(a.y), floorf(a.z)); }
#define floor(a) floor_(a)
FN float fract(float a) { return a - floorf(a); }
FN float2 fract(float2 a) { return a - floor(a); }
FN float3 fract(float3 a) { return a - floor(a); }
FN float abs_(float a) { return fabsf(a); }
#define abs(a) abs_(a)
FN float min(float a, float b) { return a < b ? a : b; }
FN float max(float a, float b) { return a > b ? a : b; }
FN float clamp(float a, float b, float c) { return a < b ? b : a > c ? c : a; }
FN float3 clamp(float3 a, float b, float c) { return float3(clamp(a.x, b, c), clamp(a.y, b, c), clamp(a.z, b, c)); }
FN float saturate(float a) { return clamp(a, 0, 1); }
FN float mix(float a, float b, float t) { return a + (b - a) * t; }
FN float3 mix(float3 a, float3 b, float t) { return a + (b - a) * t; }
FN float step(float a, float x) { return x < a ? 0.0f : 1.0f; }
FN float smoothstep(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }
FN float dot(float2 a, float2 b) { return a.x * b.x + a.y * b.y; }
FN float dot(float3 a, float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
FN float length(float2 a) { return sqrtf(dot(a, a)); }
FN float length(float3 a) { return sqrtf(dot(a, a)); }
FN float3 normalize(float3 a) { return a / length(a); }
FN float3 cross(float3 a, float3 b) { return float3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
FN float3 reflect(float3 d, float3 n) { return d - n * (2 * dot(d, n)); }
#endif

#ifdef __METAL_VERSION__
/* Metal has names of its own, winding and many others: in here ours come first.  The scene goes
 * into the same namespace: see mac/gpu.m */
namespace live
{
#endif

typedef struct
{
	int w, h;               /* the picture, in pixels */
	float time;             /* seconds */
	float day;              /* 0 to 1: the time of the day, where a scene knows one: 0.5 is noon; below 0: it goes by */
	int quality;            /* 1 light, for a background, 2, 3 as fine as it gets */
	float turn, look;       /* the mouse in the program that shows it, -1 to 1 */
} LIVE;

/* ---- chance: whole numbers, so that it is the same everywhere ---- */

FN uint h_mix(uint a) { a ^= a >> 16; a *= 0x7feb352du; a ^= a >> 15; a *= 0x846ca68bu; a ^= a >> 16; return a; }
FN float h_one(uint a) { return (float)(a >> 8) * (1.0f / 16777216.0f); }
FN float hash1(float a) { return h_one(h_mix((uint)(int)a + 0x9e3779b9u)); }
FN float hash2(float2 p) { return h_one(h_mix((uint)(int)p.x * 73856093u ^ (uint)(int)p.y * 19349663u)); }
FN float hash3(float3 p) { return h_one(h_mix((uint)(int)p.x * 73856093u ^ (uint)(int)p.y * 19349663u ^ (uint)(int)p.z * 83492791u)); }

FN float noise2(float2 p)
{
	float2 i = floor(p), f = p - i;
	float2 u = f * f * (3.0f - 2.0f * f);

	return mix(mix(hash2(i), hash2(i + float2(1.0f, 0.0f)), u.x),
	           mix(hash2(i + float2(0.0f, 1.0f)), hash2(i + float2(1.0f, 1.0f)), u.x), u.y);
}

/* the same, and how steep it is there: x the height, y and z the slopes */
FN float3 slope2(float2 p)
{
	float2 i = floor(p), f = p - i;
	float2 u = f * f * (3.0f - 2.0f * f), v = 6.0f * f * (1.0f - f);
	float a = hash2(i), b = hash2(i + float2(1.0f, 0.0f)), c = hash2(i + float2(0.0f, 1.0f)), d = hash2(i + float2(1.0f, 1.0f));
	float k = a - b - c + d;

	return float3(a + (b - a) * u.x + (c - a) * u.y + k * u.x * u.y, v.x * ((b - a) + k * u.y), v.y * ((c - a) + k * u.x));
}

FN float noise3(float3 p)
{
	float3 i = floor(p), f = p - i;
	float3 u = f * f * (3.0f - 2.0f * f);
	float a = mix(mix(hash3(i), hash3(i + float3(1.0f, 0.0f, 0.0f)), u.x),
	              mix(hash3(i + float3(0.0f, 1.0f, 0.0f)), hash3(i + float3(1.0f, 1.0f, 0.0f)), u.x), u.y);
	float b = mix(mix(hash3(i + float3(0.0f, 0.0f, 1.0f)), hash3(i + float3(1.0f, 0.0f, 1.0f)), u.x),
	              mix(hash3(i + float3(0.0f, 1.0f, 1.0f)), hash3(i + float3(1.0f, 1.0f, 1.0f)), u.x), u.y);

	return mix(a, b, u.z);
}

/* several of them, finer and finer: about 0 to 1 */
FN float cloud2(float2 p, int n)
{
	float a = 0.5f, sum = 0.0f;
	int i;

	for (i = 0; i < n; i++)
	{
		sum += a * noise2(p);
		p = float2(1.6f * p.x + 1.2f * p.y, -1.2f * p.x + 1.6f * p.y) + float2(17.3f, 9.1f);
		a *= 0.5f;
	}
	return sum;
}

FN float cloud3(float3 p, int n)
{
	float a = 0.5f, sum = 0.0f;
	int i;

	for (i = 0; i < n; i++)
	{
		sum += a * noise3(p);
		p = p * 2.03f + float3(11.7f, 5.3f, 7.9f);
		a *= 0.5f;
	}
	return sum;
}

FN float2 spin(float2 p, float a) { float c = cos(a), s = sin(a); return float2(c * p.x - s * p.y, s * p.x + c * p.y); }
FN float ellipse(float2 p, float2 r) { float k = length(p / r); return (k - 1.0f) * min(r.x, r.y); }
FN float3 powers(float3 a, float b) { return float3(pow(max(a.x, 0.0f), b), pow(max(a.y, 0.0f), b), pow(max(a.z, 0.0f), b)); }

#ifdef __METAL_VERSION__
}
#endif

#endif
