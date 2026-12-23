@echo off
rem Arrastra aqui un programa (.exe) de OpenGL: le pone al lado los archivos para que use la GPU.  Si ya los tiene, se los quita.
set "ELEGIDO=%~f1"
if "%~1"=="" (echo Arrastra un programa .exe encima de este archivo. & pause & exit /b)
if not exist "%SystemRoot%\T500Gpu\opengl\usar-gpu.ps1" (echo Abre antes instalar-gpu.cmd. & pause & exit /b)
powershell -NoProfile -Command "Start-Process powershell -Verb RunAs -ArgumentList ('-NoProfile -ExecutionPolicy Bypass -File \"{0}\T500Gpu\opengl\usar-gpu.ps1\" \"{1}\"' -f $env:SystemRoot, $env:ELEGIDO)"
