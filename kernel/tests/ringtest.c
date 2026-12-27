/*
 * ringtest.c - U:\DEV\AUDIO, version 2: shared rings, the clock, the microphone, MIDI with a time
 *
 * SpriNT.  Copyright (C) 2026 Francis C Bullen
 * GNU GPL, version 2 or (at your option) any later version: see COPYING
 *
 * It clicks each half second.  With a cable from the loudspeaker to the microphone (step S of
 * SpriNTtoMac's test/headless.c has one, and one for MIDI) the clicks are looked for, too.
 */
#include <mint/osbind.h>
#include <mint/mintbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "spraudio.h"

#define RATE 48000L
#define LEN 65536L

static int good, bad;
static FILE *log_;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fprintf(log_, "%s %s\n", ok ? "ok  " : "FAIL", what);
    ok ? good++ : bad++;
}

static void note(const char *what, long a, long b, long c)
{
    printf("     %s %ld %ld %ld\n", what, a, b, c);
    fprintf(log_, "     %s %ld %ld %ld\n", what, a, b, c);
}

static long now(void)
{
    return *(volatile long *)0x4baL;
}

int main(void)
{
    AUDIOSHARE *s;
    AUDIODEVICE d;
    AUDIOPORT p;
    AUDIOMIDI m;
    unsigned char b[64];
    long h, v, t, i, n, out = 0, in = 0, most = 0, found = 0, right = 0, first = 0, off_most = 0, off_least = 0, map;
    unsigned long at;

    log_ = fopen("C:\\RINGTEST.LOG", "w");
    h = Fopen("U:\\DEV\\AUDIO", 1);
    v = 0;
    check(h > 0 && Fcntl((short)h, (long)&v, AUDIO_VERSION) == 0 && v == 2, "version 2");
    if (h <= 0)
        return 1;
    for (n = 0, d.number = 0; Fcntl((short)h, (long)&d, AUDIO_DEVICES) > 0 && n < 100; n++)
        printf("     %ld %s%s: %s\n", d.number, d.input ? "microphone" : "loudspeaker", d.chosen ? " *" : "", *d.name ? d.name : "(as the Mac says)");
    check(n >= 2, "the list of devices");
    for (n = 0, p.number = 0; Fcntl((short)h, (long)&p, AUDIO_MIDI_PORTS) > 0 && n < 100; n++) {
        printf("     %ld %s: %s\n", p.number, p.input ? "from" : "to", p.name);
        if (!p.input && !out)
            out = p.number;
        if (p.input && !in)
            in = p.number;
    }
    check(out == 1, "the list of MIDI ports");

    s = (AUDIOSHARE *)Mxalloc(sizeof(*s) + LEN * 4 + LEN * 2, 0x23);
    check((long)s > 0, "memory");
    if ((long)s <= 0)
        return 1;
    memset(s, 0, sizeof(*s) + LEN * 6);
    s->rate = 1000;
    s->frames = LEN;
    check(Fcntl((short)h, (long)s, AUDIO_SHARE) < 0, "a rate that is none is refused");
    s->rate = RATE;
    s->out = (short *)(s + 1);
    s->in = s->out + LEN * 2;
    s->in_channels = 1;
    for (i = 0; i < LEN; i++)
        s->out[i * 2] = s->out[i * 2 + 1] = i % (RATE / 2) < 48 && i < RATE + 48 ? 16000 : 0;
    s->written = 2048;
    check(Fcntl((short)h, (long)s, AUDIO_SHARE) == 0, "share");
    v = out;
    check(Fcntl((short)h, (long)&v, AUDIO_MIDI_OPEN) == 0, "open a port");
    v = in;
    if (in)
        Fcntl((short)h, (long)&v, AUDIO_MIDI_OPEN);
    m.number = out;
    m.length = 3;
    m.bytes = b;
    for (i = 1; i <= 8; i++) {
        m.frame = i * 5000;
        b[0] = 0x90;
        b[1] = 60 + i;
        b[2] = 100;
        if (Fcntl((short)h, (long)&m, AUDIO_MIDI_SEND) != 0)
            break;
    }
    check(i == 9, "eight notes with a time");
    t = Supexec(now);
    for (at = 512; at < RATE + RATE / 4; at += 512) {     /* 2048 ahead */
        v = at;
        Fcntl((short)h, (long)&v, AUDIO_WAIT);
        if (v - (long)at > most)
            most = v - at;
        s->written = v + 2048;
    }
    t = (Supexec(now) - t) * 5;
    note("ms, the latest, missed:", t, most, s->missed);
    check(t > 1150 && t < 1500, "AUDIO_WAIT sleeps as long as it should");
    check(s->missed == 0, "nothing was missed");
    check(most < 1500, "it wakes in time");
    note("recorded, state, late:", s->recorded - s->played, s->in_state, s->out_late + s->in_late);
    check(s->recorded - s->played < 1000, "the microphone has the same clock");
    if (s->in_state == AUDIO_IN_RUNS && in) {
        for (i = 0; i < (long)s->recorded && i < LEN; i++)
            if (s->in[i] > 5000 && (!found || i > first + 1000)) {
                first = i;
                note("a click at, late:", i, i % (RATE / 2), s->out_late + s->in_late);
                if (labs(i % (RATE / 2) - s->out_late - s->in_late) < 100)
                    right++;
                found++;
            }
        check(found >= 2 && right == found, "the clicks came back, when out_late and in_late say");
        map = 1L << h;
        check(Fselect(100, &map, 0L, 0L) == 1, "Fselect says that MIDI has come");
        for (n = 0;; n++) {
            m.length = sizeof(b);
            if (Fcntl((short)h, (long)&m, AUDIO_MIDI_READ) <= 0)
                break;
            i = (long)m.frame - (b[1] - 60) * 5000L;
            if (!n || i > off_most)
                off_most = i;
            if (!n || i < off_least)
                off_least = i;
        }
        note("notes that came back, frames too early and too late:", n, off_least, off_most);
        check(n == 8 && off_least > -100 && off_most < 1000, "in time");
    }
    v = 1;
    Fcntl((short)h, (long)&v, AUDIO_PAUSE);
    at = s->played;
    Fselect(100, 0L, 0L, 0L);
    check(s->played == at, "AUDIO_PAUSE stops the clock");
    v = at + 1000;
    check(Fcntl((short)h, (long)&v, AUDIO_WAIT) < 0, "and nobody waits for it");
    Fclose((short)h);
    at = s->played;
    Fselect(100, 0L, 0L, 0L);
    check(s->played == at, "closed: the memory is ours again");
    Mfree(s);
    printf("\n%d passed, %d failed\n", good, bad);
    fprintf(log_, "%d passed, %d failed\n", good, bad);
    fclose(log_);
    return bad != 0;
}
