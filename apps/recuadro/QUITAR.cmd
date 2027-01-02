@echo off
rem Quita T500Recuadro.  Se queda la opcion de Windows de ver la ventana entera.
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
set "D=%ProgramFiles%\T500Recuadro"
schtasks /delete /tn T500Recuadro /f >nul 2>&1
if exist "%D%\T500Recuadro.exe" "%D%\T500Recuadro.exe" /fuera
timeout /t 2 /nobreak >nul
if exist "%D%\T500Recuadro.exe" del /q "%D%\T500Recuadro.exe"
if exist "%D%" rmdir "%D%"
if exist "%D%" (echo No se ha podido quitar del todo: reinicia y repite.) else echo QUITADO.
pause
