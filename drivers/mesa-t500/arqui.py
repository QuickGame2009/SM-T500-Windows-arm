"""arqui.py nombre triple maquina familia def [-k] : prepara el compilador cruzado de otra arquitectura en win/<nombre> y configura Mesa en b_<nombre>.  No borra nada."""
import os, subprocess, sys
n, triple, maq, fam, defi = sys.argv[1:6]; extra = sys.argv[6:]
W = '/home/claude/win'; D = f'{W}/{n}'
os.makedirs(f'{D}/bin', exist_ok=True); os.makedirs(f'{D}/lib/pkgconfig', exist_ok=True)
for t in ('cc', 'c++'):
    p = f'{D}/bin/z{t}'
    open(p, 'w').write(f'#!/bin/sh\nexec python3 -m ziglang {t} -target {triple} -L{D}/lib -I{W}/compat -include {W}/compat/falta.h "$@"\n'); os.chmod(p, 0o755)
run = lambda *a, **k: subprocess.run(a, check=True, **k)
run('/usr/bin/llvm-dlltool', '-m', maq, *extra, '-d', f'{W}/{defi}', '-l', f'{D}/lib/libsynchronization.a')
s = open(f'{W}/drm/lib/pkgconfig/libdrm.pc').read().replace('-L${prefix}/lib', f'-L{D}/lib'); open(f'{D}/lib/pkgconfig/libdrm.pc', 'w').write(s)
run(f'{D}/bin/zcc', '-O2', '-c', f'{W}/compat/falta.c', '-o', f'{D}/falta.o'); run(f'{W}/bin/zar', 'rcs', f'{D}/lib/libdrm.a', f'{D}/falta.o')
s = open(f'{W}/cruz.ini').read().replace(f'{W}/bin/zc', f'{D}/bin/zc').replace('win/drm/lib', f'win/{n}/lib').replace('aarch64', fam); open(f'{D}/cruz.ini', 'w').write(s)
o = 'gallium-drivers=freedreno,softpipe vulkan-drivers= platforms=windows egl=disabled gles1=disabled gles2=disabled llvm=disabled buildtype=release video-codecs= freedreno-kmds=msm zlib=disabled zstd=disabled xmlconfig=disabled shader-cache=disabled gallium-va=disabled gallium-mediafoundation=disabled'
r = subprocess.run(['/usr/local/bin/meson', 'setup', f'b_{n}', '--cross-file', f'{D}/cruz.ini', '--default-library=static'] + ['-D' + x for x in o.split()], cwd='/home/claude/src/mesa-full', capture_output=True, text=True)
print(r.stdout[-400:], r.stderr[-300:])
