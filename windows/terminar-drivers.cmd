@echo off
rem terminar-drivers.cmd - se abre solo la primera vez que alguien entra en Windows (tarea T500\Terminar drivers, que pone SetupComplete.cmd).
rem Instala lo que saca su firmware de las particiones de Android de la tablet: sonido, giro, brillo automatico y Wi-Fi; y Bluetooth y microSD.
rem Se puede repetir: clic derecho > Ejecutar como administrador.
rem Durante el asistente inicial Windows entra con una cuenta provisional (defaultuser0): todavia no toca
echo %USERNAME%| findstr /i /b "defaultuser" >nul && exit /b 0
net session >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
schtasks /delete /tn "\T500\Terminar drivers" /f >nul 2>&1
title SM-T500: terminando de instalar
echo Terminando de instalar los drivers.  Tarda unos minutos: no apagues la tablet ni cierres esta ventana.
call C:\T500\drivers\instalar.cmd T500Rpm T500Sd T500Bt T500Dsp T500Wifi
