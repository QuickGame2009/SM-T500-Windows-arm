# rehacer-iso.ps1 - vuelve a crear la ISO de Windows 22631.7714 con lo que ya esta descargado, limpiando antes lo que dejo a medias
# una conversion cancelada, y comprueba la version.  Lo abre REHACER-ISO.cmd.  No toca la tablet.
$ErrorActionPreference = 'Continue'
$kit = Split-Path -Parent $PSScriptRoot; $origen = Join-Path $kit 'origen.txt'; $sal = Join-Path $kit 'resultado-iso.txt'
function Di([string]$T, [string]$C = 'Gray') { Write-Host $T -ForegroundColor $C; Add-Content $sal $T -Encoding UTF8 }
function Fin([string]$T, [string]$C) { Write-Host ''; Di $T $C; Write-Host 'Acuerdate de volver a activar la proteccion en tiempo real de Defender.' -ForegroundColor Yellow; [void](Read-Host 'Pulsa Intro para cerrar'); exit }
function Version([string]$Iso) {
  try { $m = Mount-DiskImage $Iso -PassThru -ErrorAction Stop; Start-Sleep 2; $l = ($m | Get-Volume).DriveLetter; return "$((Get-WindowsImage -ImagePath "${l}:\sources\install.wim" -Index 1 -ErrorAction Stop).Version)" }
  catch { return "no se puede leer: $($_.Exception.Message)" } finally { Dismount-DiskImage $Iso -ErrorAction SilentlyContinue | Out-Null }
}
function Registros([string]$Titulo, [datetime]$Desde) {       # lo que DISM apunto como error
  Get-ChildItem "$env:windir\Logs\DISM\*.log" -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $Desde | ForEach-Object {
    $e = @(Select-String -Path $_.FullName -Pattern ', Error ' -ErrorAction SilentlyContinue | Select-Object -Last 15)
    if ($e.Count) { Add-Content $sal "---- $Titulo, $($_.Name)" -Encoding UTF8; $e | ForEach-Object { Add-Content $sal "  $($_.Line)" -Encoding UTF8 } } }
}
Set-Content $sal "REHACER LA ISO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
if (-not (Test-Path $origen)) { Fin "Falta $origen" Red }
$iso = (Get-Content $origen -TotalCount 1).Trim(); $uup = Split-Path $iso
if (-not (Test-Path "$uup\convert-UUP.cmd") -or -not (Test-Path "$uup\UUPs")) { Fin "No encuentro el convertidor en $uup" Red }
if (Test-Path $iso) { $v = Version $iso; Di "La ISO de ahora: $v"; if ($v -eq '10.0.22631.7714') { Fin 'BIEN: esta ISO ya es la 22631.7714.' Green } }
Registros 'intento anterior' (Get-Date).AddHours(-12)
$dr = Split-Path $uup -Qualifier; $libre = [int]((Get-PSDrive $dr.TrimEnd(':')).Free / 1GB); Di "Libre en $dr $libre GB"
if ($libre -lt 25) { Fin 'Hacen falta al menos 25 GB libres.  Haz sitio y repite.' Red }
while ((Get-MpComputerStatus -ErrorAction SilentlyContinue).RealTimeProtectionEnabled) {
  Write-Host 'Pausa la proteccion en tiempo real: Seguridad de Windows, Antivirus y proteccion contra amenazas, Administrar la configuracion.' -ForegroundColor Yellow
  [void](Read-Host 'Cuando este desactivada, pulsa Intro')
}
Di 'Limpiando restos de otras conversiones...'
foreach ($m in @(Get-WindowsImage -Mounted -ErrorAction SilentlyContinue)) { Di "  montada: $($m.Path) ($($m.MountStatus))" }
foreach ($m in "$dr\MountUUP", "$env:SystemDrive\MountUUP" | Select-Object -Unique) { if (Test-Path $m) { & dism.exe /English /Unmount-Image "/MountDir:$m" /Discard | Out-Null } }
& dism.exe /English /Cleanup-Mountpoints | Out-Null
foreach ($m in "$dr\MountUUP", "$env:SystemDrive\MountUUP", "$dr\W10UIuup" | Select-Object -Unique) {
  if (Test-Path $m) { & cmd.exe /c "rmdir /s /q `"$m`"" 2>$null; if (Test-Path $m) { Fin "No se puede borrar $m`: REINICIA el PC y vuelve a abrir REHACER-ISO.cmd." Red }; Di "  borrada $m" } }
# el .msu lo monta el convertidor con las otras piezas; el que hay es de otro dia y podria estar mal
Get-ChildItem "$uup\UUPs\*.msu" | ForEach-Object { Di "  se vuelve a crear $($_.Name)"; Remove-Item $_.FullName -Force }
Get-ChildItem "$uup\*.iso" | ForEach-Object { Move-Item $_.FullName "$($_.FullName).mala" -Force; Di "  apartada la ISO mala: $($_.Name).mala" }
Add-Type -Namespace T500 -Name Sueno -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint f);'
[void][T500.Sueno]::SetThreadExecutionState(2147483649)       # que el PC no se suspenda mientras tanto
$ini = Get-Date; Di "Convirtiendo desde las $(Get-Date -Format 'HH:mm').  De 30 a 60 minutos.  Cuando ponga Finished, pulsa una tecla (o el 0)." Cyan
Push-Location $uup; & cmd.exe /c "`"$uup\convert-UUP.cmd`""; Pop-Location
[void][T500.Sueno]::SetThreadExecutionState(2147483648)
Get-ChildItem "$uup\ErrorLog_*.txt" -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $ini | ForEach-Object { Add-Content $sal "---- $($_.Name)" -Encoding UTF8; Get-Content $_.FullName | ForEach-Object { Add-Content $sal "  $_" -Encoding UTF8 } }
Registros 'este intento' $ini
$n = Get-ChildItem "$uup\*.iso" | Sort-Object LastWriteTime | Select-Object -Last 1
if (-not $n) { Fin 'No se ha creado la ISO.  Pasame resultado-iso.txt' Red }
$v = Version $n.FullName; Di "$($n.Name): $v, $($n.Length) bytes, a las $(Get-Date -Format 'HH:mm')"
if ($v -ne '10.0.22631.7714') { Fin 'MAL: no es la 22631.7714.  Pasame resultado-iso.txt' Red }
Set-Content $origen $n.FullName -Encoding Default
Fin 'BIEN: es la 22631.7714 y ya queda puesta en INSTALADOR.cmd.  El archivo .iso.mala se puede borrar.' Green
