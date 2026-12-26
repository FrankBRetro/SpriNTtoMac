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
 *   a<file>     from now on the sound goes there, too: 16 bits, stereo, as this machine has them
 *   @<n>        run until <folder>/DONE.REQ is there, or n pictures without a new wish:
 *   (setting shots=<folder>: a program writes a name to SHOT.REQ there, and gets <name>.ppm)
 *   (setting midi=<file>: what is sent to the MIDI port, as text)
 *   R           reset                 v<dx>,<dy>  move the captured mouse
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../host/clip.h"
#include "../host/host.h"
#include "../host/atari.h"
#include "../host/smp.h"
#include "../host/guest.h"
#include "../host/layer.h"
#include "../host/midi.h"

extern uint8_t *SprintHost_Memory(void);

static int loudest;
static FILE *record, *midi_log;
static long frames_run;

static void midi_text(const uint8_t *m, int n)
{
	int i;

	fprintf(midi_log, "%ld:", frames_run);
	for (i = 0; i < n; i++)
		fprintf(midi_log, " %02x", m[i]);
	fputc('\n', midi_log);
	fflush(midi_log);
}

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
		frames_run++;
		if (record)
			fwrite(s, 4, r < 2048 ? r : 2048, record);
		for (i = 0; i < r * 2 && i < 4096; i++)
			loudest = abs(s[i]) > loudest ? abs(s[i]) : loudest;
	}
}

static void write_ppm(const char *name)
{
	static uint32_t *buf, serial;
	static int cap, w, h, scale;
	FILE *f;
	int i;

	host_picture(&buf, &cap, &w, &h, &scale, &serial);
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

/* for a key whose way up gets lost: the front end knows better */
static bool never(int code)
{
	(void)code;
	return false;
}

static bool wished(void)
{
	static char req[600], name[700];
	char n[60];
	const char *d = host_setting("shots");
	FILE *f;

	if (!d)
		return false;
	snprintf(req, sizeof(req), "%s/SHOT.REQ", d);
	f = fopen(req, "r");
	if (!f)
		return false;
	if (fscanf(f, "%59s", n) != 1)
	{
		fclose(f);
		return false;
	}
	fclose(f);
	snprintf(name, sizeof(name), "%s/%s.ppm", d, n);
	write_ppm(name);
	remove(req);
	return true;
}

static bool finished(void)
{
	char name[600];
	FILE *f;

	snprintf(name, sizeof(name), "%s/DONE.REQ", host_setting("shots"));
	f = fopen(name, "r");
	if (f)
		fclose(f);
	return f != NULL;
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
	if (host_setting("dots"))       /* 1 or 2, and c: red, green and blue apart */
		host_dots(atoi(host_setting("dots")), strchr(host_setting("dots"), 'c') != NULL);
	if (host_setting("midi") && (midi_log = fopen(host_setting("midi"), "w")) != NULL)
		host_midi(midi_text);
	for (i++; i < argc; i++)
	{
		const char *a = argv[i];

		switch (*a)
		{
		case 'w': run(atoi(a + 1)); frames += atoi(a + 1); break;
		case 's': write_ppm(a + 1); break;
		case '@':
			for (k = 0; k < atoi(a + 1) && !finished(); k += 5)
			{
				run(5);
				frames += 5;
				if (wished())
					k = 0;
			}
			printf("%s\n", finished() ? "finished" : "STUCK");
			fflush(stdout);
			break;
		case 'a': record = fopen(a + 1, "wb"); break;
		case 'G':                       /* memory, for a look at the kernel */
		{
			FILE *f = fopen(a + 1, "wb");

			if (f)
			{
				const uint8_t *m = SprintHost_Memory(), *r = m + layer_running();
				uint32_t p = (uint32_t)r[0] << 24 | r[1] << 16 | r[2] << 8 | r[3];

				fwrite(m, 1, 80 << 20, f);
				if (p > 144 << 20)      /* and what is near the running process */
				{
					p -= 64 << 20;
					fseek(f, p, SEEK_SET);
					fwrite(m + p, 1, 96 << 20, f);
				}
				fclose(f);
			}
			fprintf(stderr, "the running process is at %x\n", layer_running());
			break;
		}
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
		case 'L': host_ask_key(never); host_key((int)strtol(a + 1, NULL, 16), true); break;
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
		case 'y': clip_type(a + 1); break;
		case 'Y': clip_put(host_setting("drive"), a + 1); break;
		case 'q': { char *c; clip_changed(host_setting("drive")); c = clip_changed(host_setting("drive")); printf("clipboard: %s\n", c ? c : "-"); free(c); break; }
		case 'W': host_small_toggle(); run(2); break;
		case 'N': host_stop_program(); run(2); break;
		case 'D':       /* the ST RAM into a file */
		{
			FILE *f = fopen(a + 1, "wb");

			for (k = 8; f && k < 14 << 20; k += 4)
			{
				uint32_t v = atari_long(k);
				unsigned char c[4] = { v >> 24, v >> 16, v >> 8, v };

				fwrite(c, 1, 4, f);
			}
			if (f)
				fclose(f);
			break;
		}
		case 'T':       /* 4 MB of the fast RAM */
		{
			FILE *f = fopen(a + 1, "wb");

			for (k = 0x1000000; f && k < 0x1400000; k += 4)
			{
				uint32_t v = atari_long(k);
				unsigned char c[4] = { v >> 24, v >> 16, v >> 8, v };

				fwrite(c, 1, 4, f);
			}
			if (f)
				fclose(f);
			break;
		}
		case 'P':
			for (k = 0; k < 12; k++)
			{
				run(1);
				printf("%06x:%x ", atari_pc(), atari_sr());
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
