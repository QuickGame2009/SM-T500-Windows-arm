# Instala o actualiza la grafica (Adreno 610), la pantalla y el video por hardware: T500Gpu, T500Display, T500Venus y sus DLL.
# Lo llama instalar.cmd T500Display.  El firmware sale de la propia tablet (particiones apnhlos y vendor de Android): del disco solo se lee.
# La primera vez no se enciende hasta reiniciar.  Si al encender algo va mal, T500Display vuelve solo a la pantalla de Windows.
param([string]$Disco = '', [string]$Destino = $env:windir, [switch]$SoloFicheros)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $raiz = Split-Path $aqui; $inst = Join-Path $raiz 'T500Instalar.exe'; $sal = Join-Path $raiz 'instalar-gpu.txt'
$srv = 'HKLM:\SYSTEM\CurrentControlSet\Services'; $par = "$srv\T500Display\Parameters"
. (Join-Path $raiz 'android.ps1')
function Di($t) { Write-Host $t; Add-Content $sal $t -Encoding UTF8 -ErrorAction SilentlyContinue }
function Aparato($s) { Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $s | Select-Object -First 1 }
function Pon($n, $v) { Set-ItemProperty $par $n $v -Type DWord }
# los programas de 32 bits miran otro valor, que el driver no escribe.  Faltaba en las instalaciones nuevas: los juegos de 32 bits iban por la CPU (1-ene)
function Pon-32 { Get-ChildItem 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}' -ErrorAction SilentlyContinue | Where-Object { $_.GetValue('DriverDesc') -eq 'Pantalla SM-T500' } | ForEach-Object { New-ItemProperty $_.PSPath UserModeDriverNameWow -PropertyType MultiString -Value 'T500D3D.dll', 'T500D3D.dll', 'T500D3D.dll' -Force | Out-Null } }
function Acaba($t, $c, $n) { Suelta-Turno; Add-Content $sal $t -Encoding UTF8 -ErrorAction SilentlyContinue; Write-Host $t -ForegroundColor $c; exit $n }

$gpu = Join-Path $Destino 'T500Gpu'; $ven = Join-Path $Destino 'T500Venus'
function Hay-Gpu { return (Test-Path (Join-Path $gpu 'a630_sqe.fw')) -and (Get-Item (Join-Path $gpu 'a630_sqe.fw')).Length -gt 10000 -and (Fw-Entero $gpu 'a610_zap') }
function Ficheros {
  if ((Hay-Gpu) -and (Fw-Entero $ven 'venus')) { Di '  el firmware de la grafica y del video ya estaba'; return }
  $discos = if ($Disco) { @($Disco) } else { @(Get-Disk | Sort-Object Number | ForEach-Object { "\\.\PhysicalDrive$($_.Number)" }) }
  $ap = $null; $su = $null
  foreach ($x in $discos) {
    $ap = $null
    try { $script:base = [long]0; $script:fs = Abre $x; $ap = Busca-Parte 'apnhlos'; $su = Busca-Parte 'super' } catch { Di "  $x`: $($_.Exception.Message)" }
    if ($ap -and $su) { break }
    if ($script:fs) { $script:fs.Dispose(); $script:fs = $null }
  }
  if (-not $ap -or -not $su) { throw 'no encuentro las particiones de Android' }
  $tmp = Join-Path $Destino 'T500Gpu.nuevo'; if (Test-Path $tmp) { Remove-Item $tmp -Recurse -Force }; New-Item -ItemType Directory $tmp, $gpu, $ven -Force | Out-Null
  try {
    $script:base = $ap; Abre-Fat; Fat-Recorre (Read-At $script:dir0 ($script:fatRaiz * 32)) $tmp 'image' '^(a610_zap|venus)\.(mdt|b\d\d)$'
    if (-not (Fw-Entero $tmp 'a610_zap') -or -not (Fw-Entero $tmp 'venus')) { throw 'el firmware no esta entero' }
    $script:base = $su; $v = Get-VendorExtent (Read-At 0 262144); $script:base = $su + $v.Inicio * 512; Open-Ext4
    $f = Ext4-Busca 2 'firmware'; $i = if ($f) { Ext4-Busca $f 'a630_sqe.fw' }; if (-not $i) { throw 'no encuentro a630_sqe.fw' }
    $b = Get-Contenido $i; if ($b.Length -lt 10000) { throw 'a630_sqe.fw no vale' }
    [IO.File]::WriteAllBytes((Join-Path $gpu 'a630_sqe.fw'), $b)
    Get-ChildItem $tmp -File | ForEach-Object { Copy-Item $_.FullName $(if ($_.Name -like 'venus*') { $ven } else { $gpu }) -Force -ErrorAction Stop }
    Di "  firmware de la tablet: $($script:nFat + 1) archivos, $([int](($script:bFat + $b.Length) / 1KB)) KB"
  } finally { $script:fs.Dispose(); Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue }
}
if ($SoloFicheros) { $ErrorActionPreference = 'Stop'; Ficheros; exit }

