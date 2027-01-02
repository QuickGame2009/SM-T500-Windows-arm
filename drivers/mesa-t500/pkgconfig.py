#!/usr/bin/env python3
"""Lo justo de pkg-config para que Mesa encuentre nuestra libdrm.  pkgconfig.py libdrm.pc argumentos..."""
import sys
pc, a = sys.argv[1], sys.argv[2:]; c = dict(l.strip().split(': ', 1) for l in open(pc) if ': ' in l); n = [x for x in a if not x.startswith('-')]
if '--version' in a: print('0.29.2'); sys.exit(0)
if not n or not n[-1].startswith('libdrm') or n[-1].startswith('libdrm_'): sys.exit(1)
if '--modversion' in a: print(c['Version'])
if '--cflags' in a: print(c['Cflags'])
if '--libs' in a: print(c['Libs'])
if '--list-all' in a: print('libdrm - libdrm')
