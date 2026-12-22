@echo off
rem Cambiar la microSD con la tablet encendida.  Como administrador.  Solo toca ACPI\QCOM24BF\1 (la ranura).
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador. & pause & exit /b 1)
echo Cierra antes los archivos que tengas abiertos de la tarjeta.
pause
pnputil /disable-device "ACPI\QCOM24BF\1" || (echo No se pudo desconectar: NO saques la tarjeta. & pause & exit /b 1)
echo.
echo Ya puedes sacarla.  Mete la otra y pulsa una tecla.  (Si cierras esta ventana, vuelve a ejecutar esto.)
pause
pnputil /enable-device "ACPI\QCOM24BF\1"
timeout /t 5 /nobreak >nul
powershell -NoProfile -Command "Get-Disk | Format-Table Number,FriendlyName,Size -Auto; Get-Content C:\Windows\T500Bt.log -Tail 60 | Select-String deteccion"
pause
