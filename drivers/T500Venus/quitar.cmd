@echo off
rem Quita el video por hardware: Windows vuelve a su descodificador.  Clic derecho -> Ejecutar como administrador.
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
cd /d "%~dp0"
regsvr32 /u /s "%SystemRoot%\System32\T500VenusMft.dll"
ren "%SystemRoot%\System32\T500VenusMft.dll" T500VenusMft.%RANDOM%.viejo 2>nul
del "%SystemRoot%\System32\T500VenusMft.*.viejo" 2>nul
T500Instalar.exe quitar ROOT\T500Venus
echo Quitado.
pause
