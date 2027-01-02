/*
 * T500Gpu - primeros pasos con la GPU (Adreno 610) del SM-T500: darle corriente y relojes, comprobar que contesta y apagarla.
 * El proyecto T500Gpu (dispositivo, .inf y la idea de ir por etapas con una guarda) es de abujcec.
 *
 * No hace nada por si solo.  Parameters\Etapa dice hasta donde llegar la proxima vez que arranque el dispositivo; se pone a 0 antes de
 * empezar, asi que nunca se repite al encender la tablet.
 *   1  reloj de configuracion y leer (sin cambiar nada) el controlador de relojes de la GPU
 *   2  corriente de la parte comun (CX) y sus relojes; leer el SMMU de la GPU
 *   3  corriente del nucleo (GX) y su reloj, a 19,2 MHz: no hace falta pedir tension
 *   4  leer el estado de la GPU y escribir y releer sus registros de notas (CP_SCRATCH), que no hacen nada
 *   5  darle memoria (SMMU de la GPU), su microcodigo (SQE) y la primera orden: CP_ME_INIT
 *   6  firmware firmado (a610_zap, lo comprueba TrustZone), salir del modo seguro y que la GPU escriba en la RAM
 *   7  motor 2D: rellenar, copiar y girar imagenes de 2000x1200 (dosd.h)
 *   8  lo mismo con el nucleo a 200 MHz, y un dibujo
 *   9  parte 3D: un triangulo y unos cubos, con ordenes y programas hechos por Mesa (tresd.h)
 *  10  a sus velocidades normales, con su tension: 320, 465, 600 y 745 MHz (velocidad.h)
 * De la 5 en adelante estan en orden.h y usan el firmware de la propia tablet, en C:\Windows\T500Gpu (es de Qualcomm y Samsung: no se distribuye).
 * Al acabar se deshace todo.  Parameters\Paso guarda en disco por donde va: si la tablet se cuelga, dice donde.
 * La A610 no tiene un registro con su numero de modelo (en Android y Linux sale del DTB: 0x06010000).
 * Referencias (Linux): gpucc-sm6115.c, gcc-sm6115.c, gdsc.c, a6xx_gpu.c (a6xx_pm_resume), a6xx.xml, sm6115.dtsi.
 * Registro: C:\Windows\T500Gpu.log
 */
#include <ntifs.h>
#include <wdf.h>
#include <ntstrsafe.h>
#define T500_LOG L"\\SystemRoot\\T500Gpu.log"
#define T500_LOG_OPC FILE_WRITE_THROUGH
#include "../common/t500log.h"
static BOOLEAN g_Servicio, g_Callado;       /* para los programas (servicio.h); ya encendida antes en este arranque: sin registro */
#define Log(...) do { if (!g_Callado) (Log)(__VA_ARGS__); } while (0)

DRIVER_INITIALIZE DriverEntry;

#define R32(b, o)    READ_REGISTER_ULONG((volatile ULONG *)((b) + (o)))
#define W32(b, o, v) WRITE_REGISTER_ULONG((volatile ULONG *)((b) + (o)), (v))

static PUCHAR g_Gcc, g_Cc, g_Gpu, g_Smmu;

static ULONG Param(PCUNICODE_STRING N, ULONG Defecto)
{
    WDFKEY k; ULONG v = Defecto;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        if (!NT_SUCCESS(WdfRegistryQueryULong(k, N, &v))) v = Defecto;
        WdfRegistryClose(k);
    }
    return v;
}

static BOOLEAN ParamPon(PCUNICODE_STRING N, ULONG V)
{
    WDFKEY k; BOOLEAN ok = FALSE;
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ | KEY_WRITE, WDF_NO_OBJECT_ATTRIBUTES, &k))) {
        ok = NT_SUCCESS(WdfRegistryAssignULong(k, N, V)) && NT_SUCCESS(ZwFlushKey(WdfRegistryWdmGetHandle(k)));
        WdfRegistryClose(k);
    }
    return ok;
}

