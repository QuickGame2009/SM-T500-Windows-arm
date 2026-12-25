@echo off
rem Las demas ventanas, como antes: el freno solo con Edge y compania.  No reinicia.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
>"%SystemRoot%\T500Gpu\modo.txt" echo 0
echo Hecho: ahora solo Edge.  Para volver a todas, INSTALAR.cmd
pause
