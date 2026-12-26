#!/usr/bin/env python3
"""tune.py - writes PRELUDE.MID: the first prelude of J. S. Bach's Well-Tempered Clavier (1722),
with strings and a bass under it, so that there is something to hear on several channels.
SpriNTtoMac.  Copyright (C) 2026 Francis C Bullen, GPL-2.0-or-later (the arrangement)"""
import struct
N = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
def note(s):
    return N[s[0]] + s.count('#') - s.count('b') + 12 * (int(s[-1]) + 1)
BARS = """C4 E4 G4 C5 E5|C4 D4 A4 D5 F5|B3 D4 G4 D5 F5|C4 E4 G4 C5 E5|C4 E4 A4 E5 A5|C4 D4 F#4 A4 D5|B3 D4 G4 D5 G5
B3 C4 E4 G4 C5|A3 C4 E4 G4 C5|D3 A3 D4 F#4 C5|G3 B3 D4 G4 B4|G3 Bb3 E4 G4 C#5|F3 A3 D4 A4 D5|F3 Ab3 D4 F4 B4
E3 G3 C4 G4 C5|E3 F3 A3 C4 F4|D3 F3 A3 C4 F4|G2 D3 G3 B3 F4|C3 E3 G3 C4 E4|C3 G3 Bb3 C4 E4|F2 F3 A3 C4 E4
F#2 C3 A3 C4 Eb4|Ab2 F3 B3 C4 D4|G2 F3 G3 B3 D4|G2 E3 G3 C4 E4|G2 D3 G3 C4 F4|G2 D3 G3 B3 F4|G2 Eb3 A3 C4 F#4
G2 E3 G3 C4 G4|G2 D3 G3 C4 F4|G2 D3 G3 B3 F4|C2 C3 G3 Bb3 E4""".replace('\n', '|').split('|')
Q = 480; S = Q // 4
track = {k: [] for k in range(4)}
def add(k, at, length, ch, key, vel):
    track[k] += [(at, 1, bytes([0x90 | ch, key, vel])), (at + length, 0, bytes([0x80 | ch, key, 0]))]
def setup(k, ch, program, volume, pan, name):
    track[k] += [(0, 0, b'\xff\x03' + bytes([len(name)]) + name), (0, 0, bytes([0xc0 | ch, program])),
                 (0, 0, bytes([0xb0 | ch, 7, volume])), (0, 0, bytes([0xb0 | ch, 10, pan])), (0, 0, bytes([0xb0 | ch, 91, 60]))]
T = b'Prelude in C, BWV 846 - J. S. Bach'
track[0] += [(0, 0, b'\xff\x03' + bytes([len(T)]) + T), (0, 0, b'\xff\x51\x03' + struct.pack('>I', 60000000 // 66)[1:]), (0, 0, b'\xff\x58\x04\x04\x02\x18\x08')]
setup(1, 0, 6, 110, 64, b'Harpsichord'); setup(2, 1, 48, 62, 40, b'Strings'); setup(3, 2, 32, 92, 80, b'Bass')
at = 0
for b, bar in enumerate(BARS):
    n = [note(x) for x in bar.split()]
    for half in range(2):
        t = at + half * 2 * Q
        add(1, t, 2 * Q - 10, 0, n[0], 84); add(1, t + S, 2 * Q - S - 10, 0, n[1], 72)
        for i, x in enumerate([2, 3, 4, 2, 3, 4]):
            add(1, t + (2 + i) * S, S - 6, 0, n[x], 78 if i % 3 else 86)
    for x in n[1:4]:
        add(2, at, 4 * Q - 20, 1, x, 54 + min(b, 20))
    add(3, at, 4 * Q - 30, 2, n[0] - 12 if n[0] >= 48 else n[0], 80)
    at += 4 * Q
for low, run in (('C2 C3', 'F3 A3 C4 F4 C4 A3 C4 A3 F3 A3 F3 D3 F3 D3'), ('C2 B2', 'G4 B4 D5 F5 D5 B4 D5 B4 G4 B4 D4 F4 E4 D4')):
    a, b = [note(x) for x in low.split()]
    add(1, at, 4 * Q - 10, 0, a, 80); add(1, at + S, 4 * Q - S - 10, 0, b, 74); add(3, at, 4 * Q - 30, 2, a, 78)
    for i, x in enumerate(run.split()):
        add(1, at + (2 + i) * S, S - 6, 0, note(x), 76)
    at += 4 * Q
for i, x in enumerate('C2 C3 E4 G4 C5'.split()):
    add(1, at + i * 30, 6 * Q, 0, note(x), 76)
for x in 'G3 C4 E4'.split():
    add(2, at, 6 * Q, 1, note(x), 60)
add(3, at, 6 * Q, 2, note('C2'), 78)
def var(n):
    b = [n & 127]
    while n > 127:
        n >>= 7; b.insert(0, n & 127 | 128)
    return bytes(b)
out = struct.pack('>4sIHHH', b'MThd', 6, 1, 4, Q)
for k in range(4):
    d, last = b'', 0
    for t, _, m in sorted(track[k], key=lambda e: (e[0], e[1])):
        d += var(t - last) + (m if m[0] != 0xff or m[1] != 3 else m); last = t
    d += b'\x00\xff\x2f\x00'
    out += struct.pack('>4sI', b'MTrk', len(d)) + d
open('PRELUDE.MID', 'wb').write(out)
