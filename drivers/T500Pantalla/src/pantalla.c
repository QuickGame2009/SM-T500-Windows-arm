/*
 * T500Pantalla - controlador de pantalla (MDSS/DPU 6.3) del SM-T500.  EN DESARROLLO.
 *
 * Parameters\Fase = 1: SOLO MIRA.  Lee como dejo la UEFI la pantalla (relojes, capa, mezclador, tiempos del panel) y mide
 *   a cuantos Hz va.  La unica escritura posible es encender el contador de fotogramas del panel si estaba apagado, y se
 *   deja como estaba al acabar.  No cambia lo que se ve.
 * Parameters\Fase = 2: CAMBIO DE IMAGEN.  Usa dos imagenes en RAM reservada, copia en ellas lo que se ve y mueve una barra: primero
 *   como ahora (escribiendo en la imagen que se esta viendo) y luego con dos imagenes, cambiando de una a otra en el
 *   refresco del panel (direccion de la capa + CTL_FLUSH).  Al acabar vuelve a la imagen de Windows.
 * Parameters\Paso: guarda.  Si el arranque anterior se corto a medias, no se hace nada.
 *
 * Referencias (Linux): drivers/gpu/drm/msm/disp/dpu1 (catalog/dpu_6_3_sm6115.h, dpu_hw_*.c), dispcc-sm6115.c, sm6115.dtsi.
 * Registro: C:\Windows\T500Pantalla.log
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Pantalla.log"
#include "../../common/t500log.h"

DRIVER_INITIALIZE DriverEntry;

static ULONG ParamLee(PCUNICODE_STRING Nombre, ULONG Defecto)
{
    WDFKEY k; ULONG v = Defecto;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        if (!NT_SUCCESS(WdfRegistryQueryULong(k, Nombre, &v))) v = Defecto;
        WdfRegistryClose(k);
    }
    return v;
}

static BOOLEAN Paso(ULONG N)
{
    DECLARE_CONST_UNICODE_STRING(nPaso, L"Paso");
    WDFKEY k; BOOLEAN ok = FALSE;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        ok = NT_SUCCESS(WdfRegistryAssignULong(k, &nPaso, N)) && NT_SUCCESS(ZwFlushKey(WdfRegistryWdmGetHandle(k)));
        WdfRegistryClose(k);
    }
    if (!ok) Log("no puedo guardar el paso %u; se para", N);
    return ok;
}

#define R32(b, o)     READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v)  WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))

static PUCHAR Mapa(ULONG Fis, ULONG Tam)
{
    PHYSICAL_ADDRESS pa; PUCHAR p;
    pa.QuadPart = Fis;
    p = (PUCHAR)MmMapIoSpaceEx(pa, Tam, PAGE_READWRITE | PAGE_NOCACHE);
    if (!p) Log("no se puede mapear %08X", Fis);
    return p;
}

/* Leer la DPU sin alimentacion o sin reloj cuelga la tablet: primero se comprueba en el DISPCC, que siempre contesta. */
static BOOLEAN HayRelojes(VOID)
{
    static const struct { ULONG Off; PCSTR Que; BOOLEAN Hace; } r[] = {
        { 0x3000, "GDSC", TRUE }, { 0x2044, "ahb", TRUE }, { 0x2008, "mdp", TRUE }, { 0x2020, "vsync", FALSE }, { 0x2004, "pclk", FALSE },
        { 0x2018, "lut", FALSE }, { 0x2010, "rot", FALSE }, { 0x2078, "mdp cfg", FALSE }, { 0x2060, "pclk cfg", FALSE }, { 0x0004, "PLL0 L", FALSE },
    };
    PUCHAR d = Mapa(0x05F00000, 0x4000); BOOLEAN ok = TRUE;
    if (!d) return FALSE;
    for (ULONG i = 0; i < ARRAYSIZE(r); i++) {
        ULONG v = R32(d, r[i].Off);
        Log("DISPCC: %s (%04X) = %08X", r[i].Que, r[i].Off, v);
        if (!r[i].Hace) continue;
        if (i == 0 ? !(v >> 31) : ((v & 1) == 0 || ((v >> 31) && !(v & 2)))) { Log("DISPCC: %s parado: no se mira la DPU", r[i].Que); ok = FALSE; }
    }
    MmUnmapIoSpace(d, 0x4000);
    return ok;
}

