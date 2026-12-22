# Tarea de inicio T500-microSD (SYSTEM): Windows abre la ranura antes de que T500Bt le de corriente, asi que hay que
# reiniciarla cuando el driver avisa.  Solo toca ACPI\QCOM24BF\1 (la ranura); el \0 es el disco interno.
$clave = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Bt\Sesion'
for ($i = 0; $i -lt 180; $i++) {
  $v = (Get-ItemProperty -Path $clave -Name SdLista -ErrorAction SilentlyContinue).SdLista
  if ($v -eq 1) {
    Start-Sleep -Seconds 1
    pnputil.exe /restart-device 'ACPI\QCOM24BF\1' | Out-File "$PSScriptRoot\t500-sd.log"
    exit 0
  }
  Start-Sleep -Seconds 1
}
'Sin tarjeta, o MicroSd no es 2.' | Out-File "$PSScriptRoot\t500-sd.log"
