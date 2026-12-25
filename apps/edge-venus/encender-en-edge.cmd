@echo off
net session >nul 2>&1 || (powershell -Command "Start-Process -Verb RunAs '%~f0'" & exit /b)
md "%windir%\T500Gpu" 2>nul
>"%windir%\T500Gpu\once.txt" echo msedge.exe 2
echo Venus ENCENDIDO en Edge.
echo Cierra Edge del todo y vuelve a abrirlo.
pause
