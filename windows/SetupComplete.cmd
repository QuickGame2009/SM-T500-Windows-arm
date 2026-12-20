@echo off
rem SetupComplete.cmd - Windows lo ejecuta solo (como SYSTEM) al terminar la instalacion, antes del asistente
rem inicial.  Lo pone preparar-imagen en C:\Windows\Setup\Scripts.  Drivers, energia, actualizaciones y WinRE.
call C:\T500\primer-inicio.cmd
call C:\T500\activar-winre.cmd /auto > C:\T500\activar-winre.log 2>&1
exit /b 0
