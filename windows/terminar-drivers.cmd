@echo off
rem terminar-drivers.cmd - se abre solo la primera vez que alguien entra en Windows (tarea T500\Terminar drivers, que pone SetupComplete.cmd).
rem Repasa lo que se instalo antes del asistente, reintenta lo que no saliera y pide el reinicio que enciende la grafica.
rem Se puede repetir: clic derecho > Ejecutar como administrador.
rem Durante el asistente inicial Windows entra con una cuenta provisional (defaultuser0): todavia no toca
echo %USERNAME%| findstr /i /b "defaultuser" >nul && exit /b 0
net session >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
schtasks /delete /tn "\T500\Terminar drivers" /f >nul 2>&1
title SM-T500: terminando de instalar
echo Repasando los drivers.  Tarda un momento: no apagues la tablet ni cierres esta ventana.
if exist C:\T500\instalar-antes.ps1 powershell -NoProfile -ExecutionPolicy Bypass -File C:\T500\instalar-antes.ps1 -SoloHora
set T500_SIN_PAUSA=1
call C:\T500\drivers\instalar.cmd T500Rpm T500Sd T500Bt T500Dsp T500Wifi T500Display
rem el entorno de recuperacion, si no se pudo activar antes del asistente
reagentc /info | findstr /i "harddisk" >nul || call C:\T500\activar-winre.cmd /auto > C:\T500\activar-winre.log 2>&1
echo.
echo ------------------------------------------------------------
reg query HKLM\SYSTEM\CurrentControlSet\Services\T500Display\FaltaReiniciar >nul 2>&1 && goto :reinicio
findstr /c:"al REINICIAR" C:\T500\drivers\instalar-gpu.txt >nul 2>&1 && goto :reinicio
echo TODO LISTO: no hace falta reiniciar.
echo Si algo de arriba sale en rojo, repite despues este archivo: C:\T500\terminar-drivers.cmd
echo ------------------------------------------------------------
pause
exit /b 0
:reinicio
echo Falta un REINICIO para encender la grafica.
echo Si algo de arriba sale en rojo, repite despues este archivo: C:\T500\terminar-drivers.cmd
echo ------------------------------------------------------------
echo Pulsa una tecla para reiniciar, o cierra esta ventana para hacerlo luego.
pause >nul
shutdown /r /t 3
exit /b 0
