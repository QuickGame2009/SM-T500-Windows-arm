/*
 * brillo.c — brillo de la pantalla.
 *
 * El panel (HX83102E, el mismo chip que el táctil) controla la retroiluminación por comandos DSI:
 * bl_ctrl_dcs, DCS 0x51 (SET_DISPLAY_BRIGHTNESS) con 2 bytes (12 bits, 0x02D..0xFFF; "inverted dbv"
 * = byte alto primero).  Windows usa el framebuffer de la UEFI (sin driver de pantalla), así que el
 * comando se manda directamente con el controlador DSI0 (0x05E94000) en modo "FIFO" (TPG DMA FIFO),
 * igual que dsi_ctrl_hw_cmn_kickoff_fifo_command() de Linux, en mitad del vídeo.
 *
 * Parámetros (Services\HimaxSpiTouch\Parameters):
 *   BrilloStage  0 = nada, 1 = solo leer y apuntar los registros del DSI (defecto), 2 = mandar el brillo
 *   Brillo       0..100 (%); se aplica cuando cambia (se mira cada 200 ms)
 *   (HKLM\\SOFTWARE\\T500Brillo\\Brillo, si existe, manda: lo escribe el regulador de la bandeja)
 *   BrilloLp     1 = mandar en modo de bajo consumo (LP) en vez de alta velocidad
 *   BrilloGuard  guarda: si el arranque anterior se cortó mandando el comando, pasa a BrilloStage=1
 */
#include <ntddk.h>
#include <wdf.h>
#include "device.h"
#include "pmic.h"
#include "util.h"

#define DSI0_PHYS            0x05E94000ULL
#define DSI_CTRL             0x0004
#define DSI_STATUS           0x0008
#define DSI_FIFO_STATUS      0x000C
#define DSI_VIDEO_MODE_CTRL  0x0010
#define DSI_CMD_DMA_CTRL     0x003C
#define DSI_DMA_CMD_OFFSET   0x0048
#define DSI_DMA_CMD_LENGTH   0x004C
#define DSI_TRIG_CTRL        0x0084
#define DSI_DMA_SW_TRIGGER   0x0090
#define DSI_INT_CTRL         0x0110
#define DSI_TPG_CTRL         0x015C
#define DSI_TPG_DMA_INIT     0x017C
#define DSI_TPG_FIFO_RESET   0x01EC

#define BL_MIN 0x02D
#define BL_MAX 0xFFF

static PUCHAR   g_Dsi;
static PETHREAD g_BrThread;
static KEVENT   g_BrStop;
static BOOLEAN  g_BrRunning;

static ULONG BrParam(PCWSTR Name, ULONG Default)
{
    ULONG value = Default; WDFKEY key = NULL; UNICODE_STRING name;
    RtlInitUnicodeString(&name, Name);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        ULONG v = 0;
        if (NT_SUCCESS(WdfRegistryQueryULong(key, &name, &v))) value = v;
        WdfRegistryClose(key);
    }
    return value;
}
static VOID BrSet(PCWSTR Name, ULONG Value, BOOLEAN Remove)
{
    WDFKEY key = NULL; UNICODE_STRING name;
    RtlInitUnicodeString(&name, Name);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE | KEY_QUERY_VALUE,
                                                      WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        if (Remove) (VOID)WdfRegistryRemoveValue(key, &name);
        else        (VOID)WdfRegistryAssignULong(key, &name, Value);
        (VOID)ZwFlushKey(WdfRegistryWdmGetHandle(key));
        WdfRegistryClose(key);
    }
}

/* Valor que escribe el regulador de la bandeja (T500Brillo.exe) sin permisos de administrador:
 * HKLM\SOFTWARE\T500Brillo\Brillo (la clave da escritura a Usuarios; la crea instalar-brillo.cmd).
 * Si existe, manda sobre Parameters\Brillo. */
