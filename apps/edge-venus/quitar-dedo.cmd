@echo off
rem Vuelve al tactil de antes y quita T500Ventanas.  Doble clic.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
"%SystemRoot%\T500Gpu\T500Ventanas.exe" /fuera
reg delete HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Run /v T500Ventanas /f
for /f %%i in (%SystemRoot%\T500Gpu\tactil-nuevo.txt) do pnputil /delete-driver %%i /uninstall /force
del "%SystemRoot%\T500Gpu\instalado-dedo.txt" 2>nul
echo Quitado.  Reinicia la tablet.
pause
