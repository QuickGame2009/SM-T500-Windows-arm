@echo off
rem Fase 1: una imagen fija en la capa de video.  Vuelve sola al escritorio.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
call cargar.cmd || exit /b 1
echo.
echo Saldra una imagen de colores a pantalla completa, luego se movera y cambiara de tamano, y volvera el escritorio.  Unos 15 segundos.
timeout /t 3 >nul
prueba.exe imagen
prueba.exe juntar
echo.
echo FASE 1 HECHA.  Mandame resultado.txt y dime: se veia derecha, con los colores bien y el circulo redondo?
pause
