#!/usr/bin/env python3
"""files.py FOLDER VERSION: writes FOLDER/SPRINT/FILES.TXT, the list of what came with SpriNTtoMac. drive.c reads it for an update.
SpriNTtoMac. Copyright (C) 2026 Francis C Bullen - GNU GPL v2 or later, see COPYING"""
import os, sys, time
top, version = sys.argv[1], sys.argv[2]
def total(p):                           # FNV-1a, 64 bits
    h = 14695981039346656037
    for b in open(p, 'rb').read(): h = ((h ^ b) * 1099511628211) & 0xffffffffffffffff
    return h
out = []
for a, ds, fs in os.walk(top):
    for f in fs:
        p = os.path.relpath(os.path.join(a, f), top).replace(os.sep, '/')
        if p != 'SPRINT/FILES.TXT': out.append('%016x %s\n' % (total(os.path.join(a, f)), p))
with open(os.path.join(top, 'SPRINT', 'FILES.TXT'), 'w', encoding='utf-8', newline='\n') as f:
    f.write('SpriNTtoMac drive C %s %s\n' % (version, time.strftime('%Y%m%d%H%M', time.gmtime()))); f.writelines(sorted(out, key=lambda x: x[17:].upper()))
print('   drive C', version, 'with', len(out), 'files')
