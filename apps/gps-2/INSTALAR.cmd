@echo off
title Wi-Fi SM-T500
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
if not exist "%~dp0drivers\T500Wifi\T500Wifi.inf" (echo Extrae antes el zip entero.  Extract the whole zip first. & pause & exit /b 1)
for %%s in (T500Wifi T500Rpm) do sc query %%s >nul 2>&1 || (echo Falta %%s: hace falta la version v2026.12.31 o posterior.  %%s is missing: v2026.12.31 or later is required. & pause & exit /b 1)
set P=HKLM\SYSTEM\CurrentControlSet\Services\T500Wifi\Parameters
rem Directa y Variante: Wi-Fi Direct y zona con cobertura.  Relevo (cambiar de driver sin reiniciar) es solo para pruebas
reg add %P% /v Directa /t REG_DWORD /d 1 /f >nul
reg add %P% /v Variante /t REG_DWORD /d 4 /f >nul
reg add %P% /v DirectaVa /t REG_DWORD /d 0 /f >nul
reg delete %P% /v Relevo /f >nul 2>&1
set T500_SIN_PAUSA=1
call "%~dp0drivers\instalar.cmd" T500Gps T500Wifi
echo.
echo REINICIA y no borres esta carpeta: al entrar en Windows termina solo.  Espera a que lo diga la ventana.
echo RESTART and keep this folder: it finishes by itself after you sign in.  Wait for the window to say so.
set /p R=Reiniciar ahora / Restart now? (S/Y/N) 
if /i "%R%"=="S" shutdown /r /t 3
if /i "%R%"=="Y" shutdown /r /t 3
