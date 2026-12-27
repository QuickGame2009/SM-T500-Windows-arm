/*
 * red.cpp - T500Wifi: la tarjeta de red que ve Windows.
 * WiFiCx manda las ordenes (buscar, conectarse, claves) y NetAdapterCx los paquetes, en dos anillos.  Aqui solo se reciben y se pasan
 * al nucleo (interfaz.h), que es quien habla con la radio desde su hilo.  Los paquetes son tramas 802.11 sencillas: 24 bytes de cabecera y LLC.
 * Referencia: ejemplos de Microsoft wificx y netvadapter (licencia MS-PL) y su documentacion
 */
#include <ntddk.h>
#include <wdf.h>
#include <netadaptercx.h>
#include <netiodef.h>
#include <net/ring.h>
#include <net/packet.h>
#include <net/fragment.h>
#include <net/virtualaddress.h>
#include <wificx.h>
#include <dot11wificxintf.h>
#include <dot11wificxtypes.hpp>
#include "interfaz.h"

/* wdi.h usa los numeros de la documentacion: aqui se comprueba que son los de las cabeceras */
C_ASSERT(WDI_AUTH_ALGO_80211_OPEN == 1 && WDI_AUTH_ALGO_RSNA == 6 && WDI_AUTH_ALGO_RSNA_PSK == 7 && WDI_AUTH_ALGO_WPA3_SAE == 9 && WDI_AUTH_ALGO_OWE == 10);
C_ASSERT(WDI_CIPHER_ALGO_TKIP == 2 && WDI_CIPHER_ALGO_CCMP == 4 && WDI_CIPHER_ALGO_BIP == 6);
C_ASSERT(WDI_CIPHER_KEY_TYPE_PAIRWISE_KEY == 1 && WDI_CIPHER_KEY_TYPE_GROUP_KEY == 2 && WDI_CIPHER_KEY_TYPE_IGTK == 3);
C_ASSERT(WDI_BAND_ID_2400 == 1 && WDI_BAND_ID_5000 == 2 && WDI_PHY_TYPE_OFDM == 4 && WDI_PHY_TYPE_ERP == 6 && WDI_PHY_TYPE_HT == 7 && WDI_PHY_TYPE_VHT == 8);
C_ASSERT(WDI_ASSOC_STATUS_DISASSOCIATED_BY_HOST == 7 && WDI_ASSOC_STATUS_PEER_DEAUTHENTICATED == 13 && WDI_ASSOC_STATUS_DISASSOCIATE_NOT_VISIBLE == 62 && WDI_ASSOC_STATUS_RADIO_OFF == 3 && WDI_ASSOC_STATUS_ROAMING_BETTER_AP_FOUND == 10);

#define ETIQ 'iW5T'
#define CABE ((UINT)sizeof(WDI_MESSAGE_HEADER))

struct TARJETA { PVOID Triage; WDFDEVICE Dev; };        /* NetAdapterCx quiere esto lo primero */
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(TARJETA, LaTarjeta);

static WDFDEVICE g_Dev;
static NETADAPTER g_Ada;
static UCHAR g_Dir[6], g_Suyo[6];                       /* nuestra direccion; la del punto de acceso */
static KSPIN_LOCK g_Llave;
static LIST_ENTRY g_Cola;
static volatile LONG g_Abortada;
static BOOLEAN g_Cerrada = TRUE;                        /* ya no hay hilo que atienda */

/* ---------------- anillos ---------------- */
struct ANILLOS {
    NETPACKETQUEUE Q; NET_RING_COLLECTION const *R; NET_EXTENSION Va;
    KSPIN_LOCK L; BOOLEAN Anda; UINT32 P, F, FinP, FinF, Vez; volatile LONG Avisa; EX_RUNDOWN_REF Usa;     /* P y F: siguiente paquete y siguiente trozo */
};
static ANILLOS g_Tx, g_Rx;

