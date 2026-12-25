# Pone las DLL nuevas, prueba el video de la GPU y abre un Edge aparte con varios videos y apunta quien los descodifica (por el protocolo de las herramientas de desarrollo).
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\foto*.jpg", "$aqui\gpu*.txt", "$aqui\resultado.zip" -ErrorAction SilentlyContinue
Set-Content -Path $sal -Value "Video por la GPU, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
# lo del video queda apagado para el uso normal: solo lo encienden estas pruebas
New-Item -ItemType Directory "$env:windir\T500Gpu" -Force | Out-Null; Set-Content "$env:windir\T500Gpu\once.txt" 'ninguno' -Encoding ASCII
foreach ($d in 'System32', 'SysWOW64') {
    foreach ($f in Get-ChildItem "$aqui\$d\*.dll" | Sort-Object { $_.Name -notmatch '_' }, Name) {
        $dll = "$env:windir\$d\$($f.Name)"
        if ((Test-Path $dll) -and (Get-FileHash $dll).Hash -eq (Get-FileHash $f.FullName).Hash) { continue }
        if (Test-Path $dll) { Remove-Item "$dll.viejo*" -ErrorAction SilentlyContinue; Move-Item $dll "$dll.viejo$(Get-Random)" -ErrorAction SilentlyContinue }
        Copy-Item $f.FullName $dll -Force
        if ((Get-Item $dll -ErrorAction SilentlyContinue).Length -ne $f.Length) { Di "No puedo copiar $d\$($f.Name): reinicia y prueba otra vez."; exit 1 }
    }
}
Di 'DLL nuevas puestas'
if (Test-Path "$aqui\T500Venus") {
    Di 'driver de Venus nuevo...'
    foreach ($c in Get-ChildItem "$aqui\T500Venus\*.cer") { certutil -f -addstore Root $c.FullName | Out-Null; certutil -f -addstore TrustedPublisher $c.FullName | Out-Null }
    & "$aqui\T500Instalar.exe" quitar ROOT\T500Venus | Out-Null
    & "$aqui\T500Instalar.exe" instalar "$aqui\T500Venus\T500Venus.inf" ROOT\T500Venus | ForEach-Object { Di "  $_" }
    Start-Sleep 4
    $v = Get-PnpDevice -PresentOnly -ErrorAction SilentlyContinue | Where-Object Service -eq 'T500Venus' | Select-Object -First 1
    Di "Venus: $($v.Status), version $((Get-PnpDeviceProperty -InstanceId $v.InstanceId -KeyName DEVPKEY_Device_DriverVersion).Data)"
}
$env:T500_DDI11 = '2'; $env:T500_DICE = '1'
function Lanza($que, $exe, $o, $n, $seg, $max) {
    Di ''; Di "==== $que"
    $p = Start-Process "$aqui\$exe" -ArgumentList $o -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\$n.sal.txt" -RedirectStandardError "$aqui\$n.err.txt"; $null = $p.Handle
    if (-not $p.WaitForExit($seg * 1000)) { $p.Kill(); Di 'NO ACABA' } else { Di ('salida {0:X8}' -f $p.ExitCode) }
    Get-Content "$aqui\$n.sal.txt", "$aqui\$n.err.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch 'FormatTranslate|GUIDs|^\[.*\{|GetCaps' } | Select-Object -First $max | ForEach-Object { Di "  $_" }
}
Remove-Item "$aqui\gpu*.txt" -ErrorAction SilentlyContinue
Lanza 'video con la GPU (nivel 11_0)' 'T500CuboD3D.exe' '/adreno /video /prueba gpu1.txt' 'gpu1' 90 40
Lanza 'escenas de Direct3D (nivel 11_0)' 'T500CuboD3D.exe' '/tarjeta /prueba gpu2.txt' 'gpu2' 120 80
Lanza 'Venus por Direct3D: H.264 pequeno' 'T500Dxva.exe' 'h.mp4 /adreno' 'gpu3' 60 25
Lanza 'Venus por Direct3D: VP9 pequeno' 'T500Dxva.exe' 'v.webm /adreno' 'gpu4' 60 25
Lanza 'Venus por Direct3D: H.264 1080p' 'T500Dxva.exe' 'h264.mp4 /adreno /n 60' 'gpu5' 90 25
Lanza 'Venus por Direct3D: VP9 1080p' 'T500Dxva.exe' 'vp9.webm /adreno /n 60' 'gpu6' 90 25
Lanza 'Venus por Direct3D: H.264 1080p, velocidad' 'T500Dxva.exe' 'h264.mp4 /adreno /sin /n 300' 'gpu7' 90 20
$env:T500_DICE = $null
Add-Type -AssemblyName System.Drawing
function Foto($n) {      # y dice si se ve algo: en negro, todos los puntos salen iguales
    try {
        $b = New-Object Drawing.Bitmap 2000, 1200; $g = [Drawing.Graphics]::FromImage($b); $g.CopyFromScreen(0, 0, 0, 0, $b.Size); $v = @{}
        for ($y = 300; $y -lt 900; $y += 50) { for ($x = 400; $x -lt 1600; $x += 50) { $v[($b.GetPixel($x, $y).ToArgb() -band 0xF8F8F8)] = 1 } }
        $c = New-Object Drawing.Bitmap $b, 1000, 600; $c.Save("$aqui\foto$n.jpg", [Drawing.Imaging.ImageFormat]::Jpeg); $c.Dispose(); $g.Dispose(); $b.Dispose()
        Di "  en la pantalla hay $($v.Count) colores distintos$(if ($v.Count -lt 8) { ': NO SE VE' } else { ': se ve' })"
    } catch { Di "  foto: $_" }
}
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $edge) { Di 'No encuentro Edge.'; exit 1 }
Di "Edge $((Get-Item $edge).VersionInfo.ProductVersion)"
Di "H.264 de Windows: $((Get-ItemProperty 'HKLM:\SOFTWARE\Classes\CLSID\{62CE7E72-4C71-4D20-B15D-452831A87D9D}\InprocServer32').'(default)')"

