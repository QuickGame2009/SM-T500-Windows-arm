@echo off
rem t500-diag.cmd - lo lanza WinRE al arrancar (winpeshl.ini, puesto por preparar-winre).  Espera a que
rem arranquen los drivers y copia los logs y la lista de dispositivos a <Windows>\T500\winre-diag.
ping -n 30 127.0.0.1 >nul
set T=
for %%d in (C D E F G H I J K L M N O P Q R S T U V W Y Z) do if exist %%d:\T500\activar-winre.cmd set T=%%d:
if not defined T exit /b 1
set O=%T%\T500\winre-diag
mkdir %O% 2>nul
copy /y X:\Windows\HimaxSpiTouch.log %O%\ >nul 2>&1
copy /y X:\Windows\INF\setupapi.dev.log %O%\ >nul 2>&1
copy /y X:\Windows\INF\setupapi.offline.log %O%\ >nul 2>&1
pnputil /enum-devices /problem > %O%\problemas.txt 2>&1
pnputil /enum-devices > %O%\dispositivos.txt 2>&1
pnputil /enum-drivers > %O%\drivers-instalados.txt 2>&1
driverquery /v > %O%\driverquery.txt 2>&1
reg query HKLM\SYSTEM\CurrentControlSet\Services\HimaxSpiTouch /s > %O%\servicio-tactil.txt 2>&1
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ACPI /s > %O%\enum-acpi.txt 2>&1
echo %date% %time% > %O%\hecho.txt
