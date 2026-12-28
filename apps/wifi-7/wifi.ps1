# Instala el Wi-Fi como tarjeta de red y lo prueba.  El firmware sale de la propia tablet; del disco solo se lee.
param([string]$Disco = '', [string]$Destino = "$env:windir\T500Wifi", [switch]$SoloFicheros)
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $srv = 'HKLM:\SYSTEM\CurrentControlSet\Services'; $par = "$srv\T500Wifi\Parameters"; $log = "$env:windir\T500Wifi.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Apunta($q) { $q | Out-String -Width 200 -Stream | Where-Object { $_.Trim() } | ForEach-Object { Add-Content $sal "  $($_ -replace '(?i)([0-9a-f]{2}[:-]){5}[0-9a-f]{2}', '(direccion)')" -Encoding UTF8 } }
function Version($d) { $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq $d | Select-Object -First 1; if ($v) { "$((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data) $($v.Status) $($v.Problem)" } else { 'no esta' } }
function Reinicia($t) { Write-Host $t -ForegroundColor Yellow; Read-Host 'Pulsa Intro para reiniciar' | Out-Null; shutdown /r /t 3; exit }
function Fin($t, $color) {
    Di '######## registro del Wi-Fi'; Apunta (Get-Content $log -ErrorAction SilentlyContinue)
    Di '######## registro del sonido'; Apunta (Get-Content "$env:windir\T500Dsp.log" -ErrorAction SilentlyContinue | Select-Object -Last 100)
    Di '######## registro del tactil'; Apunta (Get-Content "$env:windir\HimaxSpiTouch.log" -ErrorAction SilentlyContinue | Select-Object -Last 80)
    Di '######## Windows'
    Di "  T500Wifi $(Version T500Wifi), T500Rpm $(Version T500Rpm), T500Bt $(Version T500Bt), T500Dsp $(Version T500Dsp), HimaxSpiTouch $(Version HimaxSpiTouch)"
    Di "  parametros: $((Get-Item $par -ErrorAction SilentlyContinue).GetValueNames() | Where-Object { $_ -notlike 'Mac*' } | ForEach-Object { "$_=$((Get-ItemProperty $par).$_)" })"
    foreach ($f in 'ndis.sys', 'NetAdapterCx.sys', 'WifiCx.sys', 'nwifi.sys', 'vwififlt.sys') { $x = Get-Item "$env:windir\System32\drivers\$f" -ErrorAction SilentlyContinue; Di "  $f $(if ($x) { $x.VersionInfo.FileVersionRaw } else { 'NO ESTA' })" }
    Apunta (Get-Service WlanSvc, NativeWifiP, vwififlt -ErrorAction SilentlyContinue | Select-Object Name, Status, StartType)
    Apunta (Get-NetAdapter -IncludeHidden -ErrorAction SilentlyContinue | Where-Object InterfaceDescription -match 'T500|Wi-Fi' | Select-Object Name, InterfaceDescription, Status, LinkSpeed, MediaType)
    Apunta (Get-WinEvent -LogName 'Microsoft-Windows-WLAN-AutoConfig/Operational' -MaxEvents 40 -ErrorAction SilentlyContinue | ForEach-Object { "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.Id) $(($_.Message -replace '\s+', ' '))" })
    Apunta (Get-WinEvent -FilterHashtable @{ LogName = 'System'; StartTime = (Get-Date).AddHours(-12); Level = 1, 2, 3 } -MaxEvents 400 -ErrorAction SilentlyContinue | Where-Object { $_.Message -match 'T500Wifi|bugcheck|comprobaci' -or $_.ProviderName -match 'NetAdapter|WifiCx|nwifi|NDIS' } | Select-Object -First 25 | ForEach-Object { "$($_.TimeCreated.ToString('HH:mm:ss')) $($_.ProviderName) $($_.Id) $(($_.Message -replace '\s+', ' '))" })
    Write-Host ''; Write-Host $t -ForegroundColor $color; Write-Host 'Mandame resultado.txt.' -ForegroundColor Green; exit
}
Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; using Microsoft.Win32.SafeHandles;
public static class T500Disco { [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] public static extern SafeFileHandle CreateFileW(string n, uint acceso, uint comparte, IntPtr seg, uint modo, uint marcas, IntPtr plantilla); }'
function Abre($x) {       # 0x80000000 = solo leer
  if ($x -notlike '\\.\*') { return [IO.File]::OpenRead($x) }
  $h = [T500Disco]::CreateFileW($x, [uint32]2147483648, 3, [IntPtr]::Zero, 3, 0, [IntPtr]::Zero)
  if ($h.IsInvalid) { throw "no se abre: error $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }
  return New-Object IO.FileStream $h, ([IO.FileAccess]::Read), 4096
}
# leer del disco: Windows solo deja de sector en sector, asi que se piden bloques enteros de 4 KB
$script:base = [long]0
function Read-At([long]$Pos, [int]$N) {
  $p = $Pos + $script:base; $a = $p - ($p % 4096); $sobra = [int]($p - $a); $n2 = [int]([Math]::Ceiling(($sobra + $N) / 4096.0) * 4096)
  $c = New-Object byte[] $n2; [void]$script:fs.Seek($a, [IO.SeekOrigin]::Begin); $k = 0
  while ($k -lt $n2) { $r = $script:fs.Read($c, $k, $n2 - $k); if ($r -le 0) { break }; $k += $r }
  if ($k -lt $sobra + $N) { throw "lectura cortada en $p" }
  $b = New-Object byte[] $N; [Array]::Copy($c, $sobra, $b, 0, $N); return ,$b
}
function Busca-Parte([string]$Nombre) {       # en la tabla GPT del disco
  $h = Read-At 512 512
  if ([Text.Encoding]::ASCII.GetString($h, 0, 8) -ne 'EFI PART') { return $null }
  $ent = [long][BitConverter]::ToUInt64($h, 72); $num = [int][BitConverter]::ToUInt32($h, 80); $tam = [int][BitConverter]::ToUInt32($h, 84)
  if ($num -gt 256 -or $tam -ne 128) { return $null }
  $d = Read-At ($ent * 512) ($num * $tam)
  for ($i = 0; $i -lt $num; $i++) { if ([Text.Encoding]::Unicode.GetString($d, $i * $tam + 56, 72).TrimEnd([char]0) -ceq $Nombre) { return [long][BitConverter]::ToUInt64($d, $i * $tam + 32) * 512 } }
  return $null
}
function Get-VendorExtent([byte[]]$d) {
  if ($d.Length -lt 0x4000 -or [BitConverter]::ToUInt32($d, 0x1000) -ne 0x616C4467) { throw 'super no tiene metadatos LP: se ha borrado Android de esta tablet?' }
  $h = 0x3000
  if ([BitConverter]::ToUInt32($d, $h) -ne 0x414C5030) { throw 'No encuentro la cabecera LP en super.' }
  $t = $h + [int][BitConverter]::ToUInt32($d, $h + 8)
  $pOff = [int][BitConverter]::ToUInt32($d, $h + 80); $pNum = [int][BitConverter]::ToUInt32($d, $h + 84); $pTam = [int][BitConverter]::ToUInt32($d, $h + 88)
  $eOff = [int][BitConverter]::ToUInt32($d, $h + 92); $eTam = [int][BitConverter]::ToUInt32($d, $h + 100)
  for ($i = 0; $i -lt $pNum; $i++) {
    $p = $t + $pOff + $i * $pTam
    $n = [Text.Encoding]::ASCII.GetString($d, $p, 36).TrimEnd([char]0)
    if ($n -ne 'vendor' -and $n -ne 'vendor_a') { continue }
    $prim = [int][BitConverter]::ToUInt32($d, $p + 40); $num = [int][BitConverter]::ToUInt32($d, $p + 44)
    if ($num -ne 1) { throw "vendor esta en $num trozos y este script solo sabe con uno." }
    $e = $t + $eOff + $prim * $eTam
    if ([BitConverter]::ToUInt32($d, $e + 8) -ne 0) { throw 'vendor no es un trozo lineal de super.' }
    return [pscustomobject]@{ Inicio = [long][BitConverter]::ToUInt64($d, $e + 12); Sectores = [long][BitConverter]::ToUInt64($d, $e) }
  }
  throw 'No encuentro la particion vendor dentro de super.'
}
function Open-Ext4 {
  $s = Read-At 1024 1024
  if ([BitConverter]::ToUInt16($s, 56) -ne 0xEF53) { throw 'vendor no es ext4.' }
  $script:bs = [int](1024 -shl [int][BitConverter]::ToUInt32($s, 24))
  $script:ipg = [long][BitConverter]::ToUInt32($s, 40)
  $script:its = [int][BitConverter]::ToUInt16($s, 88)
  $script:gds = 32
  if ([BitConverter]::ToUInt32($s, 96) -band 0x80) { $script:gds = [int][BitConverter]::ToUInt16($s, 254) }
  $script:gdt = [long]([BitConverter]::ToUInt32($s, 20) + 1) * $script:bs
}
function Get-Inodo([long]$N) {
  $g = [long][Math]::Floor(($N - 1) / $script:ipg)
  $d = Read-At ($script:gdt + $g * $script:gds) $script:gds
  $tabla = [long][BitConverter]::ToUInt32($d, 8)
  if ($script:gds -ge 64) { $tabla += [long][BitConverter]::ToUInt32($d, 40) * 4294967296 }
  return ,(Read-At ($tabla * $script:bs + (($N - 1) % $script:ipg) * $script:its) $script:its)
}
function Copy-Extents([byte[]]$n, [int]$o, [byte[]]$dst) {
  if ([BitConverter]::ToUInt16($n, $o) -ne 0xF30A) { throw 'Fichero sin extents: formato no esperado.' }
  $num = [int][BitConverter]::ToUInt16($n, $o + 2); $prof = [int][BitConverter]::ToUInt16($n, $o + 6)
  for ($i = 1; $i -le $num; $i++) {
    $e = $o + 12 * $i
    if ($prof -gt 0) {
      $hijo = [long][BitConverter]::ToUInt32($n, $e + 4) + [long][BitConverter]::ToUInt16($n, $e + 8) * 4294967296
      Copy-Extents (Read-At ($hijo * $script:bs) $script:bs) 0 $dst
      continue
    }
    $len = [int][BitConverter]::ToUInt16($n, $e + 4)
    if ($len -gt 32768) { continue }                       # reservado sin escribir: ceros
    $pos = [long][BitConverter]::ToUInt32($n, $e) * $script:bs
    $fis = [long][BitConverter]::ToUInt32($n, $e + 8) + [long][BitConverter]::ToUInt16($n, $e + 6) * 4294967296
    $c = [Math]::Min([long]$len * $script:bs, $dst.Length - $pos)
    if ($c -le 0) { continue }
    [Array]::Copy((Read-At ($fis * $script:bs) ([int]$c)), 0, $dst, $pos, $c)
  }
}
function Get-Contenido([long]$N) {
  $i = Get-Inodo $N
  $dst = New-Object byte[] ([int][BitConverter]::ToUInt32($i, 4))
  if ($dst.Length) { Copy-Extents $i 40 $dst }
  return ,$dst
}
function Lista([long]$Dir) {       # nombre, inodo y tipo (1 fichero, 2 carpeta, 7 enlace)
  $d = Get-Contenido $Dir; $p = 0; $r = @()
  while ($p + 8 -le $d.Length) {
    $ino = [long][BitConverter]::ToUInt32($d, $p); $rl = [int][BitConverter]::ToUInt16($d, $p + 4); if ($rl -lt 8) { break }
    if ($ino) { $n = [Text.Encoding]::UTF8.GetString($d, $p + 8, $d[$p + 6]); if ($n -ne '.' -and $n -ne '..') { $r += [pscustomobject]@{ N = $n; I = $ino; T = [int]$d[$p + 7] } } }
    $p += $rl
  }
  return ,$r
}

# ---- FAT16: la particion "modem" ----
function Abre-Fat {
  $b = Read-At 0 512
  $script:spc = [int]$b[13]; $res = [int][BitConverter]::ToUInt16($b, 14); $nf = [int]$b[16]; $script:raiz = [int][BitConverter]::ToUInt16($b, 17); $tf = [int][BitConverter]::ToUInt16($b, 22)
  if ([BitConverter]::ToUInt16($b, 11) -ne 512 -or [Text.Encoding]::ASCII.GetString($b, 54, 5) -ne 'FAT16' -or -not $script:spc) { throw 'la particion modem no es FAT16' }
  $script:fat = Read-At ($res * 512) ($tf * 512); $script:dir0 = ($res + $nf * $tf) * 512; $script:datos = $script:dir0 + $script:raiz * 32
}
function Fat-Contenido([int]$C, [int]$Tam) {      # Tam -1: una carpeta, hasta el final de la cadena
  $tr = $script:spc * 512; $cad = @(); while ($C -ge 2 -and $C -lt 0xFFF0) { $cad += $C; $C = [int][BitConverter]::ToUInt16($script:fat, $C * 2); if ($cad.Count -gt 20000) { throw 'cadena rota' } }
  if ($Tam -lt 0) { $Tam = $cad.Count * $tr }
  $d = New-Object byte[] $Tam; $i = 0
  while ($i -lt $cad.Count) {                     # los trozos seguidos, de una vez
    $n = 1; while ($i + $n -lt $cad.Count -and $cad[$i + $n] -eq $cad[$i] + $n -and $n -lt 256) { $n++ }
    $k = [Math]::Min($n * $tr, $Tam - $i * $tr); if ($k -le 0) { break }
    [Array]::Copy((Read-At ($script:datos + ([long]$cad[$i] - 2) * $tr) $k), 0, $d, $i * $tr, $k); $i += $n
  }
  return ,$d
}
$script:nFat = 0; $script:bFat = 0
function Fat-Recorre($D, [string]$A, [string]$Solo) {
  for ($p = 0; $p + 32 -le $D.Length -and $D[$p]; $p += 32) {
    if ($D[$p] -eq 0xE5 -or $D[$p] -eq 0x2E -or ($D[$p + 11] -band 8)) { continue }
    $n = [Text.Encoding]::ASCII.GetString($D, $p, 8).Trim().ToLower(); $e = [Text.Encoding]::ASCII.GetString($D, $p + 8, 3).Trim().ToLower(); if ($e) { $n = "$n.$e" }
    if ($Solo -and $n -ne $Solo) { continue }
    $c = [int][BitConverter]::ToUInt16($D, $p + 26)
    if ($D[$p + 11] -band 16) { $ruta = $A; if (-not $Solo) { $ruta = Join-Path $A $n }; New-Item -ItemType Directory $ruta -Force | Out-Null; Fat-Recorre (Fat-Contenido $c (-1)) $ruta ''; continue }
    $b = Fat-Contenido $c ([int][BitConverter]::ToUInt32($D, $p + 28))
    [IO.File]::WriteAllBytes((Join-Path $A $n), $b); $script:nFat++; $script:bFat += $b.Length
  }
}
function Ext4-Busca([long]$Dir, [string]$N) { foreach ($e in (Lista $Dir)) { if ($e.N -ceq $N) { return $e.I } }; return 0 }

function Ficheros {
  New-Item -ItemType Directory $Destino -Force | Out-Null
  $discos = if ($Disco) { @($Disco) } else { @(Get-Disk | Sort-Object Number | ForEach-Object { "\\.\PhysicalDrive$($_.Number)" }) }
  foreach ($x in $discos) {
    $mo = $null
    try { $script:base = [long]0; $script:fs = Abre $x; $mo = Busca-Parte 'modem'; $su = Busca-Parte 'super'; $ef = Busca-Parte 'efs' } catch { Di "  $x`: $($_.Exception.Message)" }
    if ($mo -and $su) { break }
    if ($script:fs) { $script:fs.Dispose(); $script:fs = $null }
  }
  if (-not $mo -or -not $su) { throw 'no encuentro las particiones de Android' }
  try {
    $script:base = $mo; Abre-Fat; Fat-Recorre (Read-At $script:dir0 ($script:raiz * 32)) $Destino 'image'
    Di "  modem: $($script:nFat) archivos, $([int]($script:bFat / 1MB)) MB"
    $script:base = $su; $v = Get-VendorExtent (Read-At 0 262144); $script:base = $su + $v.Inicio * 512; Open-Ext4
    $f = Ext4-Busca 2 'firmware'; $b = $null
    foreach ($n in 'wlanmdsp_SM-T500.mbn', 'wlanmdsp.mbn') { $i = Ext4-Busca $f $n; if ($i) { $b = Get-Contenido $i; if ($b.Length -gt 1MB) { Di "  Wi-Fi: $n, $($b.Length) bytes"; break } } }
    if (-not $b -or $b.Length -le 1MB) { throw 'no encuentro el firmware del Wi-Fi' }
    [IO.File]::WriteAllBytes((Join-Path $Destino 'wlanmdsp.mbn'), $b)
    $w = Ext4-Busca (Ext4-Busca $f 'wlan') 'qca_cld'; foreach ($n in 'bdwlan.bin', 'regdb.bin') { $i = Ext4-Busca $w $n; if (-not $i) { throw "no encuentro $n" }; $k = Get-Contenido $i; [IO.File]::WriteAllBytes((Join-Path $Destino $n), $k); Di "  calibracion: $n, $($k.Length) bytes" }
    # la direccion de fabrica del Wi-Fi: esta en la particion efs de esta misma tablet.  Solo se lee, y no se escribe en el resultado
    if ($ef) { try {
      $script:base = $ef; Open-Ext4; $i = Ext4-Busca (Ext4-Busca 2 'wifi') '.mac.info'
      if ($i) { $m = [Text.Encoding]::ASCII.GetString((Get-Contenido $i)).Trim(); if ($m -match '^([0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}$') { $m = @($m -split ':' | ForEach-Object { [Convert]::ToInt32($_, 16) }); if (-not ($m[0] -band 1) -and ($m | Measure-Object -Sum).Sum) { $script:mac = $m } } }
    } catch { Di "  direccion de fabrica: $($_.Exception.Message)" } }
    Di "  direccion de fabrica: $(if ($script:mac) { 'encontrada' } else { 'no esta; se usa la inventada' })"
  } finally { $script:fs.Dispose() }
  $tam = (Get-Item (Join-Path $Destino 'modem.mdt') -ErrorAction SilentlyContinue).Length
  if ($tam -lt 1000 -or (Get-Item (Join-Path $Destino 'wlanmdsp.mbn')).Length -ne $b.Length) { throw 'los archivos no se han copiado bien' }
}
if ($SoloFicheros) { $ErrorActionPreference = 'Stop'; Ficheros; exit }

# el sonido: a veces no arrancaba al encender.  T500Audio llama directamente a T500Dsp, asi que se apaga mientras se cambia
$qs = ((Get-Content "$aqui\T500Dsp\T500Dsp.inf" | Where-Object { $_ -match '^DriverVer' }) -split ',')[1].Trim(); $cambio = $false
$au = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq 'T500Audio' | Select-Object -First 1
if ($au -and (Version T500Dsp) -ne 'no esta' -and (Version T500Dsp) -notlike "$qs *") {
    Write-Host 'Poniendo el driver de sonido nuevo...'
    foreach ($c in Get-ChildItem "$aqui\T500Dsp\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
    Disable-PnpDevice -InstanceId $au.InstanceId -Confirm:$false -ErrorAction SilentlyContinue; Start-Sleep 2
    if ((Get-PnpDevice -InstanceId $au.InstanceId).Problem -eq 'CM_PROB_DISABLED') { pnputil /add-driver "$aqui\T500Dsp\T500Dsp.inf" /install | Out-Null; $cambio = $true }
    Enable-PnpDevice -InstanceId $au.InstanceId -Confirm:$false -ErrorAction SilentlyContinue
    if (-not $cambio) { Write-Host 'El sonido esta en uso: se deja como estaba.' }
}
# el tactil: el nuevo se recupera solo si se queda enganchado.  Queda puesto al reiniciar
$th = ((Get-Content "$aqui\HimaxSpiTouch\HimaxSpiTouch.inf" | Where-Object { $_ -match '^DriverVer' }) -split ',')[1].Trim()
if ((Version HimaxSpiTouch) -notlike "$th *" -and -not (Test-Path "$aqui\tactil-puesto.txt")) {       # una sola vez, para no reiniciar sin fin
    Set-Content "$aqui\tactil-puesto.txt" $th
    Write-Host 'Poniendo el driver del tactil nuevo...  El tactil puede dejar de ir unos segundos.'
    foreach ($c in Get-ChildItem "$aqui\HimaxSpiTouch\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
    pnputil /add-driver "$aqui\HimaxSpiTouch\HimaxSpiTouch.inf" /install | Out-Null
    $tp = "$srv\HimaxSpiTouch\Parameters"; if (-not (Test-Path $tp)) { New-Item $tp | Out-Null }; $cambio = $true
}
# el registro del tactil escribia en el disco cada segundo: ya no hace falta
if (Test-Path "$srv\HimaxSpiTouch\Parameters") { Set-ItemProperty "$srv\HimaxSpiTouch\Parameters" Log 0 -Type DWord }
# el modem solo se puede arrancar una vez por encendido
if ($cambio -or (Test-Path "$srv\T500Modem\Sesion") -or (Test-Path "$srv\T500Wifi\Sesion")) {
    # no se quita la tarjeta, porque Windows guarda las contrasenas por tarjeta: se deja sin arrancar en el siguiente encendido, y al instalar vuelve sola
    & "$aqui\T500Instalar.exe" quitar ROOT\T500Modem | Out-Null; if (Test-Path "$srv\T500Wifi") { sc.exe config T500Wifi start= disabled | Out-Null }
    Reinicia 'Hay que empezar con la tablet recien encendida.  Guarda tus cosas; despues de reiniciar abre OTRA VEZ este archivo.'
}
Remove-Item "$aqui\resultado.*" -Force -ErrorAction SilentlyContinue
Di "WI-FI, $(Get-Date -Format 'yyyy-MM-dd HH:mm'), encendida desde $((Get-CimInstance Win32_OperatingSystem).LastBootUpTime.ToString('HH:mm'))"
Write-Host 'Guarda tus cosas y cierra los juegos: la tablet podria reiniciarse sola.  Si pasa, abre otra vez este archivo.' -ForegroundColor Yellow
Write-Host 'Si despues Windows no arrancara bien, el Wi-Fi se apaga solo al segundo intento; y QUITAR.cmd lo quita del todo.'
Read-Host 'Pulsa Intro para empezar' | Out-Null

Di '######## ficheros'
$ErrorActionPreference = 'Stop'; try { Ficheros } catch { Di "  FALLO: $($_.Exception.Message)"; $ErrorActionPreference = 'Continue'; Fin 'No se han podido sacar los ficheros.' Red }; $ErrorActionPreference = 'Continue'

Di "######## INSTALAR: T500Rpm $(Version T500Rpm)"
foreach ($c in Get-ChildItem "$aqui\T500Rpm\*.cer", "$aqui\T500Wifi\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
$quiere = ((Get-Content "$aqui\T500Rpm\T500Rpm.inf" | Where-Object { $_ -match '^DriverVer' }) -split ',')[1].Trim()
if ((Version T500Rpm) -like "$quiere *") { Di '  T500Rpm ya es el bueno: no se toca' } else {
pnputil /add-driver "$aqui\T500Rpm\T500Rpm.inf" /install | Where-Object { $_.Trim() } | ForEach-Object { Di "  $_" }; $r = $LASTEXITCODE
Di "  T500Rpm $(Version T500Rpm) (salida $r)"
if ($r -in 3010, 1641) { Reinicia 'Windows pide reiniciar.  Despues abre OTRA VEZ este archivo.' }
if ($r -notin 0, 259) { Fin 'T500Rpm no se ha instalado.' Red }
}
& "$aqui\T500Instalar.exe" quitar ROOT\T500Modem | Out-Null
Di "  redes recordadas antes: $(@(netsh wlan show profiles | Select-String ' : ').Count)"
$previo = @(Get-Content $log -ErrorAction SilentlyContinue | Select-String '========|LISTA|CONECTADOS|no se|registro:|WPS|candidata' | Select-Object -Last 25); Di '  encendidos anteriores:'; Apunta $previo
Remove-Item $log -Force -ErrorAction SilentlyContinue
if (Test-Path $par) { Set-ItemProperty $par Fallos 0 -Type DWord; Set-ItemProperty $par Paso 0 -Type DWord; Remove-ItemProperty $par Hecho -ErrorAction SilentlyContinue }
Set-Service WlanSvc -StartupType Automatic -ErrorAction SilentlyContinue; Start-Service WlanSvc -ErrorAction SilentlyContinue
if ($script:mac -and (Test-Path $par)) {       # el driver la usa si ya esta apuntada
        $m = $script:mac; Set-ItemProperty $par Mac1 ($m[0] + $m[1] * 256 + $m[2] * 65536) -Type DWord; Set-ItemProperty $par Mac2 ($m[3] + $m[4] * 256 + $m[5] * 65536) -Type DWord
}
if (Test-Path $par) { 'Ensayo', 'Nombre', 'Tarjeta' | ForEach-Object { Remove-ItemProperty $par $_ -ErrorAction SilentlyContinue } }
Write-Host 'Instalando y arrancando la radio.  La primera vez tarda uno o dos minutos y parece que no hace nada.' -ForegroundColor Yellow
& "$aqui\T500Instalar.exe" instalar "$aqui\T500Wifi\T500Wifi.inf" ROOT\T500Wifi | ForEach-Object { Di "  $_" }
sc.exe config T500Wifi start= demand | Out-Null
if ((Version T500Wifi) -match 'DISABLED') { $v = Get-PnpDevice -PresentOnly | Where-Object Service -eq 'T500Wifi' | Select-Object -First 1; Disable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue; Enable-PnpDevice -InstanceId $v.InstanceId -Confirm:$false -ErrorAction SilentlyContinue }
if (-not (Test-Path $par)) { Fin 'T500Wifi no se ha instalado.' Red }
$t = [Diagnostics.Stopwatch]::StartNew(); while (-not ($h = (Get-ItemProperty $par).Hecho) -and $t.Elapsed.TotalSeconds -lt 150) { Start-Sleep 1 }
Di "resultado $h; T500Wifi $(Version T500Wifi)"
if ($h -ne 4 -and (Get-Content $log -ErrorAction SilentlyContinue | Select-String 'sin memoria para compartir')) { sc.exe config T500Wifi start= disabled | Out-Null; Reinicia 'Windows no tenia memoria libre para la radio.  Despues de reiniciar abre OTRA VEZ este archivo, lo primero.' }
if ($h -ne 4) { Fin 'La radio no ha arrancado; el registro dice hasta donde ha llegado.' Yellow }
if ((Version T500Wifi) -match 'FAILED') { $dr = (Get-PnpDevice -PresentOnly | Where-Object Service -eq 'T500Wifi' | Get-PnpDeviceProperty -KeyName DEVPKEY_Device_Driver).Data; Apunta (reg query "HKLM\SYSTEM\CurrentControlSet\Control\Class\$dr" /s); Fin 'La radio va, pero Windows ha rechazado la tarjeta de red.' Yellow }
$ad = $null; for ($i = 0; $i -lt 30 -and -not $ad; $i++) { Start-Sleep 1; $ad = Get-NetAdapter -ErrorAction SilentlyContinue | Where-Object { $_.InterfaceDescription -match 'SM-T500' -and $_.Status -and $_.Status -ne 'Not Present' } | Select-Object -First 1 }
if (-not $ad) { Fin 'La radio va, pero Windows no ha creado la tarjeta de red.' Yellow }

Di "######## REDES (tarjeta '$($ad.Name)')"
Start-Sleep 12; $n = netsh wlan show networks mode=bssid; Apunta (netsh wlan show drivers)
$cuantas = @($n | Where-Object { $_ -match '^SSID ' }).Count; Write-Host "Windows ve $cuantas redes." -ForegroundColor Cyan
Di "  redes recordadas: $(@(netsh wlan show profiles | Select-String ' : ').Count)"
function Red { ((netsh wlan show interfaces | Select-String '^\s+SSID\s+: (.+)$' | Select-Object -First 1).Matches.Groups[1].Value) }
Write-Host 'Mirando si se conecta solo (medio minuto)...'
$red = $null; for ($i = 0; $i -lt 15 -and -not $red; $i++) { Start-Sleep 2; $red = Red }
Di "se conecta solo: $(if ($red) { 'si' } else { 'no' })"
Write-Host ''; $b = Read-Host 'Quieres probar el WPS?  Hace falta un router con boton WPS.  1 = si, 2 = no'; Di "probar WPS: $b"
if ($b -eq '1') {
    Write-Host 'Para probarlo, Windows tiene que olvidar tu red.  Ten a mano la contrasena por si el WPS no fuera.' -ForegroundColor Yellow
    if ($red -and (Read-Host "Olvidar '$red' ahora?  1 = si, 2 = no") -eq '1') { netsh wlan delete profile name="$red" | Out-Null; $red = $null; Start-Sleep 5 }
    if (-not $red) { $red = Red }; if ($red) { netsh wlan disconnect | Out-Null }
    Write-Host '  1. Abre la lista de redes de Windows, elige la tuya y pulsa Conectar (con "Conectar automaticamente" marcado).'
    Write-Host '  2. Donde pide la clave tiene que poner que tambien puedes pulsar el boton del router.  No escribas nada.'
    Write-Host '  3. Con ese mensaje en pantalla, pulsa el boton WPS del router y espera hasta dos minutos sin tocar nada.'
    $b = Read-Host 'Has pulsado el boton del router?  1 = si, 2 = no (contesta cuando termine)'; Di "boton pulsado: $b"
    $b = Read-Host 'Que ha pasado?  1 = se ha conectado con el boton, 2 = no sale el mensaje del boton, 3 = sale pero no se conecta'; Di "WPS: $b"
    Apunta (netsh wlan show networks mode=bssid | Select-String -Pattern 'WPS')
    Start-Sleep 3; $red = Red
}
if (-not $red) { Write-Host 'Conectate ahora a tu Wi-Fi con la contrasena, desde el icono de red.  Deja marcado "Conectar automaticamente".' -ForegroundColor Yellow; $b = Read-Host 'Que ha pasado?  1 = conectado, 2 = no se conecta, 3 = no salen las redes'; Di "conectarse: $b"; $red = Red }
if ($red) { netsh wlan set profileparameter name="$red" connectionmode=auto | Out-Null; Di "  recordada: $(if (netsh wlan show profile name="$red" | Select-String 'autom') { 'si, y se conecta sola' } else { 'no' })" }
Apunta (netsh wlan show interfaces)
$ip = Get-NetIPAddress -InterfaceIndex $ad.ifIndex -AddressFamily IPv4 -ErrorAction SilentlyContinue | Select-Object -First 1
$gw = (Get-NetRoute -InterfaceIndex $ad.ifIndex -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Select-Object -First 1).NextHop
Di "  direccion: $(if ($ip) { $ip.PrefixOrigin } else { 'ninguna' }); router: $(if ($gw) { 'si' } else { 'no' })"
if ($ip -and $gw) {
    Di '######## INTERNET (solo por el Wi-Fi)'
    Apunta (ping -n 20 -S $ip.IPAddress $gw | Select-Object -Last 4); Apunta (ping -n 5 -S $ip.IPAddress 1.1.1.1 | Select-Object -Last 4)
    $url = 'https://speed.cloudflare.com/__down?bytes=30000000'
    $k = curl.exe -s -o NUL --interface $ip.IPAddress --max-time 30 -w '%{size_download} %{speed_download} %{http_code}' $url; $x = "$k" -split ' '; Di "  bajar, 1 a la vez: $([Math]::Round([double]$x[1] * 8 / 1e6, 1)) Mbit/s ($($x[0]) bytes, $($x[2]))"
    $l = @(); foreach ($q in 1..6) { $l += '-o', 'NUL', $url }
    $t = [Diagnostics.Stopwatch]::StartNew(); $k = curl.exe -s -Z --parallel-immediate --interface $ip.IPAddress --max-time 40 -w '%{size_download} ' $l; $n = 0; "$k" -split ' ' | Where-Object { $_ } | ForEach-Object { $n += [double]$_ }
    Di "  bajar, 6 a la vez: $([Math]::Round($n * 8 / 1e6 / $t.Elapsed.TotalSeconds, 1)) Mbit/s ($n bytes)"
    Di "  ajuste de Windows: $((netsh int tcp show global | Select-String -Pattern 'ventana|Window' | Out-String).Trim())"
    Apunta (Get-NetAdapterStatistics -Name $ad.Name -ErrorAction SilentlyContinue | Select-Object ReceivedUnicastPackets, ReceivedDiscardedPackets, ReceivedPacketErrors, SentUnicastPackets, OutboundDiscardedPackets)
    Di '######## CUANTO TRABAJA EL PROCESADOR'
    Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class T500Cpu { [DllImport("kernel32.dll")] static extern bool GetSystemTimes(out long i, out long k, out long u); public static long[] Mira() { long i, k, u; GetSystemTimes(out i, out k, out u); return new long[] { i, k + u }; } }'
    function Trabajo($nombre) {      # baja durante 12 s y apunta que programas gastan
        $l = @('-s', '-Z', '--parallel-immediate', '--interface', $ip.IPAddress, '--max-time', '12', '-w', '%{size_download},'); foreach ($q in 1..6) { $l += '-o', 'NUL', 'https://speed.cloudflare.com/__down?bytes=90000000' }
        $r0 = (Get-NetAdapterStatistics -Name $ad.Name -ErrorAction SilentlyContinue).RscStatistics; $p0 = @{}; Get-Process | ForEach-Object { if ($_.Id) { $p0[$_.Id] = $_.TotalProcessorTime.Ticks } }; $c0 = [T500Cpu]::Mira(); $t = [Diagnostics.Stopwatch]::StartNew()
        $k = curl.exe $l; $s = $t.Elapsed.TotalSeconds; $c1 = [T500Cpu]::Mira(); $n = 0; "$k" -split '[, ]+' | Where-Object { $_ } | ForEach-Object { $n += [double]$_ }
        $r1 = (Get-NetAdapterStatistics -Name $ad.Name -ErrorAction SilentlyContinue).RscStatistics
        $tot = [Math]::Max(1, $c1[1] - $c0[1]); $usa = 100 * (1 - ($c1[0] - $c0[0]) / $tot); $mb = $n * 8 / 1e6 / $s
        Di "  ${nombre}: $([Math]::Round($mb, 1)) Mbit/s, procesador al $([Math]::Round($usa)) %$(if ($mb -gt 1) { ", $([Math]::Round($usa * 100 / $mb)) % por cada 100 Mbit/s" }); unidos $($r1.CoalescedPackets - $r0.CoalescedPackets) paquetes en $($r1.CoalescingEvents - $r0.CoalescingEvents)"
        Apunta (Get-Process | Where-Object Id | ForEach-Object { [pscustomobject]@{ Programa = $_.ProcessName; Parte = [Math]::Round(100 * ($_.TotalProcessorTime.Ticks - $(if ($p0.ContainsKey($_.Id)) { $p0[$_.Id] } else { 0 })) / $tot, 1) } } | Where-Object Parte -ge 0.5 | Sort-Object Parte -Descending | Select-Object -First 8 | ForEach-Object { "$($_.Parte) % $($_.Programa)" })
    }
    Write-Host 'Midiendo el procesador mientras descarga (medio minuto).  No toques nada.' -ForegroundColor Yellow
    Apunta (Get-NetAdapterRsc -Name $ad.Name -ErrorAction SilentlyContinue | Select-Object IPv4Enabled, IPv4OperationalState, IPv4FailureReason, IPv6Enabled, IPv6OperationalState | Format-List)
    Apunta (Get-NetAdapterChecksumOffload -Name $ad.Name -ErrorAction SilentlyContinue | Select-Object IpIPv4Enabled, TcpIPv4Enabled, UdpIPv4Enabled | Format-List)
    $global = (Get-NetOffloadGlobalSetting -ErrorAction SilentlyContinue).ReceiveSegmentCoalescing; Di "  unir paquetes, en Windows: $global"
    Set-NetOffloadGlobalSetting -ReceiveSegmentCoalescing Enabled -ErrorAction SilentlyContinue; Start-Sleep 2
    Trabajo 'uniendo paquetes'
    Set-NetOffloadGlobalSetting -ReceiveSegmentCoalescing Disabled -ErrorAction SilentlyContinue; Start-Sleep 2
    Trabajo 'de uno en uno'
    Set-NetOffloadGlobalSetting -ReceiveSegmentCoalescing Enabled -ErrorAction SilentlyContinue
    $tmp = "$env:TEMP\t500sube.bin"; [IO.File]::WriteAllBytes($tmp, (New-Object byte[] 10000000))
    $k = curl.exe -s -o NUL --interface $ip.IPAddress --max-time 30 -w '%{speed_upload}' --data-binary "@$tmp" 'https://speed.cloudflare.com/__up'; Di "  subir: $([Math]::Round([double]$k * 8 / 1e6, 1)) Mbit/s"; Remove-Item $tmp -Force
}
$b = Read-Host 'El Bluetooth y el sonido, van?  1 = si, 2 = algo ha dejado de ir, 3 = no lo he mirado'; Di "Bluetooth y sonido: $b"
if ($ip -and $gw) { Fin 'HAY WI-FI.  Reinicia cuando quieras: tiene que conectarse solo, medio minuto despues de encender.' Green }
Fin 'Windows ve la tarjeta, pero no se ha conectado.' Yellow
