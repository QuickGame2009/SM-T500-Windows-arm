# Mover ventanas y cambiarlas de tamano, con y sin los efectos de transparencia de Windows.  No instala nada; al acabar deja el ajuste como estaba.
$ErrorActionPreference = 'Continue'
$aqui = $PSScriptRoot; $sal = "$aqui\resultado.txt"; $perfil = "$env:TEMP\t500-edge"; $dib = "$env:windir\T500Completa.log"
function Di($t) { Write-Host $t; Add-Content -Path $sal -Value $t -Encoding UTF8 }
Remove-Item "$aqui\foto*.jpg", "$aqui\resultado.zip" -ErrorAction SilentlyContinue
Set-Content -Path $sal -Value "Transparencia, $(Get-Date -Format 'yyyy-MM-dd HH:mm')" -Encoding UTF8
Add-Type -TypeDefinition 'using System; using System.Runtime.InteropServices; public static class Aviso { [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr SendMessageTimeoutW(IntPtr w, uint m, IntPtr a, string b, uint f, uint t, out IntPtr r); public static void Da() { IntPtr r; SendMessageTimeoutW((IntPtr)0xFFFF, 0x1A, IntPtr.Zero, "ImmersiveColorSet", 2, 3000, out r); } }'
$clave = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize'; $era = (Get-ItemProperty $clave).EnableTransparency
function Pon($v) { Set-ItemProperty $clave EnableTransparency $v -Type DWord; [Aviso]::Da(); Start-Sleep 3 }
. "$aqui\edge.ps1"
$edge = "${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe" | Where-Object { Test-Path $_ } | Select-Object -First 1
icacls $aqui /grant '*S-1-15-2-1:(OI)(CI)RX' '*S-1-15-2-2:(OI)(CI)RX' /q | Out-Null
$foto2 = 50
function Vez($que, $titulo, $dedo) {
    Di ''; Di "==== $que"; $antes = @(Get-Content $dib -ErrorAction SilentlyContinue).Count
    $p = Start-Process "$aqui\T500CuboD3D.exe" -ArgumentList "/arrastra `"$titulo`" 12 $dedo" -WorkingDirectory $aqui -PassThru -NoNewWindow -RedirectStandardOutput "$aqui\mueve.txt"
    Start-Sleep 8; Foto $script:foto2; $script:foto2++
    [void]$p.WaitForExit(30000); Start-Sleep 1
    Get-Content "$aqui\mueve.txt" -ErrorAction SilentlyContinue | ForEach-Object { Di "  $_" }
    Get-Content $dib -ErrorAction SilentlyContinue | Select-Object -Skip $antes | Where-Object { $_ -match 'fluidez' } | ForEach-Object { Di "  $_" }
}
try {
    Di "transparencia: $era"
    $n = Start-Process notepad -PassThru; Start-Sleep 3
    Pon 1; Vez 'Bloc de notas, dedo, CON transparencia' 'Bloc de notas' 'dedo'
    Pon 0; Vez 'Bloc de notas, dedo, SIN transparencia' 'Bloc de notas' 'dedo'
    Pon 1; Vez 'Bloc de notas, raton, CON transparencia' 'Bloc de notas' ''
    Get-Process notepad -ErrorAction SilentlyContinue | Where-Object { $_.StartTime -gt (Get-Date).AddSeconds(-120) } | Stop-Process -Force -ErrorAction SilentlyContinue
    if ($edge) {
        $script:normal = $true
        function Con($que, $mueve) {
            $script:mueve = $mueve; $antes = @(Get-Content $dib).Count
            Prueba $que 'vp9.webm' @()
            Get-Content $dib | Select-Object -Skip $antes | Where-Object { $_ -match 'fluidez|sin memoria' } | ForEach-Object { Di "  $_" }
        }
        Con 'Edge con VP9, cambiar de tamano, raton, CON transparencia' '/arrastra "Edge y Venus" 10 raton esquina'
        Con 'Edge con VP9, cambiar de tamano, dedo, CON transparencia' '/arrastra "Edge y Venus" 10 dedo esquina'
        Pon 0
        Con 'Edge con VP9, cambiar de tamano, dedo, SIN transparencia' '/arrastra "Edge y Venus" 10 dedo esquina'
        Con 'Edge con VP9, mover, dedo, SIN transparencia' '/arrastra "Edge y Venus" 10 dedo'
    }
} finally { Pon $(if ($null -eq $era) { 1 } else { $era }) }
Remove-Item $perfil -Recurse -Force -ErrorAction SilentlyContinue
Compress-Archive -Force -DestinationPath "$aqui\resultado.zip" -Path (@($sal) + @(Get-ChildItem "$aqui\foto*.jpg" -ErrorAction SilentlyContinue | ForEach-Object FullName))
Write-Host 'HECHO. Mandame resultado.zip' -ForegroundColor Green
