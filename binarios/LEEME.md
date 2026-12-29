# UEFI y drivers para la Galaxy Tab A7 Wi-Fi (SM-T500, gta4lwifi)

Guía de instalación completa: [../docs/TUTORIAL.md](../docs/TUTORIAL.md) (English quick start at the end).
También están en la página de **Releases** del repositorio.

| Fichero | Qué es |
|---|---|
| `Mu-gta4lwifi-SM-T500-2026-12-22-pantalla.img` | **UEFI actual** (se flashea en la partición `boot`). Mapa de memoria del SM-T500, táctil por SPI con su interrupción, zona térmica de la CPU, ranura microSD, dispositivos ACPI `SMTA0001-7` para que Windows instale solo los drivers, y carga con la tablet apagada (USB-C 3 A). |
| `SM-T500-drivers-2026-12-29.zip` | **Drivers actuales**, todos (ARM64, firma de prueba), con `instalar.cmd`. `preparar-imagen` los usa solo. Qué hace cada uno: [../drivers/README.md](../drivers/README.md). |
| `SM-T500-bluetooth-microsd-2026-12-22.zip` | Para añadir el Bluetooth y la microSD a un Windows **ya instalado**: la UEFI del 22-dic (sin el dispositivo de pantalla), sus tres drivers y el instalador. Sin el firmware del Bluetooth, que se saca de cada tablet. |
| `Mu-gta4lwifi-SM-T500-2026-12-20.img` | UEFI anterior, sin Bluetooth ni microSD. Por si hiciera falta volver a ella. |

SHA256:
- `Mu-gta4lwifi-SM-T500-2026-12-22-pantalla.img` `0333ccffd26d59430d1ad228662934f89c31a10239a909a73c0534cdc77558d3`
- `SM-T500-drivers-2026-12-29.zip` `cf57976a97e026c4b679fd34adccaf7d42fa520c2842a535ba95f6541def84a2`
- `SM-T500-bluetooth-microsd-2026-12-22.zip` `6e6b6c3b119fd548c20b4e9537472f348252b8650354ed1f09927768cad06396`
- `Mu-gta4lwifi-SM-T500-2026-12-20.img` `d6a600221c3cfac8101f35bc32a320cdd00799d3cb5c6bae3e3be605e50d8f6a`

Flashear desde TWRP (haz antes la copia de seguridad del paso 2 de la guía):

```
adb push Mu-gta4lwifi-SM-T500-2026-12-22-pantalla.img /tmp/uefi.img
adb shell "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 && sync"
```

Para volver a Android: lo mismo con tu `backup\boot.img`.

Compilarla tú: `.github/workflows/build-uefi.yml` (`lpi=none`). Las imágenes compiladas desde Mu-Silicium sin el
`uefi/overlay/` de este repositorio se cuelgan nada más arrancar bootmgfw: en el `AcpiTables.inf` original de gta4lwifi
el FILE_GUID no es `gEfiAcpiTableStorageGuid` y Windows arranca sin ACPI.
