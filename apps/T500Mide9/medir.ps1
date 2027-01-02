# Que frena a la GPU en Direct3D 9: quita una cosa cada vez y mide.  No instala nada.
$ErrorActionPreference = 'Continue'; $aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $mira = 'C:\T500Mira'; $lista = "$mira\gpu.txt"
Remove-Item "$aqui\resultado.*" -ErrorAction SilentlyContinue; New-Item $mira -ItemType Directory -Force | Out-Null
"MEDIR LLENADO, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" | Set-Content $sal -Encoding UTF8
foreach ($o in 'nada', 'sysmem', 'gmem') {
    Set-Content $lista $o -Encoding ASCII; Write-Host "Midiendo ($o)..."
    $p = Start-Process "$aqui\T500Mide9-x86.exe" -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\s.txt" -RedirectStandardError "$aqui\e.txt"; $null = $p.Handle
    $bien = $p.WaitForExit(90000); if (-not $bien) { $p.Kill() }; Start-Sleep 1
    @("==== $o, $(if ($bien) { "salida $($p.ExitCode)" } else { 'NO ACABA' })") + @(Get-Content "$aqui\s.txt") + @(Get-Content "$aqui\e.txt" | Select-Object -First 40) | Add-Content $sal -Encoding UTF8
}
Remove-Item $lista, "$aqui\s.txt", "$aqui\e.txt" -Force -ErrorAction SilentlyContinue
Get-Content $sal -Encoding UTF8; Write-Host ''; Write-Host 'LISTO.  Mandame resultado.txt.' -ForegroundColor Green
