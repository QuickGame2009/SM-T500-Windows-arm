# poner-uefi.ps1 - con la tablet en TWRP, escribe en boot la UEFI mas reciente de binarios y
# comprueba que ha quedado bien.  No toca Windows ni sus archivos.
param([string]$Uefi = '')
. (Join-Path $PSScriptRoot 'common.ps1')
Set-StrictMode -Off
$kit = Split-Path -Parent $PSScriptRoot
try {
  if (-not $Uefi) { $u = Get-ChildItem (Join-Path $kit 'binarios') -Filter 'Mu-gta4lwifi-SM-T500-*.img' | Sort-Object Name | Select-Object -Last 1; if (-not $u) { throw 'No hay ninguna UEFI en binarios.' }; $Uefi = $u.FullName }
  Write-Host "UEFI: $(Split-Path -Leaf $Uefi)" -ForegroundColor Cyan
  Assert-Device
  $m = (Invoke-Adb @('shell', 'getprop ro.product.device; getprop ro.boot.em.model; cat /proc/cmdline') 20).Out
  if ($m -notmatch 'gta4lwifi|SM-T500') { throw 'Este dispositivo no es una SM-T500.' }
  $boot = (Get-DeviceLayout).Parts | Where-Object Name -eq 'boot'; if (-not $boot) { throw 'No encuentro la particion boot.' }
  $tam = (Get-Item $Uefi).Length; if ($tam -lt 3MB -or $tam -gt $boot.Size * 512) { throw 'La UEFI no mide lo que deberia.' }
  $f = [IO.File]::OpenRead($Uefi); $b = New-Object byte[] 8; [void]$f.Read($b, 0, 8); $f.Dispose(); if ([Text.Encoding]::ASCII.GetString($b) -ne 'ANDROID!') { throw 'Ese archivo no es una imagen de arranque.' }
  $h = (Get-FileHash -Algorithm SHA256 $Uefi).Hash.ToLower()
  $r = Invoke-Adb @('push', $Uefi, '/tmp/uefi.img') 120; if ($r.Code) { throw "adb push: $($r.Err)" }
  $x = (Invoke-DeviceScript 'sha256sum /tmp/uefi.img' 'suma.sh' 60).Out.Trim().Split(' ')[0]; if ($x -ne $h) { throw 'La UEFI no ha llegado bien a la tablet.  No se ha cambiado nada.' }
  $x = (Invoke-DeviceScript "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 2>&1; sync; echo 3 > /proc/sys/vm/drop_caches; head -c $tam /dev/block/by-name/boot | sha256sum" 'uefi.sh' 120).Out
  if ($x -notmatch $h) { throw "La UEFI no ha quedado bien escrita: repite antes de reiniciar la tablet.  $x" }
  Write-Host ''; Write-Host 'BIEN: UEFI escrita y comprobada.  En la tablet: Reiniciar, Sistema.' -ForegroundColor Green
} catch { Write-Host ''; Write-Host "ERROR: $($_.Exception.Message)" -ForegroundColor Red }
[void](Read-Host 'Pulsa Intro para cerrar')
