@echo off
rem instalar-separados.cmd — instala T500Pmic (bateria, carga, USB-C, botones, hora) y T500Plataforma
rem (CPU y brillo), que salen de HimaxSpiTouch.  Ejecutar como administrador en la tablet, desde la carpeta
rem donde esten los .sys/.inf/.cat/.cer de los dos y T500Instalar.exe.
rem Mientras siga cargado el HimaxSpiTouch antiguo, los nuevos se instalan pero NO arrancan su parte.
rem Despues: cambiar HimaxSpiTouch.sys por el de solo tactil en modo disco y reiniciar.
cd /d "%~dp0"
net session >nul 2>&1 || (echo Hay que ejecutarlo como administrador & pause & exit /b 1)
for %%f in (*.cer) do (
  certutil -f -addstore Root "%%f" >nul
  certutil -f -addstore TrustedPublisher "%%f" >nul
)
set S=HKLM\SYSTEM\CurrentControlSet\Services
echo Copiando los parametros de HimaxSpiTouch (hora, brillo, CPU, USB)...
reg copy %S%\HimaxSpiTouch\Parameters %S%\T500Pmic\Parameters /s /f >nul
reg copy %S%\HimaxSpiTouch\Parameters %S%\T500Plataforma\Parameters /s /f >nul
T500Instalar.exe instalar T500Pmic.inf ROOT\T500Pmic
T500Instalar.exe instalar T500Plataforma.inf ROOT\T500Plataforma
T500Instalar.exe ver ROOT\T500Pmic
T500Instalar.exe ver ROOT\T500Plataforma
echo.
echo Ahora: modo disco, cambiar HimaxSpiTouch.sys por el de solo tactil, y reiniciar.
echo Logs: %SystemRoot%\T500Pmic.log y %SystemRoot%\T500Plataforma.log
pause
