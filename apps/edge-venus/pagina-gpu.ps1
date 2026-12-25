# En que se va la GPU al mover ventanas y cambiarlas de tamano.  Edge pintando las paginas con el procesador y con la GPU.  No instala nada.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"; $dib = "$env:windir\T500Completa.log"; $mira = 'C:\T500Mira'
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Write-Host 'No toques la pantalla: las ventanas se mueven solas (unos 5 minutos).' -ForegroundColor Yellow
Remove-Item "$aqui\foto*.jpg", "$aqui\resultado.zip", $mira -Recurse -Force -ErrorAction SilentlyContinue
Set-Content -Path $sal -Value "Mirar la GPU, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
Di "transparencia: $((Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize').EnableTransparency)"
function Fluidez($antes) { Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -match 'fluidez|sin memoria' } | ForEach-Object { Di "  $_" } }
. "$aqui\edge.ps1"
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null
$script:normal = $true
$gpu = @('--enable-gpu-rasterization')
foreach ($x in @('1. tamano, raton, como siempre', 'raton esquina', @(), $null), @('2. tamano, raton, PAGINA CON LA GPU', 'raton esquina', $gpu, $null), @('3. tamano, dedo, PAGINA CON LA GPU', 'dedo esquina', $gpu, $null), @('4. tamano, dedo, sin video, como siempre', 'dedo esquina', @(), 'v.pause()'), @('5. mover, dedo, PAGINA CON LA GPU', 'dedo', $gpu, $null)) {
    $script:mueve = "/arrastra `"Edge y Venus`" 10 $($x[1])"; $script:otra = $x[3]; $antes = @(Get-Content $dib).Count; $Error.Clear()
    Prueba $x[0] 'vp9.webm' $x[2]
    Fluidez $antes; $Error | Select-Object -First 5 | ForEach-Object { Di "  fallo del guion: $_ $($_.InvocationInfo.PositionMessage -replace '\s+', ' ')" }
}
Remove-Item $perfil, $mira -Recurse -Force -ErrorAction SilentlyContinue
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg", "$aqui\traza-*" -ErrorAction SilentlyContinue | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
