#!/usr/bin/env python3
# gen.py - random 68030 programs, to compare the JIT with the interpreter
#   gen.py <seed> <functions> > rnd.s
# SpriNTtoMac. Copyright (C) 2026 Francis C Bullen. SPDX-License-Identifier: GPL-2.0-or-later
#
# a0-a3 point into a buffer. d0-d7 are loaded from the state and stored back,
# and so are the flags. jitcmp.c calls each function a few times, so that it is
# compiled, and writes a checksum for each.
import random, sys

R = random.Random(int(sys.argv[1]))
N = int(sys.argv[2])
D = ['d%d' % i for i in range(8)]
A = ['a%d' % i for i in range(4)]
lab = 0


def d(): return R.choice(D)
def a(): return R.choice(A)
def s(): return R.choice('bwl')


def imm(z):
    n = {'b': 8, 'w': 16, 'l': 32}[z]
    return '#%d' % R.choice([0, 1, (1 << n) - 1, 1 << (n - 1), (1 << (n - 1)) - 1, R.getrandbits(n), R.getrandbits(n)])


def mem():
    k = R.randrange(9)
    if k == 0: return '%s@' % a()
    if k == 1: return '%s@+' % a()
    if k == 2: return '%s@-' % a()
    if k == 3: return '%s@(%d)' % (a(), R.randrange(-60, 60))
    if k == 4: return '%s@(%d,d6:w)' % (a(), R.randrange(-60, 60))
    if k == 5: return '%s@(%d,d6:w:%d)' % (a(), R.randrange(-60, 60), R.choice([2, 4]))
    if k == 6: return '%s@(%d,d6:w)' % (a(), R.randrange(-300, 300))
    if k == 7: return 'buf+%d:l' % R.randrange(1000, 2000)
    return '%s@(%d)@(%d)' % ('a4', R.randrange(4) * 4, R.randrange(-40, 40))


def ea(z): return R.choice([d(), d(), mem(), mem(), imm(z)])