# el proceso de Edge que descodifica va encerrado (LPAC): darle permiso para leer de Venus, solo hasta reiniciar
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class Permiso {
  [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern IntPtr CreateFileW(string n, uint a, uint s, IntPtr p, uint c, uint f, IntPtr t);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("advapi32.dll", CharSet=CharSet.Unicode, SetLastError=true)] static extern bool ConvertStringSecurityDescriptorToSecurityDescriptorW(string s, uint r, out IntPtr sd, IntPtr n);
  [DllImport("advapi32.dll", SetLastError=true)] static extern bool SetKernelObjectSecurity(IntPtr h, uint q, IntPtr sd);
  public static int Pon(string n, string sddl) {
    IntPtr sd, h = CreateFileW(n, 0x60000, 3, IntPtr.Zero, 3, 0, IntPtr.Zero);
    if (h == new IntPtr(-1)) return Marshal.GetLastWin32Error();
    int e = 0;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl, 1, out sd, IntPtr.Zero) || !SetKernelObjectSecurity(h, 4, sd)) e = Marshal.GetLastWin32Error();
    CloseHandle(h); return e;
  }
}
'@
Di "Permiso para Venus: error $([Permiso]::Pon('\\.\T500Venus', 'D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GR;;;WD)(A;;GR;;;AC)(A;;GR;;;RC)(A;;GR;;;S-1-15-2-2)')) (0 = bien)"
icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null

