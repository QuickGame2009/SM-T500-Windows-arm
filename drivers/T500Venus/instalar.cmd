@echo off
rem Video por hardware (Venus) para Windows en el SM-T500.  Clic derecho -> Ejecutar como administrador.  No hace falta reiniciar.
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
cd /d "%~dp0"
set FW=%SystemRoot%\T500Venus
if not exist "%FW%" mkdir "%FW%"
if exist firmware\venus.mdt copy /y firmware\venus.* "%FW%\" >nul
if not exist "%FW%\venus.mdt" (echo Falta el firmware: pon venus.mdt y venus.b00... en la carpeta firmware & pause & exit /b 1)
del "%SystemRoot%\T500Venus.log" "%FW%\prueba.t5v" "%FW%\fotograma.bmp" 2>nul
for %%f in (T500Venus\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
T500Instalar.exe quitar ROOT\T500Venus >nul 2>&1
T500Instalar.exe instalar T500Venus\T500Venus.inf ROOT\T500Venus || (echo El driver no se ha instalado. & pause & exit /b 1)
rem Si algun programa la tiene abierta no se puede sustituir, pero si cambiar de nombre
del "%SystemRoot%\System32\T500VenusMft.*.viejo" 2>nul
if exist "%SystemRoot%\System32\T500VenusMft.dll" ren "%SystemRoot%\System32\T500VenusMft.dll" T500VenusMft.%RANDOM%.viejo
copy /y T500Venus\T500VenusMft.dll "%SystemRoot%\System32\" >nul || (echo Cierra los reproductores de video y repite. & pause & exit /b 1)
regsvr32 /s "%SystemRoot%\System32\T500VenusMft.dll" || (echo Windows no ha aceptado el descodificador. & pause & exit /b 1)
echo.
if not exist video.mp4 (echo Instalado. & pause & exit /b 0)
echo Instalado.  Probando con video.mp4 (tarda menos de un minuto)...
echo.
probar-video.exe video.mp4 D3A04DAC
echo. >> resultado.txt
if exist "%SystemRoot%\T500Venus.log" type "%SystemRoot%\T500Venus.log" >> resultado.txt
if exist "%SystemRoot%\T500Venus.log" type "%SystemRoot%\T500Venus.log"
echo.
echo Ahora se abre el video en el reproductor de Windows.
pause
start "" video.mp4
