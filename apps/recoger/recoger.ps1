# Recoge cuatro archivos de Windows (para ver por que falla el WPS) y mide el procesador con el Wi-Fi.  No instala nada y no reinicia.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $dir = "$aqui\para-claude"; $sal = "$dir\resultado.txt"; $zip = "$aqui\para-claude.zip"
Remove-Item $dir, $zip -Recurse -Force -ErrorAction SilentlyContinue; New-Item -ItemType Directory $dir | Out-Null
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
function Apunta($q) { $q | Out-String -Width 200 -Stream | Where-Object { $_.Trim() } | ForEach-Object { Add-Content $sal "  $($_ -replace '(?i)([0-9a-f]{2}[:-]){5}[0-9a-f]{2}', '(direccion)')" -Encoding UTF8 } }
Di "RECOGER, $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
foreach ($f in 'wlansvc.dll', 'wcncsvc.dll', 'WcnApi.dll', 'wlanapi.dll', 'wlanmsm.dll', 'wlansec.dll') { $o = "$env:windir\System32\$f"; if (Test-Path $o) { Copy-Item $o $dir; Di "  $f $((Get-Item $o).VersionInfo.FileVersionRaw)" } else { Di "  $f no esta" } }

function Canal { $m = netsh wlan show interfaces | Select-String '^\s+(Canal|Channel)\s+: (\d+)' | Select-Object -First 1; if ($m) { [int]$m.Matches[0].Groups[2].Value } else { 0 } }
function Perfil { $m = netsh wlan show interfaces | Select-String '^\s+(Perfil|Profile)\s+: (.+)$' | Select-Object -First 1; if ($m) { $m.Matches[0].Groups[2].Value.Trim() } }
$ad = Get-NetAdapter -ErrorAction SilentlyContinue | Where-Object InterfaceDescription -match 'SM-T500' | Select-Object -First 1
for ($i = 0; $i -lt 3 -and (Canal) -le 14; $i++) {       # en 2,4 GHz: volver a entrar, que el driver prefiere 5 GHz
    $p = Perfil; if (-not $p) { Read-Host 'Conectate a tu Wi-Fi de casa y pulsa Intro' | Out-Null; $p = Perfil }
    if ((Canal) -gt 14) { break }
    Write-Host 'Pasando a la red de 5 GHz...'; netsh wlan disconnect | Out-Null; Start-Sleep 4; if ($p) { netsh wlan connect name="$p" | Out-Null }; Start-Sleep 12
}
Di "canal $(Canal), enlace $((Get-NetAdapter -Name $ad.Name).LinkSpeed)"
$ip = Get-NetIPAddress -InterfaceIndex $ad.ifIndex -AddressFamily IPv4 -ErrorAction SilentlyContinue | Where-Object PrefixOrigin -ne 'WellKnown' | Select-Object -First 1
$gw = (Get-NetRoute -InterfaceIndex $ad.ifIndex -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Select-Object -First 1).NextHop
if ($ip -and $gw) {
    Write-Host 'Cierra el navegador y no toques nada durante un minuto.' -ForegroundColor Yellow; Read-Host 'Pulsa Intro para medir' | Out-Null
    Apunta (ping -n 10 -S $ip.IPAddress $gw)
Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class T500Cpu { [DllImport("kernel32.dll")] static extern bool GetSystemTimes(out long i, out long k, out long u); public static long[] Mira() { long i, k, u; GetSystemTimes(out i, out k, out u); return new long[] { i, k + u }; } }'
function Trabajo($nombre) {      # baja durante 12 s y apunta que programas gastan
    $l = @('-s', '-Z', '--parallel-immediate', '--interface', $ip.IPAddress, '--max-time', '10', '-w', '%{size_download},'); foreach ($q in 1..6) { $l += '-o', 'NUL', 'https://speed.cloudflare.com/__down?bytes=90000000' }
    $r0 = (Get-NetAdapterStatistics -Name $ad.Name -ErrorAction SilentlyContinue).RscStatistics; $p0 = @{}; Get-Process | ForEach-Object { if ($_.Id) { $p0[$_.Id] = $_.TotalProcessorTime.Ticks } }; $c0 = [T500Cpu]::Mira(); $t = [Diagnostics.Stopwatch]::StartNew()
    $k = curl.exe $l; $s = $t.Elapsed.TotalSeconds; $c1 = [T500Cpu]::Mira(); $n = 0; "$k" -split '[, ]+' | Where-Object { $_ } | ForEach-Object { $n += [double]$_ }
    $r1 = (Get-NetAdapterStatistics -Name $ad.Name -ErrorAction SilentlyContinue).RscStatistics
    $tot = [Math]::Max(1, $c1[1] - $c0[1]); $usa = 100 * (1 - ($c1[0] - $c0[0]) / $tot); $mb = $n * 8 / 1e6 / $s
    Di "  ${nombre}: $([Math]::Round($mb, 1)) Mbit/s, procesador al $([Math]::Round($usa)) %$(if ($mb -gt 1) { ", $([Math]::Round($usa * 100 / $mb)) % por cada 100 Mbit/s" }); unidos $($r1.CoalescedPackets - $r0.CoalescedPackets) paquetes en $($r1.CoalescingEvents - $r0.CoalescingEvents)"
    Apunta (Get-Process | Where-Object Id | ForEach-Object { [pscustomobject]@{ Programa = $_.ProcessName; Parte = [Math]::Round(100 * ($_.TotalProcessorTime.Ticks - $(if ($p0.ContainsKey($_.Id)) { $p0[$_.Id] } else { 0 })) / $tot, 1) } } | Where-Object Parte -ge 0.5 | Sort-Object Parte -Descending | Select-Object -First 8 | ForEach-Object { "$($_.Parte) % $($_.Programa)" })
}

    foreach ($v in 1, 2) {
        Set-NetOffloadGlobalSetting -ReceiveSegmentCoalescing Enabled -ErrorAction SilentlyContinue; Start-Sleep 2; Trabajo 'uniendo paquetes'
        Set-NetOffloadGlobalSetting -ReceiveSegmentCoalescing Disabled -ErrorAction SilentlyContinue; Start-Sleep 2; Trabajo 'de uno en uno'
    }
    Set-NetOffloadGlobalSetting -ReceiveSegmentCoalescing Enabled -ErrorAction SilentlyContinue
    Di "canal al acabar $(Canal)"
} else { Di 'sin internet por el Wi-Fi: no se mide' }
Apunta (Get-Content "$env:windir\T500Wifi.log" -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch 'aviso 4003|TFTP|QRTR|GLINK|aparece una red' } | Select-Object -Last 90)
Compress-Archive -Path "$dir\*" -DestinationPath $zip -Force
if (Test-Path $zip) { Remove-Item $dir -Recurse -Force }
Write-Host ''; Write-Host 'Listo.  Mandame para-claude.zip.' -ForegroundColor Green
