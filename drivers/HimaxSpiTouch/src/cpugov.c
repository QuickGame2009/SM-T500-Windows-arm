/*
 * cpugov.c — "gobernador" de frecuencia de la CPU, como el schedutil de Linux, para el bloque
 * qcom,cpufreq-hw del SM6115 (ver CpuFreqReport en pmic.c para los registros).
 *
 * Sin el PEP de Qualcomm Windows no pide nunca otra frecuencia: la UEFI deja los Silver (0-3) en
 * 1305 MHz y los Gold (4-7) en 300 MHz, por eso con 8 núcleos iba más lento.  Cada 50 ms se mira
 * la carga de cada núcleo (tiempo en reposo de SystemProcessorPerformanceInformation) y se pide
 * para cada grupo el escalón más bajo que cubre 1,25 x la carga del núcleo más ocupado del grupo.
 * Sube al momento y baja tras 3 muestras seguidas por debajo.  Los límites térmicos (LMh) los
 * aplica el propio hardware.
 *
 * Parámetros: CpuGov (1 = activo, por defecto; 0 = no tocar), CpuPerf0 / CpuPerf1 (índice fijo
 * para ese grupo en lugar del gobernador), CpuGovMs (periodo, por defecto 50).
 */
#include <ntddk.h>
#include <wdf.h>
#include "device.h"
#include "pmic.h"
#include "util.h"

typedef struct _SPPI {
    LARGE_INTEGER IdleTime, KernelTime, UserTime, DpcTime, InterruptTime;
    ULONG InterruptCount;
} SPPI;

NTSYSAPI NTSTATUS NTAPI ZwQuerySystemInformation(ULONG Class, PVOID Info, ULONG Len, PULONG Ret);
#define SystemProcessorPerformanceInformation 8

#define MAXCPU 8
#define NIDX   12

static PETHREAD g_GovThread;
static KEVENT   g_GovStop;
static BOOLEAN  g_GovRunning;

static ULONG GovParam(PCWSTR Name, ULONG Default)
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

static VOID GovSet(PCWSTR Name, ULONG Value, BOOLEAN Remove)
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

typedef struct {
    PUCHAR Base;
    ULONG  Mhz[NIDX];
    ULONG  N;          /* escalones distintos */
    ULONG  Cur;
    ULONG  Fixed;      /* 0xFFFFFFFF = gobernador */
    ULONG  Low;        /* muestras seguidas pidiendo menos */
} DOM;

static VOID SetIdx(DOM *d, ULONG i)
{
    if (i == d->Cur) return;
    WRITE_REGISTER_ULONG((volatile ULONG *)(d->Base + 0x920), i);
    d->Cur = i;
}