static VOID AnilloEmpieza(ANILLOS *A)
{
    KIRQL i;
    ExInitializeRundownProtection(&A->Usa);
    KeAcquireSpinLock(&A->L, &i);
    A->P = A->FinP = NetRingCollectionGetPacketRing(A->R)->BeginIndex; A->F = A->FinF = NetRingCollectionGetFragmentRing(A->R)->BeginIndex;
    A->Avisa = 0; A->Vez++; A->Anda = TRUE;
    KeReleaseSpinLock(&A->L, i);
}
static VOID AnilloPara(ANILLOS *A)
{
    KIRQL i; BOOLEAN andaba;
    KeAcquireSpinLock(&A->L, &i); andaba = A->Anda; A->Anda = FALSE; A->Vez++; KeReleaseSpinLock(&A->L, i);
    if (andaba) ExWaitForRundownProtectionRelease(&A->Usa);
}
static VOID AnilloAvanza(ANILLOS *A)                    /* devolver lo hecho y coger lo nuevo */
{
    KIRQL i; NET_RING *p = NetRingCollectionGetPacketRing(A->R), *f = NetRingCollectionGetFragmentRing(A->R);
    KeAcquireSpinLock(&A->L, &i);
    if (A->Anda) { p->BeginIndex = A->P; f->BeginIndex = A->F; A->FinP = p->EndIndex; A->FinF = f->EndIndex; }
    KeReleaseSpinLock(&A->L, i);
}
static VOID AnilloCancela(ANILLOS *A)                   /* devolverlo todo ya */
{
    KIRQL i; NET_RING *p = NetRingCollectionGetPacketRing(A->R), *f = NetRingCollectionGetFragmentRing(A->R);
    KeAcquireSpinLock(&A->L, &i);
    A->Vez++;
    if (A == &g_Rx) for (UINT32 k = A->P; k != p->EndIndex; k = NetRingIncrementIndex(p, k)) NetRingGetPacketAtIndex(p, k)->Ignore = 1;
    p->BeginIndex = A->P = A->FinP = p->EndIndex; f->BeginIndex = A->F = A->FinF = f->EndIndex;
    KeReleaseSpinLock(&A->L, i);
}
static BOOLEAN AnilloToca(ANILLOS *A)
{
    KIRQL i; BOOLEAN hay = FALSE;
    if (!A->Avisa) return FALSE;
    KeAcquireSpinLock(&A->L, &i);
    if (A->Anda && A->P != NetRingCollectionGetPacketRing(A->R)->BeginIndex && ExAcquireRundownProtection(&A->Usa)) hay = TRUE;
    KeReleaseSpinLock(&A->L, i);
    if (hay && !InterlockedExchange(&A->Avisa, 0)) { ExReleaseRundownProtection(&A->Usa); hay = FALSE; }
    return hay;
}
extern "C" VOID RedToca(VOID)
{
    if (AnilloToca(&g_Tx)) { NetTxQueueNotifyMoreCompletedPacketsAvailable(g_Tx.Q); ExReleaseRundownProtection(&g_Tx.Usa); }
    if (AnilloToca(&g_Rx)) { NetRxQueueNotifyMoreReceivedPacketsAvailable(g_Rx.Q); ExReleaseRundownProtection(&g_Rx.Usa); }
}
static UINT32 g_SacaVez;
extern "C" ULONG RedSaca(UCHAR *B, ULONG Cabe)
{
    KIRQL i; ULONG n = 0;
    KeAcquireSpinLock(&g_Tx.L, &i);
    if (g_Tx.Anda) {
        NET_RING *p = NetRingCollectionGetPacketRing(g_Tx.R), *f = NetRingCollectionGetFragmentRing(g_Tx.R);
        while (g_Tx.P != g_Tx.FinP) {
            NET_PACKET const *q = NetRingGetPacketAtIndex(p, g_Tx.P);
            if (q->Ignore || !q->FragmentCount) { if (q->FragmentCount) g_Tx.F = NetRingAdvanceIndex(f, q->FragmentIndex, q->FragmentCount); g_Tx.P = NetRingIncrementIndex(p, g_Tx.P); continue; }
            for (UINT32 k = 0; k < q->FragmentCount; k++) {
                const UINT32 id = NetRingAdvanceIndex(f, q->FragmentIndex, k); NET_FRAGMENT const *t = NetRingGetFragmentAtIndex(f, id); const ULONG m = (ULONG)t->ValidLength;
                if (n + m <= Cabe) RtlCopyMemory(B + n, (UCHAR const *)NetExtensionGetFragmentVirtualAddress(&g_Tx.Va, id)->VirtualAddress + t->Offset, m);
                n += m;
            }
            if (!n) n = Cabe + 1;
            break;
        }
        g_SacaVez = g_Tx.Vez;
    }
    KeReleaseSpinLock(&g_Tx.L, i);
    return n;
}
extern "C" VOID RedSacado(VOID)
{
    KIRQL i;
    KeAcquireSpinLock(&g_Tx.L, &i);
    if (g_Tx.Anda && g_SacaVez == g_Tx.Vez && g_Tx.P != g_Tx.FinP) {
        NET_RING *p = NetRingCollectionGetPacketRing(g_Tx.R); NET_PACKET const *q = NetRingGetPacketAtIndex(p, g_Tx.P);
        g_Tx.F = NetRingAdvanceIndex(NetRingCollectionGetFragmentRing(g_Tx.R), q->FragmentIndex, q->FragmentCount);
        g_Tx.P = NetRingIncrementIndex(p, g_Tx.P);
    }
    KeReleaseSpinLock(&g_Tx.L, i);
}
extern "C" BOOLEAN RedMete(const UCHAR *D, ULONG N)
{
    KIRQL i; BOOLEAN ok = FALSE;
    KeAcquireSpinLock(&g_Rx.L, &i);
    if (g_Rx.Anda && g_Rx.P != g_Rx.FinP && g_Rx.F != g_Rx.FinF) {
        NET_RING *p = NetRingCollectionGetPacketRing(g_Rx.R), *f = NetRingCollectionGetFragmentRing(g_Rx.R);
        NET_FRAGMENT *t = NetRingGetFragmentAtIndex(f, g_Rx.F); NET_PACKET *q = NetRingGetPacketAtIndex(p, g_Rx.P);
        if (N <= t->Capacity) {
            RtlCopyMemory(NetExtensionGetFragmentVirtualAddress(&g_Rx.Va, g_Rx.F)->VirtualAddress, D, N);
            t->Offset = 0; t->ValidLength = N;
            q->FragmentIndex = g_Rx.F; q->FragmentCount = 1; q->Layout = {}; q->Ignore = 0;
            g_Rx.F = NetRingIncrementIndex(f, g_Rx.F); g_Rx.P = NetRingIncrementIndex(p, g_Rx.P);
            ok = TRUE;
        }
    }
    KeReleaseSpinLock(&g_Rx.L, i);
    return ok;
}