/* Antes de cada cosa que podria colgar la tablet */
static VOID Paso(ULONG N, PCSTR Que)
{
    DECLARE_CONST_UNICODE_STRING(n, L"Paso");
    if (g_Callado) return;
    ParamPon(&n, N);
    Log("[%u] %s", N, Que);
}

static PUCHAR Mapa(ULONG Fis, SIZE_T Tam)
{
    PHYSICAL_ADDRESS p;
    p.QuadPart = Fis;
    return (PUCHAR)MmMapIoSpaceEx(p, Tam, PAGE_READWRITE | PAGE_NOCACHE);
}

static BOOLEAN Espera31(PUCHAR B, ULONG Off, BOOLEAN Puesto)
{
    for (ULONG i = 0; i < 1000; i++) {
        if ((R32(B, Off) >> 31) == (ULONG)(Puesto != FALSE)) return TRUE;
        KeStallExecutionProcessor(5);
    }
    return FALSE;
}

/* ---------------- lo que se enciende, para apagarlo al reves ---------------- */
typedef struct { PUCHAR *B; ULONG Off, Bit; BOOLEAN Mirar; PCSTR Que; } RELOJ;     /* Mirar: el bit 31 dice si anda (BRANCH_HALT) */
static const RELOJ g_Relojes[] = {
    /* 1: GCC, el camino hasta la GPU */
    { &g_Gcc, 0x36004, 0, TRUE,  "gcc_gpu_cfg_ahb" },
    /* 2: GCC, su camino a la RAM, y la parte comun */
    { &g_Gcc, 0x79004, 15, FALSE, "gcc_gpu_gpll0" },   { &g_Gcc, 0x79004, 31, FALSE, "gcc_gpu_throttle_core" },
    { &g_Gcc, 0x71154, 0, FALSE, "gcc_bimc_gpu_axi" }, { &g_Gcc, 0x3600C, 0, FALSE, "gcc_gpu_memnoc_gfx" },
    { &g_Cc, 0x1078, 0, FALSE, "ahb" }, { &g_Cc, 0x107C, 0, FALSE, "crc_ahb" }, { &g_Cc, 0x1004, 0, FALSE, "cxo_aon" }, { &g_Cc, 0x109C, 0, TRUE, "cxo" },
    { &g_Cc, 0x1098, 0, TRUE, "cx_gmu" }, { &g_Cc, 0x5000, 0, FALSE, "voto_smmu" },
    { &g_Gcc, 0x36018, 0, FALSE, "gcc_gpu_snoc_dvm" },      /* solo anda con CX ya encendido (medido el 23-dic) */
    /* 3: el nucleo */
    { &g_Cc, 0x1060, 0, FALSE, "gx_cxo" }, { &g_Cc, 0x10A4, 0, FALSE, "cx_gfx3d" }, { &g_Cc, 0x1054, 0, FALSE, "gx_gfx3d" },
};
static BOOLEAN g_Mio[ARRAYSIZE(g_Relojes)];     /* los que estaban apagados: solo esos se apagan luego */
static BOOLEAN g_Cx, g_Gx;

static BOOLEAN Reloj(ULONG I)
{
    const RELOJ *r = &g_Relojes[I];
    const ULONG a = R32(*r->B, r->Off);
    if (!(a & (1u << r->Bit))) { W32(*r->B, r->Off, a | (1u << r->Bit)); g_Mio[I] = TRUE; }
    KeStallExecutionProcessor(10);
    if (r->Mirar && !(R32(*r->B, r->Off) & 2) && !Espera31(*r->B, r->Off, FALSE)) { Log("  el reloj %s no arranca (%08X)", r->Que, R32(*r->B, r->Off)); return FALSE; }
    Log("  %s: %08X -> %08X", r->Que, a, R32(*r->B, r->Off));
    return TRUE;
}
static BOOLEAN Relojes(ULONG De, ULONG A) { for (; De <= A; De++) if (!Reloj(De)) return FALSE; return TRUE; }

