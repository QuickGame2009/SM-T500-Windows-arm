@echo off
rem activar-winre.cmd - en la TABLET (CMD de administrador).  Activa el Entorno de recuperacion (WinRE) con la
rem imagen de C:\Recovery\WindowsRE (preparada desde el PC con preparar-winre.cmd, o la original de Windows) y le
rem pone testsigning/nointegritychecks en el BCD, que hacen falta para nuestros drivers y los parches.
rem Requiere Control\Syspart (lo pone 5-montar.cmd): sin el, reagentc no puede abrir el BCD.
rem Para entrar en WinRE:  shutdown /r /o /t 0   (o Configuracion > Sistema > Recuperacion > Inicio avanzado)
rem Con /auto (SetupComplete.cmd) no se para a esperar una tecla.
set P=pause
rem (con /auto, P es un comando que no hace nada: "rem" dentro de un parentesis rompia el script)
if /i "%~1"=="/auto" set P=cd .
fltmc >nul 2>&1 || (echo Hay que ejecutarlo como administrador & %P% & exit /b 1)
rem Lo primero, desactivarlo: Windows ya lo activa al instalarse, y al desactivarlo se lleva Winre.wim a System32\Recovery
reagentc /disable >nul 2>&1
if not exist C:\Recovery\WindowsRE\Winre.wim (
  if not exist C:\Windows\System32\Recovery\Winre.wim (echo No hay Winre.wim & %P% & exit /b 1)
  mkdir C:\Recovery\WindowsRE 2>nul
  xcopy /h /y C:\Windows\System32\Recovery\Winre.wim C:\Recovery\WindowsRE\
)
reagentc /setreimage /path C:\Recovery\WindowsRE /target C:\Windows || (%P% & exit /b 1)
reagentc /enable || (%P% & exit /b 1)
echo.
echo === BCD: testsigning y nointegritychecks en todas las entradas de Windows (tambien WinRE) ===
for /f "tokens=2" %%i in ('bcdedit /enum osloader /v ^| findstr /i /b "identificador identifier"') do (
  echo Entrada %%i
  bcdedit /set %%i testsigning on
  bcdedit /set %%i nointegritychecks on
)
echo.
echo === Comprobacion (deben salir Yes / Si) ===
bcdedit /enum osloader | findstr /i /b "descripci description testsigning nointegritychecks"
echo.
reagentc /info
echo.
echo Para probarlo:  shutdown /r /o /t 0
%P%
