# Tarea T500-microSD (SYSTEM).  Se lanza al arrancar y con los sucesos 100/101 de T500Bt (bandeja metida/sacada).
# Windows abre la ranura antes de que T500Bt le de corriente y no se entera de los cambios de tarjeta: hay que
# reiniciarla.  Solo toca ACPI\QCOM24BF\1 (la ranura); el \0 es el disco interno.
param([switch]$Inicio)
$disp = 'ACPI\QCOM24BF\1'
$clave = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Bt\Sesion'
$letras = "$PSScriptRoot\t500-sd-letras.txt"
$log = "$PSScriptRoot\t500-sd.log"
if ((Test-Path $log) -and (Get-Item $log).Length -gt 100KB) { Remove-Item $log -Force }
function Apuntar($t) { "$(Get-Date -Format 'dd/MM HH:mm:ss') $t" | Out-File $log -Append }
function Lista { (Get-ItemProperty -Path $clave -Name SdLista -ErrorAction SilentlyContinue).SdLista }

if ($Inicio) { for ($i = 0; $i -lt 180 -and $null -eq (Lista); $i++) { Start-Sleep -Seconds 1 } }
$v = Lista
if ($null -eq $v) { Apuntar 'T500Bt no ha preparado la ranura (MicroSd no es 2, o ha fallado: mira T500Bt.log).'; exit 1 }
if ($Inicio -and $v -ne 1) { Apuntar 'Arranque sin tarjeta.'; exit 0 }

# Si se ha sacado, soltar antes las unidades que tenia (aunque haya archivos abiertos); nunca la del sistema.
if ($v -ne 1 -and (Test-Path $letras)) {
  foreach ($l in (Get-Content $letras)) {
    if ($l -match '^[D-Z]$' -and "${l}:" -ne $env:SystemDrive) { fsutil.exe volume dismount "${l}:" | Out-Null; Apuntar "Unidad ${l}: soltada" }
  }
  Remove-Item $letras -Force
}
for ($i = 1; $i -le 3; $i++) {
  pnputil.exe /restart-device $disp | Out-Null
  $c = $LASTEXITCODE
  Apuntar "SdLista=$v, reinicio de la ranura: codigo $c"
  if ($c -eq 0) { break }
  Start-Sleep -Seconds 2
}
if ($v -eq 1) {
  for ($i = 0; $i -lt 10; $i++) {
    Start-Sleep -Seconds 1
    $d = Get-Disk | Where-Object { $_.BusType -eq 'SD' -and -not $_.IsBoot -and -not $_.IsSystem } | Select-Object -First 1
    if ($d) {
      $q = @(Get-Partition -DiskNumber $d.Number -ErrorAction SilentlyContinue | Where-Object DriveLetter | ForEach-Object { "$($_.DriveLetter)" })
      if ($q.Count) { $q | Out-File $letras -Encoding ascii; Apuntar "Tarjeta $($d.FriendlyName) en $($q -join ', ')"; exit 0 }
    }
  }
  Apuntar 'No aparece ninguna unidad (bandeja vacia o tarjeta sin formato).'
}