static VOID EvtTxEmpieza(NETPACKETQUEUE) { AnilloEmpieza(&g_Tx); }
static VOID EvtTxPara(NETPACKETQUEUE)    { AnilloPara(&g_Tx); }
static VOID EvtTxAvanza(NETPACKETQUEUE)  { AnilloAvanza(&g_Tx); KeSetEvent(&g_Trabajo, 0, FALSE); }
static VOID EvtTxCancela(NETPACKETQUEUE) { AnilloCancela(&g_Tx); }
static VOID EvtTxAvisa(NETPACKETQUEUE, BOOLEAN Si) { InterlockedExchange(&g_Tx.Avisa, Si ? 1 : 0); if (Si) KeSetEvent(&g_Trabajo, 0, FALSE); }
static VOID EvtRxEmpieza(NETPACKETQUEUE) { AnilloEmpieza(&g_Rx); }
static VOID EvtRxPara(NETPACKETQUEUE)    { AnilloPara(&g_Rx); }
static VOID EvtRxAvanza(NETPACKETQUEUE)  { AnilloAvanza(&g_Rx); }
static VOID EvtRxCancela(NETPACKETQUEUE) { AnilloCancela(&g_Rx); }
static VOID EvtRxAvisa(NETPACKETQUEUE, BOOLEAN Si) { InterlockedExchange(&g_Rx.Avisa, Si ? 1 : 0); if (Si) KeSetEvent(&g_Trabajo, 0, FALSE); }

static VOID Extension(NET_EXTENSION_QUERY *Q) { NET_EXTENSION_QUERY_INIT(Q, NET_FRAGMENT_EXTENSION_VIRTUAL_ADDRESS_NAME, NET_FRAGMENT_EXTENSION_VIRTUAL_ADDRESS_VERSION_1, NetExtensionTypeFragment); }

static NTSTATUS EvtCrearTx(NETADAPTER, NETTXQUEUE_INIT *Init)
{
    NET_PACKET_QUEUE_CONFIG c; NETPACKETQUEUE q; NTSTATUS st; NET_EXTENSION_QUERY e;
    NET_PACKET_QUEUE_CONFIG_INIT(&c, EvtTxAvanza, EvtTxAvisa, EvtTxCancela); c.EvtStart = EvtTxEmpieza; c.EvtStop = EvtTxPara;
    st = NetTxQueueCreate(Init, WDF_NO_OBJECT_ATTRIBUTES, &c, &q);
    if (!NT_SUCCESS(st)) { NucleoLog("red: cola de salida: %08X", (ULONG)st, 0); return st; }
    g_Tx.Q = q; g_Tx.R = NetTxQueueGetRingCollection(q);
    Extension(&e); NetTxQueueGetExtension(q, &e, &g_Tx.Va);
    return STATUS_SUCCESS;
}
static NTSTATUS EvtCrearRx(NETADAPTER, NETRXQUEUE_INIT *Init)
{
    NET_PACKET_QUEUE_CONFIG c; NETPACKETQUEUE q; NTSTATUS st; NET_EXTENSION_QUERY e;
    NET_PACKET_QUEUE_CONFIG_INIT(&c, EvtRxAvanza, EvtRxAvisa, EvtRxCancela); c.EvtStart = EvtRxEmpieza; c.EvtStop = EvtRxPara;
    st = NetRxQueueCreate(Init, WDF_NO_OBJECT_ATTRIBUTES, &c, &q);
    if (!NT_SUCCESS(st)) { NucleoLog("red: cola de entrada: %08X", (ULONG)st, 0); return st; }
    g_Rx.Q = q; g_Rx.R = NetRxQueueGetRingCollection(q);
    Extension(&e); NetRxQueueGetExtension(q, &e, &g_Rx.Va);
    return STATUS_SUCCESS;
}

