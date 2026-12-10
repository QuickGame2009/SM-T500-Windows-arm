/*
 * pmic.c — diagnóstico de solo lectura del PMI632 por SPMI (ver pmic.h).
 *
 * Protocolo del árbitro v5 tomado de Linux drivers/spmi/spmi-pmic-arb.c:
 *   - core + 0x900 + 4*n : tabla APID -> PPID (bits 19:8 = SID<<8 | periférico)
 *   - cnfg + 0x700 + 4*n : propietario (EE) de cada APID (bits 2:0)
 *   - obsrvr + 0x10000*ee + 0x80*apid : canal de lectura
 *        +0x00 CMD   = (opcode << 27) | (dirección baja << 4) | (bytes - 1)
 *        +0x08 STATUS  bit0 hecho, bit1 fallo, bit2 denegado, bit3 descartado
 *        +0x18 RDATA0
 * Registros del cargador y del QG: smb5-reg.h y qg-reg.h del kernel de Samsung.
 */
#include <ntddk.h>
#include <wdf.h>
#include "device.h"
#include "pmic.h"
#include "util.h"

#define SPMI_CORE_PHYS    0x01C40000ULL
#define SPMI_CORE_LEN     0x1100
#define SPMI_CNFG_PHYS    0x01C0A000ULL
#define SPMI_CNFG_LEN     0x1000
#define SPMI_OBS_PHYS     0x03E00000ULL     /* EE 0 */
#define SPMI_OBS_LEN      0x10000
#define ARB_VERSION       0x0000
#define ARB_APID_MAP(n)   (0x900 + 4 * (n))
#define ARB_OWNER(n)      (0x700 + 4 * (n))
#define ARB_MAX_APID      ((SPMI_CORE_LEN - 0x900) / 4)
#define OBS_CMD           0x00
#define OBS_STATUS        0x08
#define OBS_RDATA0        0x18
#define OP_EXT_READL      1u

#define PMI_SID           2

/* Periféricos del PMI632 que se leen (dirección alta). */
static const UCHAR PmicPeriphs[] = { 0x10, 0x11, 0x12, 0x13, 0x15, 0x16, 0x48 };
static const char *PmicNames[]   = { "CHGR", "DCDC", "BATIF", "USBIN", "TYPEC", "MISC", "QG" };
#define NPERIPH (sizeof(PmicPeriphs) / sizeof(PmicPeriphs[0]))

/* Registros de estado que se vigilan (se registra cualquier cambio). */
static const USHORT Watch[] = {
    0x1006, 0x1007, 0x1010,           /* estado de carga 1/2, RT del cargador */
    0x110B, 0x1110, 0x1140,           /* power path, RT del DCDC, OTG */
    0x1210,                           /* RT de BATIF (batería presente, temperatura) */
    0x1308, 0x1310, 0x1340,           /* APSD, RT de USBIN (bit4 = enchufado), suspend */
    0x1506, 0x1508, 0x1509, 0x150B,   /* Type-C: sink, source, máquina, misc */
    0x150F, 0x1510, 0x1544,           /* micro-USB, RT de Type-C, modo configurado */
    0x4808,                           /* estado del QG */
};
#define NWATCH (sizeof(Watch) / sizeof(Watch[0]))

static KSTART_ROUTINE PmicThread;

static ULONG ParamGet(PCWSTR Name, ULONG Default)
{
    ULONG value = Default;
    WDFKEY key = NULL;
    UNICODE_STRING name;
    RtlInitUnicodeString(&name, Name);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_READ,
                                                      WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        ULONG v = 0;
        if (NT_SUCCESS(WdfRegistryQueryULong(key, &name, &v))) value = v;
        WdfRegistryClose(key);
    }
    return value;
}

static VOID ParamSet(PCWSTR Name, ULONG Value, BOOLEAN Remove)
{
    WDFKEY key = NULL;
    UNICODE_STRING name;
    RtlInitUnicodeString(&name, Name);
    if (NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), KEY_SET_VALUE | KEY_QUERY_VALUE,
                                                      WDF_NO_OBJECT_ATTRIBUTES, &key))) {
        if (Remove) (VOID)WdfRegistryRemoveValue(key, &name);
        else        (VOID)WdfRegistryAssignULong(key, &name, Value);
        (VOID)ZwFlushKey(WdfRegistryWdmGetHandle(key));
        WdfRegistryClose(key);
    }
}