static ULONG UserBrillo(VOID)
{
    UNICODE_STRING path = RTL_CONSTANT_STRING(L"\\Registry\\Machine\\SOFTWARE\\T500Brillo");
    UNICODE_STRING name = RTL_CONSTANT_STRING(L"Brillo");
    OBJECT_ATTRIBUTES oa; HANDLE k; ULONG v = 0xFFFFFFFF;
    InitializeObjectAttributes(&oa, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwOpenKey(&k, KEY_QUERY_VALUE, &oa))) return v;
    UCHAR buf[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 8]; ULONG len = 0;
    PKEY_VALUE_PARTIAL_INFORMATION pi = (PKEY_VALUE_PARTIAL_INFORMATION)buf;
    if (NT_SUCCESS(ZwQueryValueKey(k, &name, KeyValuePartialInformation, pi, sizeof(buf), &len)) &&
        pi->Type == REG_DWORD && pi->DataLength == 4)
        v = *(ULONG *)pi->Data;
    ZwClose(k);
    return v;
}

static ULONG R(ULONG o) { return READ_REGISTER_ULONG((volatile ULONG *)(g_Dsi + o)); }
static VOID  W(ULONG o, ULONG v) { WRITE_REGISTER_ULONG((volatile ULONG *)(g_Dsi + o), v); }

static VOID DumpRegs(PCSTR When)
{
    HxLog("BRILLO %s: CTRL %08X STATUS %08X FIFO %08X VIDEO %08X DMA_CTRL %08X TRIG %08X INT %08X TPG %08X",
          When, R(DSI_CTRL), R(DSI_STATUS), R(DSI_FIFO_STATUS), R(DSI_VIDEO_MODE_CTRL),
          R(DSI_CMD_DMA_CTRL), R(DSI_TRIG_CTRL), R(DSI_INT_CTRL), R(DSI_TPG_CTRL));
}

/* DCS long write (0x39): 51 hi lo.  Formato MSM: cabecera {wc_lo, wc_hi, tipo, 0x40|0x80 (con datos, último)}. */
static BOOLEAN SendBrightness(ULONG Level, BOOLEAN Lp)
{
    UCHAR b[8] = { 3, 0, 0x39, 0xC0, 0x51, (UCHAR)(Level >> 8), (UCHAR)(Level & 0xFF), 0xFF };
    ULONG w0 = b[0] | (b[1] << 8) | (b[2] << 16) | ((ULONG)b[3] << 24);
    ULONG w1 = b[4] | (b[5] << 8) | (b[6] << 16) | ((ULONG)b[7] << 24);

    ULONG ctrl = R(DSI_CTRL), trig = R(DSI_TRIG_CTRL), dma = R(DSI_CMD_DMA_CTRL);
    if (!(ctrl & 1)) { HxLog("BRILLO: el DSI está apagado (CTRL %08X)", ctrl); return FALSE; }

    W(DSI_TRIG_CTRL, (trig & ~0x7u) | 0x4);           /* disparo del DMA por software */
    W(DSI_CTRL, ctrl | (1u << 2));                     /* motor de comandos activo */
    W(DSI_TPG_CTRL, (1u << 1) | (1u << 2) | (0x3u << 16));
    W(DSI_TPG_DMA_INIT, w0);
    W(DSI_TPG_DMA_INIT, w1);                           /* 2 palabras: par, sin relleno */
    ULONG d = dma & ~((1u << 31) | (1u << 30) | (1u << 26));
    d |= (1u << 30) | (1u << 28);                      /* maestro, modo embebido */
    if (Lp) d |= (1u << 26);
    W(DSI_CMD_DMA_CTRL, d);
    W(DSI_DMA_CMD_OFFSET, 0);
    W(DSI_DMA_CMD_LENGTH, 8);
    KeMemoryBarrier();
    W(DSI_INT_CTRL, R(DSI_INT_CTRL) | 1u);            /* borrar DMA_DONE pendiente */
    W(DSI_DMA_SW_TRIGGER, 1);

    BOOLEAN done = FALSE;
    for (ULONG i = 0; i < 200 && !done; i++) {         /* hasta ~20 ms */
        if (R(DSI_INT_CTRL) & 1u) done = TRUE;
        else KeStallExecutionProcessor(100);
    }
    W(DSI_INT_CTRL, R(DSI_INT_CTRL) | 1u);
    W(DSI_TPG_CTRL, 0);
    W(DSI_TPG_FIFO_RESET, 1); KeStallExecutionProcessor(1); W(DSI_TPG_FIFO_RESET, 0);
    W(DSI_CMD_DMA_CTRL, dma);
    W(DSI_CTRL, ctrl);
    W(DSI_TRIG_CTRL, trig);
    return done;
}

