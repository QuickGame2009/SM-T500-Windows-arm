@echo off
rem Fase 4: video en ventana, con el escritorio encima.  25 segundos solo, y luego se abre el reproductor para probarlo.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
cd /d "%~dp0"
call cargar.cmd || exit /b 1
prueba.exe anotar "== FASE 4: video en ventana"
echo La ventana se movera sola 25 segundos.  No toques nada.
start "" /wait T500Video.exe video.mp4 /mueve /prueba:25 /registro:resultado.txt
prueba.exe juntar
echo.
echo Ahora se abre el reproductor normal.  Prueba a moverlo, ponerle otra ventana y el menu Inicio encima, los menus de velocidad y
echo subtitulos, y pantalla completa.  Si algo se queda mal, cierra el reproductor o reinicia.
start "" T500Video.exe video.mp4 /repetir
echo.
echo Mandame resultado.txt, y una foto si algo se ve raro.
pause
prueba.exe juntar