/* ---------------- avisos a Windows ---------------- */
extern "C" VOID RedAviso(ULONG Aviso, ULONG Que, ULONG Tx, USHORT Puerto, LONG Estado, const UCHAR *D, ULONG N)
{
    WDF_OBJECT_ATTRIBUTES a; WDFMEMORY m; PVOID b; UINT16 id = 0;
    switch (Aviso) {
    case A_FIN:
        switch (Que) {
        case Q_BUSCAR: id = WDI_INDICATION_SCAN_COMPLETE; break;
        case Q_CONECTAR: id = WDI_INDICATION_CONNECT_COMPLETE; break;
        case Q_CAMBIAR: id = WDI_INDICATION_ROAM_COMPLETE; break;
        case Q_DESCONECTAR: id = WDI_INDICATION_DISCONNECT_COMPLETE; break;
        case Q_REINICIAR: id = WDI_INDICATION_DOT11_RESET_COMPLETE; break;
        case Q_RADIO: id = WDI_INDICATION_SET_RADIO_STATE_COMPLETE; break;
        case Q_MODO: id = WDI_INDICATION_CHANGE_OPERATION_MODE_COMPLETE; break;
        default: return;
        }
        break;
    case A_REDES: id = WDI_INDICATION_BSS_ENTRY_LIST; break;
    case A_ASOCIADO: id = WDI_INDICATION_ASSOCIATION_RESULT; if (N >= 14) RtlCopyMemory(g_Suyo, D + 8, 6); break;
    case A_DESASOCIADO: id = WDI_INDICATION_DISASSOCIATION; break;
    case A_ENLACE: id = WDI_INDICATION_LINK_STATE_CHANGE; break;
    case A_RADIO: id = WDI_INDICATION_RADIO_STATUS; break;
    case A_SAE: id = WDI_INDICATION_SAE_AUTH_PARAMS_NEEDED; break;
    default: return;
    }
    if (!g_Ada && Aviso != A_FIN) return;
    WDF_OBJECT_ATTRIBUTES_INIT(&a); a.ParentObject = g_Dev;
    if (!NT_SUCCESS(WdfMemoryCreate(&a, NonPagedPoolNx, ETIQ, CABE + N, &m, &b))) return;
    RtlZeroMemory(b, CABE);
    { auto h = static_cast<PWDI_MESSAGE_HEADER>(b); h->PortId = Puerto; h->TransactionId = Tx; h->Status = Estado; }
    if (N) RtlCopyMemory(static_cast<UCHAR *>(b) + CABE, D, N);
    WifiDeviceReceiveIndication(g_Dev, id, m);
    WdfObjectDelete(m);
}
extern "C" ENCARGO *RedEncargo(BOOLEAN Sae)
{
    KIRQL i; ENCARGO *e = NULL;
    KeAcquireSpinLock(&g_Llave, &i);
    for (PLIST_ENTRY l = g_Cola.Flink; l != &g_Cola; l = l->Flink) {
        ENCARGO *x = CONTAINING_RECORD(l, ENCARGO, Lista);
        if ((x->Que == Q_SAE) == (Sae != FALSE)) { e = x; RemoveEntryList(l); break; }
    }
    KeReleaseSpinLock(&g_Llave, i);
    return e;
}
extern "C" VOID RedSuelta(ENCARGO *E, LONG Estado)
{
    if (E->Req) WifiRequestComplete(static_cast<WIFIREQUEST>(E->Req), Estado, CABE);
    ExFreePoolWithTag(E, ETIQ);
}
extern "C" BOOLEAN RedAbortar(ULONG Tx) { return Tx && (ULONG)g_Abortada == Tx; }

/* ---------------- ordenes de Windows ---------------- */
static UINT Cuentas(UCHAR *B)                           /* las cuentas que tenemos; las demas, a cero */
{
    struct { USHORT T, N; } c; UINT64 v[13] = {}, f[18] = {}; UINT32 fis = WDI_PHY_TYPE_VHT; UINT o = 0;
    v[0] = g_Cuenta[0]; v[1] = g_Cuenta[1]; v[11] = g_Cuenta[1]; f[0] = g_Cuenta[0]; f[2] = g_Cuenta[2]; f[10] = g_Cuenta[1];
    c.T = 0xA6; c.N = 6 + sizeof(v); RtlCopyMemory(B, &c, 4); RtlCopyMemory(B + 4, g_Suyo, 6); RtlCopyMemory(B + 10, v, sizeof(v)); o = 10 + sizeof(v);
    c.T = 0xA7; c.N = 4 + sizeof(f); RtlCopyMemory(B + o, &c, 4); RtlCopyMemory(B + o + 4, &fis, 4); RtlCopyMemory(B + o + 8, f, sizeof(f));
    return o + 8 + sizeof(f);
}
static VOID EvtOrden(WDFDEVICE, WIFIREQUEST Req)        /* puede llegar a DISPATCH */
{
    UINT entra = 0, sale = 0; UCHAR *b = static_cast<UCHAR *>(WifiRequestGetInOutBuffer(Req, &entra, &sale)); const UINT16 id = WifiRequestGetMessageId(Req);
    ULONG que = Q_NADA; BOOLEAN tarea = TRUE, cerrada; ENCARGO *e; KIRQL i; UINT n;
    if (!b || entra < CABE) { WifiRequestComplete(Req, STATUS_INVALID_PARAMETER, 0); return; }
    switch (id) {
    case WDI_TASK_SCAN: que = Q_BUSCAR; break;
    case WDI_TASK_CONNECT: que = Q_CONECTAR; break;
    case WDI_TASK_ROAM: que = Q_CAMBIAR; break;
    case WDI_TASK_DISCONNECT: que = Q_DESCONECTAR; break;
    case WDI_TASK_DOT11_RESET: que = Q_REINICIAR; break;
    case WDI_TASK_SET_RADIO_STATE: que = Q_RADIO; break;
    case WDI_TASK_CHANGE_OPERATION_MODE: que = Q_MODO; break;
    case WDI_SET_SAE_AUTH_PARAMS: que = Q_SAE; break;
    case WDI_SET_ADD_CIPHER_KEYS: que = Q_CLAVES; tarea = FALSE; break;
    case WDI_SET_DELETE_CIPHER_KEYS: que = Q_CLAVES_FUERA; tarea = FALSE; break;
    case WDI_ABORT_TASK:
        for (UINT o = CABE; o + 4 <= entra; ) {
            const UINT t = b[o] | (b[o + 1] << 8), l = b[o + 2] | (b[o + 3] << 8);
            if (l > entra - o - 4) break;
            if (t == 0x2B && l >= 8) { LONG tx; RtlCopyMemory(&tx, b + o + 8, 4); InterlockedExchange(&g_Abortada, tx); KeSetEvent(&g_Trabajo, 0, FALSE); NucleoLog("WDI: dejar la orden %u", (ULONG)tx, 0); }
            o += 4 + l;
        }
        WifiRequestComplete(Req, STATUS_SUCCESS, CABE);
        return;
    case WDI_GET_STATISTICS:
        n = CABE + 118 + 152;
        if (sale < n) { WifiRequestSetBytesNeeded(Req, n); WifiRequestComplete(Req, STATUS_BUFFER_OVERFLOW, CABE); return; }
        WifiRequestComplete(Req, STATUS_SUCCESS, CABE + Cuentas(b + CABE));
        return;
    /* ajustes que no cambian nada en esta tarjeta */
    case WDI_SET_ADAPTER_CONFIGURATION: case WDI_SET_CONNECTION_QUALITY: case WDI_SET_RECEIVE_PACKET_FILTER: case WDI_SET_MULTICAST_LIST:
    case WDI_SET_PRIVACY_EXEMPTION_LIST: case WDI_SET_DEFAULT_KEY_ID: case WDI_SET_ASSOCIATION_PARAMETERS: case WDI_SET_FLUSH_BSS_ENTRY:
    case WDI_SET_POWER_STATE: case WDI_SET_NEIGHBOR_REPORT_ENTRIES: case WDI_SET_NETWORK_LIST_OFFLOAD: case WDI_SET_END_DWELL_TIME:
        WifiRequestComplete(Req, STATUS_SUCCESS, CABE);
        return;
    default:
        NucleoLog("WDI: orden %u sin atender", id, 0);
        WifiRequestComplete(Req, STATUS_NOT_SUPPORTED, CABE);
        return;
    }
    e = static_cast<ENCARGO *>(ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(ENCARGO) + entra - CABE, ETIQ));
    if (!e) { WifiRequestComplete(Req, STATUS_INSUFFICIENT_RESOURCES, CABE); return; }
    { auto h = reinterpret_cast<PWDI_MESSAGE_HEADER>(b); e->Tx = h->TransactionId; e->Puerto = h->PortId; }
    e->Que = que; e->N = entra - CABE; e->Req = tarea ? NULL : Req;
    RtlCopyMemory(e->D, b + CABE, e->N);
    KeAcquireSpinLock(&g_Llave, &i); cerrada = g_Cerrada; KeReleaseSpinLock(&g_Llave, i);
    if (cerrada) { ExFreePoolWithTag(e, ETIQ); WifiRequestComplete(Req, STATUS_DEVICE_NOT_READY, CABE); return; }
    if (tarea) WifiRequestComplete(Req, STATUS_SUCCESS, CABE);      /* recibida; el final, con un aviso */
    KeAcquireSpinLock(&g_Llave, &i); InsertTailList(&g_Cola, &e->Lista); KeReleaseSpinLock(&g_Llave, i);
    KeSetEvent(&g_Trabajo, 0, FALSE);
}

