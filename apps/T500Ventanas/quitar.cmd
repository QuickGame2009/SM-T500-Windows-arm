@echo off
rem Quita T500Ventanas.  El tactil va como siempre.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
schtasks /delete /tn T500Ventanas /f
"%SystemRoot%\T500Gpu\T500Ventanas.exe" /fuera
echo Quitado.
pause
