@echo off
rem Uso:  windows\preparar-imagen.cmd <ISO de Windows 11 ARM64> [Himax_firmware_lide_hsd.bin]
rem Crea imagen\install.wim lista para la tablet.  Ver preparar-imagen.ps1 para las opciones.
net session >nul 2>&1 || (echo Ejecuta esta consola como administrador & pause & exit /b 1)
if "%~1"=="" (echo Uso: %~nx0 ^<ISO^> [firmware del tactil] & exit /b 1)
if "%~2"=="" (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0preparar-imagen.ps1" -Origen "%~1"
) else (
  powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0preparar-imagen.ps1" -Origen "%~1" -Firmware "%~2"
)