static BOOLEAN Corriente(ULONG Gdsc, ULONG Estado, PCSTR Que)
{
    const ULONG a = R32(g_Cc, Gdsc);
    BOOLEAN ok;
    W32(g_Cc, Gdsc, a & ~3u);           /* bit 0: apagar; bit 1: que mande el hardware */
    ok = Espera31(g_Cc, Estado, TRUE);
    KeStallExecutionProcessor(5);
    Log("  corriente %s: %08X -> %08X (estado %08X): %s", Que, a, R32(g_Cc, Gdsc), R32(g_Cc, Estado), ok ? "bien" : "NO ENCIENDE");
    return ok;
}

static BOOLEAN Rcg(ULONG Cmd, ULONG Cfg)
{
    W32(g_Cc, Cmd + 4, Cfg);
    W32(g_Cc, Cmd, R32(g_Cc, Cmd) | 1);
    for (ULONG i = 0; i < 500; i++) { if (!(R32(g_Cc, Cmd) & 1)) return TRUE; KeStallExecutionProcessor(1); }
    Log("  el reloj %X no cambia (%08X)", Cmd, R32(g_Cc, Cmd));
    return FALSE;
}

static VOID Apagar(VOID)
{
    const ULONG n = ARRAYSIZE(g_Relojes);
    for (ULONG i = n; i-- > 12; ) if (g_Mio[i]) { W32(*g_Relojes[i].B, g_Relojes[i].Off, R32(*g_Relojes[i].B, g_Relojes[i].Off) & ~(1u << g_Relojes[i].Bit)); g_Mio[i] = FALSE; }
    if (g_Gx) { W32(g_Cc, 0x100C, R32(g_Cc, 0x100C) | 1); Log("  nucleo apagado: %s", Espera31(g_Cc, 0x100C, FALSE) ? "bien" : "no lo confirma"); W32(g_Cc, 0x1508, R32(g_Cc, 0x1508) | 1); g_Gx = FALSE; }
    for (ULONG i = 12; i-- > 5; ) if (g_Mio[i]) { W32(*g_Relojes[i].B, g_Relojes[i].Off, R32(*g_Relojes[i].B, g_Relojes[i].Off) & ~(1u << g_Relojes[i].Bit)); g_Mio[i] = FALSE; }
    if (g_Cx) { W32(g_Cc, 0x106C, R32(g_Cc, 0x106C) | 1); Log("  parte comun apagada: %s", Espera31(g_Cc, 0x1540, FALSE) ? "bien" : "no lo confirma"); g_Cx = FALSE; }
    for (ULONG i = 5; i-- > 0; ) if (g_Mio[i]) { W32(*g_Relojes[i].B, g_Relojes[i].Off, R32(*g_Relojes[i].B, g_Relojes[i].Off) & ~(1u << g_Relojes[i].Bit)); g_Mio[i] = FALSE; }
}

#include "orden.h"

