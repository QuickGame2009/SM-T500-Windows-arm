@echo off
rem Abre un video y apunta cada segundo quien lo descodifica y quien gasta CPU.  Clic derecho -> Ejecutar como administrador.
rem Con otro video: arrastralo sobre este archivo, o  medir.cmd mi-video.mp4
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
cd /d "%~dp0"
set V=%~1
if "%V%"=="" set V=video.mp4
medir-video.exe "%V%" 30
echo.
pause
