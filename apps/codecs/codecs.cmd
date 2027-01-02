@echo off
rem Comprueba HEVC y VP9 en Venus, imagen a imagen, y los activa en el reproductor si salen perfectos.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
set P=%ProgramFiles%\T500Video
if not exist "%P%\T500Video.exe" (echo Instala antes video-fijo-2. & pause & exit /b 1)
start "" /wait "%P%\T500Video.exe" /cerrar
if exist T500Venus (
    echo Driver de Venus nuevo...
    for %%f in (T500Venus\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
    T500Instalar.exe quitar ROOT\T500Venus >nul 2>&1
    T500Instalar.exe instalar T500Venus\T500Venus.inf ROOT\T500Venus || (echo El driver de Venus no se ha instalado.  Mandame una foto. & pause & exit /b 1)
    timeout /t 4 /nobreak >nul
)
del resultado.txt "%SystemRoot%\T500Venus.log" 2>nul
set /a HEVC=1, VP9=2
echo Comprobando.  Tarda un minuto o dos: no toques nada...
for %%i in (h*.t5v) do call :uno %%~ni HEVC
for %%i in (v*.t5v) do call :uno %%~ni VP9
set /a TODO=HEVC+VP9
copy /y T500Video.exe "%P%\" >nul || echo El reproductor no se ha podido cambiar.
reg add HKLM\SOFTWARE\T500Video /v Codecs /t REG_DWORD /d %TODO% /f >nul
echo Activados: %TODO% (1 HEVC, 2 VP9, 3 los dos) >> resultado.txt
echo ---- T500Venus.log >> resultado.txt
type "%SystemRoot%\T500Venus.log" >> resultado.txt 2>nul
cls
type resultado.txt
echo.
echo HECHO.  Mandame resultado.txt.  Ahora se abre un video VP9: mira si se ve bien.
pause
start "" /wait "%P%\T500Video.exe" v1080.webm
exit /b
:uno
echo ---- %1 >> resultado.txt
echo   %1...
prueba.exe codec %1.t5v || set /a %2=0
exit /b
