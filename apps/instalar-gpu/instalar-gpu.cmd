@echo off
rem Deja puesto T500Gpu (la GPU para los programas) y prueba OpenGL con ella.  Para quitarlo: quitar-gpu.cmd
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
echo Guarda lo que tengas abierto: si algo sale mal, la tablet puede colgarse o reiniciarse.
echo La GPU no se enciende al arrancar Windows: solo cuando la pide un programa.
pause
if not exist firmware\a630_sqe.fw (echo Falta la carpeta firmware. & pause & exit /b 1)
for %%d in (T500Gpu T500Rpm) do for %%f in (%%d\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
if exist T500Rpm pnputil /add-driver T500Rpm\T500Rpm.inf /install
T500Instalar.exe quitar ROOT\T500Gpu >nul 2>&1
del "%SystemRoot%\T500Gpu.log" 2>nul
mkdir "%SystemRoot%\T500Gpu" 2>nul
copy /y firmware\*.* "%SystemRoot%\T500Gpu" >nul
T500Instalar.exe instalar T500Gpu\T500Gpu.inf ROOT\T500Gpu || (echo El driver no se ha instalado.  Mandame una foto. & pause & exit /b 1)
timeout /t 2 /nobreak >nul
cd T500Cubo
del prueba*.* 2>nul
call :prueba 1 sysmem,nobin,notile,noubwc 3
call :prueba 2 sysmem,nobin 3
call :prueba 3 perf_nada 3
call :prueba 4 perf_nada 100
cd ..
echo T500Gpu.log: > resultado-gpu.txt
type "%SystemRoot%\T500Gpu.log" >> resultado-gpu.txt
for %%i in (1 2 3 4) do (echo ---- prueba %%i >> resultado-gpu.txt & type T500Cubo\prueba%%i.txt >> resultado-gpu.txt 2>nul & type T500Cubo\errores%%i.txt >> resultado-gpu.txt 2>nul)
echo.
type resultado-gpu.txt
echo.
echo HECHO.  Mandame resultado-gpu.txt.  Ahora se abre T500Cubo (teclas + y - para mas o menos cubos, F11 pantalla completa, Esc salir).
start "" /d T500Cubo T500Cubo\T500Cubo.exe
pause
exit /b
:prueba
echo Prueba %1 de 4...
set FD_MESA_DEBUG=%2
if "%2"=="perf_nada" set FD_MESA_DEBUG=
start "" /wait cmd /c "T500Cubo.exe %3 /prueba prueba%1.txt 2> errores%1.txt"
set FD_MESA_DEBUG=
exit /b
