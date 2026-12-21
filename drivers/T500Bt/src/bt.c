/*
 * T500Bt — Bluetooth WCN3990 del SM-T500 (SM6115).
 *
 * Fase 1 (21-dic-2026): encender las alimentaciones del chip.  Según el DT de Android (bt_wcn3990) son
 * pm6125 L9 (vdd-io), L16 (vdd-xtal), L17 (vdd-core) y L23 (vdd-pa).  Son reguladores del RPM (dueño EE4 en
 * el árbitro SPMI): Windows no puede escribirlos, hay que pedírselo al RPM como hace Linux:
 *
 *   GLINK RPM (drivers/rpmsg/qcom_glink_rpm.c + qcom_glink_native.c): dos colas en la RAM de mensajes del RPM
 *   (0x045F0000, 0x7000; tabla "grt0" en los últimos 256 bytes: ap2r = nosotros -> RPM, r2ap = RPM -> nosotros),
 *   cada una con tail, head y datos.  Aviso al RPM: bit 0 del registro IPC del APCS (0x0F111000 + 8).
 *   Protocolo: VERSION / VERSION_ACK, OPEN "rpm_requests" / OPEN_ACK, y datos con TX_DATA (sin intents).
 *
 *   Petición SMD-RPM (drivers/soc/qcom/smd-rpm.c, drivers/regulator/qcom_smd-regulator.c):
 *   "req\0" + {msg_id, estado activo 0, tipo "ldoa", n.º de LDO, longitud} + pares {clave, 4, valor}
 *   con "swen" = 1 (encender) y "uv" = microvoltios.  El RPM contesta "msg#" (y "err\0" si falla).
 *
 * Aquí no se usa la interrupción del RPM: se mira la cola cada milisegundo durante la petición.
 * Parámetros (Services\T500Bt\Parameters): Encender = 1 (por defecto) pide L16/L17/L23 al arrancar;
 * 0 = solo lee la tabla y no habla con el RPM.  Log: C:\Windows\T500Bt.log.
 */
#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>

#define RPM_MSG_RAM      0x045F0000ull
#define RPM_MSG_RAM_SIZE 0x7000
#define APCS_GLB         0x0F111000ull
#define APCS_IPC         0x8

#define RPM_TOC_SIZE  256
#define RPM_TOC_MAGIC 0x67727430   /* grt0 */
#define RPM_TX_FIFO_ID 0x61703272  /* ap2r */
#define RPM_RX_FIFO_ID 0x72326170  /* r2ap */

#define GLINK_CMD_VERSION      0
#define GLINK_CMD_VERSION_ACK  1
#define GLINK_CMD_OPEN         2
#define GLINK_CMD_CLOSE        3
#define GLINK_CMD_OPEN_ACK     4
#define GLINK_CMD_INTENT       5
#define GLINK_CMD_RX_DONE      6
#define GLINK_CMD_RX_INTENT_REQ 7
#define GLINK_CMD_RX_INTENT_REQ_ACK 8
#define GLINK_CMD_TX_DATA      9
#define GLINK_CMD_CLOSE_ACK    11
#define GLINK_CMD_TX_DATA_CONT 12
#define GLINK_CMD_READ_NOTIF   13
#define GLINK_CMD_RX_DONE_W_REUSE 14
#define GLINK_CMD_SIGNALS      15
#define GLINK_FEATURE_INTENTLESS 0x2

#define RPM_SERVICE_TYPE_REQUEST 0x00716572 /* "req\0" */
#define RPM_MSG_TYPE_ERR         0x00727265 /* "err\0" */
#define RPM_MSG_TYPE_MSG_ID      0x2367736d /* "msg#" */
#define QCOM_SMD_RPM_LDOA        0x616f646c /* "ldoa" */
#define RPM_KEY_SWEN             0x6e657773 /* "swen" */
#define RPM_KEY_UV               0x00007675 /* "uv" */

#define LCID 1

typedef struct _PIPE {
    volatile ULONG *Tail, *Head;
    volatile UCHAR *Fifo;
    ULONG Len;
} PIPE;

typedef struct _GLINK {
    PUCHAR Ram, Apcs;
    PIPE Rx, Tx;
    BOOLEAN VerOk, OpenAck;
    ULONG Rcid;
    BOOLEAN RespOk;
    LONG RespStatus;     /* 0 bien, 1 error del RPM */
    CHAR RespErr[32];
} GLINK;

