@echo off
rem arreglar-setup.cmd <letra_win> - despues del primer arranque, si sale "Windows no puede actualizar la
rem configuracion de arranque": la instalacion ya termino su parte importante (specialize) y solo falla al
rem limpiar el BCD, porque Windows no reconoce la ESP de la tablet.  Esto la da por terminada.
rem Tablet en modo disco (3-massstorage.cmd como administrador).  Consola de administrador.
setlocal
if "%~1"=="" (echo Uso: %~nx0 ^<letra de Windows^>   p. ej.  %~nx0 K & exit /b 1)
set "W=%~1:"
if not exist "%W%\Windows\System32\config\SYSTEM" (echo En %W% no esta Windows & exit /b 1)
reg load HKLM\T500FIX "%W%\Windows\System32\config\SYSTEM" || exit /b 1
reg add HKLM\T500FIX\Setup\Status\ChildCompletion /v setup.exe /t REG_DWORD /d 3 /f
reg unload HKLM\T500FIX
echo Hecho.  Reinicia la tablet: creara el usuario y llegara al escritorio.
