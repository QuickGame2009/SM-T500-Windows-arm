# Abre un Edge aparte con un video y apunta quien lo descodifica (por el protocolo de las herramientas de desarrollo).  Lo usan video.ps1 y la prueba rapida de GitHub.
Add-Type -AssemblyName System.Drawing
function Foto($n) {      # y dice si se ve algo: en negro, todos los puntos salen iguales
    try {
        $b = New-Object Drawing.Bitmap 2000, 1200; $g = [Drawing.Graphics]::FromImage($b); $g.CopyFromScreen(0, 0, 0, 0, $b.Size); $v = @{}
        for ($y = 300; $y -lt 900; $y += 50) { for ($x = 400; $x -lt 1600; $x += 50) { $v[($b.GetPixel($x, $y).ToArgb() -band 0xF8F8F8)] = 1 } }
        $c = New-Object Drawing.Bitmap $b, 1000, 600; $c.Save("$aqui\foto$n.jpg", [Drawing.Imaging.ImageFormat]::Jpeg); $c.Dispose(); $g.Dispose(); $b.Dispose()
        Di "  en la pantalla hay $($v.Count) colores distintos$(if ($v.Count -lt 8) { ': NO SE VE' } else { ': se ve' })"
    } catch { Di "  foto: $_" }
}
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
function Info {      # lo que Edge sabe de la grafica: es lo de edge://gpu
  try {
    $w = New-Object Net.WebSockets.ClientWebSocket; $script:tarea = $null; [void]$script:txt.Clear()
    [void]$w.ConnectAsync([Uri](Invoke-RestMethod 'http://127.0.0.1:9333/json/version' -TimeoutSec 5).webSocketDebuggerUrl, [Threading.CancellationToken]::None).Wait(8000)
    $g = (Lee $w (Manda $w 'SystemInfo.getInfo' @{}) 15000).result.gpu
    $g | ConvertTo-Json -Depth 8 | Set-Content "$aqui\tarjeta$($script:foto - 1).json" -Encoding UTF8
    foreach ($d in $g.devices) { Di "  tarjeta: $($d.vendorId) $($d.deviceId) $($d.vendorString) $($d.deviceString) $($d.driverVersion)" }
    $x = $g.auxAttributes; foreach ($k in 'glRenderer', 'glVersion', 'pixelShaderVersion', 'maxMsaaSamples', 'processCrashCount', 'inProcessGpu', 'sandboxed', 'glImplementationParts', 'supportsDirectComposition', 'supportsOverlays', 'nv12OverlaySupport') { if ($null -ne $x.$k) { Di "  $k = $($x.$k)" } }
    foreach ($v in $g.videoDecoding) { Di "  descodifica $($v.profile) hasta $($v.maxResolution.width)x$($v.maxResolution.height)" }
    Di "  video: $($g.featureStatus.video_decode), dibujo: $($g.featureStatus.gpu_compositing), web: $($g.featureStatus.rasterization)"
    Di "  apanos: $($g.driverBugWorkarounds -join ' ')"
    $w.Dispose()
  } catch { Di "  sin informacion de la grafica: $_" }
}
function Prueba($nombre, $video, $mas) {
  Di ''; Di "==== $nombre"
  Cierra; Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
  $script:avisos = New-Object Collections.ArrayList; $script:tarea = $null; [void]$script:txt.Clear()
  $pag = ([Uri]"$aqui\prueba.html").AbsoluteUri
  Start-Process $edge -ArgumentList (@("--user-data-dir=`"$perfil`"", '--remote-debugging-port=9333', '--no-first-run', '--no-default-browser-check', '--autoplay-policy=no-user-gesture-required', '--enable-logging', '--log-level=0', '--start-maximized') + $mas + $(if ($script:normal) { "`"$pag`"" } else { "--app=`"$pag`"" }))
  $p = $null
  for ($i = 0; $i -lt 40 -and -not $p; $i++) { Start-Sleep 1; try { $p = (Invoke-RestMethod 'http://127.0.0.1:9333/json' -TimeoutSec 3) | Where-Object { $_.url -like '*prueba.html*' } | Select-Object -First 1 } catch {} }
  if (-not $p) { Di 'Edge no contesta.'; return }
  $ws = New-Object Net.WebSockets.ClientWebSocket
  try { $ws.ConnectAsync([Uri]$p.webSocketDebuggerUrl, [Threading.CancellationToken]::None).Wait(8000) | Out-Null } catch { Di "Edge no deja mirar: $_"; return }
  [void](Lee $ws (Manda $ws 'Media.enable' @{}) 5000); Start-Sleep 3
  [void](Lee $ws (Manda $ws 'Runtime.evaluate' @{ expression = "empieza('$video')" }) 5000)
  if ($script:otra) { [void](Lee $ws (Manda $ws 'Runtime.evaluate' @{ expression = $script:otra }) 5000) }
  [void](Lee $ws 0 5000)
  $a = @{}; Mios | ForEach-Object { $a[[int]$_.ProcessId] = 1 }
  $cpu = { $h = @{}; Get-Process msedge -ErrorAction SilentlyContinue | Where-Object { $a[$_.Id] } | ForEach-Object { $h[$_.Id] = $_.TotalProcessorTime.TotalSeconds }; $h }
  $trozos = { $h = @{}; Get-Process msedge -ErrorAction SilentlyContinue | Where-Object { $a[$_.Id] } | ForEach-Object { $h[$_.Id] = @($_.UserProcessorTime.TotalSeconds, $_.PrivilegedProcessorTime.TotalSeconds) }; $h }; $k0 = & $trozos
  $c0 = & $cpu; $d0 = (Get-Process dwm | Measure-Object CPU -Sum).Sum; $t0 = Get-Date; $q = @()
  $mv = if ($script:mueve) { Start-Process "$aqui\T500CuboD3D.exe" -ArgumentList $script:mueve -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\mueve.txt" }
  foreach ($i in 0, 1) {
    $r = Lee $ws (Manda $ws 'Runtime.evaluate' @{ expression = 'dime()' }) 5000; $q += $r.result.result.value
    if (-not $i) { [void](Lee $ws 0 6000); Foto $script:foto; $script:foto++; [void](Lee $ws 0 6000) }
  }
  $s = ((Get-Date) - $t0).TotalSeconds
  if ($mv) { [void]$mv.WaitForExit(20000); Get-Content "$aqui\mueve.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" } }
  Di ('segundo|imagenes|perdidas|tamano|estado|error:  {0}   ->   {1}   en {2:N1} s' -f $q[0], $q[1], $s)
  $c1 = & $cpu; $g = 0; foreach ($k in $c1.Keys) { $g += $c1[$k] - [double]$c0[$k] }
  Di ('procesador (100 = un nucleo): Edge {0:N0}, pantalla (dwm) {1:N0}' -f ($g * 100 / $s), (((Get-Process dwm | Measure-Object CPU -Sum).Sum - $d0) * 100 / $s))
  $k1 = & $trozos; $quien = @{}; foreach ($x in Mios) { $quien[[int]$x.ProcessId] = if ($x.CommandLine -match '--type=(\S+)') { $Matches[1] } else { 'principal' } }
  foreach ($k in $k1.Keys) { if ($k0[$k]) { $u = ($k1[$k][0] - $k0[$k][0]) * 100 / $s; $n = ($k1[$k][1] - $k0[$k][1]) * 100 / $s; if ($u + $n -gt 3) { Di ('  {0} ({1}): programa {2:N0}, Windows y drivers {3:N0}' -f $quien[$k], $k, $u, $n) } } }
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
  $o = Get-CimInstance Win32_OperatingSystem; Di "  memoria libre: $([int]($o.FreePhysicalMemory / 1024)) de $([int]($o.TotalVisibleMemorySize / 1024)) MB"
  $ws.Dispose(); Info; Cierra
  $l = "$perfil\chrome_debug.log"; if (Test-Path $l) { Copy-Item $l "$aqui\registro$($script:foto - 1).txt"; Get-Content $l | Where-Object { $_ -match 'edia|MF|D3D|dcomp|gpu|angle|gl\\' } | Select-Object -Last 25 | ForEach-Object { Di "  registro: $_" } }
}
