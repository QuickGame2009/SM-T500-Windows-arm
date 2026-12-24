@echo off
rem Prueba Direct3D 10 en la GPU de la tablet.  No instala nada ni toca el driver de pantalla.  Hace falta tener puesto gpu-8 (instalar-gpu.cmd).
cd /d "%~dp0"
del resultado-d3d.txt gpu*.* cpu*.* errores.txt 2>nul
sc query T500Gpu | find "RUNNING" >nul || (echo T500Gpu no esta en marcha: instala antes gpu-8. & pause & exit /b 1)
set T500_DICE=1
echo Prueba 1 de 3: 3 cubos con la GPU...
start "" /wait cmd /c "T500CuboD3D.exe 3 /prueba gpu3.txt 2>> gpu3.err"
echo Prueba 2 de 3: 100 cubos con la GPU...
start "" /wait cmd /c "T500CuboD3D.exe 100 /prueba gpu100.txt 2>> gpu100.err"
echo Prueba 3 de 3: 3 cubos con la CPU, para comparar...
start "" /wait cmd /c "T500CuboD3D.exe 3 /warp /prueba cpu3.txt 2>> cpu3.err"
for %%p in (gpu3 gpu100 cpu3) do (
    echo ---- %%p>> resultado-d3d.txt
    type %%p.err >> resultado-d3d.txt 2>nul
    type %%p.txt >> resultado-d3d.txt 2>nul
    if exist %%p.txt.bmp (powershell -NoProfile -Command "Add-Type -AssemblyName System.Drawing; $b=[Drawing.Image]::FromFile((Resolve-Path '%%p.txt.bmp').Path); $b.Save((Join-Path $pwd '%%p.jpg'),[Drawing.Imaging.ImageFormat]::Jpeg); $b.Dispose()" & del %%p.txt.bmp) else (echo No ha llegado a guardar la imagen>> resultado-d3d.txt)
)
powershell -NoProfile -Command "Get-WinEvent -FilterHashtable @{LogName='Application';ProviderName='Application Error';StartTime=(Get-Date).AddMinutes(-10)} -ErrorAction SilentlyContinue | Where-Object Message -match 'T500CuboD3D' | ForEach-Object Message" >> resultado-d3d.txt
echo ---- T500Gpu.log>> resultado-d3d.txt
powershell -NoProfile -Command "Get-Content $env:SystemRoot\T500Gpu.log -Tail 40" >> resultado-d3d.txt
type resultado-d3d.txt
echo.
echo HECHO.  Mandame resultado-d3d.txt, gpu3.jpg y cpu3.jpg.  Ahora se abre la ventana de los cubos (Esc para salir).
start "" T500CuboD3D.exe 3
pause
