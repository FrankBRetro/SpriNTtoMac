#!/usr/bin/env python3
"""mkicons.py [folder]: the icons of SpriNTtoMac as SVG, for C:\\ICONS (system/ICONS)

SpriNTtoMac. Copyright (C) 2026 Francis C Bullen
SPDX-License-Identifier: GPL-2.0-or-later

All of them are drawn here.  64 x 64; a program is a tile with a sign on it, a group a folder in
its own colour, things on the desktop are what they are.
"""
import os, sys, math
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'system', 'ICONS')

def grad(i, a, b, x2=0, y2=1, mid=None):
    m = f'<stop offset="{mid[0]}" stop-color="{mid[1]}"/>' if mid else ''
    return f'<linearGradient id="{i}" x1="0" y1="0" x2="{x2}" y2="{y2}"><stop offset="0" stop-color="{a}"/>{m}<stop offset="1" stop-color="{b}"/></linearGradient>'

def svg(name, defs, body):
    os.makedirs(os.path.dirname(os.path.join(OUT, name)), exist_ok=True)
    open(os.path.join(OUT, name + '.SVG'), 'w', newline='').write(
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><defs>{defs}</defs>{body}</svg>\n')

C = dict(blue=('#6db8ff', '#1763d6'), sky=('#8fe3ff', '#1a93cf'), green=('#8fe388', '#1f9a45'), teal=('#7fe6d2', '#0f8f86'),
         red=('#ff9a8a', '#d2323a'), orange=('#ffc46b', '#ea7413'), yellow=('#ffe680', '#e9a90f'), purple=('#c79bff', '#6a37c8'),
         pink=('#ffa6d4', '#d03a90'), grey=('#c9d1dc', '#6b7686'), dark=('#5b6573', '#1d232c'), brown=('#d9b08a', '#8a5a34'), white=('#ffffff', '#d5dce8'))

def tile(name, colour, sign, extra=''):
    a, b = C[colour]
    svg(name, grad('t', a, b) + extra,
        f'<path d="M8 57.5h48" stroke="#000" stroke-opacity=".16" stroke-width="4" stroke-linecap="round"/>'
        f'<rect x="4" y="3" width="56" height="54" rx="13" fill="url(#t)"/>'
        f'<path d="M5 26V16A12 12 0 0 1 17 4h30a12 12 0 0 1 12 12v10q-27 9-54 0z" fill="#fff" fill-opacity=".2"/>'
        f'<rect x="4.75" y="3.75" width="54.5" height="52.5" rx="12.25" fill="none" stroke="#000" stroke-opacity=".28" stroke-width="1.5"/>{sign}')

def darker(c, part):
    return '#' + ''.join('%02x' % int(int(c[i:i + 2], 16) * part) for i in (1, 3, 5))

def group(name, colour, sign):
    a, b = C[colour]
    edge = darker(b, .45)
    svg('GROUPS/' + name[:8], grad('t', a, b) + grad('p', darker(b, .95), darker(b, .7)),
        f'<path d="M7 59h50" stroke="#000" stroke-opacity=".16" stroke-width="4" stroke-linecap="round"/>'
        f'<path d="M5 16a6 6 0 0 1 6-6h12a5 5 0 0 1 4 2l4 5h22a6 6 0 0 1 6 6v28H5z" fill="url(#p)" stroke="{edge}" stroke-width="1.600" stroke-linejoin="round"/>'
        f'<rect x="4" y="22" width="56" height="36" rx="7" fill="url(#t)"/>'
        f'<path d="M5 31v-3a6 6 0 0 1 6-5h42a6 6 0 0 1 6 5v3q-27 6-54 0z" fill="#fff" fill-opacity=".22"/>'
        f'<rect x="4.800" y="22.800" width="54.400" height="34.400" rx="6.200" fill="none" stroke="{edge}" stroke-width="1.600"/>'
        f'<g transform="translate(32 40.500)">{sign}</g>')

W = 'fill="#fff"'
def ln(d, w=4, c='#fff'): return f'<path d="{d}" fill="none" stroke="{c}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'
def fl(d, c='#fff'): return f'<path d="{d}" fill="{c}"/>'
def rc(x, y, w, h, r=2, c='#fff', o=1): return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{c}" fill-opacity="{o}"/>'
def ci(x, y, r, c='#fff'): return f'<circle cx="{x}" cy="{y}" r="{r}" fill="{c}"/>'
def ring(x, y, r, w=4, c='#fff'): return f'<circle cx="{x}" cy="{y}" r="{r}" fill="none" stroke="{c}" stroke-width="{w}"/>'
def page(x=18, y=11, w=28, h=38, c='#fff'): return fl(f'M{x} {y+3}a3 3 0 0 1 3-3h{w-12}l9 9v{h-12}a3 3 0 0 1-3 3h-{w-6}a3 3 0 0 1-3-3z', c) + fl(f'M{x+w-9} {y}v6a3 3 0 0 0 3 3h6z', '#b9c6d8')

# ---- the programs ----
tile('PROGRAM', 'grey', rc(13, 14, 38, 32, 4) + rc(13, 14, 38, 8, 4, 'var(--accent, #4c5767)') + ln('M20 31h16M20 38h24', 3, '#8a97a8'))
tile('EDWORD', 'blue', page() + ln('M24 26h16M24 32h16M24 38h10', 2.6, '#5b8fd8') + fl('M50 18l5 5-17 19-7 2 2-7z', '#ffb02e'))
tile('TEXT', 'white', ln('M16 17h32M16 25h26M16 33h32M16 41h18', 3.6, '#5a6a80'))
tile('FSHEET', 'green', rc(13, 13, 38, 35, 3) + rc(13, 13, 38, 8, 3, '#c3efc8') + ln('M14 29.500h36M14 38.500h36M26 14v33M38.500 14v33', 1.8, '#3fae62') + rc(27, 30.4, 10.6, 7.2, 0, '#ffd45a'))
tile('FCAL', 'red', rc(13, 14, 38, 35, 5) + fl('M13 24v-5a5 5 0 0 1 5-5h28a5 5 0 0 1 5 5v5z', '#a81f2c') + ln('M22 11v7M42 11v7', 3.6) + ''.join(rc(x, y, 5, 5, 1.2, '#ea6a6a' if (x, y) != (34, 36) else '#3a78e0') for y in (28, 36) for x in (18, 26, 34, 42)))
tile('FCONTACT', 'orange', ci(32, 24, 8.5) + fl('M15 47c0-10 7-14 17-14s17 4 17 14z'))
tile('DEBASE', 'teal', ''.join(f'<path d="M14 {y}v7c0 3 8 5.500 18 5.500S50 {y+10} 50 {y+7}v-7z" fill="#e6fbf7"/><ellipse cx="32" cy="{y}" rx="18" ry="5.500" fill="#fff" stroke="#5cc9bb" stroke-width="1.400"/>' for y in (38, 27.5, 17)))
tile('EDCOUNTS', 'green', ring(32, 30, 17, 3.6) + ln('M38 23c-1-4-9-4.500-9.500 1.500-.5 4 1.500 6 .5 10-.5 2-1.500 3-2.500 3.500h12M25 30h10', 3.4))
tile('FPAINT', 'purple', fl('M31 12c12 0 20 7 20 16 0 7-6 9-11 8-4-.8-6 1-5 4 1 4-1 7-6 6-9-1-16-8-16-17 0-10 8-17 18-17z') + ci(23, 23, 3.3, '#ff5a5a') + ci(32, 19, 3.3, '#ffc52e') + ci(41, 23, 3.3, '#3dbb5e') + ci(20.5, 32, 3.3, '#3a86ff'))
tile('FDRAW', 'sky', f'<rect x="14" y="14" width="20" height="20" rx="2" fill="#fff"/><circle cx="40" cy="36" r="11" fill="#ffd45a" stroke="#fff" stroke-width="2.600"/>' + ln('M16 47C22 36 30 50 36 46', 3))
tile('FFRACT', 'dark', ''.join(f'<circle cx="{32+r*math.cos(a):.1f}" cy="{30+r*math.sin(a):.1f}" r="{s:.1f}" fill="{c}"/>' for r, s, a, c in [(0, 9.5, 0, '#ffcf4a'), (13.2, 4.8, math.pi, '#ff8f3a'), (19.6, 2.4, math.pi, '#ff5a5a')] + [(11.6 + 0, 3.6, k * math.pi / 3 + .5, '#ff9f3e') for k in (0, 1, 2, 4, 5)] + [(17, 1.8, k * math.pi / 3 + .5, '#e85a8a') for k in (0, 1, 2, 4, 5)]))
tile('FVIEW', 'sky', page(13, 11, 27, 36) + ln('M19 25h14M19 31h9', 2.6, '#7eb6d8') + ring(39, 36, 9, 4, '#1c4f78') + ci(39, 36, 7, '#e8f7ff') + ln('M46 43l6 6', 5, '#1c4f78'))
tile('FSOUND', 'pink', fl('M13 25h8l11-9v29l-11-9h-8z') + ln('M38 24c3 4 3 9 0 13M44 19c6 7 6 16 0 23', 3.6))
tile('FARCHIVE', 'yellow', fl('M12 22l6-9h28l6 9z', '#fff6d6') + rc(12, 22, 40, 27, 3) + rc(28, 13, 8, 22, 0, '#e08a10') + ''.join(rc(29.5 + (k % 2) * 2.6, 15 + k * 3, 2.6, 2, 0, '#fff') for k in range(6)))
tile('FDIFF', 'green', page(12, 11, 24, 32) + page(28, 18, 24, 32, '#dcf7df') + ln('M17 24h11M17 30h8', 2.6, '#8fc79b') + ln('M34 32h11', 2.6, '#1f9a45') + ln('M34 38h11', 2.6, '#e0474d') + ln('M34 44h7', 2.6, '#8fc79b'))
tile('FBENCH', 'red', fl('M11 41a21 21 0 1 1 42 0z') + ''.join(ln(f'M{32+17*math.cos(a):.1f} {41-17*math.sin(a):.1f}L{32+13.5*math.cos(a):.1f} {41-13.5*math.sin(a):.1f}', 2.4, '#d2323a') for a in [math.pi * k / 6 for k in range(1, 6)]) + ln('M32 40l9-12', 3.4, '#2b3442') + ci(32, 41, 3.8, '#2b3442') + rc(13, 45, 38, 4, 2, '#fff', .8))
tile('FCAP', 'dark', fl('M12 22a4 4 0 0 1 4-4h6l3-5h14l3 5h6a4 4 0 0 1 4 4v20a4 4 0 0 1-4 4H16a4 4 0 0 1-4-4z') + ci(32, 32, 10, '#3a4656') + ci(32, 32, 6.4, '#74c4ff') + ci(29.6, 29.6, 2, '#fff') + ci(46, 23.5, 1.8, '#ff5a5a'))
tile('BACKER', 'teal', rc(13, 13, 38, 35, 4) + rc(20, 13, 24, 13, 0, '#9fdcd3') + rc(35, 15, 5, 9, 1, '#fff') + rc(18, 31, 28, 17, 2, '#d7f3ee') + ln('M32 34v9M28 40l4 4 4-4', 2.8, '#0f8f86'))
tile('YCOPY', 'blue', rc(12, 11, 28, 27, 3, '#dcebff') + rc(18, 11, 15, 9, 0, '#85b4ee') + rc(24, 22, 28, 27, 3) + rc(30, 22, 15, 9, 0, '#5f9be6') + rc(39, 24, 3.4, 5.4, .6) + rc(29, 36, 18, 13, 1.4, '#dcebff'))
tile('STOPUS', 'orange', rc(11, 13, 42, 35, 3) + rc(11, 13, 42, 7, 3, '#7a3c08') + rc(28.5, 20, 7, 28, 0, '#ffe1bd') + ln('M15 26h10M15 31h7M15 36h9M15 41h6M39 26h10M39 31h8M39 36h5M39 41h9', 2, '#c98242') + ln('M30.500 28h3M30.500 34h3M30.500 40h3', 2.4, '#ea7413'))
tile('FDESK', 'blue', rc(11, 13, 42, 34, 3) + rc(11, 13, 42, 7, 3, '#1b4fa8') + fl('M16 28h7l2 3h9v11H16z', '#ffc845') + page(38, 26, 11, 16, '#dcebff'))
tile('MSHELL', 'dark', rc(11, 13, 42, 34, 4, '#0e1218') + ln('M18 24l7 6-7 6', 4, '#7dffa0') + ln('M30 37h11', 4, '#7dffa0'))
tile('SPRWIN', 'dark', rc(11, 13, 42, 34, 4, '#0e1218') + ln('M18 24l7 6-7 6', 4, '#ffd45a') + ln('M30 37h11', 4, '#ffd45a'))
tile('TASKMAN', 'green', rc(11, 13, 42, 34, 4, '#0d3b20') + ln('M15 33h7l4-11 6 17 5-12 3 6h9', 3.2, '#8dffb0'))
tile('XGDOSCFG', 'white', '<path d="M14 45L26 14h5l12 31h-6.500l-2.800-8H23l-2.800 8zM24.800 32h7.300L28.500 21z" fill="#2e4a78"/>' + ring(44.5, 39, 5.4, 3.4, '#ea7413') + ln('M50.500 33v12', 3.4, '#ea7413'))
spider = ''.join(ln(f'M32 {y0}L{32+s*x1} {y1}L{32+s*x2} {y2}', 2.8, '#2a1c05') for s in (1, -1) for y0, x1, y1, x2, y2 in ((27, 11, 17, 16, 23), (30, 14, 26, 20, 32), (33, 14, 35, 19, 43), (36, 9, 42, 12, 50)))
tile('SPIDE', 'yellow', ln('M32 4v14', 1.6, '#7a5a10') + spider + ci(32, 21, 5.6, '#2a1c05') + f'<ellipse cx="32" cy="35" rx="8.500" ry="10.500" fill="#2a1c05"/>' + fl('M32 29l3.500 6-3.500 6-3.500-6z', '#ff5a3a') + ci(30, 20, 1.3) + ci(34, 20, 1.3))
tile('SPIDEMAC', 'orange', ln('M32 4v14', 1.6, '#7a3a08') + spider + ci(32, 21, 5.6, '#2a1c05') + f'<ellipse cx="32" cy="35" rx="8.500" ry="10.500" fill="#2a1c05"/>' + fl('M32 29l3.500 6-3.500 6-3.500-6z', '#6db8ff') + ci(30, 20, 1.3) + ci(34, 20, 1.3))
tile('SPECS', 'dark', rc(10, 17, 44, 27, 4, '#12161c') + ''.join(rc(14 + x * 5 + (y % 2) * 1.5, 22 + y * 5, 3.6, 3, .8, '#aab4c2') for y in range(4) for x in range(6)) + ''.join(fl(f'M{45+i*2.2:.1f} 44l5-9h2.300l-5 9z', c) for i, c in enumerate(('#ff4d4d', '#ffd23e', '#3ecf5a', '#3ab7ff'))))
tile('GEORGE', 'green', rc(11, 12, 42, 30, 4, '#0c2a17') + rc(15, 16, 34, 22, 2, '#1d5c33') + fl('M19 35c0-9 4-15 10-16l-1-3 5 2c6 0 11 4 12 8l3 1-2 3-7 1c1 2 1 3 0 4z', '#9dffb0') + ci(37.5, 24, 1.4, '#0c2a17') + rc(26, 42, 12, 4, 0, '#0c2a17') + rc(20, 46, 24, 3, 1.5, '#0c2a17'))
tile('UAE', 'white', rc(17, 36, 30, 12, 4, '#3a4656') + ln('M32 36V22', 6, '#6b7686') + ci(32, 19, 7.5, '#e23b3b') + ci(29.6, 16.6, 2, '#ff9a8a') + rc(38, 39.5, 5.5, 3.6, 1.6, '#e23b3b'))
tile('DOZE', 'grey', rc(12, 12, 40, 27, 3, '#e8ecf2') + rc(16, 16, 32, 19, 1, '#12306e') + ln('M20 22l4 3-4 3M27 29h6', 2.6, '#cfe0ff') + rc(9, 42, 46, 7, 2, '#e8ecf2') + rc(40, 44, 10, 3, 1, '#6b7686'))
tile('MYBROWSE', 'blue', ci(32, 30, 18) + f'<ellipse cx="32" cy="30" rx="8" ry="18" fill="none" stroke="#1763d6" stroke-width="2.200"/>' + ln('M14.500 30h35M17 21h30M17 39h30', 2.2, '#1763d6') + ring(32, 30, 18, 2.2, '#1763d6'))
tile('QUICKRT', 'dark', ci(26, 32, 11, '#ff6a5a') + ci(40, 35, 8, '#5ab0ff') + ci(22.5, 28, 3, '#ffd0c8') + ci(37.5, 32, 2.2, '#d8edff') + ln('M12 47h40', 3, '#8894a6'))
tile('FMUSE', 'dark', ''.join(rc(13 + 6.6 * k, 45 - h, 5, h, 1.4, c) for k, (h, c) in enumerate(((10, '#3ecf5a'), (20, '#8fe05a'), (30, '#ffd23e'), (24, '#ffb02e'), (15, '#ff8a3e'), (8, '#ff5a5a')))) + ln('M13 49h38', 2, '#8894a6'))
tile('FTRACKER', 'teal', rc(11, 12, 42, 36, 4, '#0b2f33') + ''.join(rc(14.5 + 12.6 * x, 16 + 5.4 * y, 9.8 if (x * 5 + y * 3) % 7 else 5, 2.8, 1, '#ffe07a' if y == 2 else '#6fe0cf') for x in range(3) for y in range(6)) + f'<rect x="12.500" y="25" width="39" height="6" rx="1.500" fill="none" stroke="#fff" stroke-width="1.800"/>')
tile('MIXER', 'grey', ''.join(rc(x - 1.5, 13, 3, 35, 1.5, '#4c5767') + rc(x - 5.5, y, 11, 7, 2) + ln(f'M{x-3} {y+3.5}h6', 1.8, '#d2323a') for x, y in ((18, 31), (32, 18), (46, 25))))
tile('MIDIPLAY', 'purple', rc(11, 15, 42, 31, 3) + ln('M19.400 15v31M27.800 15v31M36.200 15v31M44.600 15v31', 1.6, '#8a6ac0') + ''.join(rc(x, 15, 5.6, 18, 1, '#2a2140') for x in (16.600, 25, 41.800)) + ci(48.800, 40, 2.4, '#ffb02e'))
tile('RTPLAY', 'orange', ring(32, 30, 17, 3.4) + fl('M27 21l15 9-15 9z') + ln('M32 9v4M53 30h-4M32 51v-4M11 30h4', 3))
tile('FMAIL', 'sky', rc(11, 16, 42, 29, 4) + ln('M13 19l19 15 19-15', 3, '#1a7fb4') + ln('M13 43l13-13M51 43L38 30', 2.2, '#9fd4ec'))
tile('STJABBER', 'green', fl('M12 18a5 5 0 0 1 5-5h24a5 5 0 0 1 5 5v13a5 5 0 0 1-5 5H26l-8 7v-7h-1a5 5 0 0 1-5-5z') + fl('M50 25a4 4 0 0 1 3 4v11a4 4 0 0 1-4 4v5l-6-5H32l5-5h7a6 6 0 0 0 6-6z', '#c9f3cc') + ci(22, 25, 2.2, '#1f9a45') + ci(29, 25, 2.2, '#1f9a45') + ci(36, 25, 2.2, '#1f9a45'))
tile('MARSHAL', 'yellow', fl('M32 10l5.800 13.200 14.300 1.300-10.800 9.500 3.200 14L32 40.600 19.500 48l3.200-14L11.900 24.500l14.300-1.300z') + ci(32, 30, 6, '#e08a10') + rc(28.800, 26.800, 2.800, 2.800, .4) + rc(32.600, 26.800, 2.800, 2.800, .4) + rc(28.800, 30.600, 2.800, 2.800, .4) + rc(32.600, 30.600, 2.800, 2.800, .4))
tile('FLOAD', 'green', rc(10, 17, 44, 27, 4, '#0d3b20') + ''.join(rc(13.500 + 5.500 * k, 41 - h, 4, h, 1, '#8dffb0') for k, h in enumerate((6, 10, 7, 15, 20, 13, 17))))
tile('FPULSE', 'green', rc(10, 15, 44, 14, 4, '#0d3b20') + rc(10, 33, 44, 14, 4, '#0d3b20') + rc(14, 19, 31, 6, 2, '#8dffb0') + rc(14, 37, 17, 6, 2, '#ffd45a'))
tile('FPRIO', 'red', rc(18, 16, 28, 28, 4) + rc(24, 22, 16, 16, 2, '#d2323a') + ln(''.join(f'M{x} 10v4M{x} 46v4M12 {x-2}h4M48 {x-2}h4' for x in (24, 32, 40)), 3))
tile('PASSBALL', 'orange', ring(32, 30, 18, 3, '#fff') + ''.join(ln(f'M{32+18*math.cos(a):.1f} {30+18*math.sin(a):.1f}L{32+18*math.cos(a+math.pi*2/3):.1f} {30+18*math.sin(a+math.pi*2/3):.1f}', 1.8, '#ffe1bd') for a in (0, 2.094, 4.189)) + ci(32, 30, 7) + ci(29.600, 27.600, 2, '#ffd9b0'))
tile('LOUPE', 'sky', ring(28, 26, 13, 5) + ln('M38 36l12 12', 7) + ln('M21 25a7.500 7.500 0 0 1 6-6', 3))
tile('SHAPEUI', 'purple', rc(12, 13, 40, 13, 6.5) + ci(45, 19.500, 4.4, '#6a37c8') + rc(12, 30, 26, 5, 2.500, '#e6d8ff') + rc(12, 39, 40, 9, 4.500, '#e6d8ff') + rc(12, 39, 25, 9, 4.500))
tile('STAPLEY', 'red', ln('M17 47V22q0-7 7-7h16q7 0 7 7v25', 6, '#e8ecf2') + ci(26, 28, 5.4) + ci(38, 28, 5.4) + ci(27.200, 28.800, 2.4, '#2b3442') + ci(36.800, 28.800, 2.4, '#2b3442') + ln('M26 39q6 5 12 0', 2.8))
tile('AMIGA', 'white', rc(17, 36, 30, 12, 4, '#3a4656') + ln('M32 36V22', 6, '#6b7686') + ci(32, 19, 7.5, '#e23b3b') + ci(29.6, 16.6, 2, '#ff9a8a') + rc(38, 39.5, 5.5, 3.6, 1.6, '#e23b3b'))
tile('ATARI', 'grey', rc(14, 11, 36, 24, 3) + rc(18, 15, 28, 16, 1, '#5fd06a') + rc(9, 38, 46, 12, 2.500, '#e8ecf2') + ''.join(fl(f'M{13+4*k} 43l1.500-3h3l-1.500 3z', '#8a97a8') for k in range(10)) + rc(13, 45, 38, 2.800, 1, '#8a97a8'))
tile('FCONV', 'teal', page(11, 11, 20, 27) + page(33, 22, 20, 27, '#d7f3ee') + ln('M34 14h9v5M39.500 15.500l3.500 3.500 3.500-3.500M30 46h-9v-5M17.500 44.500l3.500-3.500 3.500 3.500', 2.8))
tile('TOUR', 'green', ln('M20 50V13', 4) + fl('M22 14q8-5 15 0t14 0v18q-7 5-14 0t-15 0z', '#ffd45a') + ci(20, 12, 3))
tile('ONTIME', 'blue', ring(32, 30, 18, 4) + ln('M32 19v11l8 5', 4))
tile('SORTRACE', 'red', ''.join(rc(13, 14 + 7 * k, w, 4.600, 1.500, '#fff' if k != 2 else '#ffd45a') for k, w in enumerate((10, 17, 24, 31, 38))))
tile('FMIDI', 'purple', rc(11, 14, 42, 32, 3) + ''.join(rc(16.5 + x * 7, 14, 3.8, 19, 1, '#2b1a4d') for x in (0, 1, 3, 4)) + ln('M18 34v11M25 34v11M32 15v30M39 34v11M46 34v11', 1.4, '#b7a3dc'))
tile('STREX', 'orange', page() + fl('M27 24l13 8-13 8z', '#ea7413'))
tile('REXXD', 'orange', page() + fl('M27 24l13 8-13 8z', '#8a5a34'))
tile('LINES', 'dark', ''.join(ln(f'M14 {14+i*6}L{14+i*7} 47', 1.8, c) for i, c in enumerate(('#ff6a6a', '#ffb14a', '#ffe85a', '#7bea6a', '#5ab8ff', '#b48aff'))))
tile('TEAPOT', 'sky', fl('M19 27h24c5 0 6 9-1 10-2 5-5 8-11 8s-11-4-12-11c-5-1-7-5-8-9h5c1 2 2 3 3 3z') + rc(22, 21, 18, 4, 2) + ci(31, 18.5, 2.6))
tile('TEAPOTS', 'purple', fl('M19 27h24c5 0 6 9-1 10-2 5-5 8-11 8s-11-4-12-11c-5-1-7-5-8-9h5c1 2 2 3 3 3z', '#ffd45a') + rc(22, 21, 18, 4, 2) + ci(31, 18.5, 2.6))
tile('SHAPES', 'blue', fl('M18 30l12-6v14l-12 6z', '#dcebff') + fl('M30 24l12 6v14l-12-6z', '#a7cbff') + fl('M18 30l12-6 12 6-12 6z') + ci(44, 20, 6.5, '#ffd45a'))
tile('PLASMA', 'pink', ln('M11 22c10-9 14 9 22 2s10-6 19 0', 5, '#ffd45a') + ln('M11 32c10-9 14 9 22 2s10-6 19 0', 5, '#fff') + ln('M11 42c10-9 14 9 22 2s10-6 19 0', 5, '#7fe3ff'))
tile('FIRE', 'dark', fl('M33 9c2 9 13 13 13 25 0 9-6 15-14 15s-14-6-14-14c0-6 4-9 5-14 3 2 4 4 4 7 4-4 7-10 6-19z', '#ff7a1f') + fl('M32 28c5 5 7 8 7 12a7 7 0 0 1-14 0c0-4 5-6 7-12z', '#ffdc4a'))
tile('WATER', 'blue', fl('M32 9c8 11 14 18 14 25a14 14 0 0 1-28 0c0-7 6-14 14-25z') + ln('M24 35c0 5 3 8 7 8', 3, '#6db8ff'))
tile('FLIGHT', 'sky', fl('M52 14L12 29l12 5 4 13 7-9 9 6z') + fl('M52 14L24 34l4 13 2-10z', '#9cc9e4'))
tile('PLANET', 'dark', ci(32, 30, 12.5, '#ffb46a') + f'<ellipse cx="32" cy="30" rx="22" ry="6" fill="none" stroke="#ffe2b8" stroke-width="3" transform="rotate(-18 32 30)"/>' + fl('M20.200 26a12.500 12.500 0 0 1 24-1.500z', '#ffb46a'))
tile('GALAXY', 'purple', ln('M32 30c4-3 9 0 9 5s-6 9-13 8-12-8-10-16 11-13 20-11', 3.4) + ln('M32 30c-4 3-9 0-9-5', 3.4) + ci(32, 30, 4.4, '#ffe85a') + ci(48, 40, 1.6) + ci(17, 15, 1.6) + ci(47, 13, 1.3))
tile('GPUPULSE', 'green', '<path d="M17.5 20.6v-6h2.6v5.3z M17.5 45.5v6h2.6v-6z" fill="#e8cc70"/><path d="M22.7 19.1v-6h2.6v5.3z M22.7 45.8v6h2.6v-6z" fill="#e8cc70"/><path d="M27.9 17.6v-6h2.6v5.3z M27.9 46.1v6h2.6v-6z" fill="#e8cc70"/><path d="M33.1 16.1v-6h2.6v5.3z M33.1 46.4v6h2.6v-6z" fill="#e8cc70"/><path d="M38.3 14.6v-6h2.6v5.3z M38.3 46.7v6h2.6v-6z" fill="#e8cc70"/><path d="M43.5 13.1v-6h2.6v5.3z M43.5 47.0v6h2.6v-6z" fill="#e8cc70"/>' + fl('M48 13l5 3v29l-5 1.500z', '#10141c') + fl('M13 21l35-8v33.500l-35-2z', '#2b303c') + fl('M16 23.500l29-6.500v26l-29-1.500z', '#3a4150') + fl('M19 36v-5l3.600-.5v5.500zM25 36v-9l3.600-.6v9.700zM31 36.200v-5.700l3.600-.5v6.300zM37 36.500v-13.500l3.600-.7v14.300z', '#b8ff6a'))
tile('SCENES', 'sky', '<path d="M12 44l12-20 8 12 6-9 14 17z" fill="#fff"/><path d="M24 24l-5 8 4 2 3-2 3 1z" fill="#8fb7e8"/>' + ci(46, 17, 4.2, '#ffe85a') + rc(12, 46.5, 40, 3, 1.5, '#cfe6ff'))
tile('PROCS', 'grey', '<ellipse cx="32" cy="31" rx="20" ry="9" fill="none" stroke="#fff" stroke-width="2.4" transform="rotate(-18 32 31)"/>' + ci(32, 31, 6.4, '#ffc94a') + ci(49, 23, 3.4, '#7fe0ff') + ci(16, 38, 2.8, '#ff9ad0'))
tile('PULSE', 'green', ''.join(rc(13, 14 + y * 8.6, 38, 5.6, 1.6, '#0d3b20') + rc(13, 14 + y * 8.6, w, 5.6, 1.6, '#d6ff7a') for y, w in enumerate((30, 17, 35, 10))))
tile('SPRPANEL', 'grey', ''.join(ln(f'M{x} 14v33', 3.4, '#3a4452') + rc(x - 6, y, 12, 8, 3) for x, y in ((20, 32), (32, 17), (44, 26))))
tile('BLTBNCH2', 'orange', ln('M12 40l9-11 7 6 9-15 5 8 10-14', 4.4) + rc(12, 45, 40, 3.4, 1.7))

# ---- the groups ----
group('GROUP', 'sky', ''.join(rc(x, y, 7, 7, 2) for x in (-13, -3.5, 6) for y in (-9, 1.5)))
group('OFFICE', 'orange', rc(-13, -6, 26, 17, 3) + ln('M-5-7v-3h10v3', 3) + rc(-13, 1, 26, 2, 0, '#ea7413') + rc(-3, -.5, 6, 5, 1.2, '#ea7413'))
group('WRITING', 'blue', fl('M9-12l5 5-16 16-7 2 2-7z') + ln('M-14 12h26', 2.8))
group('PICTURES', 'teal', rc(-15, -11, 30, 23, 3) + ci(7, -4.5, 2.8, '#ffc52e') + fl('M-13 10l9-13 6 8 4-4 7 9z', '#0f8f86'))
group('MUSIC', 'pink', ln('M-6 8v-17l14-3v17', 3.4) + f'<ellipse cx="-9" cy="8.500" rx="4.400" ry="3.600" fill="#fff"/><ellipse cx="5" cy="5.500" rx="4.400" ry="3.600" fill="#fff"/>')
group('SYSTEM', 'grey', ''.join(f'<rect x="-3" y="-13" width="6" height="26" rx="1.500" fill="#fff" transform="rotate({a})"/>' for a in (0, 45, 90, 135)) + ci(0, 0, 9) + ci(0, 0, 4.2, '#7d8897'))
group('PROGRAMMING', 'purple', ln('M-7-7l-8 7 8 7M7-7l8 7-8 7M3-10l-6 20', 3.6))
group('EMULATORS', 'red', rc(-14, -11, 28, 19, 3) + rc(-11, -8, 22, 13, 1, '#7c1620') + fl('M-3-6l8 4.500-8 4.500z') + rc(-7, 10, 14, 2.6, 1.3))
group('TOOLS', 'dark', ln('M-10 10L6-6', 5) + '<path d="M5-13a8 8 0 0 0-2 9l3 3a8 8 0 0 0 9-10l-5 5-4-1-1-4z" fill="#fff"/>' + ln('M9 10L2 3', 5, '#ffc845'))
group('PROGRAMS', 'sky', ''.join(rc(x, y, 7, 7, 2) for x in (-13, -3.5, 6) for y in (-9, 1.5)))
group('APPS', 'blue', rc(-13, -10, 9.5, 9.5, 2.4) + ci(6, -5.2, 5.2) + fl('M-8.300 2.500l5.600 9.500h-11.200z') + rc(1.5, 2.5, 9.5, 9.5, 2.4))
group('RECENT', 'green', ci(0, 0, 12.5) + ln('M0-7.500V0l5.500 3.500', 3, '#1f9a45'))
group('DEMOS', 'purple', fl('M0-13l3.600 8.400 9.100.800-6.900 6 2.100 8.900L0 6.400l-7.900 4.700 2.100-8.900-6.900-6 9.100-.8z', '#ffe05a'))
group('GAMES', 'green', fl('M-8-7H8c5 0 7 5 8 11 .8 5-4 7-7 3l-2.500-3h-13L-9 7c-3 4-7.800 2-7-3 1-6 3-11 8-11z') + ln('M-7-3v6M-10 0h6', 2.4, '#1f9a45') + ci(6, -2, 1.7, '#e0474d') + ci(10, 1.4, 1.7, '#3a78e0'))
group('INTERNET', 'sky', ci(0, 0, 12.5) + f'<ellipse cx="0" cy="0" rx="5.500" ry="12.500" fill="none" stroke="#1a93cf" stroke-width="1.800"/>' + ln('M-12 0h24M-10.500-6h21M-10.500 6h21', 1.8, '#1a93cf'))
group('GRAPHICS', 'teal', rc(-15, -11, 30, 23, 3) + ci(7, -4.5, 2.8, '#ffc52e') + fl('M-13 10l9-13 6 8 4-4 7 9z', '#0f8f86'))

# ---- things on the desktop ----
shade = '<path d="M9 59h46" stroke="#000" stroke-opacity=".18" stroke-width="4" stroke-linecap="round"/>'
svg('DISK', grad('a', '#f4f7fb', '#a9b4c3') + grad('b', '#8b97a8', '#566273'),
    shade + '<path d="M13 14a5 5 0 0 1 5-4h28a5 5 0 0 1 5 4l7 27v11a6 6 0 0 1-6 6H12a6 6 0 0 1-6-6V41z" fill="url(#a)" stroke="#4a5464" stroke-width="1.500"/>'
    '<path d="M6.500 41h51v11a5.500 5.500 0 0 1-5.500 5.500H12A5.500 5.500 0 0 1 6.500 52z" fill="url(#b)"/><circle cx="50" cy="49.500" r="2.600" fill="#8dff9a"/><path d="M13 47h20M13 52h20" stroke="#3d4757" stroke-width="2" stroke-linecap="round"/>')
svg('REMOVE', grad('a', '#fff3d6', '#e2b55f') + grad('b', '#b98a3a', '#7d5716'),
    shade + '<path d="M13 14a5 5 0 0 1 5-4h28a5 5 0 0 1 5 4l7 27v11a6 6 0 0 1-6 6H12a6 6 0 0 1-6-6V41z" fill="url(#a)" stroke="#6b4a12" stroke-width="1.500"/>'
    '<path d="M6.500 41h51v11a5.500 5.500 0 0 1-5.500 5.500H12A5.500 5.500 0 0 1 6.500 52z" fill="url(#b)"/><rect x="12" y="46" width="30" height="4.500" rx="2" fill="#3a2805"/><circle cx="50" cy="49" r="2.600" fill="#8dff9a"/>')
svg('FLOPPY', grad('a', '#5e8fe8', '#234f9e') + grad('m', '#f3f6fa', '#aeb9c7'),
    shade + '<path d="M6 11a5 5 0 0 1 5-5h38l9 9v38a5 5 0 0 1-5 5H11a5 5 0 0 1-5-5z" fill="url(#a)" stroke="#142f63" stroke-width="1.500"/>'
    '<path d="M17 6.800h29V22a2 2 0 0 1-2 2H19a2 2 0 0 1-2-2z" fill="url(#m)"/><rect x="35" y="9.500" width="6.500" height="11.500" rx="1" fill="#2d4674"/><rect x="13" y="31" width="38" height="26.200" rx="2" fill="#fff"/>')
svg('FOLDER', grad('a', 'var(--folder-light, #ffe08a)', 'var(--folder, #eda52a)') + grad('b', 'var(--folder-back, #d8952a)', 'var(--folder-deep, #a8690c)'),
    shade + '<path d="M5 15a5 5 0 0 1 5-5h14a5 5 0 0 1 4 2l4 5h22a5 5 0 0 1 5 5v31H5z" fill="url(#b)" stroke="var(--folder-edge, #6e4304)" stroke-width="1.800" stroke-linejoin="round"/>'
    '<path d="M4 29a5 5 0 0 1 5-5h46a5 5 0 0 1 5 5l-2 23a6 6 0 0 1-6 6H12a6 6 0 0 1-6-6z" fill="url(#a)" stroke="var(--folder-edge, #6e4304)" stroke-width="1.800" stroke-linejoin="round"/><path d="M9.500 27.500h45" stroke="var(--folder-shine, #fff3c4)" stroke-width="2" stroke-linecap="round"/>')
svg('DOCUMENT', grad('a', '#ffffff', '#dbe3ee'),
    '<path d="M16 60.500h34" stroke="#000" stroke-opacity=".16" stroke-width="3.600" stroke-linecap="round"/><path d="M11 9a5 5 0 0 1 5-5h23l14 14v37a5 5 0 0 1-5 5H16a5 5 0 0 1-5-5z" fill="url(#a)" stroke="#7b8aa0" stroke-width="1.500"/><path d="M39 4.500V14a4 4 0 0 0 4 4h9.500z" fill="#b7c4d6"/>'
    '<path d="M19 27h26M19 34h26M19 41h26M19 48h16" stroke="#8fa0b8" stroke-width="2.800" stroke-linecap="round"/>')
svg('TRASH', grad('a', '#e8edf3', '#98a4b4', 1, 0) + grad('b', '#f6f8fb', '#aab5c4'),
    shade + '<path d="M13 19h38l-3 35a5 5 0 0 1-5 5H21a5 5 0 0 1-5-5z" fill="url(#a)" stroke="#525d6d" stroke-width="1.500"/><path d="M24 26l1.500 26M32 26v26M40 26l-1.500 26" stroke="#677385" stroke-width="2.600" stroke-linecap="round"/>'
    '<path d="M26 11V8a3 3 0 0 1 3-3h6a3 3 0 0 1 3 3v3" fill="none" stroke="#525d6d" stroke-width="3"/><rect x="8" y="10" width="48" height="9" rx="4" fill="url(#b)" stroke="#525d6d" stroke-width="1.500"/>')
svg('PRINTER', grad('a', '#eef2f7', '#9ba7b8') + grad('p', '#ffffff', '#e2e9f2'),
    shade + '<path d="M16 6h27l6 6v16H16z" fill="url(#p)" stroke="#7b8aa0" stroke-width="1.500"/><path d="M22 14h16M22 20h20" stroke="#8fa0b8" stroke-width="2.400" stroke-linecap="round"/>'
    '<rect x="5" y="25" width="54" height="25" rx="6" fill="url(#a)" stroke="#4a5464" stroke-width="1.500"/><rect x="14" y="39" width="36" height="19" rx="2" fill="#fff" stroke="#7b8aa0" stroke-width="1.500"/><path d="M20 46h24M20 52h15" stroke="#5b8fd8" stroke-width="2.400" stroke-linecap="round"/><circle cx="51" cy="32" r="2.400" fill="#5fdc7a"/>')
svg('HELP', grad('a', '#fff2a8', '#ffc93a'),
    '<path d="M15 4h34a11 11 0 0 1 11 11v20a11 11 0 0 1-11 11H37l-13 14 2-14H15A11 11 0 0 1 4 35V15A11 11 0 0 1 15 4z" fill="url(#a)" stroke="#8a6206" stroke-width="1.600" stroke-linejoin="round"/>'
    '<path d="M24 19c0-11 17-10 16 0-.6 6-7.500 5.500-7.500 12" fill="none" stroke="#3b2a02" stroke-width="5" stroke-linecap="round"/><circle cx="32.300" cy="38.500" r="3.100" fill="#3b2a02"/>')
