# Venus fuera de Edge: H.264 y HEVC comparados con el procesador, varios videos a la vez y un programa x64.  No instala nada.
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Set-Content -Path $sal -Value "Varios videos, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
Di '==== RAM'; Get-Content "$env:windir\T500Gpu.log" -ErrorAction SilentlyContinue | Where-Object { $_ -match 'RAM (al maximo|a 1017)' } | Select-Object -Last 8 | ForEach-Object { Di "  $_" }
$script:n = 0
function Abre1($exe, $o) { $script:n++; $s = "$aqui\s$($script:n)"; $p = Start-Process "$aqui\$exe" -ArgumentList $o -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$s.txt" -RedirectStandardError "$s.err.txt"; $null = $p.Handle; @{ p = $p; s = $s; q = "$exe $o" } }
function Espera1($x) {
    if (-not $x.p.WaitForExit(90000)) { $x.p.Kill(); $f = 'NO ACABA' } else { $f = 'salida {0:X8}, procesador {1:N1} s' -f $x.p.ExitCode, $x.p.TotalProcessorTime.TotalSeconds }
    Di "$($x.q): $f"; Get-Content "$($x.s).txt", "$($x.s).err.txt" -ErrorAction SilentlyContinue | Where-Object { $_ -match 'BIEN|MAL|Venus|nivel' } | Select-Object -First 8 | ForEach-Object { Di "  $_" }
    Remove-Item "$($x.s).txt", "$($x.s).err.txt" -ErrorAction SilentlyContinue
}
$antes = @(Get-Content "$env:windir\T500Completa.log" -ErrorAction SilentlyContinue).Count
Di '==== uno a uno'
Espera1 (Abre1 'T500Dxva.exe' 'h.mp4 /adreno'); Espera1 (Abre1 'T500Dxva.exe' 'x.mp4 /adreno'); Espera1 (Abre1 'T500Dxva.exe' 'v.webm /adreno')
Espera1 (Abre1 'T500Dxva.exe' 'hevc.mp4 /adreno /n 150')
Espera1 (Abre1 'T500Dxva-x64.exe' 'x.mp4 /adreno')
Di '==== tres a la vez'
$t = @((Abre1 'T500Dxva.exe' 'h.mp4 /adreno'), (Abre1 'T500Dxva.exe' 'x.mp4 /adreno'), (Abre1 'T500Dxva.exe' 'v.webm /adreno')); $t | ForEach-Object { Espera1 $_ }
Di '==== T500Completa.log'; Get-Content "$env:windir\T500Completa.log" -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -match 'Venus|descodif|sin memoria|nivel' } | Select-Object -First 60 | ForEach-Object { Di "  $_" }
Di '==== T500Venus.log'; Get-Content "$env:windir\T500Venus.log" -Tail 60 -ErrorAction SilentlyContinue | Where-Object { $_ -notmatch 'flags 20000000' } | ForEach-Object { Di "  $_" }
Write-Host 'HECHO. Mandame resultado.txt' -ForegroundColor Green
