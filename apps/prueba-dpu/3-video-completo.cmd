@echo off
rem Fase 3: video a pantalla completa, Venus -> rotador -> pantalla.  Se cierra solo a los 20 segundos.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
call cargar.cmd || exit /b 1
prueba.exe anotar "== FASE 3: video a pantalla completa"
start "" /wait T500Video.exe video.mp4 /solo /prueba:20 /registro:resultado.txt
prueba.exe juntar
echo.
echo FASE 3 HECHA.  Mandame resultado.txt y dime si iba fluido.
pause
