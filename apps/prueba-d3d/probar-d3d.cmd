@echo off
rem Prueba Direct3D 10 en la GPU de la tablet.  No instala nada ni toca el driver de pantalla.  Hace falta tener puesto gpu-8 (instalar-gpu.cmd).
cd /d "%~dp0"
del resultado-d3d.txt resultado.zip gpu*.* cpu*.* escenas*.* 2>nul
sc query T500Gpu | find "RUNNING" >nul || (echo T500Gpu no esta en marcha: instala antes gpu-8. & pause & exit /b 1)
set T500_DICE=1
echo Prueba 1 de 5: 3 cubos con la GPU...
call :prueba gpu3 3
echo Prueba 2 de 5: 100 cubos con la GPU...
call :prueba gpu100 100
echo Prueba 3 de 5: 3 cubos con la CPU, para comparar...
call :prueba cpu3 3 /warp
echo Prueba 4 de 5: 21 escenas, con la GPU y con la CPU...
call :prueba escenas /compara
echo Prueba 5 de 5: otra vez, sin una de las optimizaciones de Mesa...
set IR3_SHADER_DEBUG=nopreamble
call :prueba escenas2 /compara
set IR3_SHADER_DEBUG=
powershell -NoProfile -Command "Get-WinEvent -FilterHashtable @{LogName='Application';ProviderName='Application Error';StartTime=(Get-Date).AddMinutes(-10)} -ErrorAction SilentlyContinue | Where-Object Message -match 'T500CuboD3D' | ForEach-Object Message" >> resultado-d3d.txt
echo ---- T500Gpu.log>> resultado-d3d.txt
powershell -NoProfile -Command "Get-Content $env:SystemRoot\T500Gpu.log -Tail 25" >> resultado-d3d.txt
type resultado-d3d.txt
powershell -NoProfile -Command "Compress-Archive -Force -Path resultado-d3d.txt, *.jpg, *.png -DestinationPath resultado.zip"
echo.
echo HECHO.  Mandame resultado.zip.  Ahora se abre la ventana de los cubos (Esc para salir).
start "" T500CuboD3D.exe 3
pause
exit /b
:prueba
start "" /wait cmd /c "T500CuboD3D.exe %2 %3 /prueba %1.txt 2>> %1.err"
echo ---- %1 >> resultado-d3d.txt
type %1.err >> resultado-d3d.txt 2>nul
type %1.txt >> resultado-d3d.txt 2>nul
set F=Jpeg& set X=jpg
set P=%1
if %P:~0,7%==escenas (set F=Png& set X=png)
if exist %1.txt.bmp (powershell -NoProfile -Command "Add-Type -AssemblyName System.Drawing; $b=[Drawing.Image]::FromFile((Resolve-Path '%1.txt.bmp').Path); $b.Save((Join-Path $pwd '%1.%X%'),[Drawing.Imaging.ImageFormat]::%F%); $b.Dispose()" & del %1.txt.bmp) else (echo No ha llegado a guardar la imagen>> resultado-d3d.txt)
exit /b