static VOID Volcar(PUCHAR B, PCSTR Que, ULONG Base, ULONG Desde, ULONG N)
{
    for (ULONG i = 0; i < N; i += 8)
        Log("%s+%03X: %08X %08X %08X %08X  %08X %08X %08X %08X", Que, Desde + 4 * i, R32(B, Base + Desde + 4 * i), R32(B, Base + Desde + 4 * i + 4),
            R32(B, Base + Desde + 4 * i + 8), R32(B, Base + Desde + 4 * i + 12), R32(B, Base + Desde + 4 * i + 16), R32(B, Base + Desde + 4 * i + 20),
            R32(B, Base + Desde + 4 * i + 24), R32(B, Base + Desde + 4 * i + 28));
}

/* desde el principio de la DPU (0x05E01000) */
#define CTL   0x1000
#define VIG   0x4000
#define DMA   0x24000
#define LM    0x44000
#define PP    0x70000
#define INTF  0x6A800

static VOID Capa(PUCHAR B, PCSTR Que, ULONG Base)
{
    ULONG s = R32(B, Base), o = R32(B, Base + 0xC), xy = R32(B, Base + 0x10);
    Log("CAPA %s: origen %ux%u, salida %ux%u en %u,%u, memoria %08X, paso %u, formato %08X", Que, s & 0xFFFF, s >> 16, o & 0xFFFF, o >> 16, xy & 0xFFFF, xy >> 16,
        R32(B, Base + 0x14), R32(B, Base + 0x24) & 0xFFFF, R32(B, Base + 0x30));
}

static VOID MirarDpu(VOID)
{
    PUCHAR m = Mapa(0x05E00000, 0x72000), B; ULONG h, vt, w, al, en, est, f0, f1, l, lmax = 0; LARGE_INTEGER fr, t0, t1; ULONG64 us;
    if (!m) return;
    B = m + 0x1000;
    Log("MDSS: version %08X, interrupcion %08X", R32(m, 0), R32(m, 0x14));
    Log("DPU: version %08X, interrupciones: activas %08X, estado %08X", R32(B, 0), R32(B, 0x10), R32(B, 0x14));
    Capa(B, "VIG0", VIG); Capa(B, "DMA0", DMA);
    if (!Paso(3)) goto fin;
    w = R32(B, LM + 4);
    Log("MEZCLADOR: %ux%u; CTL capas %08X, ext %08X, top %08X, flush %08X, intf %08X, tuberias %08X", w & 0xFFFF, w >> 16, R32(B, CTL), R32(B, CTL + 0x40),
        R32(B, CTL + 0x14), R32(B, CTL + 0x18), R32(B, CTL + 0xF4), R32(B, CTL + 0xFC));
    Volcar(B, "VIG0", VIG, 0, 16); Volcar(B, "DMA0", DMA, 0, 24); Volcar(B, "LM0", LM, 0, 16); Volcar(B, "CTL0", CTL, 0, 16); Volcar(B, "CTL0", CTL, 0xE0, 16);
    if (!Paso(4)) goto fin;
    Volcar(B, "INTF1", INTF, 0, 32); Volcar(B, "INTF1", INTF, 0xA0, 8);
    h = R32(B, INTF + 8) >> 16;
    vt = h ? R32(B, INTF + 0xC) / h : 0;
    w = R32(B, INTF + 0x3C); al = h ? (R32(B, INTF + 0x24) + 1 - R32(B, INTF + 0x1C)) / h : 0;
    Log("PANEL: %u puntos por linea (%u visibles), %u lineas (%u visibles), motor %s", h, (w >> 16) - (w & 0xFFFF) + 1, vt, al, R32(B, INTF) & 1 ? "en marcha" : "PARADO");
    if (!Paso(5)) goto fin;
    en = R32(B, INTF + 0xA8); est = R32(B, INTF + 0x26C);
    Log("PANEL: contador %08X, estado %08X", en, est);
    if (en != 3) { W32(B, INTF + 0xA8, 3); Log("PANEL: contador encendido para medir"); Espera(50); }
    /* empezar justo en un cambio de fotograma; mientras, ver hasta que linea llega */
    f0 = R32(B, INTF + 0xAC);
    t0 = KeQueryPerformanceCounter(&fr);
    for (;;) {
        f1 = R32(B, INTF + 0xAC); l = R32(B, INTF + 0xB0);
        if (l > lmax && l < 0x10000) lmax = l;
        t1 = KeQueryPerformanceCounter(NULL);
        if (f1 != f0 || t1.QuadPart - t0.QuadPart > fr.QuadPart / 10) break;
        KeStallExecutionProcessor(20);
    }
    if (f1 == f0) Log("PANEL: el contador de fotogramas no avanza (%u, linea %u)", f0, l);
    else {
        f0 = f1; t0 = t1;
        Espera(3000);
        f1 = R32(B, INTF + 0xAC);
        for (ULONG i = 0; i < 5000 && R32(B, INTF + 0xAC) == f1; i++) KeStallExecutionProcessor(10);
        t1 = KeQueryPerformanceCounter(NULL); f1 = R32(B, INTF + 0xAC);
        us = (ULONG64)(t1.QuadPart - t0.QuadPart) * 1000000 / fr.QuadPart;
        if (us && f1 != f0) {
            ULONG mhz = (ULONG)((ULONG64)(f1 - f0) * 1000000000ull / us);
            Log("PANEL: %u fotogramas en %u ms = %u,%03u Hz (cada uno %u us); ultima linea vista %u", f1 - f0, (ULONG)(us / 1000), mhz / 1000, mhz % 1000, (ULONG)(us / (f1 - f0)), lmax);
        }
    }
    if (en != 3) W32(B, INTF + 0xA8, en);
    /* la memoria de la capa, varias veces: si cambia, alguien ya cambia de imagen */
    for (ULONG i = 0; i < 3; i++) { Log("CAPA: memoria en uso VIG0 %08X, DMA0 %08X", R32(B, VIG + 0xA4), R32(B, DMA + 0xA4)); Espera(100); }
fin:
    MmUnmapIoSpace(m, 0x72000);
}

