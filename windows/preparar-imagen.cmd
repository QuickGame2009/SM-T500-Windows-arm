@echo off
rem Uso:  windows\preparar-imagen.cmd <ISO de Windows 11 ARM64> [Himax_firmware_lide_hsd.bin] [-BypassNRO] [mas opciones]
rem Crea imagen\install.wim lista para la tablet.  -BypassNRO: el asistente de Windows no exige Internet.
rem Las demas opciones, en preparar-imagen.ps1.
net session >nul 2>&1 || (echo Ejecuta esta consola como administrador & pause & exit /b 1)
if "%~1"=="" (echo Uso: %~nx0 ^<ISO^> [firmware del tactil] [-BypassNRO] & exit /b 1)
set "ISO=%~1"
set "FW="
set "MAS="
:sigue
shift /1
if "%~1"=="" goto :ya
set "UNO=%~1"
if not "%UNO:~0,1%"=="-" if not defined FW if not defined MAS (set "FW=%~1" & goto :sigue)
set MAS=%MAS% %1
goto :sigue
:ya
if defined FW (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0preparar-imagen.ps1" -Origen "%ISO%" -Firmware "%FW%"%MAS%
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0preparar-imagen.ps1" -Origen "%ISO%"%MAS%
)
