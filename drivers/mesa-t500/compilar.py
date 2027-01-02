#!/usr/bin/env python3
"""compilar.py mesa trabajo salida [arm64|x64|x86] [cabeceras_wdk] [falsa]

Compila el OpenGL (y con las cabeceras del WDK, tambien el Direct3D 10) de la GPU de la tablet, desde Linux o Windows.
  mesa      Mesa 26.2.8 descomprimida y con mesa-26.2.8-t500.patch ya puesto
  trabajo   carpeta para lo intermedio
  salida    donde se dejan las DLL
  falsa     hace como que hay una GPU (los trabajos se dan por hechos): para probar en un PC que nada revienta
Hace falta: pip install meson ninja mako pyyaml packaging ziglang==0.17.1, y flex y bison (en Windows, winflexbison).
"""
import glob, os, shutil, subprocess, sys
AQUI = os.path.dirname(os.path.abspath(__file__))
mesa, trabajo, salida = (os.path.abspath(p) for p in sys.argv[1:4])
arq = sys.argv[4] if len(sys.argv) > 4 else 'arm64'; wdk = sys.argv[5] if len(sys.argv) > 5 else ''; falsa = 'falsa' in sys.argv[6:]
triple, fam, maq, sufijo = {'arm64': ('aarch64-windows-gnu', 'aarch64', 'arm64', ''), 'x64': ('x86_64-windows-gnu', 'x86_64', 'i386:x86-64', ''), 'x86': ('x86-windows-gnu', 'x86', 'i386', '@')}[arq]
U = lambda p: p.replace('\\', '/')
W = U(os.path.join(trabajo, arq + ('-falsa' if falsa else '-g'))); shutil.rmtree(os.path.join(trabajo, arq), ignore_errors=True); os.makedirs(W + '/lib/pkgconfig', exist_ok=True); os.makedirs(salida, exist_ok=True)
zig = [U(sys.executable), '-m', 'ziglang']
def run(*a, **k): print('+', *a, flush=True); subprocess.run(list(a), check=True, **k)
def pon(f, t):          # solo se toca lo que cambia: ninja mira las fechas, y asi vale lo compilado otro dia
    os.makedirs(os.path.dirname(f), exist_ok=True)
    if not os.path.exists(f) or open(f, 'rb').read() != t: open(f, 'wb').write(t)
P = U(trabajo) + '/propio'
for c in ('compat', 'drm'):
    for r, _, fs in os.walk(os.path.join(AQUI, c)):
        for f in fs: pon(os.path.join(P, os.path.relpath(os.path.join(r, f), AQUI)), open(os.path.join(r, f), 'rb').read())
pon(P + '/pkgconfig.py', open(os.path.join(AQUI, 'pkgconfig.py'), 'rb').read())
comp, drm = P + '/compat', P + '/drm/include'
extra = ['-target', triple, '-L' + W + '/lib', '-I' + comp, '-include', comp + '/falta.h'] + (['-DT500_FALSA'] if falsa else ['-gline-tables-only'])     # -g: solo para sacar aparte el .pdb con los nombres de las funciones
s = 'LIBRARY api-ms-win-core-synch-l1-2-0.dll\nEXPORTS\n' + ''.join(n + (sufijo + str(b) if sufijo else '') + '\n' for n, b in (('WaitOnAddress', 16), ('WakeByAddressSingle', 4), ('WakeByAddressAll', 4)))
open(W + '/s.def', 'w').write(s)
run(*zig, 'dlltool', '-m', maq, *(['-k'] if sufijo else []), '-d', W + '/s.def', '-l', W + '/lib/libsynchronization.a')
run(*zig, 'cc', *extra, '-O2', '-c', comp + '/falta.c', '-o', W + '/falta.o'); run(*zig, 'ar', 'rcs', W + '/lib/libdrm.a', W + '/falta.o')
open(W + '/lib/pkgconfig/libdrm.pc', 'w').write(f'Name: libdrm\nDescription: solo cabeceras\nVersion: 2.4.133\nLibs: -L{W}/lib -ldrm\nCflags: -I{drm}\n')
lista = lambda l: '[' + ', '.join("'" + x + "'" for x in l) + ']'
pon(W + '/cruz.ini', f"""[binaries]
c = {lista(zig + ['cc'] + extra)}
cpp = {lista(zig + ['c++'] + extra)}
ar = {lista(zig + ['ar'])}
ranlib = {lista(zig + ['ranlib'])}
dlltool = {lista(zig + ['dlltool'])}
pkg-config = {lista([U(sys.executable), P + '/pkgconfig.py', W + '/lib/pkgconfig/libdrm.pc'])}
[properties]
needs_exe_wrapper = true
[host_machine]
system = 'windows'
cpu_family = '{fam}'
cpu = '{fam}'
endian = 'little'
""".encode())
nat = []
if os.name == 'nt':
    pon(W + '/nativo.ini', f"[binaries]\nc = {lista(zig + ['cc'])}\ncpp = {lista(zig + ['c++'])}\nar = {lista(zig + ['ar'])}\n".encode()); nat = ['--native-file', W + '/nativo.ini']
op = 'gallium-drivers=freedreno,softpipe vulkan-drivers= platforms=windows egl=disabled gles1=disabled gles2=disabled llvm=disabled buildtype=release video-codecs= freedreno-kmds=msm zlib=disabled zstd=disabled xmlconfig=disabled shader-cache=disabled gallium-va=disabled gallium-mediafoundation=disabled'
if falsa: op = op.replace('=release', '=debugoptimized')
objetivo = ['src/gallium/targets/libgl-gdi/opengl32.dll']
if wdk:
    op += ' gallium-d3d10umd=true'; objetivo.append('src/gallium/targets/d3d10umd/libgallium_d3d10.dll')
    for h in 'd3d10umddi.h d3dkmddi.h d3dkmdt.h d3dkmthk.h d3dukmdt.h d3dumddi.h dxgiddi.h dxmini.h wmidata.h d3d10tokenizedprogramformat.hpp d3d11tokenizedprogramformat.hpp'.split():
        v = [f for d in ('um', 'shared', 'km') for f in glob.glob(os.path.join(wdk, d, h))]
        if not v: sys.exit('falta ' + h)
        shutil.copy2(v[0], os.path.join(mesa, 'include', 'winddk', h))
b = W + '/b'
if not os.path.exists(b + '/build.ninja'): run(sys.executable, '-m', 'mesonbuild.mesonmain', 'setup', b, mesa, '--cross-file', W + '/cruz.ini', *nat, '--default-library=static', *('-D' + x for x in op.split()))
falta = False                                   # el enlazador solo avisa de lo que falta, y luego revienta al usarlo
with subprocess.Popen([sys.executable, '-m', 'ninja', '-k', '0', '-C', b, *objetivo], stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as n:
    for l in n.stdout: sys.stdout.buffer.write(l); sys.stdout.buffer.flush(); falta |= b'undefined symbol' in l
if n.returncode or falta: sys.exit('no compila' if n.returncode else 'faltan funciones: mira "undefined symbol"')
for d in glob.glob(b + '/src/gallium/targets/*/*.dll') + glob.glob(b + '/src/gallium/targets/d3d10umd/*.pdb') + ([] if falsa else glob.glob(b + '/src/gallium/targets/wgl/*.pdb')): shutil.copy(d, salida)
print(os.listdir(salida))
