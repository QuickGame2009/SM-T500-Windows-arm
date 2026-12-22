@echo off
rem Instala (o actualiza) el Bluetooth y la ranura microSD: T500Rpm, T500Bt y T500Sd.
rem En la tablet: clic derecho -> Ejecutar como administrador.  Necesita la UEFI del 22-12-2026 o posterior (da igual
rem flashearla antes o despues) y, para el Bluetooth, el firmware de la propia tablet (6-bluetooth.cmd) en "firmware".
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
cd /d "%~dp0"
for %%d in (T500Rpm T500Bt T500Sd) do if not exist "%%d\%%d.inf" (echo Falta %%d\%%d.inf & pause & exit /b 1)

rem --- firmware del Bluetooth
if not exist "%SystemRoot%\T500Bt" mkdir "%SystemRoot%\T500Bt"
if exist "firmware\apbtfw11.tlv" copy /y "firmware\apbtfw11.tlv" "%SystemRoot%\T500Bt\" >nul
if exist "firmware\apnv11.bin" copy /y "firmware\apnv11.bin" "%SystemRoot%\T500Bt\" >nul
set "BT=si"
if not exist "%SystemRoot%\T500Bt\apbtfw11.tlv" set "BT=no"
if not exist "%SystemRoot%\T500Bt\apnv11.bin" set "BT=no"
if "%BT%"=="no" echo AVISO: falta el firmware del Bluetooth.  La microSD funcionara; el Bluetooth no.

rem --- restos de la version anterior (un solo driver y tareas programadas)
schtasks /delete /tn T500-microSD /f >nul 2>&1
schtasks /delete /tn T500-microSD-cambio /f >nul 2>&1
reg delete HKLM\SYSTEM\CurrentControlSet\Services\T500Bt\Parameters /v MicroSd /f >nul 2>&1
for %%f in (t500-sd.ps1 t500-sd.log t500-sd-letras.txt tareas-sd.ps1 instalar-sd.cmd expulsar-sd.cmd expulsar-sd.ps1 ver-sd.cmd) do if exist "C:\T500\%%f" del /q "C:\T500\%%f"
if exist T500Instalar.exe T500Instalar.exe quitar ROOT\T500Bt >nul 2>&1

rem --- drivers
for /r %%f in (*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
for %%d in (T500Rpm T500Bt T500Sd) do (
  echo %%d...
  pnputil /add-driver "%%d\%%d.inf" /install
)
echo.
echo Listo.  REINICIA la tablet para que empiece a funcionar.
echo Registros: %SystemRoot%\T500Rpm.log, T500Bt.log y T500Sd.log
pause
