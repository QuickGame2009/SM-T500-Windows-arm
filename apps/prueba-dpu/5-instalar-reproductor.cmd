@echo off
rem Pone el reproductor en Abrir con.  No cambia el reproductor de siempre.  Para quitarlo: 5-instalar-reproductor.cmd quitar
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
set P=%ProgramFiles%\T500Video
if /i "%~1"=="quitar" goto quitar
if not exist "%P%" mkdir "%P%"
start "" /wait T500Video.exe /cerrar
timeout /t 2 /nobreak >nul
copy /y T500Video.exe "%P%\" >nul || (echo Cierra el reproductor y repite. & pause & exit /b 1)
start "" /wait "%P%\T500Video.exe" /registrar
echo LISTO.  En un video: clic derecho - Abrir con - T500 Video (hardware).
echo De momento, tras reiniciar no hay capa de video: el reproductor funciona, pero dibuja con la CPU.
pause
exit /b
:quitar
start "" /wait T500Video.exe /cerrar
start "" /wait T500Video.exe /borrar
rmdir /s /q "%P%" 2>nul
echo Quitado.
pause
