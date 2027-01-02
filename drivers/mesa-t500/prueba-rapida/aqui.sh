# compila aqui la version de prueba (x64, sin GPU) y la prueba
set -e; cd /home/claude/ci
python3 drivers/mesa-t500/compilar.py /home/claude/src/mesa-full /home/claude/rapido/t /home/claude/rapido/sal x64 /home/claude/wdk/kit falsa > /tmp/aqui.log 2>&1 || { grep -E "error|FAILED|falta" /tmp/aqui.log | head -20; tail -5 /tmp/aqui.log; exit 1; }
python3 -m ziglang c++ -target x86_64-windows-gnu -O2 -o /home/claude/rapido/sal/T500CuboD3D.exe apps/T500CuboD3D/T500CuboD3D.cpp -ld3d11 -ld2d1 -ldwrite -ldxgi -ld3dcompiler_47 -ldwmapi -lgdi32 -luser32 -ldbghelp 2>&1 | grep error || true
ls -la /home/claude/rapido/sal