/* ---------------- las etapas ---------------- */
static BOOLEAN Etapas(ULONG Hasta)
{
    ULONG v[8], bien = 0, fus;
    PUCHAR q;
    g_Gcc = Mapa(0x01400000, 0x80000); g_Cc = Mapa(0x05990000, 0x9000);
    if (!g_Gcc || !g_Cc) { Log("no se pueden mapear los relojes"); return FALSE; }

    Paso(11, "reloj de configuracion");
    if (!Relojes(0, 0)) return FALSE;
    Paso(12, "leer el controlador de relojes de la GPU");
    Log("  corrientes: CX %08X (%08X), GX %08X, aislar %08X; PLL0 %08X, PLL1 %08X; nucleo %08X %08X", R32(g_Cc, 0x106C), R32(g_Cc, 0x1540), R32(g_Cc, 0x100C), R32(g_Cc, 0x1508),
        R32(g_Cc, 0), R32(g_Cc, 0x100), R32(g_Cc, 0x101C), R32(g_Cc, 0x1020));
    if ((q = Mapa(0x01B46000, 0x1000)) != NULL) { fus = R32(q, 4); Log("  clase de velocidad (fusibles): %u", (fus >> 21) & 0xFF); MmUnmapIoSpace(q, 0x1000); }
    if (Hasta < 2) return TRUE;

    Paso(21, "relojes de su camino a la RAM");
    if (!Relojes(1, 4)) return FALSE;
    Paso(22, "corriente de la parte comun (CX)");
    g_Cx = TRUE;
    if (!Corriente(0x106C, 0x1540, "CX")) return FALSE;
    Paso(23, "relojes de la parte comun");
    if (!Rcg(0x1120, (5u << 8) | 5) || !Relojes(5, 11)) return FALSE;       /* GMU: GPLL0 / 3 = 200 MHz */
    Paso(24, "leer el SMMU de la GPU");
    if ((g_Smmu = Mapa(0x059A0000, 0x10000)) != NULL)
        Log("  SMMU: ID0 %08X, ID1 %08X, ID2 %08X, ID7 %08X, CR0 %08X", R32(g_Smmu, 0x20), R32(g_Smmu, 0x24), R32(g_Smmu, 0x28), R32(g_Smmu, 0x3C), R32(g_Smmu, 0));
    if (Hasta < 3) return TRUE;

    Paso(31, "corriente del nucleo (GX)");
    W32(g_Cc, 0x1008, R32(g_Cc, 0x1008) | 1); KeStallExecutionProcessor(2); W32(g_Cc, 0x1008, R32(g_Cc, 0x1008) & ~1u);
    W32(g_Cc, 0x1508, R32(g_Cc, 0x1508) & ~1u);
    g_Gx = TRUE;
    if (!Corriente(0x100C, 0x100C, "GX")) return FALSE;
    Paso(32, "reloj del nucleo a 19,2 MHz");
    if (!Rcg(0x101C, 0)) return FALSE;
    W32(g_Cc, 0x1054, R32(g_Cc, 0x1054) | (1u << 14) | (1u << 13));         /* que su memoria no se apague */
    if (!Relojes(12, 14)) return FALSE;
    if (Hasta < 4) return TRUE;

    Paso(41, "leer el estado de la GPU");
    g_Gpu = Mapa(0x05900000, 0x40000);
    if (!g_Gpu) return FALSE;
    Log("  RBBM_STATUS %08X", R32(g_Gpu, 0x210 * 4));
    Log("  RBBM_INT_0_STATUS %08X", R32(g_Gpu, 0x201 * 4));
    Paso(42, "escribir y releer sus registros de notas");
    for (ULONG i = 0; i < 8; i++) W32(g_Gpu, (0x883 + i) * 4, 0xA6100000 + i * 0x1111);
    for (ULONG i = 0; i < 8; i++) { v[i] = R32(g_Gpu, (0x883 + i) * 4); bien += v[i] == 0xA6100000 + i * 0x1111; }
    Log("  leido: %08X %08X %08X %08X %08X %08X %08X %08X", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
    for (ULONG i = 0; i < 8; i++) W32(g_Gpu, (0x883 + i) * 4, 0);
    Log(bien == 8 ? "LA GPU CONTESTA: guarda y devuelve lo que se le escribe" : "la GPU no guarda lo que se le escribe (%u de 8)", bien);
    if (bien != 8 || Hasta < 5) return bien == 8;
    return Ordenes(Hasta);
}

static VOID Desmapear(VOID)
{
    if (g_Gpu) { MmUnmapIoSpace(g_Gpu, 0x40000); g_Gpu = NULL; }
    if (g_Smmu) { MmUnmapIoSpace(g_Smmu, 0x10000); g_Smmu = NULL; }
    if (g_Cc) { MmUnmapIoSpace(g_Cc, 0x9000); g_Cc = NULL; }
    if (g_Gcc) { MmUnmapIoSpace(g_Gcc, 0x80000); g_Gcc = NULL; }
}

#include "servicio.h"

/* La tablet se duerme o se apaga */
static NTSTATUS EvtD0Exit(WDFDEVICE D, WDF_POWER_DEVICE_STATE S)
{
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S);
    WdfWaitLockAcquire(g_Candado, NULL);
    if (g_Encendida) { if (Hecho() != g_Mandado) Colgada("la tablet se duerme"); else ApagarGpu(); }
    WdfWaitLockRelease(g_Candado);
    return STATUS_SUCCESS;
}

