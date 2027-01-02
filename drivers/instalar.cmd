@echo off
rem instalar.cmd - instala o actualiza en la tablet los drivers que haya junto a este fichero (una carpeta por driver).
rem Clic derecho -> Ejecutar como administrador.  Con nombres instala solo esos:  instalar.cmd T500Bt T500Sd
rem   HimaxSpiTouch   tactil            T500Rpm   alimentacion (hace falta para T500Bt y T500Sd)
rem   T500Pmic        bateria, carga    T500Bt    Bluetooth: el firmware lo saca de la propia tablet
rem   T500Plataforma  CPU y brillo      T500Sd    ranura microSD
rem   T500UsbC        conector USB-C    T500Wifi  Wi-Fi: el firmware lo saca de la propia tablet; al actualizar reinicia y termina solo
rem   T500Dsp         sonido, giro y brillo automaticos (con T500Audio): saca lo que necesita de la propia tablet; al actualizar, igual que el Wi-Fi
rem   T500Display     grafica, pantalla y video (con T500Gpu y T500Venus): el firmware lo saca de la propia tablet; se enciende al reiniciar
rem   T500Gps         GPS (con T500Wifi): lo usan Mapas y los demas programas
rem Con T500_CALLADO=1 no se para a preguntar (instalacion de Windows).
rem T500Pep no se instala aqui: es un servicio de arranque y lo pone windows\preparar-imagen.
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
set "PARA=pause"
if defined T500_CALLADO set "PARA=cd ."
if defined T500_SIN_PAUSA set "PARA=cd ."
cd /d "%~dp0"
set "LISTA=%*"
if not defined LISTA set "LISTA=HimaxSpiTouch T500Pmic T500Plataforma T500UsbC T500Rpm T500Bt T500Sd T500Dsp T500Wifi T500Display"

rem --- certificados de prueba
for /r %%f in (*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)

for %%d in (%LISTA%) do if exist "%%d\%%d.inf" call :uno %%d
echo.
echo Listo.  REINICIA la tablet para que empiece a funcionar.
echo Registros: %SystemRoot%\(nombre del driver).log
%PARA%
exit /b 0

:uno
echo --- %1
if /i "%1"=="T500Wifi" goto :wifi
if /i "%1"=="T500Gps" goto :gps
if /i "%1"=="T500Dsp" goto :sonido
if /i "%1"=="T500Audio" goto :sonido
if /i "%1"=="T500Display" goto :grafica
if /i "%1"=="T500Gpu" goto :grafica
if /i "%1"=="T500Venus" goto :grafica
if /i "%1"=="T500Bt" call :bluetooth
if /i "%1"=="T500Sd" call :microsd
pnputil /add-driver "%1\%1.inf" /install
rem UEFI anteriores al 20-12-2026: no tienen estos dispositivos y se crean como dispositivos raiz
if /i "%1"=="T500Pmic" call :raiz %1 SMTA0001
if /i "%1"=="T500Pmic" if exist "T500Pmic\ciclos.ps1" powershell -NoProfile -ExecutionPolicy Bypass -File "T500Pmic\ciclos.ps1"
if /i "%1"=="T500Plataforma" call :raiz %1 SMTA0002
if /i "%1"=="T500UsbC" call :raiz %1 SMTA0003
exit /b 0

:wifi
powershell -NoProfile -ExecutionPolicy Bypass -File "T500Wifi\instalar-wifi.ps1"
exit /b 0

:gps
T500Instalar.exe instalar "T500Gps\T500Gps.inf" ROOT\T500Gps
exit /b 0

:sonido
powershell -NoProfile -ExecutionPolicy Bypass -File "T500Dsp\instalar-sonido.ps1"
exit /b 0

:grafica
powershell -NoProfile -ExecutionPolicy Bypass -File "T500Display\instalar-gpu.ps1"
exit /b 0

:raiz
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\%2 >nul 2>&1 && exit /b 0
if exist T500Instalar.exe T500Instalar.exe instalar "%1\%1.inf" ROOT\%1
exit /b 0

:bluetooth
if not exist "%SystemRoot%\T500Bt" mkdir "%SystemRoot%\T500Bt"
if exist "firmware\apbtfw11.tlv" copy /y "firmware\apbtfw11.tlv" "%SystemRoot%\T500Bt\" >nul
if exist "firmware\apnv11.bin" copy /y "firmware\apnv11.bin" "%SystemRoot%\T500Bt\" >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "T500Bt\instalar-bluetooth.ps1"
rem restos de la version de un solo driver
reg delete HKLM\SYSTEM\CurrentControlSet\Services\T500Bt\Parameters /v MicroSd /f >nul 2>&1
if exist T500Instalar.exe T500Instalar.exe quitar ROOT\T500Bt >nul 2>&1
exit /b 0

:microsd
rem restos de la version con tareas programadas
schtasks /delete /tn T500-microSD /f >nul 2>&1
schtasks /delete /tn T500-microSD-cambio /f >nul 2>&1
for %%f in (t500-sd.ps1 t500-sd.log t500-sd-letras.txt tareas-sd.ps1 instalar-sd.cmd expulsar-sd.cmd expulsar-sd.ps1 ver-sd.cmd) do if exist "C:\T500\%%f" del /q "C:\T500\%%f"
exit /b 0