/* ---------------- fase 2: cambiar de imagen en el refresco ---------------- */
#define ANCHO  1200
#define ALTO   2000
#define PASO_B (ANCHO * 4)
#define TAM_B  (PASO_B * ALTO)
#define BARRA  120
#define SALTO  12
#define ETIQ   'aP5T'
/* Windows no da 9,6 MB seguidos ni recien arrancado (medido el 22-dic).  Las imagenes van en la zona del CDSP (0x51A00000, 30 MB):
   la UEFI la reserva ("PIL Reserved"), Windows no la toca y el CDSP no se arranca. */
#define ZONA_IMG 0x51A00000

static ULONG Fot(PUCHAR B) { return R32(B, INTF + 0xAC); }

/* Espera al siguiente fotograma del panel (como mucho 100 ms). */
static BOOLEAN OtroFot(PUCHAR B)
{
    ULONG f = Fot(B);
    for (ULONG i = 0; i < 5000; i++) { if (Fot(B) != f) return TRUE; KeStallExecutionProcessor(20); }
    return FALSE;
}

/* Pone la capa a leer de Dir.  El hardware lo hace en el siguiente refresco; devuelve si se ha hecho en ese. */
static BOOLEAN Cambiar(PUCHAR B, ULONG Dir)
{
    W32(B, VIG + 0x14, Dir);
    KeMemoryBarrier();
    W32(B, CTL + 0x18, 1);              /* solo la capa VIG0 */
    if (!OtroFot(B)) return FALSE;
    for (ULONG i = 0; i < 50 && R32(B, VIG + 0xA4) != Dir; i++) KeStallExecutionProcessor(10);
    return R32(B, VIG + 0xA4) == Dir;
}

static ULONG Donde(ULONG N)               /* va y vuelve */
{
    ULONG m = (ANCHO - BARRA) / SALTO, k = N % (2 * m);
    return SALTO * (k < m ? k : 2 * m - k);
}

/* Quita la barra de donde estaba en esta imagen y la pone en X. */
static VOID Barra(PUCHAR Img, const UCHAR *Fondo, ULONG *Antes, ULONG X)
{
    static ULONG blanco[BARRA];
    if (!blanco[0]) for (ULONG i = 0; i < BARRA; i++) blanco[i] = i < 8 || i >= BARRA - 8 ? 0xFF000000 : 0xFFFFA000;
    for (ULONG y = 0; y < ALTO; y++) {
        PUCHAR l = Img + PASO_B * y;
        if (*Antes != MAXULONG) RtlCopyMemory(l + 4 * *Antes, Fondo + PASO_B * y + 4 * *Antes, 4 * BARRA);
        RtlCopyMemory(l + 4 * X, blanco, sizeof(blanco));
    }
    *Antes = X;
    KeMemoryBarrier();
}

