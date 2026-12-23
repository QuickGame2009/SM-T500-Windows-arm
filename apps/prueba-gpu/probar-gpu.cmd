@echo off
rem GPU: encenderla, darle memoria y su firmware (carpeta firmware, sacado de la propia tablet), que ejecute ordenes, que mueva imagenes y apagarla.  No queda nada encendido ni puesto para el arranque.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
set P=HKLM\SYSTEM\CurrentControlSet\Services\T500Gpu\Parameters
echo Guarda lo que tengas abierto: si algo sale mal, la tablet puede colgarse o reiniciarse.  No queda nada para el siguiente arranque.
pause
for %%f in (T500Gpu\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
rem T500Rpm nuevo: deja pedir la tension de la GPU
for %%f in (T500Rpm\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
if exist T500Rpm pnputil /add-driver T500Rpm\T500Rpm.inf /install
T500Instalar.exe quitar ROOT\T500Gpu >nul 2>&1
del "%SystemRoot%\T500Gpu.log" 2>nul
if not exist firmware\a630_sqe.fw (echo Falta la carpeta firmware. & pause & exit /b 1)
mkdir "%SystemRoot%\T500Gpu" 2>nul
del "%SystemRoot%\T500Gpu\*.bmp" 2>nul
copy /y escenas\*.t5g "%SystemRoot%\T500Gpu" >nul
copy /y firmware\*.* "%SystemRoot%\T500Gpu" >nul
T500Instalar.exe instalar T500Gpu\T500Gpu.inf ROOT\T500Gpu || (echo El driver no se ha instalado.  Mandame una foto. & pause & exit /b 1)
call :etapa 10
:fin
T500Instalar.exe quitar ROOT\T500Gpu >nul 2>&1
copy /y "%SystemRoot%\T500Gpu.log" resultado-gpu.txt >nul
del *.bmp 2>nul
copy /y "%SystemRoot%\T500Gpu\*.bmp" . >nul 2>&1
echo.
type resultado-gpu.txt
echo.
echo HECHO.  Mandame resultado-gpu.txt, triangulo.bmp y cubo.bmp
for %%i in (triangulo.bmp cubo.bmp) do if exist %%i start "" %%i
pause
exit /b
:etapa
echo Probando, unos segundos...
reg add %P% /v Etapa /t REG_DWORD /d %1 /f >nul
powershell -NoProfile -Command "Get-PnpDevice | Where-Object { $_.HardwareID -contains 'ROOT\T500Gpu' } | ForEach-Object { pnputil /restart-device $_.InstanceId | Out-Null }"
timeout /t 10 /nobreak >nul
findstr /c:"etapa %1: BIEN" "%SystemRoot%\T500Gpu.log" >nul
exit /b %errorlevel%