Set-Content $sal "GRAFICA, PANTALLA Y VIDEO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
Coge-Turno
if ([Environment]::OSVersion.Version.Build -lt 22000) { Acaba 'Necesita Windows 11.' Red 1 }
if (-not (Test-Path 'HKLM:\SYSTEM\CurrentControlSet\Enum\ACPI\SMTA0007')) { Acaba 'La UEFI no tiene el dispositivo de pantalla: hace falta Mu-gta4lwifi-SM-T500-2026-12-22-pantalla.img o posterior.' Red 1 }
if (-not (Aparato T500Rpm)) { Acaba 'Falta T500Rpm (alimentacion): instala antes instalar.cmd T500Rpm.' Red 1 }
try { $ErrorActionPreference = 'Stop'; Ficheros } catch { $f = $_.Exception.Message; $ErrorActionPreference = 'Continue'; Acaba "No se ha podido sacar el firmware de la tablet: $f  No se ha cambiado nada." Red 1 } finally { $ErrorActionPreference = 'Continue' }

$dll = @(Get-ChildItem "$aqui\System32\*.dll", "$aqui\SysWOW64\*.dll" | Sort-Object { $_.Name -notmatch '_' }, Name | ForEach-Object { [pscustomobject]@{ De = $_.FullName; A = "$env:windir\$($_.Directory.Name)\$($_.Name)" } })
$dll += [pscustomobject]@{ De = "$raiz\T500Venus\T500VenusMft.dll"; A = "$env:windir\System32\T500VenusMft.dll" }
$faltan = @($dll | Where-Object { (Get-FileHash $_.A -ErrorAction SilentlyContinue).Hash -ne (Get-FileHash $_.De).Hash })
$era = Get-ItemProperty $par -ErrorAction SilentlyContinue; $estreno = $era.Completa -ne 2
$iguales = $true; foreach ($d in 'T500Gpu', 'T500Venus', 'T500Display') { if (-not (Mismo-Driver $d "$raiz\$d\$d.sys")) { $iguales = $false } }
if (-not $faltan -and $iguales -and $era.Completa -eq 2) { Pon-32; Acaba 'La grafica, la pantalla y el video ya estan al dia.' Green 0 }

