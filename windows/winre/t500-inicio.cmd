@echo off
rem t500-inicio.cmd - lo ejecuta WinRE al arrancar (winpeshl.ini, puesto por preparar-winre), en segundo plano.
rem  1) Tactil: instala el HID virtual (VHF) con T500VhfRE.inf (el hidvhf.inf de Windows no funciona en WinRE).
rem  2) USB: sin suspension selectiva, para que se detecte lo que se enchufa (como primer-inicio.cmd en Windows).
rem  3) Si existe <Windows>\T500\winre-diag, copia ahi los logs y la lista de dispositivos al cabo de 30 s.
set L=X:\Windows\t500-inicio.log
echo %date% %time% > %L%
for /d %%d in (X:\Windows\System32\DriverStore\FileRepository\t500vhfre.inf_*) do drvload "%%d\t500vhfre.inf" >> %L% 2>&1
powercfg /setacvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0 >> %L% 2>&1
powercfg /setdcvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0 >> %L% 2>&1
powercfg /setactive scheme_current >> %L% 2>&1
pnputil /scan-devices >> %L% 2>&1

set O=
for %%d in (C D E F G H I J K L M N O P Q R S T U V W Y Z) do if exist %%d:\T500\winre-diag\ set O=%%d:\T500\winre-diag
if not defined O exit /b 0
ping -n 30 127.0.0.1 >nul
copy /y %L% %O%\ >nul 2>&1
copy /y X:\Windows\HimaxSpiTouch.log %O%\ >nul 2>&1
copy /y X:\Windows\INF\setupapi.dev.log %O%\ >nul 2>&1
pnputil /enum-devices /problem > %O%\problemas.txt 2>&1
pnputil /enum-devices > %O%\dispositivos.txt 2>&1
pnputil /enum-drivers > %O%\drivers-instalados.txt 2>&1
echo %date% %time% > %O%\hecho.txt