/* ---------------- lo que sabe hacer la tarjeta ---------------- */
static NTSTATUS Capacidades(WDFDEVICE D)
{
    NTSTATUS st;
    WIFI_DEVICE_CAPABILITIES d = {}; d.Size = sizeof(d);
    d.HardwareRadioState = TRUE; d.SoftwareRadioState = TRUE; d.ActionFramesSupported = FALSE;
    RtlCopyMemory(d.FirmwareVersion, "HL.3.2.4", sizeof("HL.3.2.4"));
    d.NumRxStreams = 1; d.NumTxStreams = 1; d.SAEAuthenticationSupported = TRUE;
    d.BluetoothCoexistenceSupport = WDI_BLUETOOTH_COEXISTENCE_PERFORMANCE_MAINTAINED;
    st = WifiDeviceSetDeviceCapabilities(D, &d);
    if (!NT_SUCCESS(st)) { NucleoLog("red: capacidades (1): %08X", (ULONG)st, 0); return st; }

    DOT11_AUTH_CIPHER_PAIR uni[] = {
        { DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_NONE }, { DOT11_AUTH_ALGO_RSNA, DOT11_CIPHER_ALGO_CCMP }, { DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_CCMP },
        { DOT11_AUTH_ALGO_RSNA, DOT11_CIPHER_ALGO_TKIP }, { DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_TKIP },
        { DOT11_AUTH_ALGO_WPA3_SAE, DOT11_CIPHER_ALGO_CCMP }, { DOT11_AUTH_ALGO_OWE, DOT11_CIPHER_ALGO_CCMP } };
    DOT11_AUTH_CIPHER_PAIR ges[] = { { DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_NONE }, { DOT11_AUTH_ALGO_RSNA, DOT11_CIPHER_ALGO_BIP }, { DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_BIP },
        { DOT11_AUTH_ALGO_WPA3_SAE, DOT11_CIPHER_ALGO_BIP }, { DOT11_AUTH_ALGO_OWE, DOT11_CIPHER_ALGO_BIP } };
    WIFI_STATION_CAPABILITIES s = {}; s.Size = sizeof(s);
    s.ScanSSIDListSize = 4; s.DesiredSSIDListSize = 1; s.PrivacyExemptionListSize = 1; s.KeyMappingTableSize = 32; s.DefaultKeyTableSize = 4; s.WEPKeyValueMaxLength = 0x20; s.MaxNumPerSTA = 4;
    s.MFPCapable = TRUE;
    s.NumSupportedUnicastAlgorithms = ARRAYSIZE(uni); s.UnicastAlgorithmsList = uni;
    s.NumSupportedMulticastDataAlgorithms = ARRAYSIZE(uni); s.MulticastDataAlgorithmsList = uni;
    s.NumSupportedMulticastMgmtAlgorithms = ARRAYSIZE(ges); s.MulticastMgmtAlgorithmsList = ges;
    st = WifiDeviceSetStationCapabilities(D, &s);
    if (!NT_SUCCESS(st)) { NucleoLog("red: capacidades (2): %08X", (ULONG)st, 0); return st; }

    WDI_PHY_TYPE f2[] = { WDI_PHY_TYPE_HRDSSS, WDI_PHY_TYPE_ERP, WDI_PHY_TYPE_HT }, f5[] = { WDI_PHY_TYPE_OFDM, WDI_PHY_TYPE_HT, WDI_PHY_TYPE_VHT };
    static WDI_CHANNEL_MAPPING_ENTRY c2[] = { { 1, 2412 }, { 2, 2417 }, { 3, 2422 }, { 4, 2427 }, { 5, 2432 }, { 6, 2437 }, { 7, 2442 }, { 8, 2447 }, { 9, 2452 }, { 10, 2457 }, { 11, 2462 }, { 12, 2467 }, { 13, 2472 } };
    static WDI_CHANNEL_MAPPING_ENTRY c5[] = { { 36, 5180 }, { 40, 5200 }, { 44, 5220 }, { 48, 5240 }, { 52, 5260 }, { 56, 5280 }, { 60, 5300 }, { 64, 5320 }, { 100, 5500 }, { 104, 5520 }, { 108, 5540 },
        { 112, 5560 }, { 116, 5580 }, { 120, 5600 }, { 124, 5620 }, { 128, 5640 }, { 132, 5660 }, { 136, 5680 }, { 140, 5700 } };
    UINT32 a2[] = { 20 }, a5[] = { 20, 40, 80 };
    WIFI_BAND_INFO bi[2] = {};
    bi[0].BandID = WDI_BAND_ID_2400; bi[0].BandState = TRUE; bi[0].NumValidPhyTypes = ARRAYSIZE(f2); bi[0].ValidPhyTypeList = f2; bi[0].NumValidChannelTypes = ARRAYSIZE(c2); bi[0].ValidChannelTypes = c2; bi[0].NumChannelWidths = ARRAYSIZE(a2); bi[0].ChannelWidthList = a2;
    bi[1].BandID = WDI_BAND_ID_5000; bi[1].BandState = TRUE; bi[1].NumValidPhyTypes = ARRAYSIZE(f5); bi[1].ValidPhyTypeList = f5; bi[1].NumValidChannelTypes = ARRAYSIZE(c5); bi[1].ValidChannelTypes = c5; bi[1].NumChannelWidths = ARRAYSIZE(a5); bi[1].ChannelWidthList = a5;
    WIFI_BAND_CAPABILITIES b = {}; b.Size = sizeof(b); b.NumBands = 2; b.BandInfoList = bi;
    st = WifiDeviceSetBandCapabilities(D, &b);
    if (!NT_SUCCESS(st)) { NucleoLog("red: capacidades (3): %08X", (ULONG)st, 0); return st; }

    static WIFI_PHY_INFO fi[5]; static const UINT16 vel[] = { 2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108 };
    const WDI_PHY_TYPE t[] = { WDI_PHY_TYPE_HRDSSS, WDI_PHY_TYPE_ERP, WDI_PHY_TYPE_OFDM, WDI_PHY_TYPE_HT, WDI_PHY_TYPE_VHT };
    for (UINT k = 0; k < ARRAYSIZE(t); k++) {
        const UINT de = k == 2 ? 4 : 0, a = k == 0 ? 4 : ARRAYSIZE(vel);
        fi[k].PhyType = t[k]; fi[k].NumberDataRateEntries = a - de;
        for (UINT j = de; j < a; j++) { fi[k].DataRateList[j - de].DataRateFlag = WDI_DATA_RATE_RX_RATE | WDI_DATA_RATE_TX_RATE; fi[k].DataRateList[j - de].DataRateValue = vel[j]; }
    }
    WIFI_PHY_CAPABILITIES p = {}; p.Size = sizeof(p); p.NumPhyTypes = ARRAYSIZE(t); p.PhyInfoList = fi;
    st = WifiDeviceSetPhyCapabilities(D, &p);
    if (!NT_SUCCESS(st)) NucleoLog("red: capacidades (4): %08X", (ULONG)st, 0);
    return st;
}