static VOID GovThread(PVOID Ctx)
{
    UNREFERENCED_PARAMETER(Ctx);
    static const ULONGLONG phys[2] = { 0x0F521000ULL, 0x0F523000ULL };
    DOM dom[2];
    RtlZeroMemory(dom, sizeof(dom));
    /* Guarda: si cambiar la frecuencia colgara o reiniciara la tablet, el siguiente arranque no lo hace. */
    if (GovParam(L"CpuGovGuard", 0)) {
        HxLog("GOV: el arranque anterior se cortó cambiando la frecuencia; gobernador desactivado (CpuGov=0)");
        GovSet(L"CpuGov", 0, FALSE);
        GovSet(L"CpuGovGuard", 0, TRUE);
        goto out;
    }
    GovSet(L"CpuGovGuard", 1, FALSE);
    for (ULONG d = 0; d < 2; d++) {
        PHYSICAL_ADDRESS pa; pa.QuadPart = (LONGLONG)phys[d];
        dom[d].Base = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
        if (!dom[d].Base) { HxLog("GOV: no se pudo mapear el dominio %u", d); goto out; }
        ULONG last = 0xFFFFFFFF;
        for (ULONG i = 0; i < NIDX; i++) {
            ULONG f = READ_REGISTER_ULONG((volatile ULONG *)(dom[d].Base + 0x110 + 32 * i));
            if (f == last) break;
            last = f;
            dom[d].Mhz[i] = (f >> 30) ? (f & 0xFF) * 192 / 10 : 300;
            dom[d].N = i + 1;
        }
        dom[d].Cur = READ_REGISTER_ULONG((volatile ULONG *)(dom[d].Base + 0x920));
        dom[d].Fixed = GovParam(d ? L"CpuPerf1" : L"CpuPerf0", 0xFFFFFFFF);
        if (dom[d].Fixed != 0xFFFFFFFF && dom[d].Fixed < dom[d].N) {
            dom[d].Cur = 0xFFFFFFFF; SetIdx(&dom[d], dom[d].Fixed);
        }
        HxLog("GOV: dominio %u: %u escalones, %u-%u MHz, %s", d, dom[d].N, dom[d].Mhz[0],
              dom[d].Mhz[dom[d].N ? dom[d].N - 1 : 0],
              dom[d].Fixed != 0xFFFFFFFF ? "fijo (CpuPerf)" : "gobernador");
    }

    ULONG ms = GovParam(L"CpuGovMs", 50);
    if (ms < 10) ms = 10;
    ULONG ncpu = KeQueryActiveProcessorCountEx(ALL_PROCESSOR_GROUPS);
    if (ncpu > MAXCPU) ncpu = MAXCPU;
    HxLog("GOV: activo con %u procesadores, cada %u ms", ncpu, ms);

    SPPI prev[MAXCPU], cur[MAXCPU];
    ULONG ret = 0;
    if (!NT_SUCCESS(ZwQuerySystemInformation(SystemProcessorPerformanceInformation, prev, sizeof(prev), &ret))) {
        HxLog("GOV: no se puede leer la carga de la CPU");
        goto out;
    }
    ULONG tick = 0, upSum[2] = { 0 }, changes[2] = { 0 };
    for (;;) {
        LARGE_INTEGER due; due.QuadPart = -(LONGLONG)ms * 10000;
        if (KeWaitForSingleObject(&g_GovStop, Executive, KernelMode, FALSE, &due) == STATUS_SUCCESS) break;
        if (!NT_SUCCESS(ZwQuerySystemInformation(SystemProcessorPerformanceInformation, cur, sizeof(cur), &ret)))
            continue;
        ULONG n = ret / sizeof(SPPI); if (n > ncpu) n = ncpu;
        ULONG load[2] = { 0, 0 };     /* carga máxima (%) de cada grupo */
        for (ULONG i = 0; i < n; i++) {
            LONGLONG idle = cur[i].IdleTime.QuadPart - prev[i].IdleTime.QuadPart;
            LONGLONG tot  = (cur[i].KernelTime.QuadPart - prev[i].KernelTime.QuadPart)
                          + (cur[i].UserTime.QuadPart - prev[i].UserTime.QuadPart);   /* Kernel incluye el reposo */
            ULONG l = (tot > 0) ? (ULONG)(100 - (idle * 100) / tot) : 0;
            if (l > 100) l = 100;
            ULONG d = (i < 4) ? 0 : 1;
            if (l > load[d]) load[d] = l;
            prev[i] = cur[i];
        }
        for (ULONG d = 0; d < 2; d++) {
            DOM *x = &dom[d];
            if (x->Fixed != 0xFFFFFFFF || !x->N) continue;
            /* objetivo: frecuencia actual * carga * 1,25 */
            ULONG curMhz = x->Mhz[x->Cur < x->N ? x->Cur : x->N - 1];
            ULONG target = curMhz * load[d] * 125 / 10000;
            ULONG want = x->N - 1;
            for (ULONG i = 0; i < x->N; i++) if (x->Mhz[i] >= target) { want = i; break; }
            if (load[d] >= 90) want = x->N - 1;                       /* saturado: al máximo */
            if (want > x->Cur || x->Cur >= x->N) { SetIdx(x, want); x->Low = 0; changes[d]++; }
            else if (want < x->Cur) { if (++x->Low >= 3) { SetIdx(x, want); x->Low = 0; changes[d]++; } }
            else x->Low = 0;
            upSum[d] += x->Cur;
        }
        if (++tick == 30000 / ms) { GovSet(L"CpuGovGuard", 0, TRUE); HxLog("GOV: 30 s sin problemas"); }
        if ((tick % (60000 / ms)) == 0) {   /* resumen cada minuto */
            ULONG t = 60000 / ms;
            HxLog("GOV: último minuto: Silver escalón medio %u.%u (ahora %u MHz, %u cambios), Gold escalón medio %u.%u (ahora %u MHz, %u cambios)",
                  upSum[0] / t, (upSum[0] * 10 / t) % 10, dom[0].Mhz[dom[0].Cur < dom[0].N ? dom[0].Cur : 0], changes[0],
                  upSum[1] / t, (upSum[1] * 10 / t) % 10, dom[1].Mhz[dom[1].Cur < dom[1].N ? dom[1].Cur : 0], changes[1]);
            upSum[0] = upSum[1] = changes[0] = changes[1] = 0;
        }
    }
out:
    for (ULONG d = 0; d < 2; d++) if (dom[d].Base) MmUnmapIoSpace(dom[d].Base, 0x1000);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

VOID CpuGovStart(VOID)
{
    if (g_GovRunning) return;
    if (GovParam(L"CpuGov", 1) == 0 || GovParam(L"CpuReport", 1) == 0) { HxLog("GOV: desactivado"); return; }
    KeInitializeEvent(&g_GovStop, NotificationEvent, FALSE);
    HANDLE h; OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    if (!NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, GovThread, NULL))) return;
    if (NT_SUCCESS(ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode, (PVOID *)&g_GovThread, NULL)))
        g_GovRunning = TRUE;
    ZwClose(h);
}

VOID CpuGovStop(VOID)
{
    if (!g_GovRunning) return;
    KeSetEvent(&g_GovStop, IO_NO_INCREMENT, FALSE);
    KeWaitForSingleObject(g_GovThread, Executive, KernelMode, FALSE, NULL);
    ObDereferenceObject(g_GovThread);
    g_GovThread = NULL;
    g_GovRunning = FALSE;
}