/* ---------------- log ---------------- */
static VOID Log(PCSTR Fmt, ...)
{
    CHAR b[300];
    va_list a;
    LARGE_INTEGER t;
    TIME_FIELDS tf;
    size_t n0 = 0, n = 0;
    KeQuerySystemTime(&t);
    ExSystemTimeToLocalTime(&t, &t);
    RtlTimeToTimeFields(&t, &tf);
    RtlStringCbPrintfA(b, sizeof(b), "%02u:%02u:%02u ", tf.Hour, tf.Minute, tf.Second);
    RtlStringCbLengthA(b, sizeof(b), &n0);
    va_start(a, Fmt);
    RtlStringCbVPrintfA(b + n0, sizeof(b) - n0 - 2, Fmt, a);
    va_end(a);
    RtlStringCbCatA(b, sizeof(b), "\r\n");
    RtlStringCbLengthA(b, sizeof(b), &n);
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return;
    UNICODE_STRING us = RTL_CONSTANT_STRING(L"\\SystemRoot\\T500Bt.log");
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK io;
    HANDLE h;
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (NT_SUCCESS(ZwCreateFile(&h, FILE_APPEND_DATA | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL,
                                FILE_SHARE_READ, FILE_OPEN_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) {
        ZwWriteFile(h, NULL, NULL, NULL, &io, b, (ULONG)n, NULL, NULL);
        ZwClose(h);
    }
}

static VOID Espera(ULONG Ms)
{
    LARGE_INTEGER d;
    d.QuadPart = -(LONGLONG)Ms * 10000;
    KeDelayExecutionThread(KernelMode, FALSE, &d);
}

/* ---------------- colas ---------------- */
static ULONG RxAvail(GLINK *g)
{
    ULONG h = READ_REGISTER_ULONG((PULONG)g->Rx.Head), t = READ_REGISTER_ULONG((PULONG)g->Rx.Tail);
    return (h < t) ? g->Rx.Len - t + h : h - t;
}

static VOID RxPeek(GLINK *g, PVOID Data, ULONG Off, ULONG Count)
{
    ULONG t = READ_REGISTER_ULONG((PULONG)g->Rx.Tail) + Off;
    PULONG d = (PULONG)Data;
    if (t >= g->Rx.Len) t -= g->Rx.Len;
    for (ULONG i = 0; i < Count / 4; i++) {
        d[i] = READ_REGISTER_ULONG((PULONG)(g->Rx.Fifo + t));
        t += 4;
        if (t >= g->Rx.Len) t -= g->Rx.Len;
    }
}

static VOID RxAdvance(GLINK *g, ULONG Count)
{
    ULONG t = READ_REGISTER_ULONG((PULONG)g->Rx.Tail) + Count;
    if (t >= g->Rx.Len) t -= g->Rx.Len;
    WRITE_REGISTER_ULONG((PULONG)g->Rx.Tail, t);
}

static ULONG TxAvail(GLINK *g)
{
    ULONG h = READ_REGISTER_ULONG((PULONG)g->Tx.Head), t = READ_REGISTER_ULONG((PULONG)g->Tx.Tail);
    return (t <= h) ? g->Tx.Len - h + t : t - h;
}

/* Escribe Len bytes (múltiplo de 8) en la cola de salida y avisa al RPM. */
static BOOLEAN TxWrite(GLINK *g, const VOID *Data, ULONG Len)
{
    const ULONG *s = (const ULONG *)Data;
    ULONG h;
    for (ULONG i = 0; i < 100 && TxAvail(g) <= Len; i++) Espera(1);
    if (TxAvail(g) <= Len) { Log("GLINK: cola de salida llena"); return FALSE; }
    h = READ_REGISTER_ULONG((PULONG)g->Tx.Head);
    for (ULONG i = 0; i < Len / 4; i++) {
        WRITE_REGISTER_ULONG((PULONG)(g->Tx.Fifo + h), s[i]);
        h += 4;
        if (h >= g->Tx.Len) h -= g->Tx.Len;
    }
    KeMemoryBarrier();
    WRITE_REGISTER_ULONG((PULONG)g->Tx.Head, h);
    KeMemoryBarrier();
    WRITE_REGISTER_ULONG((PULONG)(g->Apcs + APCS_IPC), 1);   /* aviso al RPM (canal 0) */
    return TRUE;
}

static BOOLEAN SendCmd(GLINK *g, USHORT Cmd, USHORT P1, ULONG P2)
{
    ULONG m[2];
    m[0] = Cmd | ((ULONG)P1 << 16);
    m[1] = P2;
    return TxWrite(g, m, 8);
}

/* ---------------- recepción ---------------- */
static VOID ParseRpm(GLINK *g, const UCHAR *d, ULONG n)
{
    ULONG svc, len, off = 8;
    if (n < 8) return;
    svc = *(const ULONG *)d;
    len = *(const ULONG *)(d + 4);
    if (svc != RPM_SERVICE_TYPE_REQUEST) { Log("RPM: respuesta con servicio %08X", svc); return; }
    g->RespStatus = 0;
    while (off + 8 <= n && off < 8 + len) {
        ULONG ty = *(const ULONG *)(d + off), ml = *(const ULONG *)(d + off + 4);
        if (ty == RPM_MSG_TYPE_MSG_ID && ml >= 4 && off + 12 <= n)
            Log("RPM: confirmado msg_id %u", *(const ULONG *)(d + off + 8));
        else if (ty == RPM_MSG_TYPE_ERR) {
            ULONG k = 0;
            g->RespStatus = 1;
            for (; k < ml && k < sizeof(g->RespErr) - 1 && off + 8 + k < n; k++) g->RespErr[k] = (CHAR)d[off + 8 + k];
            g->RespErr[k] = 0;
            Log("RPM: ERROR \"%s\"", g->RespErr);
        }
        off += 8 + ((ml + 3) & ~3u);
    }
    g->RespOk = TRUE;
}

/* Procesa lo que haya en la cola de entrada.  FALSE si hay algo que no se entiende. */
static BOOLEAN RxPoll(GLINK *g)
{
    for (;;) {
        ULONG avail = RxAvail(g), m[2], cmd, p1, p2;
        if (avail < 8) return TRUE;
        RxPeek(g, m, 0, 8);
        cmd = m[0] & 0xFFFF; p1 = m[0] >> 16; p2 = m[1];
        switch (cmd) {
        case GLINK_CMD_VERSION:
            Log("GLINK: RPM -> VERSION %u funciones %X", p1, p2);
            RxAdvance(g, 8);
            SendCmd(g, GLINK_CMD_VERSION_ACK, 1, GLINK_FEATURE_INTENTLESS & p2);
            g->VerOk = TRUE;
            break;
        case GLINK_CMD_VERSION_ACK:
            Log("GLINK: RPM -> VERSION_ACK %u funciones %X", p1, p2);
            RxAdvance(g, 8);
            g->VerOk = TRUE;
            break;
        case GLINK_CMD_OPEN: {
            ULONG nl = p2 & 0xFFFF, tot = (8 + nl + 7) & ~7u;
            CHAR name[40] = { 0 };
            if (avail < tot) return TRUE;
            if (nl > 32) nl = 32;
            RxPeek(g, name, 8, (nl + 3) & ~3u);
            name[39] = 0;
            Log("GLINK: RPM -> OPEN rcid %u \"%s\"", p1, name);
            RxAdvance(g, tot);
            if (!strcmp(name, "rpm_requests")) {
                g->Rcid = p1;
                SendCmd(g, GLINK_CMD_OPEN_ACK, (USHORT)p1, 0);
            }
            break;
        }
        case GLINK_CMD_OPEN_ACK:
            Log("GLINK: RPM -> OPEN_ACK lcid %u", p1);
            RxAdvance(g, 8);
            if (p1 == LCID) g->OpenAck = TRUE;
            break;
        case GLINK_CMD_TX_DATA:
        case GLINK_CMD_TX_DATA_CONT: {
            ULONG h[4], chunk, tot;
            UCHAR buf[256];
            if (avail < 16) return TRUE;
            RxPeek(g, h, 0, 16);
            chunk = h[2];
            tot = (16 + chunk + 7) & ~7u;
            if (avail < tot) return TRUE;
            if (chunk <= sizeof(buf)) {
                RxPeek(g, buf, 16, (chunk + 3) & ~3u);
                Log("GLINK: RPM -> datos rcid %u %u bytes (quedan %u)", p1, chunk, h[3]);
                ParseRpm(g, buf, chunk);
            } else Log("GLINK: RPM -> datos demasiado largos (%u)", chunk);
            RxAdvance(g, tot);
            break;
        }
        case GLINK_CMD_INTENT: {
            ULONG tot = (8 + p2 * 8 + 7) & ~7u;
            if (avail < tot) return TRUE;
            Log("GLINK: RPM -> INTENT (%u)", p2);
            RxAdvance(g, tot);
            break;
        }
        case GLINK_CMD_CLOSE: case GLINK_CMD_CLOSE_ACK: case GLINK_CMD_RX_INTENT_REQ: case GLINK_CMD_READ_NOTIF:
        case GLINK_CMD_RX_DONE: case GLINK_CMD_RX_DONE_W_REUSE: case GLINK_CMD_RX_INTENT_REQ_ACK: case GLINK_CMD_SIGNALS:
            Log("GLINK: RPM -> orden %u (%u, %u)", cmd, p1, p2);
            RxAdvance(g, 8);
            break;
        default:
            Log("GLINK: RPM -> orden desconocida %u (%08X %08X); se para", cmd, m[0], m[1]);
            return FALSE;
        }
    }
}

static BOOLEAN EsperaQue(GLINK *g, BOOLEAN *Flag, ULONG Ms)
{
    for (ULONG i = 0; i < Ms; i++) {
        if (!RxPoll(g)) return FALSE;
        if (*Flag) return TRUE;
        Espera(1);
    }
    return *Flag;
}

/* Petición "ldoa" al RPM: encender el LDO n.º Id a Uv microvoltios. */
static BOOLEAN PedirLdo(GLINK *g, ULONG Id, ULONG Uv, ULONG MsgId)
{
    ULONG pkt[18];              /* cabecera glink 16 + req 8 + request 20 + 2 pares 24 = 68 -> 72 */
    ULONG dlen = 8 + 20 + 24;
    RtlZeroMemory(pkt, sizeof(pkt));
    pkt[0] = GLINK_CMD_TX_DATA | ((ULONG)LCID << 16);
    pkt[1] = 0;                 /* iid: sin intents */
    pkt[2] = dlen;              /* chunk_size */
    pkt[3] = 0;                 /* left_size */
    pkt[4] = RPM_SERVICE_TYPE_REQUEST;
    pkt[5] = 20 + 24;
    pkt[6] = MsgId;
    pkt[7] = 0;                 /* QCOM_SMD_RPM_ACTIVE_STATE */
    pkt[8] = QCOM_SMD_RPM_LDOA;
    pkt[9] = Id;
    pkt[10] = 24;
    pkt[11] = RPM_KEY_SWEN; pkt[12] = 4; pkt[13] = 1;
    pkt[14] = RPM_KEY_UV;   pkt[15] = 4; pkt[16] = Uv;
    g->RespOk = FALSE;
    g->RespStatus = -1;
    if (!TxWrite(g, pkt, (16 + dlen + 7) & ~7u)) return FALSE;
    if (!EsperaQue(g, &g->RespOk, 1000)) { Log("RPM: L%u sin respuesta", Id); return FALSE; }
    Log("RPM: L%u a %u uV -> %s", Id, Uv, g->RespStatus == 0 ? "aceptado" : "RECHAZADO");
    return g->RespStatus == 0;
}

static VOID Fase1(ULONG Encender)
{
    GLINK g;
    PHYSICAL_ADDRESS pa;
    ULONG toc[RPM_TOC_SIZE / 4];
    RtlZeroMemory(&g, sizeof(g));

    pa.QuadPart = RPM_MSG_RAM;
    g.Ram = (PUCHAR)MmMapIoSpaceEx(pa, RPM_MSG_RAM_SIZE, PAGE_READWRITE | PAGE_NOCACHE);
    pa.QuadPart = APCS_GLB;
    g.Apcs = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
    if (!g.Ram || !g.Apcs) { Log("no se pudo mapear la RAM del RPM o el APCS"); goto fin; }

    for (ULONG i = 0; i < RPM_TOC_SIZE / 4; i++)
        toc[i] = READ_REGISTER_ULONG((PULONG)(g.Ram + RPM_MSG_RAM_SIZE - RPM_TOC_SIZE + 4 * i));
    Log("TOC: magia %08X, %u entradas", toc[0], toc[1]);
    if (toc[0] != RPM_TOC_MAGIC || toc[1] > (RPM_TOC_SIZE - 8) / 12) { Log("TOC no válida"); goto fin; }
    for (ULONG i = 0; i < toc[1]; i++) {
        ULONG id = toc[2 + 3 * i], off = toc[3 + 3 * i], sz = toc[4 + 3 * i];
        Log("TOC: id %08X desplazamiento %X tamaño %X", id, off, sz);
        if (off > RPM_MSG_RAM_SIZE || off + sz > RPM_MSG_RAM_SIZE) continue;
        PIPE *p = (id == RPM_RX_FIFO_ID) ? &g.Rx : (id == RPM_TX_FIFO_ID) ? &g.Tx : NULL;
        if (!p) continue;
        p->Len = sz;
        p->Tail = (volatile ULONG *)(g.Ram + off);
        p->Head = (volatile ULONG *)(g.Ram + off + 4);
        p->Fifo = g.Ram + off + 8;
    }
    if (!g.Rx.Fifo || !g.Tx.Fifo) { Log("no están las colas ap2r/r2ap"); goto fin; }
    Log("colas: salida tail %u head %u, entrada tail %u head %u",
        READ_REGISTER_ULONG((PULONG)g.Tx.Tail), READ_REGISTER_ULONG((PULONG)g.Tx.Head),
        READ_REGISTER_ULONG((PULONG)g.Rx.Tail), READ_REGISTER_ULONG((PULONG)g.Rx.Head));
    if (!Encender) { Log("Encender = 0: no se habla con el RPM"); goto fin; }

    /* Como Linux (glink_rpm_probe): se empieza desde cero */
    WRITE_REGISTER_ULONG((PULONG)g.Tx.Head, 0);
    WRITE_REGISTER_ULONG((PULONG)g.Rx.Tail, 0);
    SendCmd(&g, GLINK_CMD_VERSION, 1, GLINK_FEATURE_INTENTLESS);
    if (!EsperaQue(&g, &g.VerOk, 1000)) { Log("GLINK: el RPM no contesta a VERSION"); goto fin; }

    {   /* OPEN "rpm_requests" (nombre con su 0: 13 bytes; 8 + 13 -> 24) */
        ULONG m[6];
        RtlZeroMemory(m, sizeof(m));
        m[0] = GLINK_CMD_OPEN | ((ULONG)LCID << 16);
        m[1] = 13;
        RtlCopyMemory(&m[2], "rpm_requests", 13);
        TxWrite(&g, m, 24);
    }
    if (!EsperaQue(&g, &g.OpenAck, 1000)) { Log("GLINK: sin OPEN_ACK"); goto fin; }
    {   BOOLEAN dummy = FALSE; EsperaQue(&g, &dummy, 50); }   /* recoger el OPEN del RPM si llega */
    Log("GLINK: canal rpm_requests abierto (lcid %u, rcid %u)", LCID, g.Rcid);

    PedirLdo(&g, 16, 1800000, 1);   /* vdd-xtal */
    PedirLdo(&g, 17, 1304000, 2);   /* vdd-core */
    PedirLdo(&g, 23, 3304000, 3);   /* vdd-pa   */
fin:
    if (g.Ram) MmUnmapIoSpace(g.Ram, RPM_MSG_RAM_SIZE);
    if (g.Apcs) MmUnmapIoSpace(g.Apcs, 0x1000);
}

/* ---------------- KMDF ---------------- */
static ULONG g_Encender = 1;
static BOOLEAN g_Hecho = FALSE;

static VOID Hilo(PVOID Ctx)
{
    UNREFERENCED_PARAMETER(Ctx);
    Log("---- T500Bt (fase 1: alimentaciones), Encender=%u ----", g_Encender);
    Fase1(g_Encender);
    Log("fin de la fase 1");
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static NTSTATUS EvtD0Entry(WDFDEVICE Device, WDF_POWER_DEVICE_STATE Prev)
{
    HANDLE h;
    UNREFERENCED_PARAMETER(Device);
    UNREFERENCED_PARAMETER(Prev);
    if (g_Hecho) return STATUS_SUCCESS;
    g_Hecho = TRUE;
    if (NT_SUCCESS(PsCreateSystemThread(&h, THREAD_ALL_ACCESS, NULL, NULL, NULL, Hilo, NULL))) ZwClose(h);
    return STATUS_SUCCESS;
}

static NTSTATUS EvtDeviceAdd(WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pp;
    WDFDEVICE dev;
    UNREFERENCED_PARAMETER(Driver);
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp);
    pp.EvtDeviceD0Entry = EvtD0Entry;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pp);
    return WdfDeviceCreate(&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
}

static VOID LeerParametros(PUNICODE_STRING RegPath)
{
    RTL_QUERY_REGISTRY_TABLE q[2];
    ULONG def = 1;
    WCHAR ruta[300];
    UNICODE_STRING us;
    RtlZeroMemory(q, sizeof(q));
    RtlZeroMemory(ruta, sizeof(ruta));
    us.Buffer = ruta; us.Length = 0; us.MaximumLength = sizeof(ruta) - sizeof(WCHAR);
    RtlAppendUnicodeStringToString(&us, RegPath);
    RtlAppendUnicodeToString(&us, L"\\Parameters");
    q[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_TYPECHECK;
    q[0].Name = L"Encender";
    q[0].EntryContext = &g_Encender;
    q[0].DefaultType = (REG_DWORD << RTL_QUERY_REGISTRY_TYPECHECK_SHIFT) | REG_DWORD;
    q[0].DefaultData = &def;
    q[0].DefaultLength = sizeof(ULONG);
    RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, ruta, q, NULL, NULL);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG cfg;
    LeerParametros(RegistryPath);
    WDF_DRIVER_CONFIG_INIT(&cfg, EvtDeviceAdd);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}