function Mios { Get-CimInstance Win32_Process -Filter "Name='msedge.exe'" | Where-Object { $_.CommandLine -like '*t500-edge*' } }
function Cierra { Mios | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }; Start-Sleep 2 }
$script:n = 0; $script:foto = 1
function Manda($ws, $m, $p) {
  $script:n++; $b = [Text.Encoding]::UTF8.GetBytes((@{ id = $script:n; method = $m; params = $p } | ConvertTo-Json -Compress -Depth 5))
  $ws.SendAsync([ArraySegment[byte]]::new($b), 'Text', $true, [Threading.CancellationToken]::None).Wait(); $script:n
}
$script:tarea = $null; $script:buf = [byte[]]::new(65536); $script:txt = New-Object Text.StringBuilder
function Lee($ws, $id, $ms) {      # guarda los avisos y devuelve la respuesta $id
  $fin = [Environment]::TickCount + $ms
  while ([Environment]::TickCount -lt $fin -and $ws.State -eq 'Open') {
    if (-not $script:tarea) { $script:tarea = $ws.ReceiveAsync([ArraySegment[byte]]::new($script:buf), [Threading.CancellationToken]::None) }
    if (-not $script:tarea.Wait(100)) { continue }
    $r = $script:tarea.Result; $script:tarea = $null
    [void]$script:txt.Append([Text.Encoding]::UTF8.GetString($script:buf, 0, $r.Count))
    if (-not $r.EndOfMessage) { continue }
    $t = $script:txt.ToString(); [void]$script:txt.Clear()
    try { $o = $t | ConvertFrom-Json } catch { continue }
    if ($o.method -like 'Media.*') { [void]$script:avisos.Add($o) }
    if ($id -and $o.id -eq $id) { return $o }
  }
}
function Prueba($nombre, $video, $mas) {
  Di ''; Di "==== $nombre"
  Cierra; Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
  $script:avisos = New-Object Collections.ArrayList; $script:tarea = $null; [void]$script:txt.Clear()
  $pag = ([Uri]"$aqui\prueba.html").AbsoluteUri
  Start-Process $edge -ArgumentList (@("--user-data-dir=`"$perfil`"", '--remote-debugging-port=9333', '--no-first-run', '--no-default-browser-check', '--autoplay-policy=no-user-gesture-required', '--enable-logging', '--log-level=0', '--start-maximized') + $mas + "--app=`"$pag`"")
  $p = $null
  for ($i = 0; $i -lt 40 -and -not $p; $i++) { Start-Sleep 1; try { $p = (Invoke-RestMethod 'http://127.0.0.1:9333/json' -TimeoutSec 3) | Where-Object { $_.url -like '*prueba.html*' } | Select-Object -First 1 } catch {} }
  if (-not $p) { Di 'Edge no contesta.'; return }
  $ws = New-Object Net.WebSockets.ClientWebSocket
  try { $ws.ConnectAsync([Uri]$p.webSocketDebuggerUrl, [Threading.CancellationToken]::None).Wait(8000) | Out-Null } catch { Di "Edge no deja mirar: $_"; return }
  [void](Lee $ws (Manda $ws 'Media.enable' @{}) 5000); Start-Sleep 3
  [void](Lee $ws (Manda $ws 'Runtime.evaluate' @{ expression = "empieza('$video')" }) 5000)
  [void](Lee $ws 0 5000)
  $a = @{}; Mios | ForEach-Object { $a[[int]$_.ProcessId] = 1 }
  $cpu = { $s = 0; Get-Process msedge -ErrorAction SilentlyContinue | Where-Object { $a[$_.Id] } | ForEach-Object { $s += $_.TotalProcessorTime.TotalSeconds }; $s }
  $c0 = & $cpu; $d0 = (Get-Process dwm | Measure-Object CPU -Sum).Sum; $t0 = Get-Date; $q = @()
  foreach ($i in 0, 1) {
    $r = Lee $ws (Manda $ws 'Runtime.evaluate' @{ expression = 'dime()' }) 5000; $q += $r.result.result.value
    if (-not $i) { [void](Lee $ws 0 6000); Foto $script:foto; $script:foto++; [void](Lee $ws 0 6000) }
  }
  $s = ((Get-Date) - $t0).TotalSeconds
  Di ('segundo|imagenes|perdidas|tamano|estado|error:  {0}   ->   {1}   en {2:N1} s' -f $q[0], $q[1], $s)
  Di ('procesador (100 = un nucleo): Edge {0:N0}, pantalla (dwm) {1:N0}' -f (((& $cpu) - $c0) * 100 / $s), (((Get-Process dwm | Measure-Object CPU -Sum).Sum - $d0) * 100 / $s))
  foreach ($x in Mios) {
    $m = try { (Get-Process -Id $x.ProcessId).Modules | Where-Object { $_.ModuleName -match 'T500|msmpeg2vdec|vp9|mfmediaengine|d3d10warp|hevc|av1' } | ForEach-Object ModuleName | Sort-Object -Unique } catch { "sin ver: $($_.Exception.Message)" }
    $tipo = if ($x.CommandLine -match '--type=(\S+)') { $Matches[1] } else { 'principal' }; if ($x.CommandLine -match '--utility-sub-type=(\S+)') { $tipo += ' ' + $Matches[1] }
    if ($m) { Di "  $tipo : $($m -join ', ')" }
  }
  $pr = [ordered]@{}
  foreach ($o in $script:avisos) {
    foreach ($y in $o.params.properties) { if ($y.name -match 'Renderer|Decoder|video_tracks|resolution') { $pr[$y.name] = $y.value } }
    foreach ($y in $o.params.messages | Where-Object { $_.message -notmatch 'av_read_frame|DecryptingVideo' }) { Di "  aviso $($y.level): $($y.message)"  }
    foreach ($y in $o.params.errors) { Di "  ERROR: $($y | ConvertTo-Json -Compress -Depth 6)" }
  }
  foreach ($k in $pr.Keys) { Di "  $k = $($pr[$k])" }
  $ws.Dispose(); Cierra
  $l = "$perfil\chrome_debug.log"; if (Test-Path $l) { Get-Content $l | Where-Object { $_ -match 'edia|MF|D3D|dcomp' } | Select-Object -Last 25 | ForEach-Object { Di "  registro: $_" } }
}
Prueba '1. H.264, Edge con nivel 11_0' 'h264.mp4' @()
Prueba '2. VP9, Edge con nivel 11_0' 'vp9.webm' @()
$env:T500_DDI11 = '0'
Prueba '3. VP9, Edge como hasta ahora' 'vp9.webm' @()
Di ''; Di '==== T500Venus.log'; Get-Content "$env:SystemRoot\T500Venus.log" -Tail 60 -ErrorAction SilentlyContinue | ForEach-Object { Di $_ }
Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
Write-Host ''; Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg" | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
