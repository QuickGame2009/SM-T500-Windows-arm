# Instalar Windows 11 ARM64 en el Galaxy Tab A7 Wi-Fi (SM-T500) desde cero

Guía completa, desde una tablet con Android de fábrica hasta el escritorio de Windows.
Está probada en una tablet SM-T500 con bootloader `T500XXS8CXG1` y Windows 11 Pro **22631.7714** ARM64.

> **Antes de empezar**
> - Se **borra Android** y todos los datos de la tablet. Para volver a Android hay que flashear el firmware oficial con Odin.
> - Desbloquear el bootloader activa Knox para siempre y puede anular la garantía.
> - Es un proyecto experimental: lo haces bajo tu responsabilidad.
> - **Qué funciona:** pantalla táctil, gráfica con aceleración, Wi-Fi, Bluetooth, sonido por los altavoces, giro y brillo automáticos, vídeo por hardware, USB, batería y carga (también apagada), botones, ranura microSD, suspensión y recuperación de Windows.
> - **Qué no funciona:** cámaras, micrófono y auriculares con cable. La lista completa está en el [README](../README.md#qué-funciona).
> - **Hasta dónde está probada:** la instalación entera, en **una sola** SM-T500 (panel `lide_hsd`) que ya había tenido Windows antes. Falta probarla partiendo de una tablet recién salida de Android, en otros PC y la vuelta a Android. Haz la copia de seguridad.

**Cuánto se tarda:** 1 hora para crear la ISO, unos 25 minutos con el instalador y otros 20-30 hasta el asistente de Windows.

## Qué necesitas

- La tablet **SM-T500** (la versión Wi-Fi; no sirve para la SM-T505 LTE sin adaptar).
- Una SM-T500 de **64 GB**. La de 32 GB no vale: no queda sitio para Windows, y el instalador se para antes de cambiar nada.
- Un PC con **Windows 10 u 11** (64 bits), con unos 40 GB libres (la conversión de la ISO es lo que más ocupa).
- Un cable USB-C que transmita datos.
- Un cargador. Un teclado USB no hace falta, pero viene bien tenerlo a mano.
- Descargas:
  - Este repositorio: botón **Code → Download ZIP**. Descomprímelo en una ruta **sin espacios**, por ejemplo `C:\sm-t500`.
  - [Android platform-tools](https://developer.android.com/tools/releases/platform-tools) (adb). Descomprímelas dentro de la carpeta del kit, de modo que quede `C:\sm-t500\platform-tools\adb.exe`. (Si ya tienes `adb` en el PATH no hace falta: escribe `adb` en vez de `platform-tools\adb` en los comandos de esta guía.)
  - **Odin** para Windows y los **drivers USB de Samsung**.
  - Un **TWRP para el SM-T500 (gta4lwifi)** en formato `.tar` para Odin.
  - La ISO de Windows (paso 3).

En esta guía la carpeta del kit es `C:\sm-t500`. Todos los comandos se escriben en una consola **de administrador** (CMD o PowerShell) abierta en esa carpeta: `cd C:\sm-t500`.

## 1. Desbloquear el bootloader e instalar TWRP

Es el procedimiento habitual de Samsung. Si tu TWRP trae instrucciones propias, síguelas.

1. En Android: *Ajustes → Información de la tablet → Información de software*, pulsa 7 veces en *Número de compilación*. En *Opciones de desarrollador*, activa **Desbloqueo OEM**.
2. Apaga la tablet. Mantén **Volumen + y Volumen −** y conecta el cable al PC. En la pantalla azul, **mantén Volumen +** para desbloquear (borra la tablet).
3. Al reiniciar, completa el asistente de Android, conéctate a internet y comprueba que *Desbloqueo OEM* sigue activo.
4. Vuelve al modo Download (paso 2, pulsación corta de Volumen +). En Odin, pon el `.tar` de TWRP en **AP**, desmarca *Auto Reboot* y pulsa *Start*.
5. Cuando termine, sal del modo Download y entra directamente en TWRP: mantén **Volumen + y Encendido** hasta que aparezca. (Si arranca Android antes, puede sustituir TWRP y habrá que repetirlo.)

**Para entrar en TWRP más adelante:** apaga la tablet y mantén **Volumen + y Encendido**.

## 2. Comprobar la tablet y hacer copia de seguridad (obligatorio)

Con la tablet en TWRP y conectada al PC:

```
1-info.cmd
2-backup.cmd
```

- `1-info.cmd` crea la carpeta `info\`. En `info\arranque-resumen.txt` mira `ro.boot.bootloader`: el número tras la `S` o la `U` es la versión del bootloader (la probada es la 8, `T500XXS8…`).
- `2-backup.cmd` crea la carpeta `backup\` con todas las particiones pequeñas (boot, recovery, vbmeta, **efs**, **persist**, modem…) y una copia de la tabla de particiones.
- **Copia `backup\` a otro disco o a la nube.** `efs` y `persist` son únicas de tu tablet: no se pueden recuperar de ningún sitio. **No las compartas ni las subas a un sitio público.**

## 3. Descargar Windows 11 22631.7714 ARM64

El parche de arranque solo reconoce esa compilación exacta (y la 22621.1). No uses 24H2 ni posteriores.

1. En [uupdump.net](https://uupdump.net/) busca `22631.7714` y elige la de **arm64**.
2. Elige tu idioma y la edición **Windows Pro**. Método: *Descargar y convertir a ISO*.
3. Descomprime el paquete en una ruta sin espacios y ejecuta `uup_download_windows.cmd`. Al final tendrás un fichero `.ISO`.
   - Ejecútalo **como administrador** y con la *Protección en tiempo real* de Windows Defender desactivada mientras dure (si el antivirus bloquea un archivo de la imagen montada, el convertidor se salta las actualizaciones sin parar).
   - Tarda 30-60 minutos. En la parte *Updating install.wim* no debe salir ningún `Error:`.
   - Si una conversión anterior se canceló, antes limpia: `dism /Unmount-Image /MountDir:C:\MountUUP /Discard`, `dism /Cleanup-Mountpoints`, reinicia el PC y borra `C:\MountUUP`.
4. **Comprueba la versión** antes de seguir: monta la ISO (doble clic) y ejecuta `dism /Get-WimInfo /WimFile:X:\sources\install.wim /Index:1` (X = letra de la ISO). Debe poner *Versión 10.0.22631* y *Compilación de Service Pack 7714*. El nombre del fichero ISO suele decir `22621.1…` aunque dentro esté la 7714: lo que cuenta es lo que dice `dism`. Si sale 22621.1, las actualizaciones no se integraron: repite la conversión.

## 4. Mirar qué panel táctil tienes

El SM-T500 se fabricó con varios paneles. Con la tablet en TWRP y conectada:

```
platform-tools\adb shell grep -o mdss_dsi_[a-z0-9_]* /proc/cmdline
```

- Si sale `mdss_dsi_hx83102e_…` (por ejemplo `…_lide_hsd_video` o `…_hlt_auo_video`), sigue: esos dos son los probados.
- Si sale `nt36523_…` o `ft8201ab_…`, el chip táctil es de otra marca y el driver no sirve. El instalador se para y te lo dice.

## 5. Instalar con `INSTALADOR.cmd`

Abre `INSTALADOR.cmd` y acepta el permiso de administrador. Arriba debe poner en verde que ve la SM-T500 en TWRP. Batería por encima del 50 %.

**Botón 1, *Preparar* (unos 10-20 minutos, no cambia nada en la tablet):**

1. Elige la ISO del paso 3.
2. *Copia de seguridad*: si ya la hiciste en el paso 2, desmárcala. Si no, déjala puesta.
3. Deja marcado *No exigir Internet en el asistente*.
4. Pulsa **1. Preparar** y espera a que ponga **PREPARADO**. No hace falta desactivar el antivirus. Si fallara porque bloquea un archivo de la imagen, pausa la *Protección en tiempo real*, repite y vuelve a activarla.

**Botón 2, *Instalar Windows* (unos 12 minutos, BORRA la tablet):**

1. En TWRP, *Montar*, y desmarca todas las particiones.
2. Pulsa **2. Instalar Windows** y escribe `BORRAR`. Pone la UEFI, formatea y copia Windows.
3. **Si Windows ofrece formatear o inicializar un disco, pulsa Cancelar siempre.**
4. Las líneas `BfspCopyFile … failed` que salen en medio son normales. Tiene que acabar en **LISTO**.
5. En la tablet: **Reiniciar → Sistema**.

**Si falla:** el motivo sale en rojo y el registro queda en la carpeta del kit (`instalador-….log`). Si llegó a formatear, **no reinicies a Sistema**: en TWRP, *Reiniciar → Recovery*, conecta y pulsa otra vez *Instalar Windows*. Si el PC no ve la tablet, cambia de puerto USB.

Si prefieres hacerlo a mano, o el instalador no te funciona: [paso a paso sin el instalador](#paso-a-paso-sin-el-instalador).

## 6. Primer arranque

Deja la ranura microSD **sin tarjeta** hasta llegar al escritorio y la tablet con el cargador puesto.

1. Sale el logo de Samsung, la UEFI y la rueda de Windows, y luego **«Un momento…»**. Ahí se instalan el Bluetooth, el sonido, el Wi-Fi, la gráfica y el vídeo con el firmware de tu propia tablet. Tarda **unos 20-30 minutos: no la apagues**.
2. **Se reinicia sola una vez más** y sale el asistente de Windows. Ese reinicio enciende la gráfica.
3. Haz el asistente: región, teclado, Wi-Fi (también con el botón WPS) y cuenta. El teclado en pantalla sale al tocar un cuadro de texto. La pantalla no gira hasta llegar al escritorio.
   - **Sin Internet:** «No tengo Internet» y «Continuar con la configuración limitada», para una cuenta local.
   - **Si ofrece sincronizar los datos de Edge, elige «Ahora no».** En la prueba, esa página se quedó cargando sin fin. Si te pasa, mantén Encendido hasta apagar y vuelve a encender: el asistente empieza otra vez.
   - **No uses Mayús + F10:** en la prueba dejó la pantalla en negro. Se sale apagando y encendiendo.
4. Al entrar en Windows se abre una ventana que repasa los drivers. Cuando ponga **TODO LISTO**, ya está. Si te pide reiniciar, hazlo.

**Si algo va mal:**

- **Más de 45 minutos sin llegar al asistente:** apaga, entra en TWRP, conéctala y abre `LEER-REGISTROS.cmd`. Deja los registros en la carpeta `registros-HHmm` del kit.
- **Pantalla en negro después del reinicio extra:** espera 5 minutos, apaga manteniendo Encendido y vuelve a encender. Tras un fallo, el driver de la gráfica arranca con la pantalla básica de Windows.
- **Cambiar algo de la instalación sin repetir *Preparar*:** `CORREGIR-IMAGEN.cmd` pone en la imagen los scripts del kit (unos 5 minutos).

## 7. Después de instalar

- **Windows Update** funciona como en cualquier PC, con las actualizaciones automáticas. La versión 23H2 ya no recibe actualizaciones acumulativas (la de noviembre de 2026 fue la última), así que solo llegan las de **Microsoft Defender** y algún driver opcional (por ejemplo, el USB de Samsung si conectas un móvil, que no hace falta). Las versiones nuevas (24H2 y posteriores) no funcionan en este procesador.
  Si algún día una actualización cambiara `partmgr.sys`/`volmgr.sys`, Windows dejaría de arrancar (pantalla azul `INACCESSIBLE_BOOT_DEVICE`): ver *Problemas frecuentes*.
- **Internet sin Wi-Fi:** un adaptador USB → Ethernet (los de chip Realtek RTL8153 o ASIX AX88179 funcionan sin instalar nada) o el móvil compartiendo Internet por USB (*Módem USB*). En algunos Samsung con One UI 8 el Módem USB se apaga solo: en el móvil marca `*#0808#`, elige **RNDIS + DM + MODEM**, reinicia y vuelve a conectarlo (después déjalo otra vez en MTP + ADB).
- **Si falta algún driver:** `C:\T500\terminar-drivers.cmd` como administrador. Repasa alimentación, microSD, Bluetooth, sonido, Wi-Fi y gráfica, y se puede repetir. Los del táctil, la batería, la CPU y el USB-C los pone `C:\T500\primer-inicio.cmd`. Lo que hizo cada uno queda en `C:\T500\drivers.log`.
- **Para enseñar los registros a alguien:** `windows\guardar-registros.cmd` del kit, abierto en la tablet, los junta en `registros-tablet.zip`, en el Escritorio. Lleva nombres de redes Wi-Fi: no lo publiques sin mirarlo.
- **Bluetooth:** cada tablet se crea su propia dirección la primera vez. Al reinstalar Windows cambia y hay que volver a emparejar.
- **microSD:** la tarjeta aparece sola al meter la bandeja. Expúlsala antes de sacarla, con el icono de junto al reloj.
- **Reloj:** los primeros segundos de cada encendido puede salir la fecha de la UEFI; se corrige solo, también sin Internet. Solo hace falta haber tenido la hora bien puesta una vez.
- **Los primeros minutos (hasta una hora) tras instalar Windows va lento**: está terminando tareas en segundo plano (aplicaciones de la Store, indexado, primer análisis de Defender). Es normal; después va fluido.
- **Brillo:** icono del sol junto al reloj (puede estar en la flecha de iconos ocultos): clic = barra de brillo, clic derecho = niveles; también Ctrl+Alt+Flecha arriba/abajo. El brillo cambia con el modo de la CPU (30 % en ahorro, 50 % normal, 70 % rendimiento, 80 % máximo); si lo cambias tú, se recuerda para ese modo. (`BrilloPorModo` = 0 en `T500Plataforma\Parameters` lo desactiva.)
- **Velocidad del procesador (modos).** El driver `T500Plataforma` decide a qué velocidad van los núcleos. Hay 5 modos:

  | Modo | Qué hace | Para qué |
  |---|---|---|
  | 5 · Automático (por defecto) | Con el cargador puesto, el 3 (máximo); con batería, el 1 (normal). Cambia solo al enchufar o desenchufar | Uso diario sin pensar en ello |
  | 0 · Ahorro | Sube poco y con techo (núcleos pequeños hasta ~1,3 GHz, grandes hasta la mitad); baja enseguida; límite 75 °C | Más batería, leer, vídeo ligero |
  | 1 · Normal | Sube y baja según la carga | Equilibrio entre batería y fluidez |
  | 2 · Rendimiento | Sube antes y tarda más en bajar; nunca baja del todo | Más fluido, algo más de consumo |
  | 3 · Máximo | Todos los núcleos siempre a la máxima velocidad | Lo más fluido; gasta más batería y calienta más (en las pruebas no pasó de 62 °C) |
  | 4 · Personalizado | Cada ajuste por separado (`CpuMargen`, `CpuSatur`, `CpuBajada`, `CpuMin0/1`, `CpuMax0/1`, `CpuSalto`, `CpuArrastre`, `CpuHotC`; detalles en `drivers\T500Plataforma\src\cpugov.c`) | Para experimentar |

  Si activas el **Ahorro de batería de Windows** (en el centro de actividades o en *Configuración → Sistema → Energía y batería*), la CPU pasa al modo 0 mientras esté activo, sea cual sea el modo elegido (salvo el 4).
  En el automático se puede cambiar qué modo usa en cada caso con los valores `CpuAutoAC` (con cargador, 3), `CpuAutoBat` (con batería, 1) y `CpuAutoAhorro` (con ahorro de batería, 0).
  En todos los modos, si la CPU pasa de su temperatura límite (85 °C, 75 °C en ahorro), baja la velocidad hasta que se enfría.
  Con batería y el modo 3 fijo, la tablet dura bastante poco (unas 2-3 horas): el automático es la mejor opción para el día a día.
  **Cómo cambiarlo:** en CMD de administrador en la tablet, `C:\T500\cpu-modo 3` (o el número que quieras; `cpu-modo 5` vuelve al automático). Se aplica en 2 segundos, sin reiniciar. `C:\T500\cpu-modo` sin número muestra el modo actual. También se puede con `regedit`: `HKLM\SYSTEM\CurrentControlSet\Services\T500Plataforma\Parameters`, valor `CpuModo` (DWORD).
- Otros ajustes (`regedit`, en `HKLM\SYSTEM\CurrentControlSet\Services\...\Parameters`):
  - `Log` = 1 en cualquiera de los drivers activa su registro en `C:\Windows\<driver>.log`.
- Windows sale en **horizontal** desde el asistente (`windows\pantalla-horizontal.reg`, que pone `preparar-imagen`). La rueda del arranque sale en vertical: la dibuja la UEFI. Se puede cambiar en *Configuración → Pantalla → Orientación*.
- Para entrar en el entorno de recuperación: `shutdown /r /o /t 0` (o *Configuración → Sistema → Recuperación → Inicio avanzado*). Si cambias la orientación de la pantalla y quieres la misma en WinRE: `windows\preparar-winre.cmd <letra>` desde el PC.

## Problemas frecuentes

| Síntoma | Qué hacer |
|---|---|
| Pantalla negra tras flashear la UEFI | Entra en TWRP y vuelve a flashear `backup\boot.img`. Prueba otra imagen de `binarios\`. |
| Pantalla azul `INACCESSIBLE_BOOT_DEVICE` (0x7B) o rueda que no termina | `partmgr.sys`/`volmgr.sys` sin parchear. En modo disco: `powershell -ExecutionPolicy Bypass -File windows\parchear-sistema.ps1 -Windows K:\Windows` |
| Se queda en la rueda tras instalar drivers | En modo disco desactiva el último driver: `reg load HKLM\T K:\Windows\System32\config\SYSTEM`, `reg add HKLM\T\ControlSet001\Services\T500Pep /v Start /t REG_DWORD /d 4 /f` (o `T500UsbC`), `reg unload HKLM\T` |
| El táctil no responde | Mira tu panel (paso 4). Si es `hx83102e`, falta `C:\Windows\System32\drivers\Himax_firmware_lide_hsd.bin`. |
| Menú Inicio o Configuración no abren | La fase *specialize* no terminó: la imagen no se preparó con el kit. Vuelve a instalar. |
| El PC no ve el disco en modo disco | En el Administrador de dispositivos desinstala "Android ADB Interface", desconecta y conecta el cable. Si sigue sin verse: reinicia a TWRP y `adb shell cat /cache/ms.log`. |
| Volver a Android | Odin con el firmware oficial del SM-T500 (BL, AP, CP, CSC). |

## Paso a paso, sin el instalador

Hace lo mismo que `INSTALADOR.cmd` (paso 5), con los scripts de uno en uno.

### A. Copiar el firmware del táctil y del Bluetooth

El táctil necesita un fichero de firmware de la propia tablet (no se puede publicar en el repositorio), y **depende de la pantalla que lleve tu tablet**: el SM-T500 se fabricó con varios paneles. Con la tablet en TWRP, mira cuál es el tuyo:

```
platform-tools\adb shell grep -o mdss_dsi_[a-z0-9_]* /proc/cmdline
```

Sale algo como `mdss_dsi_hx83102e_lide_hsd_video`. Lo que va entre `hx83102e_` y `_video` (aquí `lide_hsd`) es tu panel. Copia su firmware **siempre con el nombre `Himax_firmware_lide_hsd.bin`**, que es el que busca el driver (cambia `lide_hsd` en la segunda línea por el tuyo, por ejemplo `hlt_auo`):

```
platform-tools\adb shell mount /vendor
platform-tools\adb pull /vendor/firmware/Himax_firmware_lide_hsd.bin Himax_firmware_lide_hsd.bin
```

Paneles probados: `lide_hsd` y `hlt_auo`. Si tu panel no empieza por `hx83102e` (por ejemplo `nt36523_…` o `ft8201ab_…`), el chip táctil es Novatek o FocalTech y este driver no sirve: usa teclado y ratón USB.

Si `mount` dice `not in fstab` o que ya está montada, no pasa nada: sigue con el `adb pull`. Si el `pull` falla, en TWRP ve a *Montar*, marca **Vendor** y repítelo. Debe quedar `Himax_firmware_lide_hsd.bin` en la carpeta del kit.
(La partición vendor no se borra en esta guía, así que también se puede hacer más tarde.)

**Bluetooth.** También necesita el firmware de tu tablet. Con ella todavía en TWRP:

```
6-bluetooth.cmd
```

Solo lee; deja `apbtfw11.tlv` y `apnv11.bin` en `bluetooth-microsd\firmware`, donde los busca el paso siguiente. Hazlo **antes de cambiar nada más en la tablet**. Si te lo saltas, Windows lo saca de la propia tablet durante la instalación.

### B. Preparar la imagen de Windows (en el PC)

```
windows\preparar-imagen.cmd C:\ruta\de\la\ISO.iso Himax_firmware_lide_hsd.bin -BypassNRO
```

Tarda unos 10-20 minutos. Crea `imagen\install.wim` a partir de tu ISO y le añade:

- `partmgr.sys` y `volmgr.sys` parcheados (sin esto Windows no encuentra su propio disco: error 0x7B o rueda infinita);
- la indicación de cuál es la partición de sistema (`Control\Syspart`), sin la que Windows no puede abrir su configuración de arranque y la instalación no termina;
- los drivers del táctil (con su firmware), batería/carga, CPU/brillo, USB-C, Bluetooth (con su firmware) y microSD, y el PEP (`T500Pep`). Windows los instala solo durante la instalación;
- `SetupComplete.cmd`, que Windows ejecuta al terminar la instalación, antes del asistente: certificados, ajustes de energía (sin hibernación ni suspensión del USB), entorno de recuperación (WinRE), y sonido, Wi-Fi, gráfica y vídeo con el firmware de la tablet;
- WinRE preparado: con táctil, USB y acceso al disco, para poder usar *Restablecer este equipo* o la reparación de inicio;
- el asistente inicial normal de Windows, con la opción **«No tengo Internet»** para crear una cuenta local (con `-BypassNRO`).

`-BypassNRO` quita la exigencia de Internet del asistente. Ponlo salvo que vayas a usar un adaptador USB → Ethernet o el móvil por USB: el Wi-Fi de la tablet se instala justo antes del asistente, pero si fallara no podrías continuar.

El registro queda en `imagen\preparar-imagen.log`.

### C. Flashear la UEFI

La UEFI sustituye a la partición `boot` de Android. Con la tablet en TWRP:

```
platform-tools\adb push binarios\Mu-gta4lwifi-SM-T500-2026-12-29.img /tmp/uefi.img
platform-tools\adb shell "dd if=/tmp/uefi.img of=/dev/block/by-name/boot bs=1048576 && sync"
```

(Usa la imagen `.img` más reciente de `binarios\`.) A partir de aquí Android ya no arranca; TWRP sigue funcionando.
Para deshacerlo: lo mismo con `backup\boot.img`.

### D. Poner la tablet en modo disco y formatear

1. En TWRP ve a **Montar** y **desmarca todas** las particiones.
2. En el PC: `3-massstorage.cmd` (escribe `SI`). La conexión adb se corta: es normal. El PC verá un disco de unos 60 GB con muchas particiones.
   **Si Windows ofrece inicializar o formatear algún disco, cancela siempre.**
3. La primera vez, formatea y pon letras:
   ```
   5-montar.cmd -Formatear
   ```
   Escribe `BORRAR`. Formatea la partición 76 (`cache`, 200 MB) como ESP en FAT32 y la 80 (`userdata`, unos 52 GB) como Windows en NTFS. Al final muestra las letras, por ejemplo `ESP = J:  Windows = K:`.

   Las siguientes veces que entres en modo disco basta con `5-montar.cmd` (sin `-Formatear`).

### E. Instalar Windows

Con las letras del paso anterior (Windows primero, ESP después):

```
windows\apply-windows.cmd imagen\install.wim K J
```

Comprueba que las letras son las de la tablet y pulsa una tecla. Aplica la imagen, crea el arranque en la ESP y activa `testsigning` (necesario para los drivers de prueba).

Cuando termine, en TWRP pulsa **Reiniciar → Sistema** (o mantén Encendido para apagar y vuelve a encender). Sigue en el [paso 6](#6-primer-arranque).

Si al final sale **«Windows no puede actualizar la configuración de arranque»** (pasaba con versiones anteriores del kit): vuelve a preparar la imagen con `-QuitarSpecializeBcd`, o entra en TWRP, modo disco, `5-montar.cmd` y `windows\arreglar-setup.cmd K`.

---

## Cómo funciona (resumen técnico)

- **UEFI:** Mu-Silicium (port gta4lwifi) compilada desde este repositorio (`.github/workflows/build-uefi.yml` + `uefi/`), con el mapa de memoria corregido según el DTB de Samsung, ACPI del táctil y la pantalla de carga con la tablet apagada.
- **Disco:** las particiones del eMMC no se pueden mover ni cambiar de tamaño, así que Windows usa `userdata` (80) y la ESP usa `cache` (76). Windows necesita dos parches: `partmgr.sys` (la GPT tiene GUID repetidos y el disco quedaría offline) y `volmgr.sys` (reconocer el tipo de partición de Samsung). `windows\parchear-sistema.ps1` los aplica sobre los ficheros de tu propia imagen y los firma con un certificado de prueba generado en tu PC.
- **Drivers propios** (código en `drivers\`): HimaxSpiTouch (táctil SPI), T500Pmic (batería, carga, Type-C, botones, RTC), T500Plataforma (frecuencia de CPU y brillo), T500UsbC (conector USB-C para Windows), T500Pep (PEP), T500Rpm (alimentación), T500Bt (Bluetooth), T500Sd (ranura microSD), T500Dsp y T500Audio (sonido y sensores), T500Wifi, T500Gpu y T500Display (gráfica y pantalla) y T500Venus (vídeo). Explicados en [drivers/README.md](../drivers/README.md).
- Estado detallado: `estado-sm-t500.txt`.

---

## English quick start

Windows 11 22631.7714 ARM64 on the Galaxy Tab A7 Wi-Fi (SM-T500). Erases Android. Run everything from an **elevated** prompt in the kit folder.

1. Unlock the bootloader, flash TWRP with Odin (AP), boot into TWRP (Vol+ & Power).
2. `1-info.cmd`, `2-backup.cmd` — keep `backup\` safe and private (efs/persist are unique).
3. Get the **22631.7714 arm64 Pro** ISO from uupdump.net (the patcher only knows this build and 22621.1).
4. Check the touch panel: `adb shell grep -o mdss_dsi_[a-z0-9_]* /proc/cmdline`. It must start with `mdss_dsi_hx83102e_` (`lide_hsd` and `hlt_auo` are tested). `nt36523_*` and `ft8201ab_*` are not supported.
5. Put `platform-tools` in the kit folder, boot into TWRP, connect the cable and open `INSTALADOR.cmd`:
   - pick the ISO, untick the backup box if you already did step 2, press **1. Preparar** (10-20 min, changes nothing on the tablet) and wait for **PREPARADO**;
   - in TWRP → Mount, untick everything; press **2. Instalar Windows**, type `BORRAR` (**erases the tablet**, about 12 min) and wait for **LISTO**. If Windows offers to format or initialise a disk, always cancel. The `BfspCopyFile ... failed` lines are harmless;
   - on the tablet: Reboot → System.
6. First boot, charger plugged in, no microSD card: about 20-30 min at "Just a moment...", where Bluetooth, sound, Wi-Fi, GPU and video are installed with the firmware found on your own tablet. **It reboots once more on its own** (that turns the GPU on) and then the setup wizard appears.
   - If it offers to sync your Edge data, choose **"Not now"**: that page got stuck in our test. If it does, power off and on, and the wizard starts again.
   - Do not press Shift+F10: it left the screen black in our test.
7. At your first sign-in a window re-checks the drivers. When it says **TODO LISTO**, you are done.
8. More than 45 minutes without reaching the wizard? Boot TWRP, connect the tablet and run `LEER-REGISTROS.cmd`: it copies the setup logs to the kit folder.

Tested end to end on a single SM-T500 (`lide_hsd` panel) that had run Windows before. Not tested yet: starting from factory partitions, other PCs, going back to Android. Keep your backup.

**Without the installer:** `adb pull /vendor/firmware/Himax_firmware_<panel>.bin Himax_firmware_lide_hsd.bin` (always save it with the `lide_hsd` name); `windows\preparar-imagen.cmd <ISO> Himax_firmware_lide_hsd.bin -BypassNRO`; flash the newest `.img` from `binarios\` to the `boot` partition with `adb push` and `dd`; `3-massstorage.cmd`; `5-montar.cmd -Formatear`; `windows\apply-windows.cmd imagen\install.wim <win> <esp>`; reboot.

Do not install Windows feature updates (24H2 and later do not run on this processor).
