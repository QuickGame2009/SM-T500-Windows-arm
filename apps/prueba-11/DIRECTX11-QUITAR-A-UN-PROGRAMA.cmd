@echo off
rem Todos los programas ven DirectX 11.  Si alguno va peor asi, arrastra aqui su .exe: se queda con el 10.1.  Otra vez, y lo recupera.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0' -ArgumentList '\"%~nx1\"'" & exit /b)
set "P=%~nx1"
if "%P%"=="" set /p "P=Escribe el nombre del programa (por ejemplo juego.exe): "
if "%P%"=="" exit /b
powershell -NoProfile -Command "$f = $env:windir + '\T500Gpu\once.txt'; $l = @(Get-Content $f -ErrorAction SilentlyContinue | Where-Object { $_.Trim() }); $n = $env:P; $o = @($l | Where-Object { $_ -notlike ($n + ' *') }); if ($l -contains ($n + ' 1')) { Set-Content $f $o -Encoding ASCII; $n + ' vuelve a tener DirectX 11.  Cierralo y abrelo.' } else { Set-Content $f ($o + ($n + ' 1')) -Encoding ASCII; $n + ' se queda sin DirectX 11 (con el 10.1).  Cierralo y abrelo.' }"
pause
