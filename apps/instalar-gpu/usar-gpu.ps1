# usar-gpu.ps1 programa.exe : pone o quita, en la carpeta del programa, el OpenGL de la GPU que le toca (ARM64, x64 o 32 bits)
param([string]$exe)
function Fin($t) { Write-Host $t; Read-Host 'Pulsa Intro para cerrar' | Out-Null; exit }
$aqui = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { Fin "No encuentro $exe" }
$dir = Split-Path -Parent $exe
$f = [IO.File]::OpenRead($exe); $r = New-Object IO.BinaryReader($f)
try {
    if ($r.ReadUInt16() -ne 0x5A4D) { Fin 'Eso no es un programa .exe' }
    $f.Position = 0x3C; $f.Position = $r.ReadInt32() + 4; $m = $r.ReadUInt16()
} finally { $f.Close() }
$arq = switch ($m) { 0xAA64 { 'arm64' } 0x8664 { 'x64' } 0x014C { 'x86' } default { $null } }
if (-not $arq) { Fin ('No se que tipo de programa es ({0:X4}).' -f $m) }
$dlls = 'opengl32.dll', 'libgallium_wgl.dll'
if (Test-Path -LiteralPath "$dir\libgallium_wgl.dll") {
    foreach ($d in $dlls) { Remove-Item -LiteralPath "$dir\$d" -Force }
    if (Test-Path -LiteralPath "$dir\opengl32.dll.original") { Move-Item -LiteralPath "$dir\opengl32.dll.original" "$dir\opengl32.dll" }
    Fin "QUITADO: $(Split-Path -Leaf $exe) vuelve a usar el OpenGL de antes."
}
if (Test-Path -LiteralPath "$dir\opengl32.dll") { Move-Item -LiteralPath "$dir\opengl32.dll" "$dir\opengl32.dll.original" }
foreach ($d in $dlls) { Copy-Item -LiteralPath "$aqui\$arq\$d" -Destination "$dir\$d" }
Fin "PUESTO: $(Split-Path -Leaf $exe) ($arq) usara la GPU si es de OpenGL.  Arrastralo otra vez para quitarlo."