static NTSTATUS EvtD0Entry(WDFDEVICE D, WDF_POWER_DEVICE_STATE S)
{
    GROUP_AFFINITY una = { 0 }, vieja;
    DECLARE_CONST_UNICODE_STRING(nE, L"Etapa");
    DECLARE_CONST_UNICODE_STRING(nP, L"Paso");
    const ULONG hasta = Param(&nE, 0), antes = Param(&nP, 0);
    BOOLEAN ok;
    UNREFERENCED_PARAMETER(D); UNREFERENCED_PARAMETER(S);
    if (antes) Log("OJO: la vez anterior se corto en el paso %u", antes);
    if (!hasta) { if (antes) ParamPon(&nP, 0); return STATUS_SUCCESS; }
    if (!ParamPon(&nE, 0)) { Log("no puedo apuntar que ya esta hecho: no hago nada"); return STATUS_SUCCESS; }
    Log("---- hasta la etapa %u ----", hasta);
    una.Mask = 1;
    g_Servicio = g_Callado = FALSE;
    KeSetSystemGroupAffinityThread(&una, &vieja);       /* con TrustZone, siempre desde el mismo nucleo */
    ok = Etapas(min(hasta, 10u));
    Paso(90, "apagar");
    OrdenesParar();
    if (g_Gcc && g_Cc) Apagar();
    Desmapear();
    OrdenesSoltar();
    KeRevertToUserGroupAffinityThread(&vieja);
    ParamPon(&nP, 0);
    Log("---- etapa %u: %s ----", hasta, ok ? "BIEN" : "MAL");
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDFDEVICE dev; WDF_FILEOBJECT_CONFIG fc; WDF_OBJECT_ATTRIBUTES at; NTSTATUS st;
    DECLARE_CONST_UNICODE_STRING(nombre, L"\\Device\\T500Gpu");
    DECLARE_CONST_UNICODE_STRING(quien, L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;BU)");        /* el sistema, administradores y usuarios */
    UNREFERENCED_PARAMETER(Driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp);
    pp.EvtDeviceD0Entry = EvtD0Entry;
    pp.EvtDeviceD0Exit = EvtD0Exit;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pp);
    WDF_FILEOBJECT_CONFIG_INIT(&fc, EvtAbrir, WDF_NO_EVENT_CALLBACK, EvtCerrar);
    WdfDeviceInitSetFileObjectConfig(Init, &fc, WDF_NO_OBJECT_ATTRIBUTES);
    WdfDeviceInitSetIoInCallerContextCallback(Init, EvtEnElPrograma);
    if (!NT_SUCCESS(st = WdfDeviceInitAssignName(Init, &nombre)) || !NT_SUCCESS(st = WdfDeviceInitAssignSDDLString(Init, &quien))) return st;
    WDF_OBJECT_ATTRIBUTES_INIT(&at);
    at.EvtCleanupCallback = ServicioFin;
    at.ExecutionLevel = WdfExecutionLevelPassive;
    if (!NT_SUCCESS(st = WdfDeviceCreate(&Init, &at, &dev))) return st;
    return ServicioInicio(dev);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG c;
    WDF_DRIVER_CONFIG_INIT(&c, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &c, WDF_NO_HANDLE);
}
