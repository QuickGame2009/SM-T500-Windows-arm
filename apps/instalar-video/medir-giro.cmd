@echo off
rem Mide otra vez quien gira mejor el escritorio: 6 veces 9 segundos.  Deja resultado.txt
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
echo Un minuto.  No toques nada.
prueba.exe rotador
prueba.exe juntar
echo HECHO.  Mandame resultado.txt
pause
