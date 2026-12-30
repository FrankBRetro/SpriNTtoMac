#!/usr/bin/env python3
"""mkicon.py: draws the program's icon, a sprinter with the number 68: icon.svg and SpriNTtoMac.icns beside it. Needs rsvg-convert.
SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING"""
import os, struct, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, 'icon.svg')
def limb(pts,w,c): return '<path d="M%s" fill="none" stroke="%s" stroke-width="%d" stroke-linecap="round" stroke-linejoin="round"/>'%('L'.join('%d %d'%p for p in pts),c,w)
def cone(a,b,ra,rb,c):   # a limb that gets thinner
    import math
    d=math.hypot(b[0]-a[0],b[1]-a[1]); t=math.atan2(b[1]-a[1],b[0]-a[0]); k=math.acos((ra-rb)/d)
    p=lambda q,r,s:(q[0]+r*math.cos(t+s*k),q[1]+r*math.sin(t+s*k))
    A,B,C,D=p(a,ra,1),p(b,rb,1),p(b,rb,-1),p(a,ra,-1)
    return '<path d="M%.1f %.1fL%.1f %.1fA%d %d 0 0 0 %.1f %.1fL%.1f %.1fA%d %d 0 1 0 %.1f %.1fZ" fill="%s"/>'%(*A,*B,rb,rb,*C,*D,ra,ra,*A,c)
def shoe(x,y,r,c): return '<g transform="translate(%d %d) rotate(%d)"><path d="M-34 -30C-40 0 -38 22 -30 30H74C92 30 92 8 72 2C44 -6 34 -22 22 -34Z" fill="%s"/><path d="M-32 24H84Q86 40 72 40H-26Q-34 38 -32 24Z" fill="#fff"/></g>'%(x,y,r,c)
S,D='#ffd9b3','#e0a878'      # skin, and the side that is away
V,VD='#ffffff','#ccd9ee'
N,ND='#16294f','#0e1c3a'
R='#ff3b47'
hip=(470,575); sh=(585,372)
far=cone(sh,(462,418),30,25,D)+cone((462,418),(398,520),25,18,D)+'<circle cx="394" cy="528" r="25" fill="%s"/>'%D
farleg=cone((490,580),(690,574),62,45,D)+cone((690,574),(690,734),42,25,D)+cone((490,580),(626,576),66,58,ND)+shoe(706,752,-10,'#d92b38')
nearleg=cone(hip,(432,742),64,46,S)+cone((432,742),(262,700),44,26,S)+shoe(240,712,72,R)+cone(hip,(446,690),68,60,N)
torso='<path d="M410 560C420 520 420 510 424 528C470 590 530 600 572 580L548 622L540 650C500 664 440 650 404 600Z" fill="%s"/><path d="M540 318C600 304 652 338 650 392C646 460 604 530 574 584C522 604 450 582 420 530C440 460 480 368 540 318Z" fill="%s"/>'%(N,V)
bib='<g transform="translate(541 452) rotate(24)"><rect x="-52" y="-42" width="104" height="80" rx="10" fill="#ffc93c"/><text x="0" y="22" font-family="Inter,Helvetica,Arial" font-weight="900" font-size="66" text-anchor="middle" fill="%s">68</text></g>'%N
near=cone((604,378),(706,474),34,27,S)+cone((706,474),(798,384),27,19,S)+'<circle cx="806" cy="374" r="28" fill="%s"/>'%S+cone((602,374),(622,394),42,40,V)
head=cone((604,330),(640,268),30,30,S)+'<ellipse cx="664" cy="232" rx="66" ry="72" transform="rotate(14 664 232)" fill="%s"/><path d="M726 236Q748 246 736 262L716 262Z" fill="%s"/><path d="M600 262C574 196 606 146 668 146C716 146 742 172 740 204C700 196 664 204 646 222C640 250 624 266 600 262Z" fill="%s"/><path d="M594 210L738 196L740 218L598 236Z" fill="%s"/><path d="M600 214L520 190L548 224L508 244L602 236Z" fill="%s"/><circle cx="700" cy="240" r="8" fill="%s"/><path d="M692 268Q704 284 722 274" fill="none" stroke="%s" stroke-width="7" stroke-linecap="round"/>'%(S,S,N,R,R,N,N)
lanes=''.join('<path d="M%d 660L%d 940H%dL%d 660Z" fill="#fff" fill-opacity=".9"/>'%(a,b,b+w,a+4) for a,b,w in((250,-120,34),(420,240,30),(590,590,30),(760,950,34)))
speed=''.join('<rect x="%d" y="%d" width="%d" height="22" rx="11" fill="#fff" fill-opacity="%s"/>'%r for r in((150,330,190,'.85'),(190,420,120,'.6'),(140,610,130,'.7')))
svg='''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024" width="1024" height="1024"><defs>
<clipPath id="r"><path d="M100 286C100 160 160 100 286 100H738C864 100 924 160 924 286V738C924 864 864 924 738 924H286C160 924 100 864 100 738Z"/></clipPath>
<filter id="sh" x="-20%%" y="-20%%" width="140%%" height="140%%"><feDropShadow dx="0" dy="12" stdDeviation="14" flood-opacity=".35"/></filter>
<filter id="s2" x="-20%%" y="-20%%" width="140%%" height="140%%"><feDropShadow dx="0" dy="10" stdDeviation="9" flood-color="#0b1b3a" flood-opacity=".32"/></filter>
<linearGradient id="k" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#1fb5e8"/><stop offset="1" stop-color="#1463c8"/></linearGradient>
<linearGradient id="t" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#d9502e"/><stop offset="1" stop-color="#f0703a"/></linearGradient></defs>
<g filter="url(#sh)"><g clip-path="url(#r)"><rect width="1024" height="1024" fill="url(#k)"/><rect y="660" width="1024" height="364" fill="url(#t)"/><rect y="640" width="1024" height="22" fill="#0f4fa3" fill-opacity=".6"/>%s%s
<ellipse cx="490" cy="872" rx="235" ry="24" fill="#5a1708" fill-opacity=".35"/><g filter="url(#s2)" transform="translate(0 14)">%s</g></g></g></svg>'''%(lanes,speed,far+farleg+torso.split('<path')[0]+'<path'+torso.split('<path')[1]+nearleg+'<path'+torso.split('<path')[2]+bib+head+near)
open(OUT,'w').write(svg)

b = b''
for kind, n in ((b'ic11', 32), (b'ic12', 64), (b'ic07', 128), (b'ic13', 256), (b'ic08', 256), (b'ic14', 512), (b'ic09', 512), (b'ic10', 1024)):
    p = subprocess.run(['rsvg-convert', '-w', str(n), OUT], capture_output=True, check=True).stdout
    b += kind + struct.pack('>I', len(p) + 8) + p
with open(os.path.join(HERE, 'SpriNTtoMac.icns'), 'wb') as f: f.write(b'icns' + struct.pack('>I', len(b) + 8) + b)
