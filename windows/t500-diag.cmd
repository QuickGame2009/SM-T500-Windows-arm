@echo off
rem t500-diag.cmd - lo lanza WinRE al arrancar (winpeshl.ini, puesto por preparar-winre).
rem 1) Instala el driver del HID virtual del tactil (hidvhf.inf, necesita MsHidKmdf.inf que copia preparar-winre):
rem    WinRE lo deja "pendiente de configuracion" (0xC0000494); drvload lo instala en el dispositivo.
rem 2) Espera y copia los logs y la lista de dispositivos a <Windows>\T500\winre-diag.
set L=X:\Windows\t500-inicio.log
echo %date% %time% > %L%
for /d %%d in (X:\Windows\System32\DriverStore\FileRepository\hidvhf.inf_*) do drvload "%%d\hidvhf.inf" >> %L% 2>&1
pnputil /scan-devices >> %L% 2>&1
rem Deteccion en caliente del USB: sin suspension selectiva (como en primer-inicio.cmd)
powercfg /setacvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0 >> %L% 2>&1
powercfg /setdcvalueindex scheme_current 2a737441-1930-4402-8d77-b2bebba308a3 48e6b7a6-50f5-4782-a5d4-53bb8f07e226 0 >> %L% 2>&1
powercfg /setactive scheme_current >> %L% 2>&1
ping -n 30 127.0.0.1 >nul
set T=
for %%d in (C D E F G H I J K L M N O P Q R S T U V W Y Z) do if exist %%d:\T500\activar-winre.cmd set T=%%d:
if not defined T exit /b 1
set O=%T%\T500\winre-diag
mkdir %O% 2>nul
copy /y %L% %O%\ >nul 2>&1
copy /y X:\Windows\HimaxSpiTouch.log %O%\ >nul 2>&1
copy /y X:\Windows\INF\setupapi.dev.log %O%\ >nul 2>&1
copy /y X:\Windows\INF\setupapi.app.log %O%\ >nul 2>&1
copy /y X:\Windows\INF\setupapi.offline.log %O%\ >nul 2>&1
pnputil /enum-devices /problem > %O%\problemas.txt 2>&1
pnputil /enum-devices > %O%\dispositivos.txt 2>&1
pnputil /enum-drivers > %O%\drivers-instalados.txt 2>&1
driverquery /v > %O%\driverquery.txt 2>&1
reg query HKLM\SYSTEM\CurrentControlSet\Services\HimaxSpiTouch /s > %O%\servicio-tactil.txt 2>&1
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ACPI /s > %O%\enum-acpi.txt 2>&1
echo %date% %time% > %O%\hecho.txt