def ins():
    global lab
    z = s()
    k = R.randrange(46)
    if k < 4: return ['move%s %s,%s' % (z, ea(z), R.choice([d(), mem()]))]
    if k < 7: return ['%s%s %s,%s' % (R.choice(['add', 'sub', 'cmp', 'and', 'or']), z, ea(z), d())]
    if k < 9: return ['%s%s %s,%s' % (R.choice(['add', 'sub', 'and', 'or', 'eor']), z, d(), R.choice([mem()]))]
    if k == 9: return ['eor%s %s,%s' % (z, d(), d())]
    if k < 12: return ['%s%s %s,%s' % (R.choice(['addi', 'subi', 'cmpi', 'andi', 'ori', 'eori']), z, imm(z), R.choice([d(), mem()]))]
    if k == 12: return ['%s%s #%d,%s' % (R.choice(['addq', 'subq']), z, R.randrange(1, 9), R.choice([d(), mem()]))]
    if k == 13: return ['moveq #%d,%s' % (R.randrange(-128, 128), d())]
    if k < 16: return ['%s%s %s,%s' % (R.choice(['addx', 'subx']), z, d(), d())]
    if k == 16: return ['%s%s %s' % (R.choice(['neg', 'negx', 'not', 'clr', 'tst']), z, R.choice([d(), mem()]))]
    if k < 19:
        q = R.choice(['lsl', 'lsr', 'asl', 'asr', 'rol', 'ror', 'roxl', 'roxr'])
        return ['%s%s %s,%s' % (q, z, R.choice([d(), '#%d' % R.randrange(1, 9)]), d())]
    if k == 19: return ['%sw %s' % (R.choice(['lsl', 'lsr', 'asl', 'asr', 'rol', 'ror', 'roxl', 'roxr']), mem())]
    if k == 20: return [R.choice(['swap %s', 'extw %s', 'extl %s', 'extbl %s']) % d()]
    if k == 21: return ['%sw %s,%s' % (R.choice(['mulu', 'muls']), ea('w'), d())]
    if k == 22:
        x, y = R.sample(D, 2)
        return [R.choice(['%sl %s,%s' % (R.choice(['mulu', 'muls']), d(), x),
                          '%sl %s,%s:%s' % (R.choice(['mulu', 'muls']), d(), x, y)])]
    if k == 23:
        x, y = R.sample(D, 2)
        return ['oril #1,%s' % x, '%s %s,%s' % (R.choice(['divuw', 'divsw', 'divul', 'divsl']), x, y), 'tstl %s' % y]
    if k == 24:
        x, y, z2 = R.sample(D, 3)
        return ['oril #1,%s' % x, '%s %s,%s:%s' % (R.choice(['divull', 'divsll']), x, y, z2), 'tstl %s' % y]
    if k == 25: return ['%s %s,%s' % (R.choice(['btst', 'bset', 'bclr', 'bchg']), R.choice([d(), '#%d' % R.randrange(32)]), d())]
    if k == 26: return ['%s %s,%s' % (R.choice(['btst', 'bset', 'bclr', 'bchg']), R.choice([d(), '#%d' % R.randrange(8)]), mem())]
    if k == 27: return ['s%s %s' % (R.choice(['hi', 'ls', 'cc', 'cs', 'ne', 'eq', 'vc', 'vs', 'pl', 'mi', 'ge', 'lt', 'gt', 'le']), R.choice([d(), mem()]))]
    if k < 31:
        lab += 1
        body = ins_plain(R.randrange(1, 4))
        return ['b%ss L%d' % (R.choice(['hi', 'ls', 'cc', 'cs', 'ne', 'eq', 'vc', 'vs', 'pl', 'mi', 'ge', 'lt', 'gt', 'le', 'ra']), lab)] + body + ['L%d:' % lab]
    if k == 31:
        lab += 1
        n = lab
        body = [i for i in ins_plain(3) if 'd5' not in i and 'd6' not in i.split(',')[-1]]
        return ['moveq #%d,d5' % R.randrange(1, 12), 'L%d:' % n] + body + ['db%s d5,L%d' % (R.choice(['ra', 'ra', 'eq', 'cs', 'mi']), n)]
    if k == 32: return ['movem%s %s,%s@(%d)' % (R.choice('wl'), rl(), a(), R.randrange(-40, 40) * 2)]
    if k == 33: return ['movem%s %s@(%d),%s' % (R.choice('wl'), a(), R.randrange(-40, 40) * 2, rl(True))]
    if k == 34: return ['moveml d0-d3/a0-a1,sp@-', 'moveml sp@+,d1-d4/a2-a3']
    if k == 35:
        o, w = R.choice(['#%d' % R.randrange(32), 'd6']), R.choice(['#%d' % R.randrange(1, 33), 'd7'])
        return ['%s %s{%s:%s},%s' % (R.choice(['bfextu', 'bfexts', 'bfffo']), d(), o, w, d())]
    if k == 36:
        o, w = R.choice(['#%d' % R.randrange(32), 'd6']), R.choice(['#%d' % R.randrange(1, 33), 'd7'])
        return [R.choice(['%s %s{%s:%s}' % (R.choice(['bfset', 'bfclr', 'bfchg', 'bftst']), d(), o, w),
                          'bfins %s,%s{%s:%s}' % (d(), d(), o, w)])]
    if k == 37:
        o, w = '#%d' % R.randrange(32), '#%d' % R.randrange(1, 33)
        m = '%s@(%d)' % (a(), R.randrange(-40, 40))
        return [R.choice(['bfextu %s{%s:%s},%s' % (m, o, w, d()), 'bfins %s,%s{%s:%s}' % (d(), m, o, w), 'bfset %s{%s:%s}' % (m, o, w)])]
    if k == 38: return ['exg %s,%s' % tuple(R.sample(D, 2))]
    if k == 39: return ['cmpm%s %s@+,%s@+' % (z, a(), a())]
    if k == 40: return ['lea %s@(%d),%s' % (a(), R.randrange(-8, 8) * 2, a())]
    if k == 41: return ['%s%s %s,%s' % (R.choice(['adda', 'suba']), R.choice('wl'), '#%d' % R.randrange(20), a())]
    if k == 42: return ['cmpa%s %s,%s' % (R.choice('wl'), ea('w'), a())]
    if k == 43: return ['%s %s,%s' % (R.choice(['abcd', 'sbcd']), d(), d())]
    if k == 44: return [R.choice(['movew ccr,%s' % d(), 'andib #%d,ccr' % R.randrange(32), 'orib #%d,ccr' % R.randrange(32), 'tas %s' % d(), 'eorib #%d,ccr' % R.randrange(32)])]
    return ['jsr sub%d' % R.randrange(4)]


def rl(load=False):
    r = sorted(R.sample(range(6 if load else 8), R.randrange(1, 6)))
    return '/'.join('d%d' % i for i in r)


def ins_plain(n):
    out = []
    while len(out) < n:
        i = ins()
        if len(i) == 1: out += i
    return out


print('\t.text\n\t.globl functions,nfunctions,buf,state')
for f in range(N):
    print('f%d:\tmoveml d2-d7/a2-a4,sp@-' % f)
    print('\tmoveml state:l,d0-d7\n\tlea ptrs:l,a4\n\tmoveml ptrs:l,a0-a3\n\tmovew state+32:l,ccr')
    for _ in range(R.randrange(4, 16)):
        for i in ins():
            if i.endswith(':'): print(i)
            else:
                # d6 is the index: keep it small
                if 'd6:w' in i: print('\tmovew ccr,state+34:l\n\tandil #60,d6\n\tmovew state+34:l,ccr')
                print('\t' + i)
    print('\tmovew ccr,state+32:l\n\tmoveml d0-d7,state:l\n\tmoveml a0-a3,state+36:l\n\tmoveml sp@+,d2-d7/a2-a4\n\trts')
print('''sub0:	addxl d1,d0
	rts
sub1:	roxrw #1,d2
	bcss sub3
	rts
sub2:	movel d3,sp@-
	negxl sp@
	movel sp@+,d3
	rts
sub3:	subqw #1,d4
	bnes sub0
	rts
	.data
	.even
functions:''')
for f in range(N): print('\t.long f%d' % f)
print('nfunctions:\t.long %d' % N)
print('ptrs:\t.long buf+1024,buf+1400,buf+1801,buf+2200')
print('\t.bss\n\t.even\nstate:\t.space 64\nbuf:\t.space 65536*2')
