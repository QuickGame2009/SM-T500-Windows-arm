# montar-tablet.ps1 - con la tablet en modo disco (TWRP + 3-massstorage.cmd), pone letra a las particiones de
# Windows (80, "userdata") y ESP (76, "cache") para trabajar desde el PC.  Con -Formatear, ademas las formatea
# (la primera vez: BORRA los datos de Android y la cache).
#
# Por que hace falta: Windows no monta particiones con tipos de Samsung, y la GPT de la tablet tiene GUID repetidos.
# El script cambia el tipo de esas dos particiones a "datos basicos" y corrige los GUID repetidos en la tabla.
# (Es lo mismo que hacia 17-patch-partmgr en cada sesion; la tabla principal del eMMC no conserva los cambios al
# reiniciar, y TWRP sigue funcionando igual.)
#
# Uso (PowerShell como administrador, o 5-montar.cmd):
#   .\montar-tablet.ps1               pone letras
#   .\montar-tablet.ps1 -Formatear    formatea ESP (FAT32) y Windows (NTFS) y pone letras
#     (con -Si no pregunta, y con -Letras fichero apunta ahi las letras: lo usa INSTALADOR.cmd)
#   .\montar-tablet.ps1 -Cerrar       al terminar: devuelve a la 76 el tipo ESP (c12a7328-...), el de una particion de
#                                     sistema UEFI.  El PC le quita la letra.  No hace falta para arrancar (el BCD usa
#                                     Control\Syspart), es para dejar la tabla como estaba con diskpart "set id".
#   .\montar-tablet.ps1 -Reparar      con el disco ya sin conexion: solo deja bien la cabecera (ver GptTool.Tabla)
param([int]$Esp = 76, [int]$Win = 80, [switch]$Formatear, [switch]$Cerrar, [switch]$Reparar, [switch]$Si, [string]$Letras = '')
$ErrorActionPreference = 'Stop'
$id = [Security.Principal.WindowsIdentity]::GetCurrent()
if (-not (New-Object Security.Principal.WindowsPrincipal($id)).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) { throw 'Ejecuta como administrador.' }
$disk = Get-Disk | Where-Object FriendlyName -like '*Linux File-Stor*' | Select-Object -First 1
if (-not $disk) { throw 'No encuentro el disco de la tablet. Pon la tablet en modo disco con 3-massstorage.cmd.' }
$d = $disk.Number; $ss = [int]$disk.LogicalSectorSize; $raw = "\\.\PhysicalDrive$d"
Write-Host ("Disco de la tablet: {0} ({1:N1} GB)" -f $d, ($disk.Size / 1GB))
if ($disk.Size -lt 50GB -or $disk.Size -gt 70GB) { throw 'El disco no mide unos 60 GB; no parece la tablet.' }

Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Text;
using System.Collections.Generic;
public static class GptTool {
    static uint[] T;
    static uint Crc(byte[] b, int off, int len) {
        if (T == null) { T = new uint[256]; for (uint i = 0; i < 256; i++) { uint c = i; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? (0xEDB88320u ^ (c >> 1)) : (c >> 1); T[i] = c; } }
        uint r = 0xFFFFFFFFu; for (int i = 0; i < len; i++) r = T[(r ^ b[off + i]) & 0xFF] ^ (r >> 8); return ~r;
    }
    static byte[] Rd(FileStream fs, long lba, int ss, int len) { byte[] b = new byte[len]; fs.Seek(lba * ss, SeekOrigin.Begin); int got = 0; while (got < len) { int n = fs.Read(b, got, len - got); if (n <= 0) break; got += n; } return b; }
    static void Wr(FileStream fs, long lba, int ss, byte[] b) { fs.Seek(lba * ss, SeekOrigin.Begin); fs.Write(b, 0, b.Length); fs.Flush(true); }
    static bool IsZero(byte[] b, int off, int len) { for (int i = 0; i < len; i++) if (b[off + i] != 0) return false; return true; }
    static bool Eq(byte[] a, int ao, byte[] b, int bo, int len) { for (int i = 0; i < len; i++) if (a[ao + i] != b[bo + i]) return false; return true; }
    static string G(byte[] b, int off) { byte[] g = new byte[16]; Array.Copy(b, off, g, 0, 16); return new Guid(g).ToString(); }
    static List<int> Dups(byte[] ea, int n, int es, byte[] dg) {
        List<int> d = new List<int>(); HashSet<string> seen = new HashSet<string>();
        for (int i = 0; i < n; i++) {
            int o = i * es; if (IsZero(ea, o, 16)) continue;
            string u = G(ea, o + 16);
            if (IsZero(ea, o + 16, 16) || Eq(ea, o + 16, dg, 0, 16) || seen.Contains(u)) d.Add(i);
            seen.Add(u);
        }
        return d;
    }
    // Desde Windows 11 24H2, el PC cambia la cabecera al poner el disco sin conexion o en linea: dice que la tabla esta en el sector 13, pero sigue
    // en el 2 (la tabla de Samsung tiene 84 entradas y no 128).  Los datos no se pierden; si la suma no cuadra ahi, se mira en el 2.  (30-dic)
    static byte[] Tabla(FileStream fs, byte[] h, int ss, out bool mal) {
        long ent = BitConverter.ToInt64(h, 72); int n = BitConverter.ToInt32(h, 80), es = BitConverter.ToInt32(h, 84); uint c = BitConverter.ToUInt32(h, 88);
        if (es < 128 || es > 4096 || n < 1 || n > 1024) throw new Exception("cabecera GPT rara: " + n + " entradas de " + es);
        int asec = (n * es + ss - 1) / ss; mal = false;
        byte[] ea = Rd(fs, ent, ss, asec * ss); if (Crc(ea, 0, n * es) == c) return ea;
        ea = Rd(fs, 2, ss, asec * ss); if (Crc(ea, 0, n * es) != c) throw new Exception("la tabla de particiones no cuadra con su suma: no se toca");
        mal = true; return ea;
    }
    static void SetCrcs(byte[] h, int hs, uint ecrc) {
        BitConverter.GetBytes(ecrc).CopyTo(h, 88); BitConverter.GetBytes((uint)0).CopyTo(h, 16);
        BitConverter.GetBytes(Crc(h, 0, hs)).CopyTo(h, 16);
    }
    public static string Summary(string path, int ss) {
        try {
            using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite, 1)) {
                byte[] h = Rd(fs, 1, ss, ss);
                if (Encoding.ASCII.GetString(h, 0, 8) != "EFI PART") return "sin cabecera GPT";
                long ent = BitConverter.ToInt64(h, 72); int n = BitConverter.ToInt32(h, 80), es = BitConverter.ToInt32(h, 84);
                bool mal; byte[] ea = Tabla(fs, h, ss, out mal); byte[] dg = new byte[16]; Array.Copy(h, 56, dg, 0, 16);
                int used = 0; for (int i = 0; i < n; i++) if (!IsZero(ea, i * es, 16)) used++;
                return string.Format("tabla en LBA {0}, entradas={1}, en uso={2}, repetidos={3}", mal ? "2 (la cabecera dice " + ent + ")" : ent.ToString(), n, used, Dups(ea, n, es, dg).Count);
            }
        } catch (Exception ex) { return "ERROR: " + ex.Message; }
    }
    // Cambia el GUID de TIPO de las particiones indicadas (1..n) y corrige GUID unicos repetidos; recalcula CRC (principal y copia).
    public static string SetTypes(string path, int ss, int[] parts, byte[] typeGuid) {
        StringBuilder sb = new StringBuilder();
        try {
            using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.ReadWrite, FileShare.ReadWrite, 1)) {
                byte[] h = Rd(fs, 1, ss, ss);
                if (Encoding.ASCII.GetString(h, 0, 8) != "EFI PART") return "ERROR: sin cabecera GPT";
                int hs = BitConverter.ToInt32(h, 12); long alt = BitConverter.ToInt64(h, 32); long ent = BitConverter.ToInt64(h, 72);
                int n = BitConverter.ToInt32(h, 80), es = BitConverter.ToInt32(h, 84); int asec = (n * es + ss - 1) / ss;
                bool mal; byte[] ea = Tabla(fs, h, ss, out mal);
                byte[] dg = new byte[16]; Array.Copy(h, 56, dg, 0, 16);
                foreach (int p in parts) {
                    int o = (p - 1) * es;
                    if (p < 1 || p > n || IsZero(ea, o, 16)) { sb.AppendLine("ERROR: la particion " + p + " no existe"); return sb.ToString(); }
                    sb.AppendLine("Particion " + p + ": tipo " + G(ea, o) + " -> " + new Guid(typeGuid));
                    Array.Copy(typeGuid, 0, ea, o, 16);
                }
                List<int> dl = Dups(ea, n, es, dg);
                foreach (int i in dl) Array.Copy(Guid.NewGuid().ToByteArray(), 0, ea, i * es + 16, 16);
                sb.AppendLine("GUID unicos corregidos: " + dl.Count);
                // Si no cambia nada no se escribe (y no hace falta leer la copia del final del disco)
                if (!mal && Crc(ea, 0, n * es) == BitConverter.ToUInt32(h, 88)) { sb.AppendLine("La tabla ya estaba bien: no se modifica"); return sb.ToString(); }
                byte[] bh = Rd(fs, alt, ss, ss); long bent = BitConverter.ToInt64(bh, 72);
                if (Encoding.ASCII.GetString(bh, 0, 8) != "EFI PART") return "ERROR: sin copia de la cabecera GPT al final del disco";
                if (mal) {      // como la de fabrica: tabla en el sector 2, su copia 32 sectores antes del final
                    ent = 2; bent = alt - 32; BitConverter.GetBytes(ent).CopyTo(h, 72); BitConverter.GetBytes(bent).CopyTo(bh, 72);
                    BitConverter.GetBytes(bent - 1).CopyTo(h, 48); BitConverter.GetBytes(bent - 1).CopyTo(bh, 48);
                    sb.AppendLine("Cabecera corregida: la tabla esta en el sector 2");
                }
                uint ec = Crc(ea, 0, n * es); SetCrcs(h, hs, ec); SetCrcs(bh, hs, ec);
                Wr(fs, ent, ss, ea); Wr(fs, bent, ss, ea); Wr(fs, alt, ss, bh); Wr(fs, 1, ss, h);
            }
        } catch (Exception ex) { sb.AppendLine("ERROR: " + ex.Message); }
        return sb.ToString();
    }
}
'@

