@echo off
rem Actualiza solo el driver de pantalla (T500Display).  Doble clic.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
reg query HKLM\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007 >nul 2>&1 || (echo Falta la UEFI con el dispositivo de pantalla. & pause & exit /b 1)
powershell -NoProfile -Command "$s=135-[int]([Environment]::TickCount/1000); if ($s -gt 0) { 'Recien encendida: espero '+$s+' s'; Start-Sleep $s }"
for %%f in (T500Display\*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
echo Cambiando el driver de pantalla.  Parpadeara un par de veces...
powershell -NoProfile -Command "foreach ($f in Get-ChildItem $env:windir\INF\oem*.inf) { if (Select-String -Path $f -Pattern 'SMTA0007|ROOT.T500Display' -Quiet) { pnputil /delete-driver $f.Name /uninstall /force | Out-Null } }"
timeout /t 4 /nobreak >nul
if exist "%SystemRoot%\T500Display.log" move /y "%SystemRoot%\T500Display.log" T500Display-antes.log >nul
if exist "%SystemRoot%\T500Display.paso" del /f "%SystemRoot%\T500Display.paso"
pnputil /add-driver T500Display\T500Display.inf /install >nul
pnputil /scan-devices >nul
timeout /t 6 /nobreak >nul
pnputil /enum-devices /instanceid "ACPI\SMTA0007\0" | findstr /i "CM_PROB" >nul && goto mal
reg add HKLM\SYSTEM\CurrentControlSet\Services\T500Display\Parameters /v Arranque /t REG_DWORD /d 2 /f >nul || goto mal
echo.
echo LISTO.  La pantalla debe verse ya a 2000x1200.
echo Usala 2 minutos y reinicia para comprobar que vuelve sola.
pause
exit /b
:mal
echo.
echo LA PANTALLA NO HA QUEDADO BIEN.  Sigue la de Windows.  Mandame una foto de esto.
type "%SystemRoot%\T500Display.log"
pause
