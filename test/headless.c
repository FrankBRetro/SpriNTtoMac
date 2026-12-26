/*
 * headless.c - the machine without a window, for tests
 *
 * SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * headless name=value ... -- step ...
 *   w<n>        run n pictures        s<file>     write the picture (PPM)
 *   m<x>,<y>    mouse to 0..1         c / C / r   click, double click, right click
 *   d / u       left button down, up  k<hex>      press a key (scan code)
 *   K<hex>      hold a key            U<hex>      let go of it
 *   p<hex>      show the long at an address
 *   t<n>        n seconds on a thread, at the right speed
 *   j<n>        n pictures while the mouse circles and a key is tapped
 *   P           where the processor is, 12 times
 *   R           reset                 v<dx>,<dy>  move the captured mouse
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../host/host.h"
#include "../host/atari.h"
#include "../host/smp.h"
#include "../host/guest.h"

static int loudest;

static void run(int n)
{
	static int16_t s[2048 * 2];
	int i, r;

	while (n-- > 0)
	{
		if (host_off())
		{
			printf("switched off\n");
			host_exit();
			exit(0);
		}
		host_frame();
		r = (int)(host_sound_rate() / host_rate());
		host_sound(s, r < 2048 ? r : 2048);
		for (i = 0; i < r * 2 && i < 4096; i++)
			loudest = abs(s[i]) > loudest ? abs(s[i]) : loudest;
	}
}

static void write_ppm(const char *name)
{
	static uint32_t *buf, serial;
	static int cap, w, h;
	FILE *f;
	int i;

	host_picture(&buf, &cap, &w, &h, &serial);
	f = fopen(name, "wb");
	if (!f || !buf)
		return;
	fprintf(f, "P6\n%d %d\n255\n", w, h);
	for (i = 0; i < w * h; i++)
	{
		fputc(buf[i] >> 16, f);
		fputc(buf[i] >> 8, f);
		fputc(buf[i], f);
	}
	fclose(f);
	printf("%s: %dx%d, %.1f Hz\n", name, w, h, host_rate());
}

static void click(int b)
{
	host_button(b, true);
	run(4);
	host_button(b, false);
	run(4);
}

int main(int argc, char **argv)
{
	const char *set[64];
	int i, n = 0;
	double x, y;
	int dx, dy, k;
	clock_t t = clock();
	long frames = 0;

	smp_main(argc, (const char *const *)argv);
	guest_main(argc, (const char *const *)argv);
	for (i = 1; i < argc && strcmp(argv[i], "--") && n < 63; i++)
		set[n++] = argv[i];
	set[n] = NULL;
	if (!host_init(set))
		return 1;
	for (i++; i < argc; i++)
	{
		const char *a = argv[i];

		switch (*a)
		{
		case 'w': run(atoi(a + 1)); frames += atoi(a + 1); break;
		case 's': write_ppm(a + 1); break;
		case 'm':
			if (sscanf(a + 1, "%lf,%lf", &x, &y) == 2)
				host_mouse_at(x, y);
			run(15);
			break;
		case 'v':
			if (sscanf(a + 1, "%d,%d", &dx, &dy) == 2)
				host_mouse_move(dx, dy);
			run(15);
			break;
		case 'c': click(0); break;
		case 'C': click(0); click(0); break;
		case 'r': click(1); break;
		case 'd': host_button(0, true); run(4); break;
		case 'u': host_button(0, false); run(4); break;
		case 'k':
		case 'K':
		case 'U':
			k = (int)strtol(a + 1, NULL, 16);
			if (*a != 'U') { host_key(k, true); run(3); }
			if (*a != 'K') { host_key(k, false); run(3); }
			break;
		case 'p': k = (int)strtol(a + 1, NULL, 16); printf("%06x: %08x\n", k, atari_long(k)); break;
		case 't':
		{
			double n = atof(a + 1);
			struct timespec ts = { (time_t)n, (long)((n - (time_t)n) * 1e9) };
			double f, b;

			host_start();
			nanosleep(&ts, NULL);
			host_speed(&f, &b);
			host_stop();
			printf("%.1f pictures a second, busy %.0f%%\n", f, b * 100);
			break;
		}
		case 'j':
			for (k = 0; k < atoi(a + 1); k++)
			{
				host_mouse_at(0.6 + (k % 20) / 100.0, 0.6 + (k % 13) / 80.0);
				if (k % 8 == 0 || k % 8 == 5)
					host_key(k / 8 % 10 + 0x10, k % 8 == 0);
				run(1);
			}
			break;
		case 'P':
			for (k = 0; k < 12; k++)
			{
				run(1);
				printf("%06x ", atari_pc());
			}
			printf("\n");
			break;
		case 'R': host_reset(); run(2); break;
		}
	}
	printf("%ld pictures waited for, %.1f s of processor time, loudest sound %d\n", frames,
	       (double)(clock() - t) / CLOCKS_PER_SEC, loudest);
	host_exit();
	return 0;
}
