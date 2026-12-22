# Tarea T500-microSD (SYSTEM).  Se lanza al arrancar y con los sucesos 100/101 de T500Bt (bandeja metida/sacada).
# En el ACPI, la ranura (ACPI\QCOM24BF\1) solo existe con la bandeja dentro y la corriente dada: basta con decirle a
# Windows que busque cambios de hardware.  El \0 es el disco interno y no se toca.
param([switch]$Inicio)
$disp = 'ACPI\QCOM24BF\1'
$clave = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Bt\Sesion'
$log = "$PSScriptRoot\t500-sd.log"
if ((Test-Path $log) -and (Get-Item $log).Length -gt 100KB) { Remove-Item $log -Force }
function Apuntar($t) { "$(Get-Date -Format 'dd/MM HH:mm:ss') $t" | Out-File $log -Append }
function Lista { (Get-ItemProperty -Path $clave -Name SdLista -ErrorAction SilentlyContinue).SdLista }
function Ranura { Get-PnpDevice -InstanceId $disp -PresentOnly -ErrorAction SilentlyContinue }

if ($Inicio) { for ($i = 0; $i -lt 180 -and $null -eq (Lista); $i++) { Start-Sleep -Seconds 1 } }
$v = Lista
if ($null -eq $v) { Apuntar 'T500Bt no ha preparado la ranura (MicroSd no es 2, o ha fallado: mira T500Bt.log).'; exit 1 }
if ($Inicio -and $v -ne 1) { Apuntar 'Arranque sin tarjeta.'; exit 0 }

pnputil.exe /scan-devices | Out-Null
Start-Sleep -Seconds 1
$r = Ranura
Apuntar "SdLista=$v, buscar cambios: codigo $LASTEXITCODE, ranura $(if ($r) { "presente ($($r.Status), $($r.Problem))" } else { 'ausente' })"
if ($v -ne 1) { exit 0 }
if ($r -and "$($r.Problem)" -match 'DISABLED') {      # la dejo asi expulsar-sd.cmd
  pnputil.exe /enable-device $disp | Out-Null
  Apuntar "Activar la ranura: codigo $LASTEXITCODE"
}
for ($i = 0; $i -lt 10; $i++) {
  $d = Get-Disk | Where-Object { $_.BusType -eq 'SD' -and -not $_.IsBoot -and -not $_.IsSystem } | Select-Object -First 1
  if ($d) {
    $q = @(Get-Partition -DiskNumber $d.Number -ErrorAction SilentlyContinue | Where-Object DriveLetter | ForEach-Object { "$($_.DriveLetter)" })
    if ($q.Count) { Apuntar "Tarjeta $($d.FriendlyName) en $($q -join ', ')"; exit 0 }
  }
  Start-Sleep -Seconds 1
}
Apuntar 'No aparece ninguna unidad (bandeja vacia o tarjeta sin formato).'
