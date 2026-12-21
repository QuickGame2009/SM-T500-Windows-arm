@echo off
rem bcd-testsigning.cmd - pone testsigning y nointegritychecks en todas las entradas de Windows del BCD (tambien
rem la de WinRE).  Windows vuelve a crear la entrada de WinRE (sin ellas) al terminar el asistente o al actualizar,
rem y entonces WinRE no arranca (0xc0000428 en partmgr.sys).  SetupComplete.cmd lo deja como tarea al iniciar
rem (T500\BCD, como SYSTEM), asi que se corrige solo en cada arranque.
for /f "tokens=2" %%i in ('bcdedit /enum osloader /v ^| findstr /i /b "identificador identifier"') do (
  bcdedit /set %%i testsigning on >nul
  bcdedit /set %%i nointegritychecks on >nul
)
exit /b 0
