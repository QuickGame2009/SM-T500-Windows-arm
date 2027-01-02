# UEFI y drivers para la Galaxy Tab A7 Wi-Fi (SM-T500, gta4lwifi)

Guía de instalación completa: [../docs/TUTORIAL.md](../docs/TUTORIAL.md) (English quick start at the end).
También están en la página de **Releases** del repositorio.

| Fichero | Qué es |
|---|---|
| `Mu-gta4lwifi-SM-T500-2026-12-31.img` | **UEFI de prueba** (pre-release, sin confirmar todavía en la tablet). Como la del 30-dic, y además: no empieza a cargar si a la batería le faltan menos de 3 puntos para su máximo, y ese máximo se enseña como 100 %. |
| `Mu-gta4lwifi-SM-T500-2026-12-30.img` | **UEFI estable**, la de la release v2026.12.31 (se flashea en la partición `boot`; `INSTALADOR.cmd` la pone solo). Dispositivos ACPI para que Windows instale todos los drivers. Carga con la tablet apagada a 5 V, 1,55 A como mucho (sin carga rápida de 9 V: esa solo con Windows encendido), y protecciones por temperatura y tensión. En esa pantalla salen además datos de diagnóstico. Con Windows ya instalado, se pone con `PONER-UEFI.cmd`, sin reinstalar. |
| `Mu-gta4lwifi-SM-T500-2026-12-29d.img` | UEFI anterior: carga con la tablet apagada sin reinicios, hasta 2 A a 5 V. |
| `Mu-gta4lwifi-SM-T500-2026-12-29.img` | UEFI anterior, la de la instalación limpia del 29-dic: como la del 22-dic, con dispositivos ACPI también para el sonido, el Wi-Fi, la gráfica y el vídeo (`SMTA0008-11`, `T5000610`), y carga con la tablet apagada limitada a 2 A a 5 V. |
| `Mu-gta4lwifi-SM-T500-2026-12-22-pantalla.img` | UEFI más antigua. Mapa de memoria del SM-T500, táctil por SPI con su interrupción, zona térmica de la CPU, ranura microSD, dispositivos ACPI `SMTA0001-7` para que Windows instale solo los drivers, y carga con la tablet apagada (USB-C 3 A). |
| `SM-T500-wifi-2027-01-02.zip` | **Solo el driver del Wi-Fi** (pre-release), para quien ya tenga la v2026.12.31 o posterior: zona con cobertura inalámbrica y Wi-Fi Direct. Se abre `INSTALAR.cmd` en la tablet. |
| `SM-T500-drivers-2027-01-01.zip` | **Drivers de prueba** (pre-release). Como los del 30-dic, con el micrófono y la misma forma de cargar que la UEFI de prueba, y con DirectX 11 (nivel 11_0) para todos los programas menos los de Windows (`apps\DIRECTX11-QUITAR-A-UN-PROGRAMA.cmd` se lo quita a uno). Arreglado: los programas de 32 bits no usaban la GPU. `apps\arreglar-protecciones.cmd` vuelve a activar lo que se apague tras un encendido cortado. |
| `SM-T500-drivers-2026-12-30.zip` | **Drivers estables**, los de la release v2026.12.31, todos (ARM64, firma de prueba), con `instalar.cmd`. Incluye Direct3D y OpenGL de [Mesa](https://docs.mesa3d.org/license.html) (licencia MIT) adaptados; código en `drivers/mesa-t500`. `preparar-imagen` los usa solo. Qué hace cada uno: [../drivers/README.md](../drivers/README.md). |
| `SM-T500-bluetooth-microsd-2026-12-22.zip` | Para añadir el Bluetooth y la microSD a un Windows **ya instalado**: la UEFI del 22-dic (sin el dispositivo de pantalla), sus tres drivers y el instalador. Sin el firmware del Bluetooth, que se saca de cada tablet. |
| `Mu-gta4lwifi-SM-T500-2026-12-20.img` | UEFI anterior, sin Bluetooth ni microSD. Por si hiciera falta volver a ella. |

SHA256:
- `Mu-gta4lwifi-SM-T500-2026-12-31.img` `0fcf6f2b93515870f8a227818bcd34bfd18398aea98c77a314878a8ba68a954a`
- `Mu-gta4lwifi-SM-T500-2026-12-30.img` `eb3f749bfd5c13ccf5b49fc09952520f66a95a8b4f83176c7e894d00ea5b8f14`
- `Mu-gta4lwifi-SM-T500-2026-12-29d.img` `df2b4fc8955fd5dd686ff6245a1c4e82d99101749a12446724b71c193b80605f`
- `Mu-gta4lwifi-SM-T500-2026-12-29.img` `612ae0d8853efbef53910c7a3682abb82f540c7bc36f5ac8d4714f64e466fdd4`
- `Mu-gta4lwifi-SM-T500-2026-12-22-pantalla.img` `0333ccffd26d59430d1ad228662934f89c31a10239a909a73c0534cdc77558d3`
- `SM-T500-wifi-2027-01-02.zip` `e274d42166cdea37de080231f90cb0645b29d877aa620a877c055d74e4f3a997`
- `SM-T500-drivers-2027-01-01.zip` `fb0f327c1e17ed1e2aa996221e5fb802b8ccb6a3680f804d2d9b15b144eebe1b`
- `SM-T500-drivers-2026-12-30.zip` `16652c46a1036476bd27a046b43cb3905f308f766d0d63f0b6f49aef0c1d953e`
- `SM-T500-bluetooth-microsd-2026-12-22.zip` `6e6b6c3b119fd548c20b4e9537472f348252b8650354ed1f09927768cad06396`
- `Mu-gta4lwifi-SM-T500-2026-12-20.img` `d6a600221c3cfac8101f35bc32a320cdd00799d3cb5c6bae3e3be605e50d8f6a`

Flashear desde TWRP (haz antes la copia de seguridad del paso 2 de la guía):

```
adb push Mu-gta4lwifi-SM-T500-2026-12-30.img /tmp/uefi.img
adb shell "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 && sync"
```

Para volver a Android: lo mismo con tu `backup\boot.img`.

Compilarla tú: `.github/workflows/build-uefi.yml` (`lpi=none`). Las imágenes compiladas desde Mu-Silicium sin el
`uefi/overlay/` de este repositorio se cuelgan nada más arrancar bootmgfw: en el `AcpiTables.inf` original de gta4lwifi
el FILE_GUID no es `gEfiAcpiTableStorageGuid` y Windows arranca sin ACPI.
