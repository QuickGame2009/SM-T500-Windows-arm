@echo off
rem Arrastra aqui el .exe de un juego o programa que pida DirectX 11 (nivel 11_0).  Si ya lo tenia, se lo quita.
fltmc >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0' -ArgumentList '\"%~nx1\"'" & exit /b)
set "P=%~nx1"
if "%P%"=="" set /p "P=Escribe el nombre del programa (por ejemplo juego.exe): "
if "%P%"=="" exit /b
powershell -NoProfile -Command "$f = $env:windir + '\T500Gpu\once.txt'; $l = @(Get-Content $f -ErrorAction SilentlyContinue | Where-Object { $_.Trim() }); $n = $env:P; $o = @($l | Where-Object { $_ -notlike ($n + ' *') }); if ($l -contains ($n + ' 2')) { Set-Content $f $o -Encoding ASCII; 'QUITADO: ' + $n + ' vuelve a lo normal.' } else { Set-Content $f ($o + ($n + ' 2')) -Encoding ASCII; 'PUESTO: ' + $n + ' ya ve DirectX 11_0.  Cierralo y abrelo.' }"
pause
