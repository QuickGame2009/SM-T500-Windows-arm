@echo off
rem ARREGLAR-APAGADO.cmd - en la TABLET, doble clic.  Contra el pantallazo CRITICAL_PROCESS_DIED al apagar.
rem El servicio DPS (diagnostico de Windows) compartia proceso con uno imprescindible porque la tablet tiene 3 GB.  Si DPS falla al cerrarse,
rem se lo lleva por delante.  Se le pone en un proceso suyo.  Para dejarlo como estaba:  sc config DPS type= share
net session >nul 2>&1 || (powershell -NoProfile -Command "Start-Process -Verb RunAs -FilePath '%~f0'" & exit /b)
sc.exe config DPS type= own
reg query HKLM\SYSTEM\CurrentControlSet\Services\DPS /v Type | find "0x10" >nul && (echo. & echo BIEN: vale desde el proximo reinicio.) || (echo. & echo NO SE HA PODIDO CAMBIAR.  Haz una foto de esta ventana.)
pause
