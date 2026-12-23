@echo off
rem Fase 2: el rotador.  Primero una imagen fija y luego el escritorio de verdad.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
call cargar.cmd || exit /b 1
echo.
echo Primero la misma imagen; despues una ventana que se mueve, tres veces 9 segundos, girando el escritorio de tres maneras.
echo Fijate en si en alguna se ve algo raro (trozos, rayas, colores).  No toques nada.
timeout /t 4 >nul
prueba.exe rotador
prueba.exe juntar
echo.
echo FASE 2 HECHA.  Mandame resultado.txt y dime si en 1 de 3, 2 de 3 o 3 de 3 se veia algo raro.
pause