static VOID EvtFiltro(NETADAPTER, NETRECEIVEFILTER) { }     /* a la radio solo llega lo nuestro y lo de todos: filtra Windows */
static VOID EvtTarjetaFuera(WDFOBJECT A) { if (g_Ada == static_cast<NETADAPTER>(A)) g_Ada = NULL; }

/* Ensayo: crear la tarjeta SIN arrancar el modem (que solo se puede una vez por encendido).  Parameters\\Ensayo = 1; Tarjeta = lo que ha dicho Windows */
static ULONG Param(PCWSTR Nombre, BOOLEAN Pone, ULONG V)
{
    WDFKEY k; UNICODE_STRING n; ULONG v = 0;
    RtlInitUnicodeString(&n, Nombre);
    if (!NT_SUCCESS(WdfDriverOpenParametersRegistryKey(WdfGetDriver(), Pone ? KEY_READ | KEY_WRITE : KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) return 0;
    if (Pone) WdfRegistryAssignULong(k, &n, V); else if (!NT_SUCCESS(WdfRegistryQueryULong(k, &n, &v))) v = 0;
    WdfRegistryClose(k);
    return v;
}
static VOID Clave(WDFKEY K, PCWSTR Nombre, PCSTR Que)          /* cuantos bytes tiene, en este momento, algo que NDIS lee al crear la tarjeta */
{
    UNICODE_STRING n; ULONG l = 0, t = 0; UCHAR *b = static_cast<UCHAR *>(ExAllocatePool2(POOL_FLAG_NON_PAGED, 1024, 'w05T')); NTSTATUS st;
    if (!b) return;
    RtlInitUnicodeString(&n, Nombre); st = WdfRegistryQueryValue(K, &n, 1024, b, &l, &t);
    NucleoLog(Que, (ULONG)st, l); ExFreePool(b);
}
static VOID Claves(WDFDEVICE D)
{
    WDFKEY k, e; UNICODE_STRING n;
    if (!NT_SUCCESS(WdfDeviceOpenRegistryKey(D, PLUGPLAY_REGKEY_DRIVER, KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) { NucleoLog("red: no se abre la clave del driver", 0, 0); return; }
    Clave(k, L"NetCfgInstanceId", "red: NetCfgInstanceId %08X, %u bytes"); Clave(k, L"NetworkInterfaceGuids", "red: NetworkInterfaceGuids %08X, %u bytes"); Clave(k, L"NetLuidIndex", "red: NetLuidIndex %08X, %u bytes");
    Clave(k, L"DriverDesc", "red: DriverDesc %08X, %u bytes");
    RtlInitUnicodeString(&n, L"Linkage");
    if (NT_SUCCESS(WdfRegistryOpenKey(k, &n, KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &e))) { Clave(e, L"Export", "red: Export %08X, %u bytes"); Clave(e, L"RootDevice", "red: RootDevice %08X, %u bytes"); WdfRegistryClose(e); }
    else NucleoLog("red: sin Linkage", 0, 0);
    WdfRegistryClose(k);
}
static BOOLEAN g_Ensayo;
static NTSTATUS EvtCrearTarjeta(WDFDEVICE D, NETADAPTER_INIT *Init)
{
    NET_ADAPTER_DATAPATH_CALLBACKS cb; WDF_OBJECT_ATTRIBUTES a; NETADAPTER t; NTSTATUS st;
    if (WifiAdapterInitGetType(Init) != WIFI_ADAPTER_EXTENSIBLE_STATION) return STATUS_NOT_SUPPORTED;
    NET_ADAPTER_DATAPATH_CALLBACKS_INIT(&cb, EvtCrearTx, EvtCrearRx);
    NetAdapterInitSetDatapathCallbacks(Init, &cb);
    WDF_OBJECT_ATTRIBUTES_INIT(&a); a.EvtCleanupCallback = EvtTarjetaFuera;
    Claves(D);
    st = NetAdapterCreate(Init, &a, &t);
    Param(L"Tarjeta", TRUE, NT_SUCCESS(st) ? 1 : (ULONG)st);
    if (!NT_SUCCESS(st)) { NucleoLog("red: crear la tarjeta: %08X", (ULONG)st, 0); return st; }
    st = WifiAdapterInitialize(t);
    if (!NT_SUCCESS(st)) { NucleoLog("red: WifiAdapterInitialize: %08X", (ULONG)st, 0); return st; }
    if (g_Ensayo) { NucleoLog("red: ENSAYO: Windows crea la tarjeta", 0, 0); return STATUS_CANCELLED; }      /* sin radio no se pone en marcha */

    NET_ADAPTER_LINK_LAYER_ADDRESS dir; NET_ADAPTER_LINK_LAYER_ADDRESS_INIT(&dir, 6, g_Dir);
    NetAdapterSetPermanentLinkLayerAddress(t, &dir); NetAdapterSetCurrentLinkLayerAddress(t, &dir);
    NET_ADAPTER_LINK_LAYER_CAPABILITIES l; NET_ADAPTER_LINK_LAYER_CAPABILITIES_INIT(&l, 433300000ull, 433300000ull);
    NetAdapterSetLinkLayerCapabilities(t, &l); NetAdapterSetLinkLayerMtuSize(t, 1500);
    NET_ADAPTER_TX_CAPABILITIES tx; NET_ADAPTER_TX_CAPABILITIES_INIT(&tx, 1);
    NET_ADAPTER_RX_CAPABILITIES rx; NET_ADAPTER_RX_CAPABILITIES_INIT_SYSTEM_MANAGED(&rx, 2048, 1);
    rx.FragmentRingNumberOfElementsHint = 1024;
    NetAdapterSetDataPathCapabilities(t, &tx, &rx);
    NET_ADAPTER_RECEIVE_FILTER_CAPABILITIES f; NET_ADAPTER_RECEIVE_FILTER_CAPABILITIES_INIT(&f, EvtFiltro);
    f.SupportedPacketFilters = NetPacketFilterFlagDirected | NetPacketFilterFlagMulticast | NetPacketFilterFlagBroadcast | NetPacketFilterFlagPromiscuous | NetPacketFilterFlagAllMulticast;
    f.MaximumMulticastAddresses = 32;
    NetAdapterSetReceiveFilterCapabilities(t, &f);
    NET_ADAPTER_LINK_STATE e; NET_ADAPTER_LINK_STATE_INIT(&e, 433300000ull, MediaConnectStateConnected, MediaDuplexStateFull, NetAdapterPauseFunctionTypeUnsupported, NetAdapterAutoNegotiationFlagNone);
    NetAdapterSetLinkState(t, &e);              /* en Wi-Fi siempre "conectada": si hay red o no lo dice WiFiCx */
    g_Ada = t;
    st = NetAdapterStart(t);
    if (!NT_SUCCESS(st)) g_Ada = NULL;
    NucleoLog("red: tarjeta en marcha: %08X (puerto %u)", (ULONG)st, WifiAdapterGetPortId(t));
    return st;
}
static NTSTATUS EvtCrearDirecto(WDFDEVICE, WIFIDIRECT_DEVICE_INIT *) { return STATUS_NOT_SUPPORTED; }      /* Wi-Fi Direct: no */

/* ---------------- arranque ---------------- */
static NTSTATUS EvtPreparar(WDFDEVICE D, WDFCMRESLIST, WDFCMRESLIST)
{
    NTSTATUS st;
    KIRQL i;
    g_Ensayo = Param(L"Ensayo", FALSE, 0) == 1;
    if (g_Ensayo) { NucleoLog("red: ---- ensayo sin radio, nombre %u", Param(L"Nombre", FALSE, 0), 0); Param(L"Tarjeta", TRUE, 0); g_Cerrada = TRUE; return Capacidades(D); }
    KeAcquireSpinLock(&g_Llave, &i); g_Cerrada = FALSE; KeReleaseSpinLock(&g_Llave, i);
    st = NucleoEmpezar(g_Dir);
    if (NT_SUCCESS(st)) st = Capacidades(D);
    if (!NT_SUCCESS(st)) { NucleoLog("red: no se da de alta (%08X)", (ULONG)st, 0); KeAcquireSpinLock(&g_Llave, &i); g_Cerrada = TRUE; KeReleaseSpinLock(&g_Llave, i); NucleoParar(); }
    return st;
}
static NTSTATUS EvtSoltar(WDFDEVICE, WDFCMRESLIST)
{
    KIRQL i; ENCARGO *e;
    KeAcquireSpinLock(&g_Llave, &i); g_Cerrada = TRUE; KeReleaseSpinLock(&g_Llave, i);
    NucleoParar();
    while ((e = RedEncargo(FALSE)) != NULL || (e = RedEncargo(TRUE)) != NULL) RedSuelta(e, STATUS_DEVICE_NOT_READY);
    return STATUS_SUCCESS;
}
static NTSTATUS EvtApagar(WDFDEVICE, WDF_POWER_DEVICE_STATE) { if (!g_Ensayo) NucleoApagar(); return STATUS_SUCCESS; }

static NTSTATUS EvtNuevo(WDFDRIVER, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDF_OBJECT_ATTRIBUTES a; WDFDEVICE d; NTSTATUS st; WIFI_DEVICE_CONFIG c;
    st = NetDeviceInitConfig(Init); if (!NT_SUCCESS(st)) return st;
    st = WifiDeviceInitConfig(Init); if (!NT_SUCCESS(st)) return st;
    if (Param(L"Nombre", FALSE, 0) == 1) { DECLARE_CONST_UNICODE_STRING(nom, L"\\Device\\T500Wifi"); st = WdfDeviceInitAssignName(Init, &nom); if (!NT_SUCCESS(st)) return st; }
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp); pp.EvtDevicePrepareHardware = EvtPreparar; pp.EvtDeviceReleaseHardware = EvtSoltar; pp.EvtDeviceD0Exit = EvtApagar;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pp);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&a, TARJETA);
    st = WdfDeviceCreate(&Init, &a, &d); if (!NT_SUCCESS(st)) return st;
    LaTarjeta(d)->Triage = WdfGetTriageInfo(); LaTarjeta(d)->Dev = d; g_Dev = d;
    WIFI_DEVICE_CONFIG_INIT(&c, WDI_VERSION_LATEST, EvtOrden, EvtCrearTarjeta, EvtCrearDirecto);
    st = WifiDeviceInitialize(d, &c);
    NucleoLog("red: WiFiCx %08X, version de Windows %X", (ULONG)st, NT_SUCCESS(st) ? WifiDeviceGetOsWdiVersion(d) : 0);
    return st;
}
extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    WDF_DRIVER_CONFIG c;
    KeInitializeEvent(&g_Trabajo, SynchronizationEvent, FALSE); KeInitializeSpinLock(&g_Llave); KeInitializeSpinLock(&g_Tx.L); KeInitializeSpinLock(&g_Rx.L); InitializeListHead(&g_Cola);
    WDF_DRIVER_CONFIG_INIT(&c, EvtNuevo);
    return WdfDriverCreate(DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &c, WDF_NO_HANDLE);
}
