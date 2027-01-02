/*
 * spheres.c - spheres, traced ray by ray, in a window
 *
 * SpriNT. Copyright (C) 2027 Francis C Bullen
 * SPDX-License-Identifier: MIT
 *
 * One source for two processors.  With ncc.sh it is a native program, with the MiNT compiler
 * one for the 68030:
 *     sh ncc.sh SPHERES.PRG examples/spheres.c
 *     m68k-atari-mint-gcc -O3 -ffast-math -m68030 -m68881 -o SPHERE68.PRG examples/spheres.c -lgem
 * The line below the title says how long a picture takes.  "spheres <n>" ends after n pictures and
 * writes the time.  It needs a screen with 32 bits for a pixel.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <gem.h>
#include <mint/osbind.h>
#ifdef __mc68000__
typedef unsigned int pixel;
#define nv_rgb(r, g, b) ((pixel)(r) << 16 | (pixel)(g) << 8 | (pixel)(b))
#define KIND "68030"
static inline float sqrtf(float x)  { float r; __asm__("fsqrt.x %1,%0" : "=f"(r) : "f"(x)); return r; }
static inline float sinf(float x)   { float r; __asm__("fsin.x %1,%0" : "=f"(r) : "f"(x)); return r; }
static inline float cosf(float x)   { float r; __asm__("fcos.x %1,%0" : "=f"(r) : "f"(x)); return r; }
static inline float fabsf(float x)  { return x < 0 ? -x : x; }
static inline float floorf(float x) { int i = (int)x; return i > x ? i - 1 : i; }
#else
#include <math.h>
#include <pthread.h>
typedef uint32_t pixel;
#define KIND "native, 64 bits"
#endif

#define BALLS 5
typedef struct { float x, y, z; } VEC;
static struct { VEC at; float r; VEC colour; float mirror; } ball[BALLS] = {
	{ { 0, 0, 0 }, 1.0f, { 1.0f, 0.35f, 0.25f }, 0.35f },
	{ { 0, 0, 0 }, 0.6f, { 0.3f, 0.6f, 1.0f }, 0.3f },
	{ { 0, 0, 0 }, 0.6f, { 0.4f, 0.9f, 0.4f }, 0.3f },
	{ { 0, 0, 0 }, 0.6f, { 1.0f, 0.8f, 0.2f }, 0.3f },
	{ { 0, 0, 0 }, 0.45f, { 0.9f, 0.9f, 0.95f }, 0.7f }
};
static const VEC light = { -0.48f, 0.74f, -0.47f };
static pixel *image;
static int width, height;
static short vdi_handle;

static inline VEC add(VEC a, VEC b, float k) { VEC r = { a.x + b.x * k, a.y + b.y * k, a.z + b.z * k }; return r; }
static inline float dot(VEC a, VEC b)        { return a.x * b.x + a.y * b.y + a.z * b.z; }

static int hit(VEC from, VEC dir, float *t)
{
	int i, best = -1;

	for (i = 0; i < BALLS; i++)
	{
		VEC o = add(from, ball[i].at, -1);
		float b = dot(o, dir), d = b * b - dot(o, o) + ball[i].r * ball[i].r, s;

		if (d > 0 && (s = -b - sqrtf(d)) > 0.001f && s < *t)
			*t = s, best = i;
	}
	if (dir.y < -0.0001f && (from.y + 1) / -dir.y < *t && (from.y + 1) / -dir.y > 0.001f)
		*t = (from.y + 1) / -dir.y, best = BALLS;
	return best;
}

static VEC trace(VEC from, VEC dir, int depth)
{
	float t = 1e9f, far = 1e9f, l, s, m;
	int i = hit(from, dir, &t);
	VEC p, n, c, r;

	if (i < 0)
	{
		VEC sky = { 0.35f + 0.3f * dir.y, 0.5f + 0.3f * dir.y, 0.85f };
		return sky;
	}
	p = add(from, dir, t);
	if (i == BALLS)
	{
		int dark = ((int)floorf(p.x) + (int)floorf(p.z)) & 1;
		VEC up = { 0, 1, 0 }, a = { 0.85f, 0.85f, 0.8f }, b = { 0.25f, 0.25f, 0.3f };
		n = up; c = dark ? b : a; m = 0.15f;
	}
	else
	{
		n = add(p, ball[i].at, -1);
		n.x /= ball[i].r; n.y /= ball[i].r; n.z /= ball[i].r;
		c = ball[i].colour; m = ball[i].mirror;
	}
	l = dot(n, light);
	if (l > 0 && hit(p, light, &far) >= 0)
		l = 0;
	l = l > 0 ? 0.25f + 0.75f * l : 0.25f;
	c.x *= l; c.y *= l; c.z *= l;
	r = add(dir, n, -2 * dot(dir, n));
	s = dot(r, light);
	if (s > 0 && l > 0.25f && i < BALLS)
	{
		s *= s; s *= s; s *= s; s *= s; s *= s;
		c.x += s; c.y += s; c.z += s;
	}
	if (depth > 0)
	{
		VEC q = trace(p, r, depth - 1);

		c.x += (q.x - c.x) * m; c.y += (q.y - c.y) * m; c.z += (q.z - c.z) * m;
	}
	return c;
}

static inline unsigned byte(float f) { return f >= 1 ? 255 : f <= 0 ? 0 : (unsigned)(f * 255); }

static void line(int y)
{
	VEC eye = { 0, 0.6f, -5 };
	float k = 1.0f / height;
	int x;

	for (x = 0; x < width; x++)
	{
		VEC d = { (x - width * 0.5f) * k * 1.3f, (height * 0.5f - y) * k * 1.3f - 0.1f, 1.5f }, c;
		float l = 1 / sqrtf(dot(d, d));

		d.x *= l; d.y *= l; d.z *= l;
		c = trace(eye, d, 2);
		image[(long)y * ((width + 15) & ~15) + x] = nv_rgb(byte(c.x), byte(c.y), byte(c.z));
	}
}

#ifdef __mc68000__
static void picture(void)
{
	int y;

	for (y = 0; y < height; y++)
		line(y);
}
static int threads = 1;
#else
static int next_line, threads;

static void *lines(void *arg)
{
	int y;

	while ((y = __atomic_fetch_add(&next_line, 1, __ATOMIC_RELAXED)) < height)
		line(y);
	return arg;
}

static void picture(void)
{
	pthread_t t[64];
	int i, n;

	next_line = 0;
	for (n = 0; n < threads - 1 && !pthread_create(&t[n], NULL, lines, NULL); n++)
		;
	lines(NULL);
	for (i = 0; i < n; i++)
		pthread_join(t[i], NULL);
}
#endif

static void move(int frame)
{
	float a = frame * 0.05f;
	int i;

	for (i = 1; i < 4; i++)
	{
		ball[i].at.x = 1.9f * cosf(a + i * 2.0944f);
		ball[i].at.z = 1.9f * sinf(a + i * 2.0944f);
		ball[i].at.y = -0.4f;
	}
	ball[4].at.y = 1.45f + 0.35f * fabsf(sinf(a * 1.7f));
}

static void redraw(short w, GRECT *area)
{
	MFDB from, to;
	short xy[8];
	GRECT r, in;

	if (!image)
		return;
	memset(&from, 0, sizeof(from));
	memset(&to, 0, sizeof(to));
	from.fd_addr = image;
	from.fd_w = (short)width;
	from.fd_h = (short)height;
	from.fd_wdwidth = (short)((width + 15) / 16);
	from.fd_nplanes = 32;
	wind_update(BEG_UPDATE);
	wind_get_grect(w, WF_WORKXYWH, &in);
	in.g_w = in.g_w < width ? in.g_w : (short)width;
	in.g_h = in.g_h < height ? in.g_h : (short)height;
	for (wind_get_grect(w, WF_FIRSTXYWH, &r); r.g_w && r.g_h; wind_get_grect(w, WF_NEXTXYWH, &r))
		if (rc_intersect(&in, &r) && (!area || rc_intersect(area, &r)))
		{
			xy[0] = (short)(r.g_x - in.g_x); xy[1] = (short)(r.g_y - in.g_y);
			xy[2] = (short)(xy[0] + r.g_w - 1); xy[3] = (short)(xy[1] + r.g_h - 1);
			xy[4] = r.g_x; xy[5] = r.g_y; xy[6] = (short)(r.g_x + r.g_w - 1); xy[7] = (short)(r.g_y + r.g_h - 1);
			vro_cpyfm(vdi_handle, S_ONLY, xy, &from, &to);
		}
	wind_update(END_UPDATE);
}

int main(int argc, char **argv)
{
	short in[11], out[57], msg[8], w, x, e, i, running = 1, kind = NAME | CLOSER | MOVER | SIZER | FULLER | INFO, full = 0;
	int frame = 0, last = argc > 1 ? atoi(argv[1]) : 0, shown = 0;
	unsigned long t, drawn = 0, all = 0;
	char info[80];
	GRECT r, desk, before;

	if (appl_init() < 0)
		return 1;
	vdi_handle = graf_handle(&x, &x, &x, &x);
	for (i = 0; i < 10; i++)
		in[i] = 1;
	in[10] = 2;
	v_opnvwk(in, &vdi_handle, out);
	vq_extnd(vdi_handle, 1, out);
	if (out[4] != 32)
	{
		form_alert(1, "[1][Spheres needs a screen with|32 bits for each pixel.][ Cancel ]");
		v_clsvwk(vdi_handle);
		appl_exit();
		return 1;
	}
#ifndef __mc68000__
	threads = nv_processors();
	threads = threads > 64 ? 64 : threads;
#endif
	if (argc > 2)
		threads = atoi(argv[2]);
	wind_get_grect(0, WF_WORKXYWH, &desk);
	w = wind_create(kind, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
	if (w < 0)
		return 1;
	wind_set_str(w, WF_NAME, "Spheres (" KIND ")");
	wind_set_str(w, WF_INFO, "");
	wind_calc(WC_BORDER, kind, (short)(desk.g_x + 40), (short)(desk.g_y + 60), 480, 320, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
	wind_open(w, r.g_x, r.g_y, r.g_w, r.g_h);
	before = r;
	graf_mouse(ARROW, NULL);
	while (running)
	{
		wind_get_grect(w, WF_WORKXYWH, &r);
		if (!image || r.g_w != width || r.g_h != height)
		{
			if (image)
				Mfree(image);
			width = r.g_w;
			height = r.g_h;
			image = (pixel *)Malloc(4L * ((width + 15) & ~15) * height);
			if (!image)
				break;
		}
		move(frame++);
#ifdef __mc68000__
		t = clock() * (1000 / CLOCKS_PER_SEC);
		picture();
		t = clock() * (1000 / CLOCKS_PER_SEC) - t;
#else
		{
			struct timespec a, b;
			clock_gettime(CLOCK_MONOTONIC, &a);
			picture();
			clock_gettime(CLOCK_MONOTONIC, &b);
			t = (unsigned long)((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000);
		}
#endif
		drawn += t;
		all += t;
		redraw(w, NULL);
		if (++shown == 20 || frame == 1)
		{
			sprintf(info, " %d by %d, %ld.%ld ms for a picture, %d thread%s", width, height,
			        drawn / shown, drawn * 10 / shown % 10, threads, threads == 1 ? "" : "s");
			wind_set_str(w, WF_INFO, info);
			drawn = 0;
			shown = 0;
		}
		if (last && frame >= last)
			break;
		do
		{
			e = evnt_multi(MU_MESAG | MU_TIMER | MU_KEYBD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 1,
			               &x, &x, &x, &x, &x, &x);
			if (e & MU_KEYBD)
				running = 0;
			if (!(e & MU_MESAG))
				continue;
			switch (msg[0])
			{
			case WM_REDRAW:
				r.g_x = msg[4]; r.g_y = msg[5]; r.g_w = msg[6]; r.g_h = msg[7];
				redraw(w, &r);
				break;
			case WM_TOPPED:
				wind_set(w, WF_TOP, w, 0, 0, 0);
				break;
			case WM_MOVED:
			case WM_SIZED:
				r.g_x = msg[4]; r.g_y = msg[5]; r.g_w = msg[6] < 160 ? 160 : msg[6]; r.g_h = msg[7] < 120 ? 120 : msg[7];
				wind_set_grect(w, WF_CURRXYWH, &r);
				break;
			case WM_FULLED:
				full = !full;
				if (full)
					wind_get_grect(w, WF_CURRXYWH, &before);
				wind_set_grect(w, WF_CURRXYWH, full ? &desk : &before);
				break;
			case WM_CLOSED:
			case AP_TERM:
				running = 0;
				break;
			}
		} while (e & MU_MESAG && running);
	}
	wind_close(w);
	wind_delete(w);
	v_clsvwk(vdi_handle);
	appl_exit();
	if (last)
		printf("%s: %d pictures of %d by %d, %ld.%02ld ms each, %d threads\n", KIND, frame, width, height, all / frame,
		       all * 100 / frame % 100, threads);
	return 0;
}
