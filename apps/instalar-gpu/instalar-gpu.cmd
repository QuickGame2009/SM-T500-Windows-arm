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
xcopy /e /i /y /q opengl "%SystemRoot%\T500Gpu\opengl" >nul
T500Instalar.exe instalar T500Gpu\T500Gpu.inf ROOT\T500Gpu || (echo El driver no se ha instalado.  Mandame una foto. & pause & exit /b 1)
timeout /t 2 /nobreak >nul
for %%a in (arm64 x64 x86) do (
    del opengl\%%a\prueba*.* 2>nul
)
set N=0
call :prueba arm64 3
call :prueba arm64 400
call :prueba x64 3
call :prueba x86 3
echo T500Gpu.log: > resultado-gpu.txt
type "%SystemRoot%\T500Gpu.log" >> resultado-gpu.txt
for %%a in (arm64 x64 x86) do (echo ---- %%a >> resultado-gpu.txt & type opengl\%%a\prueba.txt >> resultado-gpu.txt 2>nul & type opengl\%%a\errores.txt >> resultado-gpu.txt 2>nul)
echo.
type resultado-gpu.txt
echo.
echo HECHO.  Mandame resultado-gpu.txt.  Ahora se abre T500Cubo (teclas + y - para mas o menos cubos, F11 pantalla completa, Esc salir).
start "" /d opengl\arm64 opengl\arm64\T500Cubo.exe
pause
exit /b
:prueba
set /a N+=1
echo Prueba %N% de 4: programa %1...
pushd opengl\%1
start "" /wait cmd /c "T500Cubo.exe %2 /prueba prueba.txt 2>> errores.txt"
popd
exit /b