static VOID ProbarCambio(VOID)
{
    static const struct { ULONG Prot; PCSTR Que; } modos[] = {
        { PAGE_READWRITE | PAGE_WRITECOMBINE, "agrupando escrituras" }, { PAGE_READWRITE | PAGE_NOCACHE, "sin cache" }, { PAGE_READWRITE, "con cache" },
    };
    PUCHAR m = Mapa(0x05E00000, 0x72000), B, orig = NULL, fondo = NULL, img[2] = { 0 }; ULONG fis[2] = { 0 }, antes[2] = { MAXULONG, MAXULONG }, win, en;
    PHYSICAL_ADDRESS pa; LARGE_INTEGER fr, t, t0, t1; ULONG malos = 0, n, lento = 0, peor = 0, dib = 0; BOOLEAN vuelto = TRUE;
    if (!m) return;
    B = m + 0x1000;
    KeQueryPerformanceCounter(&fr);
    win = R32(B, VIG + 0x14); en = R32(B, INTF + 0xA8);
    if (R32(B, VIG) != ((ALTO << 16) | ANCHO) || (R32(B, VIG + 0x24) & 0xFFFF) != PASO_B || R32(B, VIG + 0x30) != 0x000237FF || !win || R32(B, VIG + 0xA4) != win) {
        Log("CAMBIO: la capa no esta como se esperaba; no se toca"); goto fin;
    }
    fondo = (PUCHAR)ExAllocatePool2(POOL_FLAG_NON_PAGED, TAM_B, ETIQ);
    for (ULONG i = 0; i < 2; i++) {
        fis[i] = ZONA_IMG + i * 0xA00000;
        pa.QuadPart = fis[i];
        img[i] = (PUCHAR)MmMapIoSpaceEx(pa, TAM_B, PAGE_READWRITE | PAGE_WRITECOMBINE);
    }
    pa.QuadPart = win;
    /* Windows ya la tiene mapeada y puede no admitir otro tipo de cache: se prueban los tres.  Solo se lee. */
    for (ULONG i = 0; i < ARRAYSIZE(modos) && !orig; i++) {
        orig = (PUCHAR)MmMapIoSpaceEx(pa, TAM_B, modos[i].Prot);
        Log("CAMBIO: mapear la imagen de Windows %s: %s", modos[i].Que, orig ? "bien" : "no");
    }
    Log("CAMBIO: memoria: fondo %s, imagen 1 %s, imagen 2 %s", fondo ? "si" : "NO", img[0] ? "si" : "NO", img[1] ? "si" : "NO");
    if (!fondo || !img[0] || !img[1] || !orig) { Log("CAMBIO: falta algo de lo anterior; no se toca la pantalla"); goto fin; }
    /* primero una sola palabra de cada una: si TrustZone la protegiera, se sabria aqui (Paso 8) */
    if (!Paso(8)) goto fin;
    for (ULONG i = 0; i < 2; i++) {
        volatile ULONG *a = (volatile ULONG *)img[i], *z = (volatile ULONG *)(img[i] + TAM_B - 4);
        *a = 0x5A5A0000 + i; *z = 0xA5A50000 + i; KeMemoryBarrier();
        if (*a != 0x5A5A0000 + i || *z != 0xA5A50000 + i) { Log("CAMBIO: la zona %08X no guarda lo que se escribe (%08X, %08X)", fis[i], *a, *z); goto fin; }
    }
    Log("CAMBIO: la zona reservada %08X se puede usar", ZONA_IMG);
    t0 = KeQueryPerformanceCounter(NULL);
    for (ULONG i = 0; i < TAM_B / 8; i++) ((ULONG64 *)fondo)[i] = ((volatile ULONG64 *)orig)[i];   /* siempre alineado: vale para memoria de dispositivo */
    t1 = KeQueryPerformanceCounter(NULL);
    RtlCopyMemory(img[0], fondo, TAM_B); RtlCopyMemory(img[1], fondo, TAM_B);
    t = KeQueryPerformanceCounter(NULL);
    KeMemoryBarrier();
    Log("CAMBIO: imagen de Windows en %08X, las nuestras en %08X y %08X; leer una %u ms, escribirla %u ms", win, fis[0], fis[1],
        (ULONG)((t1.QuadPart - t0.QuadPart) * 1000 / fr.QuadPart), (ULONG)((t.QuadPart - t1.QuadPart) * 500 / fr.QuadPart));
    if (!Paso(6)) goto fin;
    if (en != 3) { W32(B, INTF + 0xA8, 3); Espera(50); }
    if (!OtroFot(B)) { Log("CAMBIO: el panel no cuenta fotogramas"); goto fin; }

    vuelto = FALSE;
    if (!Cambiar(B, fis[0])) { Log("CAMBIO: la capa no cambia (%08X, flush %08X)", R32(B, VIG + 0xA4), R32(B, CTL + 0x18)); goto volver; }
    Log("CAMBIO: LA PANTALLA YA ENSENA NUESTRA IMAGEN");

    /* 1) como ahora: cada 15,625 ms se escribe encima de lo que se esta viendo */
    t0 = KeQueryPerformanceCounter(NULL);
    for (n = 0; n < 384; n++) {
        Barra(img[0], fondo, &antes[0], Donde(n));
        while (KeQueryPerformanceCounter(NULL).QuadPart - t0.QuadPart < (LONGLONG)(n + 1) * fr.QuadPart / 64) KeStallExecutionProcessor(20);
    }
    Log("CAMBIO: hecho sin sincronizar (6 s)");
    Barra(img[0], fondo, &antes[0], 0);
    Espera(1000);
    if (!Paso(7)) goto volver;

    /* 2) dos imagenes y cambio en el refresco */
    t0 = KeQueryPerformanceCounter(NULL);
    for (n = 0; n < 360; n++) {
        ULONG o = (n + 1) & 1, f = Fot(B), d;
        t = KeQueryPerformanceCounter(NULL);
        Barra(img[o], fondo, &antes[o], Donde(n));
        d = (ULONG)((KeQueryPerformanceCounter(NULL).QuadPart - t.QuadPart) * 1000000 / fr.QuadPart);
        dib += d; peor = max(peor, d);
        if (Fot(B) != f) lento++;
        if (!Cambiar(B, fis[o]) && ++malos > 20) { Log("CAMBIO: demasiados fallos"); break; }
    }
    t1 = KeQueryPerformanceCounter(NULL);
    if (n) {
        ULONG ms = (ULONG)((t1.QuadPart - t0.QuadPart) * 1000 / fr.QuadPart);
        Log("CAMBIO: %u cambios en %u ms = %u,%u por segundo; fuera de su refresco %u; dibujo tarde %u", n, ms, n * 1000 / max(ms, 1), n * 10000 / max(ms, 1) % 10, malos, lento);
        Log("CAMBIO: dibujar la barra %u us de media, %u la peor", dib / n, peor);
        if (n == 360 && !malos) Log("CAMBIO: VSYNC FUNCIONA");
    }
    Espera(500);
volver:
    for (ULONG i = 0; i < 5 && !vuelto; i++) vuelto = Cambiar(B, win);
    Log("CAMBIO: vuelta a la imagen de Windows: %s (%08X)", vuelto ? "bien" : "NO", R32(B, VIG + 0xA4));
    for (ULONG i = 0; i < 3; i++) OtroFot(B);
fin:
    if (en != 3) W32(B, INTF + 0xA8, en);
    if (orig) MmUnmapIoSpace(orig, TAM_B);
    if (fondo) ExFreePoolWithTag(fondo, ETIQ);
    for (ULONG i = 0; i < 2; i++) if (img[i]) MmUnmapIoSpace(img[i], TAM_B);
    MmUnmapIoSpace(m, 0x72000);
}

static NTSTATUS EvtPrepare(WDFDEVICE D, WDFCMRESLIST Raw, WDFCMRESLIST Tr)
{
    DECLARE_CONST_UNICODE_STRING(nFase, L"Fase");
    DECLARE_CONST_UNICODE_STRING(nPaso, L"Paso");
    ULONG fase = ParamLee(&nFase, 0), paso = ParamLee(&nPaso, 0);
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(Raw); UNREFERENCED_PARAMETER(Tr);
    Log("---- T500Pantalla: fase %u ----", fase);
    if (paso) { Log("la vez anterior se corto en el paso %u; no se hace nada (para repetir: Parameters\\Paso = 0)", paso); return STATUS_SUCCESS; }
    if (fase >= 1 && Paso(1)) {
        if (HayRelojes() && Paso(2)) { if (fase == 1) MirarDpu(); else ProbarCambio(); }
        Paso(0);
    }
    Log("fin");
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pnp; WDFDEVICE dev;
    UNREFERENCED_PARAMETER(Driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pnp);
    pnp.EvtDevicePrepareHardware = EvtPrepare;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pnp);
    return WdfDeviceCreate(&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG cfg;
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}
