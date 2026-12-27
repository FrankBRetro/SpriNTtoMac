#!/usr/bin/env python3
"""
mkfont.py - host/sysfont.inc: the letters of DejaVu Sans Mono for the Atari's characters

SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
SPDX-License-Identifier: GPL-2.0-or-later

Needs fontTools and the fonts; only to be run to make another table.
"""
from fontTools.ttLib import TTFont
from fontTools.pens.basePen import BasePen, decomposeQuadraticSegment
import sys

WHERE = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/truetype/dejavu'
HIGH = ('ÇüéâäàåçêëèïîìÄÅÉæÆôöòûùÿÖÜ¢£¥ßƒáíóúñÑªº¿⌐¬½¼¡«»ãõØøœŒÀÃÕ¨´†¶©®™ĳĲאבגדהוזחטיכלמנסעפצקרשתןךםףץ§∧∞'
        'αβΓπΣσµτΦΘΩδ∮φ∈∩≡±≥≤⌠⌡÷≈°•·√ⁿ²³¯')
assert len(HIGH) == 128
CODE = {8: '✓', **{i: chr(i) for i in range(32, 127)}, **{128 + i: c for i, c in enumerate(HIGH)}}


class Pen(BasePen):
    def __init__(self, glyphs):
        super().__init__(glyphs)
        self.out = []

    def _moveTo(self, p):
        self.out += [1, *p]

    def _lineTo(self, p):
        self.out += [2, *p]

    def qCurveTo(self, *points):
        if points[-1] is None:                  # a contour without a point on it
            a, b = points[-2], points[0]
            start = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            self.moveTo(start)
            points = points[:-1] + (start,)
        for c, p in decomposeQuadraticSegment(points) if len(points) > 1 else ():
            self.out += [3, *c, *p]
        if len(points) == 1:
            self.lineTo(points[0])

    def _closePath(self):
        pass


print('/* made by mac/mkfont.py from DejaVu Sans Mono, see COPYING.DejaVu; 1: move, 2: line, 3: curve, 0: the end */')
for name, file in (('regular', 'DejaVuSansMono.ttf'), ('bold', 'DejaVuSansMono-Bold.ttf')):
    f = TTFont(f'{WHERE}/{file}')
    glyphs, cmap = f.getGlyphSet(), f.getBestCmap()
    data, at = [0], [0] * 256
    for c, u in sorted(CODE.items()):
        if ord(u) not in cmap:
            continue
        pen = Pen(glyphs)
        glyphs[cmap[ord(u)]].draw(pen)
        at[c] = len(data)
        data += [round(v) for v in pen.out] + [0]
    assert max(at) < 65536
    print(f'static const int16_t {name}[] = {{')
    for i in range(0, len(data), 24):
        print(','.join(map(str, data[i:i + 24])) + ',')
    print(f'}};\nstatic const uint16_t {name}_at[256] = {{')
    for i in range(0, 256, 16):
        print(','.join(map(str, at[i:i + 16])) + ',')
    print('};')
    print(name, len(data), 'none:', [CODE[c] for c in sorted(CODE) if not at[c]], glyphs['A'].width, f['head'].unitsPerEm, file=sys.stderr)