static VOID BrThread(PVOID Ctx)
{
    UNREFERENCED_PARAMETER(Ctx);
    ULONG stage = BrParam(L"BrilloStage", 1);
    if (stage >= 2 && BrParam(L"BrilloGuard", 0)) {
        HxLog("BRILLO: el arranque anterior se cortó mandando el brillo; BrilloStage=1");
        BrSet(L"BrilloStage", 1, FALSE); BrSet(L"BrilloGuard", 0, TRUE);
        stage = 1;
    }
    PHYSICAL_ADDRESS pa; pa.QuadPart = (LONGLONG)DSI0_PHYS;
    g_Dsi = (PUCHAR)MmMapIoSpaceEx(pa, 0x400, PAGE_READWRITE | PAGE_NOCACHE);
    if (!g_Dsi) { HxLog("BRILLO: no se pudo mapear el DSI"); goto out; }
    DumpRegs("inicio");
    if (stage < 2) goto out;

    ULONG last = 0xFFFFFFFF, tick = 0;
    BOOLEAN guardOn = FALSE;
    for (;;) {
        ULONG pct = UserBrillo();
        if (pct == 0xFFFFFFFF) pct = BrParam(L"Brillo", 0xFFFFFFFF);
        if (pct != 0xFFFFFFFF && pct != last) {
            if (pct > 100) pct = 100;
            ULONG lvl = BL_MIN + (BL_MAX - BL_MIN) * pct / 100;
            if (!guardOn) { BrSet(L"BrilloGuard", 1, FALSE); guardOn = TRUE; tick = 0; }
            BOOLEAN ok = SendBrightness(lvl, BrParam(L"BrilloLp", 0) != 0);
            HxLog("BRILLO: %u %% -> nivel 0x%03X, %s", pct, lvl, ok ? "enviado (DMA_DONE)" : "SIN DMA_DONE");
            if (last == 0xFFFFFFFF) DumpRegs("tras el primer envío");
            last = pct;
        }
        if (guardOn && ++tick == 50) { BrSet(L"BrilloGuard", 0, TRUE); HxLog("BRILLO: 10 s sin problemas"); }
        LARGE_INTEGER due; due.QuadPart = -2000000LL;    /* 200 ms: el regulador responde al momento */
        if (KeWaitForSingleObject(&g_BrStop, Executive, KernelMode, FALSE, &due) == STATUS_SUCCESS) break;
    }
out:
    if (g_Dsi) { MmUnmapIoSpace(g_Dsi, 0x400); g_Dsi = NULL; }
    PsTerminateSystemThread(STATUS_SUCCESS);
}

VOID BrilloStart(VOID)
{
    if (g_BrRunning) return;
    if (BrParam(L"BrilloStage", 1) == 0) { HxLog("BRILLO: desactivado"); return; }
    KeInitializeEvent(&g_BrStop, NotificationEvent, FALSE);
    HANDLE h; OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    if (!NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, BrThread, NULL))) return;
    if (NT_SUCCESS(ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_BrThread, NULL)))
        g_BrRunning = TRUE;
    ZwClose(h);
}

VOID BrilloStop(VOID)
{
    if (!g_BrRunning) return;
    KeSetEvent(&g_BrStop, IO_NO_INCREMENT, FALSE);
    KeWaitForSingleObject(g_BrThread, Executive, KernelMode, FALSE, NULL);
    ObDereferenceObject(g_BrThread);
    g_BrThread = NULL;
    g_BrRunning = FALSE;
}