foreach ($c in Get-ChildItem "$raiz\T500Gpu\*.cer", "$raiz\T500Venus\*.cer", "$aqui\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
if ($faltan -and $era.GdiCache) { Pon GdiCache 0; Start-Sleep 3 }       # con DLL y driver de versiones distintas se verian trozos viejos
foreach ($x in $faltan) {
  $h = (Get-FileHash $x.De).Hash; $n = Split-Path $x.A -Leaf
  Copy-Item $x.De "$($x.A).nuevo" -Force -ErrorAction SilentlyContinue
  if ((Get-FileHash "$($x.A).nuevo" -ErrorAction SilentlyContinue).Hash -ne $h) { Acaba "No se ha podido copiar $n`: $($Error[0])" Red 1 }
  Remove-Item "$($x.A).viejo*" -ErrorAction SilentlyContinue; $v = "$($x.A).viejo$(Get-Random)"       # en uso no se puede borrar, pero si cambiar de nombre
  if (Test-Path $x.A) { Move-Item $x.A $v -ErrorAction SilentlyContinue }
  Move-Item "$($x.A).nuevo" $x.A -Force -ErrorAction SilentlyContinue
  if (-not (Test-Path $x.A)) { Move-Item $v $x.A }
  icacls $x.A /grant '*S-1-15-2-1:(RX)' '*S-1-15-2-2:(RX)' /q | Out-Null
  if ((Get-FileHash $x.A).Hash -ne $h) { Acaba "$n esta en uso: reinicia y repite." Red 1 }
}
Di "  DLL: $($faltan.Count) nuevas de $($dll.Count)"
$r = Start-Process regsvr32.exe "/s `"$env:windir\System32\T500VenusMft.dll`"" -Wait -PassThru; if ($r.ExitCode) { Di "  AVISO: Windows no ha aceptado el descodificador de video ($($r.ExitCode))" }

foreach ($d in 'T500Gpu', 'T500Venus') {
  if (Mismo-Driver $d "$raiz\$d\$d.sys") { Di "  $d`: ya estaba"; continue }
  Instala-Driver $d "$raiz\$d\$d.inf" $inst | ForEach-Object { Di "  $d`: $_" }
  if ($LASTEXITCODE) { Acaba "$d no se ha instalado." Red 1 }
}
if (-not (Mismo-Driver T500Display "$aqui\T500Display.sys")) {
  if ($estreno) {        # que no se encienda ahora, a mitad: hasta reiniciar sigue la pantalla de Windows
    if (-not (Test-Path $par)) { New-Item $par -Force | Out-Null }
    Pon Arranque 0; Pon EsperaMin 0x7FFFFFFF
  }
  pnputil /add-driver "$aqui\T500Display.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  T500Display: $($_.Trim())" }
  if ($LASTEXITCODE -notin 0, 259, 3010, 1641) { Pon EsperaMin 120; Acaba "T500Display no se ha instalado ($LASTEXITCODE)." Red 1 }
  Start-Sleep 5
}
if ($estreno) { foreach ($n in 'Paso', 'Fallos', 'CompletaCortes') { Pon $n 0 }; Pon EsperaMin 120; Pon Completa 2; Pon Arranque 2 }
Pon GdiCache 1
Pon-32
foreach ($n in 'T500Gpu', 'T500Venus', 'T500Display') { if (-not (Test-Path "$srv\$n")) { Acaba "Falta $n despues de instalarlo." Red 1 } }

$video = @("$raiz\..\apps\T500Video.exe", "$raiz\T500Video.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if ($video) {
  $p = "$env:ProgramFiles\T500Video"; New-Item -ItemType Directory $p -Force | Out-Null; Copy-Item $video $p -Force -ErrorAction SilentlyContinue
  Start-Process "$p\T500Video.exe" '/registrar' -Wait -ErrorAction SilentlyContinue
  if (-not (Test-Path 'HKLM:\SOFTWARE\T500Video')) { New-Item 'HKLM:\SOFTWARE\T500Video' -Force | Out-Null }; Set-ItemProperty 'HKLM:\SOFTWARE\T500Video' Codecs 3 -Type DWord
}
Set-Content "$env:windir\T500Gpu\reiniciar.txt" (Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('yyyyMMddHHmmss') -Encoding ASCII
Acaba 'GRAFICA, PANTALLA Y VIDEO INSTALADOS.  Se encienden al REINICIAR.' Green 0
