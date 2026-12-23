@echo off
rem GPU: encenderla, darle memoria y su firmware (carpeta firmware, sacado de la propia tablet), que ejecute una orden y apagarla.  No queda nada encendido ni puesto para el arranque.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
set P=HKLM\SYSTEM\CurrentControlSet\Services\T500Gpu\Parameters
echo Guarda lo que tengas abierto: si algo sale mal, la tablet puede colgarse o reiniciarse.  No queda nada para el siguiente arranque.
pause
for %%f in (T500Gpu\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
T500Instalar.exe quitar ROOT\T500Gpu >nul 2>&1
del "%SystemRoot%\T500Gpu.log" 2>nul
if not exist firmware\a630_sqe.fw (echo Falta la carpeta firmware. & pause & exit /b 1)
mkdir "%SystemRoot%\T500Gpu" 2>nul
copy /y firmware\*.* "%SystemRoot%\T500Gpu" >nul
T500Instalar.exe instalar T500Gpu\T500Gpu.inf ROOT\T500Gpu || (echo El driver no se ha instalado.  Mandame una foto. & pause & exit /b 1)
for %%e in (1 2 3 4 5 6) do call :etapa %%e || goto fin
:fin
T500Instalar.exe quitar ROOT\T500Gpu >nul 2>&1
copy /y "%SystemRoot%\T500Gpu.log" resultado-gpu.txt >nul
echo.
type resultado-gpu.txt
echo.
echo HECHO.  Mandame resultado-gpu.txt
pause
exit /b
:etapa
echo Etapa %1 de 6...
reg add %P% /v Etapa /t REG_DWORD /d %1 /f >nul
powershell -NoProfile -Command "Get-PnpDevice | Where-Object { $_.HardwareID -contains 'ROOT\T500Gpu' } | ForEach-Object { pnputil /restart-device $_.InstanceId | Out-Null }"
timeout /t 3 /nobreak >nul
findstr /c:"etapa %1: BIEN" "%SystemRoot%\T500Gpu.log" >nul
exit /b %errorlevel%
