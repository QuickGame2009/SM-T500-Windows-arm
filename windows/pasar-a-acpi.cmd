@echo off
rem pasar-a-acpi.cmd - en la TABLET (CMD de administrador), una sola vez, para pasar una instalacion existente a la
rem UEFI del 20-12-2026 (dispositivos ACPI\SMTA0001-3).  Antes copia a C:\T500 las carpetas T500Pmic,
rem T500Plataforma y T500UsbC del SM-T500-drivers-2026-12-20.zip.  Despues: apagar y flashear la UEFI nueva.
rem   1. Mete los drivers nuevos en el almacen de drivers (con los ids ACPI\SMTA000x).
rem   2. Quita los dispositivos raiz antiguos (ROOT\T500Pmic...): si no, con la UEFI nueva habria dos de cada.
rem Hasta flashear la UEFI nueva no habra bateria, gobernador ni USB-C (vuelven al arrancar con ella).
net session >nul 2>&1 || (echo Hay que ejecutarlo como administrador & pause & exit /b 1)
cd /d C:\T500
for /r %%f in (*.cer) do (certutil -f -addstore Root "%%f" >nul & certutil -f -addstore TrustedPublisher "%%f" >nul)
for %%d in (T500Pmic T500Plataforma T500UsbC) do (
  findstr /i "SMTA" "%%d\%%d.inf" >nul || (echo %%d\%%d.inf no es el nuevo ^(sin ACPI\SMTA^): copia el del zip del 20-12 & pause & exit /b 1)
  pnputil /add-driver "%%d\%%d.inf"
)
T500Instalar.exe quitar ROOT\T500Pmic
T500Instalar.exe quitar ROOT\T500Plataforma
T500Instalar.exe quitar ROOT\T500UsbC
echo.
echo Listo.  Ahora apaga la tablet, flashea la UEFI Mu-gta4lwifi-SM-T500-2026-12-20.img desde TWRP y arranca.
echo En el Administrador de dispositivos deben aparecer solos los 3 dispositivos (PMIC, Plataforma, USB-C).
pause
