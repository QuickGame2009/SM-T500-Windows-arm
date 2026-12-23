@echo off
rem Comprueba HEVC y VP9 en Venus, imagen a imagen, y los activa en el reproductor si salen perfectos.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
set P=%ProgramFiles%\T500Video
if not exist "%P%\T500Video.exe" (echo Instala antes video-fijo-2. & pause & exit /b 1)
start "" /wait "%P%\T500Video.exe" /cerrar
del resultado.txt "%SystemRoot%\T500Venus.log" 2>nul
set /a HEVC=1, VP9=2
echo Comprobando.  Tarda un minuto o dos: no toques nada...
call :uno a720 NADA
for %%i in (h480 h720 h1080) do call :uno %%i HEVC
for %%i in (v480 v720 v1080) do call :uno %%i VP9
set /a TODO=HEVC+VP9
copy /y T500Video.exe "%P%\" >nul || echo El reproductor no se ha podido cambiar.
reg add HKLM\SOFTWARE\T500Video /v Codecs /t REG_DWORD /d %TODO% /f >nul
echo Activados: %TODO% (1 HEVC, 2 VP9, 3 los dos) >> resultado.txt
echo ---- T500Venus.log >> resultado.txt
type "%SystemRoot%\T500Venus.log" >> resultado.txt 2>nul
cls
type resultado.txt | findstr /v "^FW"
echo.
echo HECHO.  Mandame resultado.txt.  Ahora se abren dos videos, uno detras de otro: mira si se ven bien.
pause
start "" /wait "%P%\T500Video.exe" h1080.mp4
start "" /wait "%P%\T500Video.exe" v1080.webm
exit /b
:uno
echo ---- %1 >> resultado.txt
echo   %1...
prueba.exe codec %1.t5v || set /a %2=0
exit /b