function Repara { $r = [GptTool]::SetTypes($raw, $ss, @(), (New-Object byte[] 16)); if ($r -match 'ERROR|Cabecera') { Write-Host $r.Trim() } }
if ($Reparar) { Repara; exit 0 }
if ($Cerrar) {
    Get-Partition -DiskNumber $d -PartitionNumber $Esp -EA 0 | ? DriveLetter | % { Remove-PartitionAccessPath -DiskNumber $d -PartitionNumber $Esp -AccessPath ($_.DriveLetter + ':\') -EA 0 }
    Set-Disk -Number $d -IsOffline $true -ErrorAction SilentlyContinue
    $r = [GptTool]::SetTypes($raw, $ss, @($Esp), ([Guid]'c12a7328-f81f-11d2-ba4b-00a0c93ec93b').ToByteArray())
    Write-Host $r
    if ($r -match 'ERROR') { throw 'No se pudo editar la tabla' }
    Set-Disk -Number $d -IsOffline $false
    Update-Disk -Number $d
    Repara
    Write-Host "Particion $Esp con tipo ESP.  Ya puedes reiniciar la tablet." -ForegroundColor Green
    exit 0
}
Set-Disk -Number $d -IsOffline $true -ErrorAction SilentlyContinue
Write-Host ('Antes:   ' + [GptTool]::Summary($raw, $ss))
$t = [Guid]'ebd0a0a2-b9e5-4433-87c0-68b6b72699c7'
$r = [GptTool]::SetTypes($raw, $ss, @($Esp, $Win), $t.ToByteArray())
Write-Host $r
if ($r -match 'ERROR') { Set-Disk -Number $d -IsOffline $false; throw 'No se pudo editar la tabla' }
Set-Disk -Number $d -IsOffline $false
Update-Disk -Number $d
Start-Sleep 2
Write-Host ('Despues: ' + [GptTool]::Summary($raw, $ss))

$pe = Get-Partition -DiskNumber $d -PartitionNumber $Esp
$pw = Get-Partition -DiskNumber $d -PartitionNumber $Win
if ($pe.Size -gt 1GB -or $pw.Size -lt 30GB) { throw ("Tamanos inesperados: ESP {0:N0} MB, Windows {1:N0} MB" -f ($pe.Size/1MB), ($pw.Size/1MB)) }

# A veces el PC ve la particion pero tarda en crear su volumen, y Format-Volume falla con "MSFT_Volume ... no encontro objetos" (29-dic):
# se espera, y si no aparece se quita y se vuelve a poner el disco.
function Formatea([int]$N, [string]$Sistema, [string]$Nombre) {
    for ($i = 1; ; $i++) {
        try {
            $v = $null; for ($j = 0; $j -lt 10 -and -not $v; $j++) { $v = Get-Partition -DiskNumber $d -PartitionNumber $N | Get-Volume -ErrorAction SilentlyContinue; if (-not $v) { Start-Sleep 1 } }
            if (-not $v) { throw "el PC no ha creado el volumen de la particion $N" }
            $f = Get-Partition -DiskNumber $d -PartitionNumber $N | Format-Volume -FileSystem $Sistema -NewFileSystemLabel $Nombre -Confirm:$false -Force
            if (-not $f) { throw "la particion $N no se ha formateado" }
            return
        } catch {
            if ($i -ge 5) { throw "No se ha podido formatear la particion $N`: $($_.Exception.Message)" }
            Write-Host "  particion $N, intento $i`: $($_.Exception.Message)  Se repite." -ForegroundColor Yellow
            Set-Disk -Number $d -IsOffline $true -ErrorAction SilentlyContinue; Start-Sleep 3
            Set-Disk -Number $d -IsOffline $false -ErrorAction SilentlyContinue; Update-Disk -Number $d -ErrorAction SilentlyContinue; Start-Sleep 3
        }
    }
}
if ($Formatear) {
    Write-Host ''
    Write-Host ("Se van a BORRAR la particion {0} ({1:N0} MB, ESP) y la {2} ({3:N1} GB, Windows) de la TABLET." -f $Esp, ($pe.Size/1MB), $Win, ($pw.Size/1GB)) -ForegroundColor Yellow
    if (-not $Si -and (Read-Host 'Escribe BORRAR para continuar') -ne 'BORRAR') { Write-Host 'Cancelado.'; exit 1 }
    Formatea $Esp 'FAT32' 'ESP'
    Formatea $Win 'NTFS' 'Windows'
    Write-Host 'Formateadas.'
}
foreach ($p in $pe, $pw) {
    $p = Get-Partition -DiskNumber $d -PartitionNumber $p.PartitionNumber
    if (-not $p.DriveLetter) { $p | Add-PartitionAccessPath -AssignDriveLetter; Start-Sleep 1 }
}
$le = (Get-Partition -DiskNumber $d -PartitionNumber $Esp).DriveLetter
$lw = (Get-Partition -DiskNumber $d -PartitionNumber $Win).DriveLetter
# Particion de sistema para el BCD (19-dic): sin HKLM\SYSTEM\...\Control\Syspart\SystemPartition el nucleo no
# encuentra la ESP (particion 76) y bcdedit, specialize y WinRE fallan con 0xC0000452.  Se pone si falta.
$hive = "${lw}:\Windows\System32\config\SYSTEM"
if ($lw -and (Test-Path $hive)) {
    & reg.exe load HKLM\T500M $hive | Out-Null
    if ($LASTEXITCODE -eq 0) {
        $k = 'HKLM\T500M\ControlSet001\Control\Syspart'
        $v = (& reg.exe query $k /v SystemPartition 2>$null) -join ' '
        if ($v -notmatch 'HarddiskVolume76') {
            & reg.exe add $k /v SystemPartition /t REG_SZ /d '\Device\HarddiskVolume76' /f | Out-Null
            Write-Host 'BCD: puesto Control\Syspart\SystemPartition = \Device\HarddiskVolume76'
        } else { Write-Host 'BCD: Control\Syspart ya estaba puesto' }
        [gc]::Collect(); Start-Sleep 1
        & reg.exe unload HKLM\T500M | Out-Null
    } else { Write-Host 'No se pudo abrir el registro de Windows (comprueba Control\Syspart a mano)' -ForegroundColor Yellow }
}

Repara
if ($Letras) { Set-Content $Letras "$lw $le" -Encoding ASCII }       # para INSTALADOR.cmd
Write-Host ''
Write-Host "ESP = ${le}:    Windows = ${lw}:" -ForegroundColor Green
Write-Host "Para instalar:  windows\apply-windows.cmd imagen\install.wim $lw $le"
Write-Host 'Al terminar, expulsa los dos volumenes (o reinicia la tablet) antes de desconectar.'
