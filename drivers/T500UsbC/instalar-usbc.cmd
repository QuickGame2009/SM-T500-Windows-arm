@echo off
rem instalar-usbc.cmd — instala el conector USB-C (T500UsbC) en la tablet.  Ejecutar como administrador
rem desde la carpeta donde estén T500UsbC.sys/.inf/.cat/.cer y T500Instalar.exe.
rem Para quitarlo:  T500Instalar quitar ROOT\T500UsbC
cd /d "%~dp0"
net session >nul 2>&1 || (echo Hay que ejecutarlo como administrador & pause & exit /b 1)
for %%f in (*.cer) do (
  certutil -f -addstore Root "%%f" >nul
  certutil -f -addstore TrustedPublisher "%%f" >nul
  echo Certificado %%f instalado
)
T500Instalar.exe instalar T500UsbC.inf ROOT\T500UsbC
T500Instalar.exe ver ROOT\T500UsbC
echo.
echo Log del driver: %SystemRoot%\T500UsbC.log
pause
