@echo off
rem Pone un momento la Adreno como segunda tarjeta grafica (T500Dibujo), dibuja con ella y la quita.  El driver de pantalla no se toca.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
if not exist "%SystemRoot%\T500Gpu\a630_sqe.fw" (echo Falta T500Gpu: instala antes gpu-8. & pause & exit /b 1)
echo Guarda lo que tengas abierto.  La pantalla puede parpadear o ponerse negra un momento.
echo Si se queda negra, espera 3 minutos: se quita solo.  Si ni asi vuelve, manten pulsado el boton de encendido y enciendela otra vez.
pause
del resultado.zip resultado-dibujo.txt dibujo.* dibujo2.* 2>nul
del "%SystemRoot%\T500Dibujo.log" 2>nul
T500Instalar.exe quitar ROOT\T500Dibujo >nul 2>&1
copy /y T500D3D.dll "%SystemRoot%\System32\T500D3D.dll" >nul || (echo No puedo copiar la DLL: reinicia y prueba otra vez. & pause & exit /b 1)
for %%f in (T500Dibujo\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
echo Actualizando T500Gpu...
for %%f in (T500Gpu\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
T500Instalar.exe quitar ROOT\T500Gpu >nul 2>&1
del "%SystemRoot%\T500Gpu.log" 2>nul
T500Instalar.exe instalar T500Gpu\T500Gpu.inf ROOT\T500Gpu > dibujo.gpu 2>&1
type dibujo.gpu
timeout /t 2 /nobreak >nul
echo Instalando la tarjeta...
T500Instalar.exe instalar T500Dibujo\T500Dibujo.inf ROOT\T500Dibujo > dibujo.ins 2>&1
type dibujo.ins
timeout /t 5 /nobreak >nul
echo Dibujando con ella (como mucho 3 minutos)...
set T500_DICE=1
call :pinta dibujo "/compartir /tarjeta"
echo Otra vez, como los programas de la Tienda...
set T500_POR_TARJETA=1
call :pinta dibujo2 "/compartir"
set T500_POR_TARJETA=
echo ---- instalar> resultado-dibujo.txt
type dibujo.gpu >> resultado-dibujo.txt 2>nul
type dibujo.ins >> resultado-dibujo.txt
echo ---- tarjetas>> resultado-dibujo.txt
powershell -NoProfile -Command "Get-PnpDevice -Class Display | ForEach-Object { '{0} | {1} | {2} | {3}' -f $_.Status, $_.Problem, $_.FriendlyName, $_.InstanceId }" >> resultado-dibujo.txt
echo ---- dibujar>> resultado-dibujo.txt
for %%n in (dibujo dibujo2) do (
    echo -- %%n >> resultado-dibujo.txt
    type %%n.sal >> resultado-dibujo.txt 2>nul
    type %%n.err >> resultado-dibujo.txt 2>nul
    type %%n.txt >> resultado-dibujo.txt 2>nul
)
echo Quitandola...
T500Instalar.exe quitar ROOT\T500Dibujo >> resultado-dibujo.txt 2>&1
if exist dibujo.txt.bmp (powershell -NoProfile -Command "Add-Type -AssemblyName System.Drawing; $b=[Drawing.Image]::FromFile((Resolve-Path 'dibujo.txt.bmp').Path); $b.Save((Join-Path $pwd 'dibujo.png'),[Drawing.Imaging.ImageFormat]::Png); $b.Dispose()" & del dibujo.txt.bmp)
echo ---- T500Dibujo.log>> resultado-dibujo.txt
type "%SystemRoot%\T500Dibujo.log" >> resultado-dibujo.txt 2>nul
echo ---- T500Gpu.log>> resultado-dibujo.txt
type "%SystemRoot%\T500Gpu.log" >> resultado-dibujo.txt 2>nul
echo ---- T500Display.log>> resultado-dibujo.txt
powershell -NoProfile -Command "Get-Content $env:SystemRoot\T500Display.log -Tail 60" >> resultado-dibujo.txt 2>nul
echo ---- avisos de Windows>> resultado-dibujo.txt
powershell -NoProfile -Command "Get-WinEvent -FilterHashtable @{LogName='System','Application';StartTime=(Get-Date).AddMinutes(-6);Level=1,2,3} -ErrorAction SilentlyContinue | Where-Object { $_.ProviderName -match 'Display|dxg|Application Error|Dwm|BugCheck|WER|PnP|DriverFrameworks|Desktop Window' } | Select-Object -First 25 | ForEach-Object { '{0:HH:mm:ss} {1} {2}: {3}' -f $_.TimeCreated, $_.ProviderName, $_.Id, ($_.Message -replace '\s+', ' ') }" >> resultado-dibujo.txt
powershell -NoProfile -Command "Compress-Archive -Force -Path resultado-dibujo.txt, dibujo*.png -DestinationPath resultado.zip -ErrorAction SilentlyContinue; if (-not (Test-Path resultado.zip)) { Compress-Archive -Force -Path resultado-dibujo.txt -DestinationPath resultado.zip }"
type resultado-dibujo.txt
echo.
echo HECHO.  Mandame resultado.zip.
pause
exit /b
:pinta
powershell -NoProfile -Command "$p = Start-Process .\T500CuboD3D.exe -ArgumentList '%~2 /prueba %1.txt' -PassThru -NoNewWindow -RedirectStandardError %1.err; $null = $p.Handle; if (-not $p.WaitForExit(180000)) { $p.Kill(); 'NO ACABA' } else { 'salida {0:X8}' -f $p.ExitCode }" > %1.sal
exit /b
