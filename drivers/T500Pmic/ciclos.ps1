# ciclos.ps1 - los ciclos de la bateria que Samsung apunto con Android, para T500Pmic (tope de tension segun la edad, como Android).
# Solo LEE un fichero de la particion sec_efs: FactoryApp/batt_discharge_level (ciclos por 100).  En ella no se escribe nada.
$ErrorActionPreference = 'Stop'
try {
  $a = @((Join-Path (Split-Path $PSScriptRoot) 'android.ps1'), (Join-Path (Split-Path $PSScriptRoot) 'drivers\android.ps1')) | Where-Object { Test-Path $_ } | Select-Object -First 1
  if (-not $a) { throw 'falta android.ps1' }
  . $a
  $v = $null; $por = 'no encuentro sec_efs'
  foreach ($d in (Get-CimInstance Win32_DiskDrive | Sort-Object Index)) {
    $script:fs = $null; $script:base = [long]0
    try {
      $script:fs = Abre $d.DeviceID; $p = Busca-Parte 'sec_efs'; if (-not $p) { continue }
      $script:base = $p; Open-Ext4
      $c = Ext4-Busca 2 'FactoryApp'; if (-not $c) { throw 'sin FactoryApp' }
      $f = Ext4-Busca $c 'batt_discharge_level'; if (-not $f) { throw 'Android no apunto los ciclos' }
      $t = [Text.Encoding]::ASCII.GetString((Get-Contenido $f)); if ($t -notmatch '^\s*(\d{1,6})\b') { throw 'el dato no se entiende' }
      $n = [int]$Matches[1]; if ($n -lt 1 -or $n -gt 500000) { throw "el dato no es creible ($n)" }
      $v = $n; break
    } catch { $por = $_.Exception.Message } finally { if ($script:fs) { $script:fs.Dispose() } }
  }
  if ($null -eq $v) { throw $por }
  $k = 'HKLM:\SYSTEM\CurrentControlSet\Services\T500Pmic\Parameters'
  if (-not (Test-Path $k)) { New-Item $k -Force | Out-Null }
  Set-ItemProperty $k CiclosAndroid $v -Type DWord
  Write-Host "Bateria: unos $([int][Math]::Floor($v / 100)) ciclos con Android."
} catch { Write-Host "Bateria: sin los ciclos de Android ($($_.Exception.Message)); se usa un tope prudente, 4,36 V." }
exit 0