static ULONG Rd32(PUCHAR b, ULONG o) { return READ_REGISTER_ULONG((volatile ULONG *)(b + o)); }

static PUCHAR MapPhys(ULONGLONG Phys, SIZE_T Len)
{
    PHYSICAL_ADDRESS pa; pa.QuadPart = (LONGLONG)Phys;
    return (PUCHAR)MmMapIoSpaceEx(pa, Len, PAGE_READWRITE | PAGE_NOCACHE);
}

static VOID Unmap(PMIC_STATE *p)
{
    if (p->Core)   { MmUnmapIoSpace(p->Core, SPMI_CORE_LEN);  p->Core = NULL; }
    if (p->Cnfg)   { MmUnmapIoSpace(p->Cnfg, SPMI_CNFG_LEN);  p->Cnfg = NULL; }
    if (p->Obsrvr) { MmUnmapIoSpace(p->Obsrvr, SPMI_OBS_LEN); p->Obsrvr = NULL; }
}

/* Tabla APID: como pmic_arb_read_apid_map_v5 (prefiere la entrada cuyo dueño es el EE 0). */
static VOID FindApids(PMIC_STATE *p)
{
    for (ULONG i = 0; i < NPERIPH; i++) p->Apid[i] = 0xFFFF;
    for (ULONG n = 0; n < ARB_MAX_APID; n++) {
        ULONG reg = Rd32(p->Core, ARB_APID_MAP(n));
        if (!reg) continue;
        ULONG ppid = (reg >> 8) & 0xFFF;
        if ((ppid >> 8) != PMI_SID) continue;
        ULONG owner = Rd32(p->Cnfg, ARB_OWNER(n)) & 7;
        for (ULONG i = 0; i < NPERIPH; i++) {
            if ((ppid & 0xFF) != PmicPeriphs[i]) continue;
            HxLog("PMIC: APID %u -> SID%u %s (0x%02X00) dueño=EE%u irq=%u",
                  n, PMI_SID, PmicNames[i], PmicPeriphs[i], owner, (reg >> 24) & 1);
            if (p->Apid[i] == 0xFFFF || owner == 0) p->Apid[i] = (USHORT)n;
        }
    }
}

static LONG PeriphIndex(USHORT Addr)
{
    for (ULONG i = 0; i < NPERIPH; i++)
        if (PmicPeriphs[i] == (Addr >> 8)) return (LONG)i;
    return -1;
}

/* Lee Len (1..4) bytes de SID 2 a partir de Addr. Devuelve FALSE si falla. */
static BOOLEAN SpmiRead(PMIC_STATE *p, USHORT Addr, UCHAR *Buf, ULONG Len)
{
    LONG i = PeriphIndex(Addr);
    if (i < 0 || p->Apid[i] == 0xFFFF || Len == 0 || Len > 4) return FALSE;
    ULONG off = 0x80u * p->Apid[i];
    ULONG cmd = (OP_EXT_READL << 27) | ((ULONG)(Addr & 0xFF) << 4) | ((Len - 1) & 7);
    WRITE_REGISTER_ULONG((volatile ULONG *)(p->Obsrvr + off + OBS_CMD), cmd);
    ULONG st = 0;
    for (ULONG t = 0; t < 1000; t++) {
        st = Rd32(p->Obsrvr, off + OBS_STATUS);
        if (st & 1) break;
        KeStallExecutionProcessor(1);
    }
    if (!(st & 1) || (st & 0xE)) return FALSE;
    ULONG d = Rd32(p->Obsrvr, off + OBS_RDATA0);
    for (ULONG k = 0; k < Len; k++) Buf[k] = (UCHAR)(d >> (8 * k));
    return TRUE;
}

