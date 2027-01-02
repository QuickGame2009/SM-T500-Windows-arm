# instalador.ps1 - ventana sencilla para poner Windows en la SM-T500.  La abre INSTALADOR.cmd.  El trabajo lo hace instalador-tareas.ps1.
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
[Windows.Forms.Application]::EnableVisualStyles()
$kit = Split-Path -Parent $PSScriptRoot; $tareas = Join-Path $PSScriptRoot 'instalador-tareas.ps1'; $script:reg = ''; $estado = Join-Path $env:TEMP 't500-estado.txt'
$script:pr = $null; $script:leido = 0; $script:ojo = $null; $script:lista = $false; $script:que = ''; $script:tam = 0

$f = New-Object Windows.Forms.Form
$f.Text = 'Windows en la Galaxy Tab A7 (SM-T500)'; $f.ClientSize = New-Object Drawing.Size 760, 600; $f.StartPosition = 'CenterScreen'; $f.FormBorderStyle = 'FixedSingle'; $f.MaximizeBox = $false
$f.Font = New-Object Drawing.Font 'Segoe UI', 10
function Pon($Tipo, $X, $Y, $An, $Al, $Texto) { $c = New-Object "Windows.Forms.$Tipo"; $c.SetBounds($X, $Y, $An, $Al); if ($Texto) { $c.Text = $Texto }; $f.Controls.Add($c); return $c }
$tab = Pon Label 16 14 728 24 'Buscando la tablet...'; $tab.Font = New-Object Drawing.Font 'Segoe UI', 10, ([Drawing.FontStyle]::Bold)
[void](Pon Label 16 52 728 22 'ISO de Windows 11 (22631.7714 ARM64):')
$iso = Pon TextBox 16 76 610 26 ''; $bIso = Pon Button 634 75 110 28 'Elegir...'
$usa = Pon CheckBox 16 108 728 24 'Usar la imagen que ya esta preparada (no hace falta la ISO)'
$cop = Pon CheckBox 16 142 252 24 'Copia de seguridad de la tablet en:'; $cop.Checked = $true
$dir = Pon TextBox 270 141 356 26 (Join-Path $kit 'backup'); $bDir = Pon Button 634 140 110 28 'Elegir...'
$net = Pon CheckBox 16 174 728 24 'No exigir Internet en el asistente de Windows (recomendado)'; $net.Checked = $true
$b1 = Pon Button 16 210 360 44 '1. Preparar  (no borra nada)'; $b2 = Pon Button 384 210 360 44 '2. Instalar Windows  (BORRA la tablet)'
$pa = Pon Label 16 264 728 22 ''; $bar = Pon ProgressBar 16 288 728 18 ''
$txt = Pon RichTextBox 16 314 728 270 ''; $txt.ReadOnly = $true; $txt.BackColor = [Drawing.Color]::White; $txt.Font = New-Object Drawing.Font 'Consolas', 9; $txt.HideSelection = $false

