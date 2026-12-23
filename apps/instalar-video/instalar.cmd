@echo off
rem Instala fijos los drivers de pantalla y Venus con la capa de video, y el reproductor.  Doble clic.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007 >nul 2>&1 || (echo Falta la UEFI con el dispositivo de pantalla. & pause & exit /b 1)
if not exist "%SystemRoot%\T500Venus\venus.mdt" (echo Falta el firmware de Venus: instala antes venus-5. & pause & exit /b 1)
start "" /wait T500Video.exe /cerrar
powershell -NoProfile -Command "$s=135-[int]([Environment]::TickCount/1000); if ($s -gt 0) { 'Recien encendida: espero '+$s+' s'; Start-Sleep $s }"
for %%d in (T500Display T500Venus) do for %%f in (%%d\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
echo.
echo 1 de 3: Venus...
T500Instalar.exe quitar ROOT\T500Venus >nul 2>&1
T500Instalar.exe instalar T500Venus\T500Venus.inf ROOT\T500Venus || (echo El driver de Venus no se ha instalado.  Mandame una foto. & pause & exit /b 1)
echo 2 de 3: pantalla.  Parpadeara un par de veces...
powershell -NoProfile -Command "foreach ($f in Get-ChildItem $env:windir\INF\oem*.inf) { if (Select-String -Path $f -Pattern 'SMTA0007|ROOT.T500Display' -Quiet) { pnputil /delete-driver $f.Name /uninstall /force | Out-Null } }"
timeout /t 4 /nobreak >nul
if exist "%SystemRoot%\T500Display.log" del "%SystemRoot%\T500Display.log"
reg delete HKLM\SOFTWARE\T500Display /f >nul 2>&1
pnputil /add-driver T500Display\T500Display.inf /install >nul
timeout /t 6 /nobreak >nul
pnputil /enum-devices /instanceid "ACPI\SMTA0007\0" | findstr /i "CM_PROB" >nul && goto mal
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Display\Parameters /v Arranque /t REG_DWORD /d 2 /f >nul || goto mal
echo 3 de 3: reproductor...
set P=%ProgramFiles%\T500Video
if not exist "%P%" mkdir "%P%"
copy /y T500Video.exe "%P%\" >nul || (echo Cierra el reproductor y repite. & pause & exit /b 1)
start "" /wait "%P%\T500Video.exe" /registrar
echo.
echo LISTO.  Ya no hacen falta los de prueba: funciona tambien despues de reiniciar.
echo En un video: clic derecho - Abrir con - T500 Video (hardware).
pause
exit /b
:mal
echo.
echo LA PANTALLA NO HA QUEDADO BIEN.  Sigue la de Windows.  Mandame una foto de esto.  Para volver a la de antes: pantalla.zip
type "%SystemRoot%\T500Display.log"
pause
