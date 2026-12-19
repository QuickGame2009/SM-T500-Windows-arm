@echo off
rem Pone letra a las particiones de Windows y ESP de la tablet (en modo disco).  Primera vez:  5-montar.cmd -Formatear
cd /d "%~dp0"
net session >nul 2>&1 || (echo Ejecuta como administrador ^(clic derecho ^> Ejecutar como administrador^) & pause & exit /b 1)
powershell -NoProfile -ExecutionPolicy Bypass -File "scripts\montar-tablet.ps1" %*
echo.
pause
