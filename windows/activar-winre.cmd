@echo off
rem activar-winre.cmd - en la TABLET (CMD de administrador).  Activa el Entorno de recuperacion (WinRE) con la
rem imagen de C:\Recovery\WindowsRE (preparada desde el PC con preparar-winre.cmd, o la original de Windows) y le
rem pone testsigning/nointegritychecks en el BCD, que hacen falta para nuestros drivers y los parches.
rem Requiere Control\Syspart (lo pone 3-massstorage.cmd): sin el, reagentc no puede abrir el BCD.
rem Para entrar en WinRE:  shutdown /r /o /t 0   (o Configuracion > Sistema > Recuperacion > Inicio avanzado)
net session >nul 2>&1 || (echo Hay que ejecutarlo como administrador & pause & exit /b 1)
if not exist C:\Recovery\WindowsRE\Winre.wim (
  if not exist C:\Windows\System32\Recovery\Winre.wim (echo No hay Winre.wim & pause & exit /b 1)
  mkdir C:\Recovery\WindowsRE 2>nul
  xcopy /h /y C:\Windows\System32\Recovery\Winre.wim C:\Recovery\WindowsRE\
)
reagentc /disable >nul 2>&1
reagentc /setreimage /path C:\Recovery\WindowsRE /target C:\Windows || (pause & exit /b 1)
reagentc /enable || (pause & exit /b 1)
powershell -NoProfile -Command "$g=([regex]'[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}').Matches((reagentc /info) -join ' ') | ? Value -ne '00000000-0000-0000-0000-000000000000' | select -First 1; if(-not $g){'No encuentro la entrada de WinRE en el BCD'; exit 1}; $e='{'+$g.Value+'}'; 'Entrada de WinRE: '+$e; bcdedit /set $e testsigning on; bcdedit /set $e nointegritychecks on"
reagentc /info
echo.
echo Para probarlo:  shutdown /r /o /t 0
pause