$wim = Join-Path $kit 'imagen\install.wim'
$uefi = Get-ChildItem (Join-Path $kit 'binarios') -Filter 'Mu-gta4lwifi-SM-T500-*.img' -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -Last 1
function Botones {
  $o = $null -ne $script:pr; $hay = Test-Path $wim
  $usa.Enabled = $hay -and -not $o; if (-not $hay) { $usa.Checked = $false }
  $iso.Enabled = $bIso.Enabled = -not $o -and -not $usa.Checked; $cop.Enabled = $net.Enabled = -not $o; $dir.Enabled = $bDir.Enabled = -not $o -and $cop.Checked
  $b1.Enabled = -not $o -and $script:lista -and ($usa.Checked -or $iso.Text.Trim()); $b2.Enabled = -not $o -and $script:lista -and $hay -and $uefi
}
function Comillas($s) { return '"' + ($s -replace '"', '') + '"' }
function Lanza($Que, $Args1) {
  $script:que = $Que; $script:leido = 0; $txt.Clear(); $bar.Value = 0; $pa.Text = ''
  $script:reg = Join-Path $kit ('instalador-{0}-{1:HHmmss}.log' -f $Que, (Get-Date))
  # con cmd delante, para que tambien se guarde lo que escriben dism y los demas programas
  $o = "/d /c `"chcp 65001 >nul & powershell -NoProfile -ExecutionPolicy Bypass -File $(Comillas $tareas) $Args1 > $(Comillas $script:reg) 2>&1`""
  $script:pr = Start-Process cmd.exe -ArgumentList $o -WindowStyle Hidden -PassThru -WorkingDirectory $kit; $null = $script:pr.Handle
  Botones
}
function Lee {
  if (-not $script:reg -or -not (Test-Path $script:reg)) { return }
  try { $s = New-Object IO.FileStream $script:reg, 'Open', 'Read', 'ReadWrite' } catch { return }
  try {
    if ($s.Length -le $script:leido) { return }
    [void]$s.Seek($script:leido, 'Begin'); $b = New-Object byte[] ($s.Length - $script:leido); $n = $s.Read($b, 0, $b.Length)
    $k = [Math]::Max([Array]::LastIndexOf($b, [byte]10, $n - 1), [Array]::LastIndexOf($b, [byte]13, $n - 1)); if ($k -lt 0) { return }       # solo lineas enteras
    $script:leido += $k + 1; $t = [Text.Encoding]::UTF8.GetString($b, 0, $k + 1)
  } finally { $s.Dispose() }
  foreach ($l in $t.Replace([string][char]0xFEFF, '') -split "[`r`n]+") {
    if (-not $l.Trim()) { continue }
    if ($l -match '^\s*\[[=\s]*(\d+)[.,]\d%') { $pa.Text = ($pa.Text -replace '   \d+ %$', '') + "   $($Matches[1]) %"; continue }       # avance de dism
    if ($l -match '^@@(\d+) (.*)') { $bar.Value = [Math]::Min(100, [int]$Matches[1]); $pa.Text = $Matches[2]; $l = "== $($Matches[2])" }
    $txt.SelectionStart = $txt.TextLength; $txt.SelectionColor = if ($l -match 'ERROR') { [Drawing.Color]::Firebrick } elseif ($l -like '==*') { [Drawing.Color]::MidnightBlue } else { [Drawing.Color]::Black }
    $txt.AppendText("$l`n")
  }
  $txt.ScrollToCaret()
}
# mirar la tablet cada pocos segundos, sin parar la ventana
function Mira {
  if ($script:pr) { return }
  if ($script:ojo) {
    if (-not $script:ojo.HasExited) { return }
    $l = Get-Content $estado -Encoding UTF8 -TotalCount 1 -ErrorAction SilentlyContinue; $script:ojo.Dispose(); $script:ojo = $null
    $c = "$l" -split '\|'; $script:lista = $c[0] -eq 'SI'
    $tab.Text = if ($c.Count -gt 1) { $c[1] } else { 'No puedo mirar la tablet: falta la carpeta platform-tools (adb)?' }; $tab.ForeColor = if ($script:lista) { [Drawing.Color]::DarkGreen } else { [Drawing.Color]::Firebrick }
    Botones; $script:luego = (Get-Date).AddSeconds(4); return
  }
  if ($script:luego -and (Get-Date) -lt $script:luego) { return }
  Remove-Item $estado -Force -ErrorAction SilentlyContinue
  $script:ojo = Start-Process powershell.exe "-NoProfile -ExecutionPolicy Bypass -File $(Comillas $tareas) -Tarea mirar -Estado $(Comillas $estado)" -WindowStyle Hidden -PassThru
}
$t = New-Object Windows.Forms.Timer; $t.Interval = 500
$t.Add_Tick({
  Lee
  if ($script:pr -and $script:pr.HasExited) {
    Start-Sleep -Milliseconds 200; Lee; $c = $script:pr.ExitCode; $script:pr = $null; $script:luego = $null
    if ($c) { $pa.Text = 'Ha fallado.  Mira el texto en rojo; el registro esta en la carpeta del kit.'; [void][Windows.Forms.MessageBox]::Show($f, "Ha fallado.  El motivo esta en rojo al final del texto.`n`nEl registro completo: $(Split-Path -Leaf $script:reg)", 'SM-T500', 'OK', 'Error') }
    elseif ($script:que -eq 'instalar') { $script:lista = $false; [void][Windows.Forms.MessageBox]::Show($f, "Windows esta copiado.`n`nEn la tablet: Reiniciar, Sistema (o manten pulsado Encendido y vuelve a encenderla).`n`nEl primer arranque tarda unos 15 minutos.  No la apagues.", 'SM-T500', 'OK', 'Information') }
    else { $usa.Checked = Test-Path $wim }
    Botones
  }
  Mira
})
$bIso.Add_Click({ $d = New-Object Windows.Forms.OpenFileDialog; $d.Filter = 'Windows (*.iso, install.wim)|*.iso;*.wim|Todos|*.*'; if ($d.ShowDialog($f) -eq 'OK') { $iso.Text = $d.FileName; Botones } })
$bDir.Add_Click({ $d = New-Object Windows.Forms.FolderBrowserDialog; $d.Description = 'Donde guardar la copia de seguridad'; if ($d.ShowDialog($f) -eq 'OK') { $dir.Text = $d.SelectedPath } })
$iso.Add_TextChanged({ Botones }); $usa.Add_CheckedChanged({ Botones }); $cop.Add_CheckedChanged({ Botones })
$b1.Add_Click({
  $a = '-Tarea preparar'
  if (-not $usa.Checked) { if (-not (Test-Path -LiteralPath $iso.Text.Trim())) { [void][Windows.Forms.MessageBox]::Show($f, 'No encuentro ese archivo.', 'SM-T500'); return }; $a += " -Origen $(Comillas $iso.Text.Trim())" }
  if ($cop.Checked) {
    if (Test-Path (Join-Path $dir.Text 'efs.img')) { if ([Windows.Forms.MessageBox]::Show($f, "En esa carpeta ya hay una copia.  Si sigues, se sustituye por la de ahora.`n`nSi la otra es de antes de tocar la tablet, elige otra carpeta.", 'SM-T500', 'OKCancel', 'Warning') -ne 'OK') { return } }
    $a += " -Copia $(Comillas $dir.Text.TrimEnd('\'))"
  }
  if (-not $net.Checked) { $a += ' -ExigeInternet' }
  Lanza 'preparar' $a
})
$b2.Add_Click({
  $g = New-Object Windows.Forms.Form; $g.Text = 'Se va a borrar la tablet'; $g.ClientSize = New-Object Drawing.Size 470, 190; $g.StartPosition = 'CenterParent'; $g.FormBorderStyle = 'FixedDialog'; $g.MaximizeBox = $g.MinimizeBox = $false; $g.Font = $f.Font
  $l = New-Object Windows.Forms.Label; $l.SetBounds(16, 14, 440, 90); $l.Text = "Se borra TODO lo que haya en la tablet: Android o el Windows actual, con sus programas y archivos.`n`nEscribe BORRAR para seguir:"; $g.Controls.Add($l)
  $e = New-Object Windows.Forms.TextBox; $e.SetBounds(16, 106, 440, 26); $g.Controls.Add($e)
  $k = New-Object Windows.Forms.Button; $k.SetBounds(256, 146, 96, 30); $k.Text = 'Borrar'; $k.Enabled = $false; $k.DialogResult = 'OK'; $g.Controls.Add($k)
  $n = New-Object Windows.Forms.Button; $n.SetBounds(360, 146, 96, 30); $n.Text = 'Cancelar'; $n.DialogResult = 'Cancel'; $g.Controls.Add($n); $g.CancelButton = $n
  $e.Add_TextChanged({ $k.Enabled = $e.Text -ceq 'BORRAR' }.GetNewClosure())
  if ($g.ShowDialog($f) -ne 'OK' -or $e.Text -cne 'BORRAR') { return }
  Lanza 'instalar' "-Tarea instalar -Confirmado BORRAR -Uefi $(Comillas $uefi.FullName)"
})
$f.Add_FormClosing({ if ($script:pr) { [void][Windows.Forms.MessageBox]::Show($f, 'Todavia esta trabajando.  Espera a que acabe.', 'SM-T500'); $_.Cancel = $true } })
$usa.Checked = Test-Path $wim
if (Test-Path (Join-Path $kit 'origen.txt')) { $o = (Get-Content (Join-Path $kit 'origen.txt') -TotalCount 1).Trim(); if (Test-Path -LiteralPath $o) { $iso.Text = $o } }
if (-not $uefi) { $pa.Text = 'Falta la UEFI en la carpeta binarios.' }
Botones; $t.Start(); [void]$f.ShowDialog(); $t.Stop()
