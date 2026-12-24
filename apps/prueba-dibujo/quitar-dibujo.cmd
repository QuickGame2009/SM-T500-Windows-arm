@echo off
rem Por si la prueba se corto: quita T500Dibujo.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
T500Instalar.exe quitar ROOT\T500Dibujo
if exist "%SystemRoot%\T500Dibujo.log" copy /y "%SystemRoot%\T500Dibujo.log" T500Dibujo-log.txt >nul
echo Quitado.  Si la prueba se corto, mandame T500Dibujo-log.txt.
pause
