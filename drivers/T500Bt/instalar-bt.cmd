@echo off
rem Instala el Bluetooth (T500Bt) en el Windows de la tablet.  Clic derecho -> Ejecutar como administrador.
rem Necesita apbtfw11.tlv y apnv11.bin (los saca 6-bluetooth.cmd de la propia tablet) en la carpeta "firmware",
rem junto a este fichero.
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
cd /d "%~dp0"
set "FW=firmware"
if not exist "%FW%\apbtfw11.tlv" set "FW=..\firmware"
if not exist "%FW%\apbtfw11.tlv" goto sinfw
if not exist "%FW%\apnv11.bin" goto sinfw
set "INST=T500Instalar.exe"
if not exist "%INST%" set "INST=..\T500Instalar.exe"
if not exist "%INST%" (echo Falta T500Instalar.exe. & pause & exit /b 1)
if not exist "%SystemRoot%\T500Bt" mkdir "%SystemRoot%\T500Bt"
copy /y "%FW%\apbtfw11.tlv" "%SystemRoot%\T500Bt\" >nul || goto error
copy /y "%FW%\apnv11.bin" "%SystemRoot%\T500Bt\" >nul || goto error
certutil -addstore Root T500Bt.cer >nul
certutil -addstore TrustedPublisher T500Bt.cer >nul
sc query T500Bt >nul 2>&1
if errorlevel 1 (
  "%INST%" instalar T500Bt.inf ROOT\T500Bt
) else (
  echo Ya estaba instalado: se actualiza.
  pnputil /add-driver T500Bt.inf /install
)
echo.
echo Reinicia la tablet.  El Bluetooth aparece en Configuracion un minuto despues de arrancar.
echo Si no aparece, el registro esta en %SystemRoot%\T500Bt.log
pause
exit /b 0
:sinfw
echo Faltan apbtfw11.tlv y apnv11.bin en la carpeta "firmware".
echo Sacalos antes en el PC con 6-bluetooth.cmd ^(tablet en TWRP^).
pause
exit /b 1
:error
echo No se pudo copiar el firmware.
pause
exit /b 1
