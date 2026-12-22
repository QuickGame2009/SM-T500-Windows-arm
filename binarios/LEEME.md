# UEFI y drivers para la Galaxy Tab A7 Wi-Fi (SM-T500, gta4lwifi)

Guía de instalación completa: [../docs/TUTORIAL.md](../docs/TUTORIAL.md) (English quick start at the end).
También están en la página de **Releases** del repositorio.

| Fichero | Qué es |
|---|---|
| `Mu-gta4lwifi-SM-T500-2026-12-22.img` | **UEFI actual** (se flashea en la partición `boot`). Mapa de memoria del SM-T500, táctil por SPI con su interrupción, zona térmica de la CPU, ranura microSD, dispositivos ACPI `SMTA0001-6` para que Windows instale solo los drivers, y carga con la tablet apagada (USB-C 3 A). |
| `SM-T500-drivers-2026-12-22.zip` | **Drivers actuales**, todos (ARM64, firma de prueba), con `instalar.cmd`. `preparar-imagen` los usa solo. Qué hace cada uno: [../drivers/README.md](../drivers/README.md). |
| `SM-T500-bluetooth-microsd-2026-12-22.zip` | Para añadir el Bluetooth y la microSD a un Windows **ya instalado**: la UEFI actual, sus tres drivers y el instalador. Sin el firmware del Bluetooth, que se saca de cada tablet. |
| `Mu-gta4lwifi-SM-T500-2026-12-20.img` | UEFI anterior, sin Bluetooth ni microSD. Por si hiciera falta volver a ella. |
| `SM-T500-bluetooth-2026-12-22.zip` | Sustituido por el paquete Bluetooth + microSD. |

SHA256:
- `Mu-gta4lwifi-SM-T500-2026-12-22.img` `433a0088d3d3451049a257ba21bd18e3c71b9a495fa6867a833e287dcb2070b5`
- `SM-T500-drivers-2026-12-22.zip` `c66ee68dd99e0dff274fb9b1576e3af6f39f8237d229321dcbd58c39c5c936f1`
- `SM-T500-bluetooth-microsd-2026-12-22.zip` `6e6b6c3b119fd548c20b4e9537472f348252b8650354ed1f09927768cad06396`
- `Mu-gta4lwifi-SM-T500-2026-12-20.img` `d6a600221c3cfac8101f35bc32a320cdd00799d3cb5c6bae3e3be605e50d8f6a`
- `SM-T500-bluetooth-2026-12-22.zip` `6aff139f0051554e88264b0aeebf6c533eabff8d7360ed60de1c30d52d6139b3`

Flashear desde TWRP (haz antes la copia de seguridad del paso 2 de la guía):

```
adb push Mu-gta4lwifi-SM-T500-2026-12-22.img /tmp/uefi.img
adb shell "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 && sync"
```

Para volver a Android: lo mismo con tu `backup\boot.img`.

Compilarla tú: `.github/workflows/build-uefi.yml` (`lpi=none`). Las imágenes compiladas desde Mu-Silicium sin el
`uefi/overlay/` de este repositorio se cuelgan nada más arrancar bootmgfw: en el `AcpiTables.inf` original de gta4lwifi
el FILE_GUID no es `gEfiAcpiTableStorageGuid` y Windows arranca sin ACPI.
