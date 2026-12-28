@echo off
rem Ventana para instalar Windows en la SM-T500 desde el PC.  Doble clic.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
start "" powershell -NoProfile -STA -WindowStyle Hidden -ExecutionPolicy Bypass -File "%~dp0scripts\instalador.ps1"