static VOID DumpPeriph(PMIC_STATE *p, USHORT Base, ULONG Count)
{
    for (ULONG row = 0; row < Count; row += 16) {
        UCHAR b[16];
        for (ULONG k = 0; k < 16; k += 4)
            if (!SpmiRead(p, (USHORT)(Base + row + k), b + k, 4))
                b[k] = b[k + 1] = b[k + 2] = b[k + 3] = 0xEE;
        HxLog("PMIC: %04X: %02X %02X %02X %02X %02X %02X %02X %02X  %02X %02X %02X %02X %02X %02X %02X %02X",
              Base + row, b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
              b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    }
}

static const char *ChgState(UCHAR s)
{
    static const char *n[] = { "inhibida", "trickle", "precarga", "carga-rapida",
                                "taper", "terminada", "pausa", "desactivada" };
    return n[s & 7];
}

static const char *Apsd(UCHAR a)
{
    if (a & 0x40) return "QC3";
    if (a & 0x20) return "QC2";
    if (a & 0x10) return "flotante";
    if (a & 0x08) return "DCP(cargador)";
    if (a & 0x04) return "CDP";
    if (a & 0x02) return "OCP";
    if (a & 0x01) return "SDP(PC)";
    return "ninguno";
}

static VOID LogDecoded(PMIC_STATE *p, const UCHAR *w, BOOLEAN Changed)
{
    UCHAR v[4] = { 0 };
    LONG mv = -1, ma = 0;
    if (SpmiRead(p, 0x48C0, v, 4)) {
        ULONG vr = v[0] | ((ULONG)v[1] << 8);
        SHORT ir = (SHORT)(v[2] | ((USHORT)v[3] << 8));
        mv = (LONG)(((ULONGLONG)vr * 194637ULL) / 1000000ULL);
        ma = (LONG)(((LONGLONG)ir * 152588LL) / 1000000LL);
    }
    /* Índices en Watch[]: 0=1006 7=1308 8=1310 10=1506 11=1508 12=1509 13=150B 15=1510 16=1544 5=1140 */
    UCHAR misc = w[13];
    HxLog("PMIC:%s CC=%s %s orient=%u snk=%02X src=%02X sm=%02X | USBIN=%s APSD=%s | carga=%s st2=%02X | OTG=%u pp=%02X | modo=%02X | Vbat=%ld mV Ibat=%ld mA",
          Changed ? " CAMBIO" : "",
          (misc & 1) ? "conectado" : "libre",
          (misc & 1) ? ((misc & 0x40) ? "(tablet=SOURCE/host)" : "(tablet=SINK/carga)") : "",
          (misc >> 1) & 1, w[10], w[11], w[12],
          (w[8] & 0x10) ? "si" : "no", Apsd(w[7]),
          ChgState(w[0]), w[1], w[5] & 1, w[3], w[16], mv, ma);
}

static VOID PmicThread(PVOID Context)
{
    PDEVICE_CONTEXT c = (PDEVICE_CONTEXT)Context;
    PMIC_STATE *p = &c->Pmic;
    LARGE_INTEGER due;

    /* Que el táctil arranque primero. */
    due.QuadPart = -(LONGLONG)20 * 1000 * 10000;
    if (KeWaitForSingleObject(&p->Stop, Executive, KernelMode, FALSE, &due) == STATUS_SUCCESS)
        goto out;

    if (ParamGet(L"PmicGuard", 0)) {
        HxLog("PMIC: el arranque anterior se cortó leyendo el SPMI; diagnóstico desactivado (PmicDiag=0)");
        ParamSet(L"PmicDiag", 0, FALSE);
        ParamSet(L"PmicGuard", 0, TRUE);
        goto out;
    }

    p->Core = MapPhys(SPMI_CORE_PHYS, SPMI_CORE_LEN);
    p->Cnfg = MapPhys(SPMI_CNFG_PHYS, SPMI_CNFG_LEN);
    p->Obsrvr = MapPhys(SPMI_OBS_PHYS, SPMI_OBS_LEN);
    if (!p->Core || !p->Cnfg || !p->Obsrvr) { HxLog("PMIC: no se pudo mapear el SPMI"); goto out; }

    ParamSet(L"PmicGuard", 1, FALSE);
    HxLog("PMIC: ANTES de leer el árbitro SPMI");
    ULONG ver = Rd32(p->Core, ARB_VERSION);
    HxLog("PMIC: versión del árbitro %08X", ver);
    if (ver < 0x50000000 || ver >= 0x60000000) {
        HxLog("PMIC: no es un árbitro v5; se para");
        ParamSet(L"PmicGuard", 0, TRUE);
        goto out;
    }
    FindApids(p);
    for (ULONG i = 0; i < NPERIPH; i++)
        if (p->Apid[i] == 0xFFFF) HxLog("PMIC: %s sin APID", PmicNames[i]);

    UCHAR id[4] = { 0 };
    HxLog("PMIC: ANTES de la primera lectura SPMI");
    BOOLEAN ok = SpmiRead(p, 0x1004, id, 2);
    ParamSet(L"PmicGuard", 0, TRUE);
    HxLog("PMIC: primera lectura %s: CHGR tipo=%02X subtipo=%02X", ok ? "OK" : "FALLIDA", id[0], id[1]);
    if (!ok) goto out;

    /* Volcado inicial de los bloques del cargador y del QG. */
    DumpPeriph(p, 0x1000, 0x60);
    DumpPeriph(p, 0x1100, 0x60);
    DumpPeriph(p, 0x1200, 0x60);
    DumpPeriph(p, 0x1300, 0x60);
    DumpPeriph(p, 0x1500, 0x80);
    DumpPeriph(p, 0x1600, 0x60);
    DumpPeriph(p, 0x4800, 0x60);
    DumpPeriph(p, 0x48C0, 0x10);

    ULONG ms = ParamGet(L"PmicMs", 1000);
    if (ms < 100) ms = 100;
    UCHAR prev[NWATCH], cur[NWATCH];
    RtlFillMemory(prev, sizeof(prev), 0xEE);
    ULONG ticks = 0, errs = 0;
    for (;;) {
        BOOLEAN changed = FALSE;
        for (ULONG k = 0; k < NWATCH; k++) {
            if (!SpmiRead(p, Watch[k], &cur[k], 1)) { cur[k] = 0xEE; errs++; }
            if (cur[k] != prev[k]) changed = TRUE;
        }
        if (changed) {
            HxLog("PMIC: 1006=%02X 1007=%02X 1010=%02X 110B=%02X 1110=%02X 1140=%02X 1210=%02X 1308=%02X 1310=%02X 1340=%02X",
                  cur[0], cur[1], cur[2], cur[3], cur[4], cur[5], cur[6], cur[7], cur[8], cur[9]);
            HxLog("PMIC: 1506=%02X 1508=%02X 1509=%02X 150B=%02X 150F=%02X 1510=%02X 1544=%02X 4808=%02X errores=%u",
                  cur[10], cur[11], cur[12], cur[13], cur[14], cur[15], cur[16], cur[17], errs);
            LogDecoded(p, cur, TRUE);
            RtlCopyMemory(prev, cur, sizeof(prev));
        } else if ((++ticks % (30000 / ms + 1)) == 0) {
            LogDecoded(p, cur, FALSE);   /* cada ~30 s: tensión y corriente */
        }
        due.QuadPart = -(LONGLONG)ms * 10000;
        if (KeWaitForSingleObject(&p->Stop, Executive, KernelMode, FALSE, &due) == STATUS_SUCCESS)
            break;
    }

out:
    Unmap(p);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

NTSTATUS PmicStart(PDEVICE_CONTEXT c)
{
    PMIC_STATE *p = &c->Pmic;
    if (p->Running) return STATUS_SUCCESS;
    if (!ParamGet(L"PmicDiag", 1)) { HxLog("PMIC: desactivado (PmicDiag=0)"); return STATUS_SUCCESS; }

    KeInitializeEvent(&p->Stop, NotificationEvent, FALSE);
    HANDLE h;
    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    NTSTATUS s = PsCreateSystemThread(&h, THREAD_ALL_ACCESS, &oa, NULL, NULL, PmicThread, c);
    if (!NT_SUCCESS(s)) { HxLog("PMIC: no se pudo crear el hilo (%08X)", s); return s; }
    s = ObReferenceObjectByHandle(h, THREAD_ALL_ACCESS, *PsThreadType, KernelMode,
                                  (PVOID *)&p->Thread, NULL);
    ZwClose(h);
    if (!NT_SUCCESS(s)) { p->Thread = NULL; return s; }
    p->Running = TRUE;
    return STATUS_SUCCESS;
}

VOID PmicStop(PDEVICE_CONTEXT c)
{
    PMIC_STATE *p = &c->Pmic;
    if (!p->Running) return;
    KeSetEvent(&p->Stop, IO_NO_INCREMENT, FALSE);
    if (p->Thread) {
        KeWaitForSingleObject(p->Thread, Executive, KernelMode, FALSE, NULL);
        ObDereferenceObject(p->Thread);
        p->Thread = NULL;
    }
    p->Running = FALSE;
}
