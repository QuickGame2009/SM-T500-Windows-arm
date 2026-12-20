@echo off
rem En la tablet, con Windows ya instalado y la pantalla girada como la quieres (Configuracion > Pantalla > Orientacion):
rem guarda la configuracion de pantalla en C:\T500\pantalla-horizontal.reg.  Copia ese fichero a windows\ del kit
rem y preparar-imagen la pondra en la imagen: Windows saldra asi desde el primer inicio (asistente y WinRE incluidos).
net session >nul 2>&1 || (echo Ejecuta esta consola como administrador & pause & exit /b 1)
if not exist C:\T500 md C:\T500
set K=HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers
reg export %K%\Configuration "%TEMP%\t500-c.reg" /y >nul || (echo No se pudo exportar Configuration & exit /b 1)
reg export %K%\Connectivity "%TEMP%\t500-n.reg" /y >nul || (echo No se pudo exportar Connectivity & exit /b 1)
powershell -NoProfile -Command "$a=Get-Content $env:TEMP\t500-c.reg -Raw; $b=(Get-Content $env:TEMP\t500-n.reg -Raw) -replace '^Windows Registry Editor Version 5.00\s*',''; Set-Content C:\T500\pantalla-horizontal.reg ($a+[Environment]::NewLine+$b) -Encoding Unicode"
del "%TEMP%\t500-c.reg" "%TEMP%\t500-n.reg"
echo Guardado: C:\T500\pantalla-horizontal.reg
