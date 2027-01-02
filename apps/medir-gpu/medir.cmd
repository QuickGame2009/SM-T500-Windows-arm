@echo off
rem Mide en que se va el tiempo de cada fotograma.  No instala nada: usa el driver de gpu-8.
cd /d "%~dp0"
del resultado-medir.txt t.txt* 2>nul
set T500_TIEMPOS=1
call :uno "normal, 3 cubos" 3 0
call :uno "normal, 400 cubos" 400 0
call :uno "con BitBlt" 3 1
call :uno "sin mostrar la imagen" 3 2
set T500_GIRA=1
call :uno "esperando sin dormir" 3 0
call :uno "esperando sin dormir y sin mostrarla" 3 2
type resultado-medir.txt
echo.
echo HECHO.  Mandame resultado-medir.txt
pause
exit /b
:uno
echo Midiendo: %~1...
echo ---- %~1 >> resultado-medir.txt
set T500_PRESENTA=%3
start "" /wait cmd /c "T500Cubo.exe %2 /prueba t.txt 2>> resultado-medir.txt"
type t.txt >> resultado-medir.txt
del t.txt* 2>nul
exit /b
