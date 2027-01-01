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
#include <net/checksum.h>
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

struct APARATO { ULONG Nada; };                           /* la pieza de Wi-Fi Direct que busca y se empareja */
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(APARATO, ElAparato);

struct ADAPTADOR { ULONG Nada; };                         /* sin un tipo de contexto, NetAdapterCreate no admite atributos: C0000033 */
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(ADAPTADOR, ElAdaptador);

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
    KSPIN_LOCK L; BOOLEAN Anda; UINT32 P, F, FinP, FinF, Vez, VeP, VeF; volatile LONG Avisa; EX_RUNDOWN_REF Usa;     /* P y F: siguiente paquete y siguiente trozo; VeP y VeF: hasta donde se ensena a Windows */
};
static ANILLOS g_Tx, g_Rx;
static NET_EXTENSION g_RxSuma; static volatile BOOLEAN g_SumaIp = TRUE, g_SumaTcp = TRUE;      /* sumas comprobadas por la radio */

static VOID AnilloEmpieza(ANILLOS *A)
{
    KIRQL i;
    ExInitializeRundownProtection(&A->Usa);
    KeAcquireSpinLock(&A->L, &i);
    A->P = A->FinP = NetRingCollectionGetPacketRing(A->R)->BeginIndex; A->F = A->FinF = NetRingCollectionGetFragmentRing(A->R)->BeginIndex; A->VeP = A->P; A->VeF = A->F;
    A->Avisa = 0; A->Vez++; A->Anda = TRUE;
    KeReleaseSpinLock(&A->L, i);
}
static VOID AnilloPara(ANILLOS *A)
{
    KIRQL i; BOOLEAN andaba;
    KeAcquireSpinLock(&A->L, &i); andaba = A->Anda; A->Anda = FALSE; A->Vez++; KeReleaseSpinLock(&A->L, i);
    if (andaba) ExWaitForRundownProtectionRelease(&A->Usa);
}
static BOOLEAN AnilloAvanza(ANILLOS *A)                 /* devolver lo hecho y coger lo nuevo; si hay algo nuevo */
{
    KIRQL i; BOOLEAN hay = FALSE; NET_RING *p = NetRingCollectionGetPacketRing(A->R), *f = NetRingCollectionGetFragmentRing(A->R);
    KeAcquireSpinLock(&A->L, &i);
    if (A == &g_Tx) { A->VeP = A->P; A->VeF = A->F; }   /* lo que llega, en cambio, se ensena por tandas (RedToca): asi Windows puede unir los paquetes */
    if (A->Anda) { p->BeginIndex = A->VeP; f->BeginIndex = A->VeF; A->FinP = p->EndIndex; A->FinF = f->EndIndex; hay = A->P != A->FinP; }
    KeReleaseSpinLock(&A->L, i);
    return hay;
}
static VOID AnilloCancela(ANILLOS *A)                   /* devolverlo todo ya */
{
    KIRQL i; NET_RING *p = NetRingCollectionGetPacketRing(A->R), *f = NetRingCollectionGetFragmentRing(A->R);
    KeAcquireSpinLock(&A->L, &i);
    A->Vez++;
    if (A == &g_Rx) for (UINT32 k = A->P; k != p->EndIndex; k = NetRingIncrementIndex(p, k)) NetRingGetPacketAtIndex(p, k)->Ignore = 1;
    p->BeginIndex = A->P = A->VeP = A->FinP = p->EndIndex; f->BeginIndex = A->F = A->VeF = A->FinF = f->EndIndex;
    KeReleaseSpinLock(&A->L, i);
}
static BOOLEAN AnilloToca(ANILLOS *A)
{
    KIRQL i; BOOLEAN hay = FALSE;
    if (A->VeP == A->P && !A->Avisa) return FALSE;
    KeAcquireSpinLock(&A->L, &i);
    A->VeP = A->P; A->VeF = A->F;
    if (!A->Avisa) { KeReleaseSpinLock(&A->L, i); return FALSE; }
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
extern "C" BOOLEAN RedMete(const UCHAR *H, ULONG Nh, const UCHAR *D, ULONG N, ULONG Suma)
{
    KIRQL i; BOOLEAN ok = FALSE;
    KeAcquireSpinLock(&g_Rx.L, &i);
    if (g_Rx.Anda && g_Rx.P != g_Rx.FinP && g_Rx.F != g_Rx.FinF) {
        NET_RING *p = NetRingCollectionGetPacketRing(g_Rx.R), *f = NetRingCollectionGetFragmentRing(g_Rx.R);
        NET_FRAGMENT *t = NetRingGetFragmentAtIndex(f, g_Rx.F); NET_PACKET *q = NetRingGetPacketAtIndex(p, g_Rx.P);
        if (Nh + N <= t->Capacity) {
            UCHAR *b = (UCHAR *)NetExtensionGetFragmentVirtualAddress(&g_Rx.Va, g_Rx.F)->VirtualAddress;
            RtlCopyMemory(b, H, Nh); RtlCopyMemory(b + Nh, D, N);
            t->Offset = 0; t->ValidLength = Nh + N;
            q->FragmentIndex = g_Rx.F; q->FragmentCount = 1; q->Layout = {}; q->Ignore = 0;
            if (g_RxSuma.Enabled) {
                NET_PACKET_CHECKSUM *s = NetExtensionGetPacketChecksum(&g_RxSuma, g_Rx.P);
                *s = {}; s->Layer3 = g_SumaIp && (Suma & 1) ? NetPacketRxChecksumEvaluationValid : NetPacketRxChecksumEvaluationNotChecked;
                s->Layer4 = g_SumaTcp && (Suma & 2) ? NetPacketRxChecksumEvaluationValid : NetPacketRxChecksumEvaluationNotChecked;
            }
            g_Rx.F = NetRingIncrementIndex(f, g_Rx.F); g_Rx.P = NetRingIncrementIndex(p, g_Rx.P);
            ok = TRUE;
        }
    }
    KeReleaseSpinLock(&g_Rx.L, i);
    return ok;
}

static BOOLEAN Pendiente(ANILLOS *A)                    /* hay algo hecho que Windows no ha recogido */
{
    KIRQL i; BOOLEAN hay;
    KeAcquireSpinLock(&A->L, &i); hay = A->Anda && A->P != NetRingCollectionGetPacketRing(A->R)->BeginIndex; KeReleaseSpinLock(&A->L, i);
    return hay;
}
static VOID EvtTxEmpieza(NETPACKETQUEUE) { AnilloEmpieza(&g_Tx); }
static VOID EvtTxPara(NETPACKETQUEUE)    { AnilloPara(&g_Tx); }
static VOID EvtTxAvanza(NETPACKETQUEUE)  { if (AnilloAvanza(&g_Tx) && !g_Denso) KeSetEvent(&g_Trabajo, 0, FALSE); }
static VOID EvtTxCancela(NETPACKETQUEUE) { AnilloCancela(&g_Tx); }
static VOID EvtTxAvisa(NETPACKETQUEUE, BOOLEAN Si) { InterlockedExchange(&g_Tx.Avisa, Si ? 1 : 0); if (Si && Pendiente(&g_Tx)) KeSetEvent(&g_Trabajo, 0, FALSE); }
static VOID EvtRxEmpieza(NETPACKETQUEUE) { AnilloEmpieza(&g_Rx); }
static VOID EvtRxPara(NETPACKETQUEUE)    { AnilloPara(&g_Rx); }
static VOID EvtRxAvanza(NETPACKETQUEUE)  { AnilloAvanza(&g_Rx); }
static VOID EvtRxCancela(NETPACKETQUEUE) { AnilloCancela(&g_Rx); }
static VOID EvtRxAvisa(NETPACKETQUEUE, BOOLEAN Si) { InterlockedExchange(&g_Rx.Avisa, Si ? 1 : 0); if (Si && Pendiente(&g_Rx)) KeSetEvent(&g_Trabajo, 0, FALSE); }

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
    NET_EXTENSION_QUERY_INIT(&e, NET_PACKET_EXTENSION_CHECKSUM_NAME, NET_PACKET_EXTENSION_CHECKSUM_VERSION_1, NetExtensionTypePacket);
    NetRxQueueGetExtension(q, &e, &g_RxSuma);
    NucleoLog("red: sumas %u", g_RxSuma.Enabled, 0);
    return STATUS_SUCCESS;
}

/* La tarjeta de Wi-Fi Direct: de momento no lleva paquetes.  Lo que Windows mande se devuelve en el acto */
static VOID MudaTx(NETPACKETQUEUE Q)
{
    NET_RING_COLLECTION const *r = NetTxQueueGetRingCollection(Q); NET_RING *p = NetRingCollectionGetPacketRing(r), *f = NetRingCollectionGetFragmentRing(r);
    p->BeginIndex = p->EndIndex; f->BeginIndex = f->EndIndex;
}
static VOID MudaRxFuera(NETPACKETQUEUE Q)
{
    NET_RING_COLLECTION const *r = NetRxQueueGetRingCollection(Q); NET_RING *p = NetRingCollectionGetPacketRing(r), *f = NetRingCollectionGetFragmentRing(r);
    for (UINT32 k = p->BeginIndex; k != p->EndIndex; k = NetRingIncrementIndex(p, k)) NetRingGetPacketAtIndex(p, k)->Ignore = 1;
    p->BeginIndex = p->EndIndex; f->BeginIndex = f->EndIndex;
}
static VOID MudaNada(NETPACKETQUEUE) { }
static VOID MudaAvisa(NETPACKETQUEUE, BOOLEAN) { }
static NTSTATUS EvtMudaTx(NETADAPTER, NETTXQUEUE_INIT *Init)
{
    NET_PACKET_QUEUE_CONFIG c; NETPACKETQUEUE q;
    NET_PACKET_QUEUE_CONFIG_INIT(&c, MudaTx, MudaAvisa, MudaTx);
    return NetTxQueueCreate(Init, WDF_NO_OBJECT_ATTRIBUTES, &c, &q);
}
static NTSTATUS EvtMudaRx(NETADAPTER, NETRXQUEUE_INIT *Init)
{
    NET_PACKET_QUEUE_CONFIG c; NETPACKETQUEUE q;
    NET_PACKET_QUEUE_CONFIG_INIT(&c, MudaNada, MudaAvisa, MudaRxFuera);
    return NetRxQueueCreate(Init, WDF_NO_OBJECT_ATTRIBUTES, &c, &q);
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
        case Q_DESCUBRIR: id = WDI_INDICATION_P2P_DISCOVERY_COMPLETE; break;
        case Q_PEDIR: id = WDI_INDICATION_P2P_SEND_REQUEST_ACTION_FRAME_COMPLETE; break;
        case Q_RESPONDER: id = WDI_INDICATION_P2P_SEND_RESPONSE_ACTION_FRAME_COMPLETE; break;
        case Q_GRUPO: id = WDI_INDICATION_START_AP_COMPLETE; break;
        default: return;
        }
        break;
    case A_REDES: id = WDI_INDICATION_BSS_ENTRY_LIST; break;
    case A_ASOCIADO: id = WDI_INDICATION_ASSOCIATION_RESULT; if (N >= 14) RtlCopyMemory(g_Suyo, D + 8, 6); break;
    case A_DESASOCIADO: id = WDI_INDICATION_DISASSOCIATION; break;
    case A_ENLACE: id = WDI_INDICATION_LINK_STATE_CHANGE; break;
    case A_RADIO: id = WDI_INDICATION_RADIO_STATUS; break;
    case A_SAE: id = WDI_INDICATION_SAE_AUTH_PARAMS_NEEDED; break;
    case A_MEJOR: id = WDI_INDICATION_ROAMING_NEEDED; break;
    case A_ACCION: id = WDI_INDICATION_P2P_ACTION_FRAME_RECEIVED; break;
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
    if (id == WDI_TASK_SCAN) InterlockedIncrement(&g_Buscadas);
    if (id != WDI_GET_STATISTICS) { const LONG k = InterlockedIncrement(&g_Llegan) - 1; if (k < ARRAYSIZE(g_Dicho)) g_Dicho[k] = ((ULONG)id << 16) | reinterpret_cast<PWDI_MESSAGE_HEADER>(b)->PortId; }     /* lo apunta el hilo: aqui puede ser DISPATCH */
    switch (id) {
    case WDI_TASK_SCAN: que = Q_BUSCAR; break;
    case WDI_TASK_CONNECT: que = Q_CONECTAR; break;
    case WDI_TASK_ROAM: que = Q_CAMBIAR; break;
    case WDI_TASK_DISCONNECT: que = Q_DESCONECTAR; break;
    case WDI_TASK_DOT11_RESET: que = Q_REINICIAR; break;
    case WDI_TASK_SET_RADIO_STATE: que = Q_RADIO; break;
    case WDI_TASK_CHANGE_OPERATION_MODE: que = Q_MODO; break;
    case WDI_SET_SAE_AUTH_PARAMS: que = Q_SAE; break;
    /* Wi-Fi Direct */
    case WDI_TASK_P2P_DISCOVER: que = Q_DESCUBRIR; break;
    case WDI_TASK_P2P_SEND_REQUEST_ACTION_FRAME: que = Q_PEDIR; break;
    case WDI_TASK_P2P_SEND_RESPONSE_ACTION_FRAME: que = Q_RESPONDER; break;
    case WDI_TASK_START_AP: que = Q_GRUPO; break;
    case WDI_SET_P2P_LISTEN_STATE: que = Q_ESCUCHAR; tarea = FALSE; break;
    case WDI_SET_ADVERTISEMENT_INFORMATION: que = Q_ANUNCIAR; tarea = FALSE; break;
    case WDI_SET_P2P_WPS_ENABLED: WifiRequestComplete(Req, STATUS_SUCCESS, CABE); return;
    case WDI_GET_NEXT_ACTION_FRAME_DIALOG_TOKEN: {
        static volatile LONG ficha; const UCHAR t[5] = { 0xE1, 0, 1, 0, (UCHAR)(1 + (ULONG)InterlockedIncrement(&ficha) % 250) };
        if (sale < CABE + 5) { WifiRequestSetBytesNeeded(Req, CABE + 5); WifiRequestComplete(Req, STATUS_BUFFER_OVERFLOW, CABE); return; }
        RtlCopyMemory(b + CABE, t, 5); WifiRequestComplete(Req, STATUS_SUCCESS, CABE + 5);
        return;
    }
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
    case WDI_SET_CONNECTION_QUALITY: case WDI_SET_POWER_STATE:
        for (UINT o = CABE; o + 4 <= entra; ) {
            const UINT t = b[o] | (b[o + 1] << 8), l = b[o + 2] | (b[o + 3] << 8); ULONG v;
            if (l > entra - o - 4) break;
            if (l >= 4 && (t == 0xA3 || t == 0x44)) { RtlCopyMemory(&v, b + o + 4, 4); if (t == 0xA3) g_Prisa = v; else NucleoLog("WDI: Windows pone la tarjeta en D%u", v - 1, 0); }
            o += 4 + l;
        }
        WifiRequestComplete(Req, STATUS_SUCCESS, CABE);
        return;
    /* ajustes que no cambian nada en esta tarjeta */
    case WDI_SET_ADAPTER_CONFIGURATION: case WDI_SET_RECEIVE_PACKET_FILTER: case WDI_SET_MULTICAST_LIST:
    case WDI_SET_PRIVACY_EXEMPTION_LIST: case WDI_SET_DEFAULT_KEY_ID: case WDI_SET_ASSOCIATION_PARAMETERS: case WDI_SET_FLUSH_BSS_ENTRY:
    case WDI_SET_NEIGHBOR_REPORT_ENTRIES: case WDI_SET_NETWORK_LIST_OFFLOAD: case WDI_SET_END_DWELL_TIME:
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
/* Wi-Fi Direct no se ofrece de una sola manera valida, y Windows no dice que le molesta: acepta los datos y luego se queda callado (1-ene).
   Cada variante es un juego de datos; ensayo.ps1 las prueba sin encender la radio y deja puesta la primera con la que Windows sigue adelante. */
static const struct { UCHAR Papeles, Duenos, Clientes, Local, Dirs, Servicios, Filtro, Tabla, Claves, Antes, Accion; USHORT Campos; } VARIANTE[] = {
    { 1, 1, 1, 1, 1, 0, 2, 2, 1, 0, 0, 255 },   /* 1 */
    { 1, 1, 1, 1, 1, 1, 2, 2, 1, 0, 1, 255 },   /* 2: como el ejemplo WDI de Microsoft */
    { 2, 1, 1, 1, 2, 0, 2, 2, 1, 0, 1, 255 },   /* 3: una tarjeta para cada papel */
    { 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0 },     /* 4: el trozo de la documentacion, tal cual */
    { 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0 },     /* 5: lo minimo con direcciones */
    { 2, 1, 1, 1, 2, 0, 2, 2, 1, 1, 1, 255 },   /* 6: la 3, dicho antes que lo demas */
    { 4, 1, 1, 1, 4, 0, 8, 8, 1, 0, 1, 255 },   /* 7 */
    { 2, 1, 1, 1, 2, 1, 8, 8, 2, 0, 1, 255 },   /* 8: solo WPA2 */
    { 1, 0, 1, 1, 1, 0, 8, 1, 1, 0, 1, 256 },   /* 9: sin dueno, con otra direccion */
    { 1, 0, 1, 0, 1, 0, 8, 1, 1, 0, 0, 256 },   /* 10: la de wifi-directo-3, que no va */
};
static VOID Ofrecer(WDFDEVICE D)
{
    static WDI_MAC_ADDRESS dirs[4]; static DOT11_AUTH_CIPHER_PAIR cl[] = { { DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_CCMP }, { DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_NONE }, { DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_WEP } };
    WIFI_WIFIDIRECT_CAPABILITIES w = {}; WDFKEY k; ULONG cuantas = 0; DECLARE_CONST_UNICODE_STRING(num, L"NumberOfNetworkInterfaces");
    if (!g_Variante || g_Variante > ARRAYSIZE(VARIANTE)) return;
    /* cada pieza de Wi-Fi Direct es otra conexion para Windows: el .inf tiene que decir que caben */
    if (NT_SUCCESS(WdfDeviceOpenRegistryKey(D, PLUGPLAY_REGKEY_DRIVER, KEY_READ, WDF_NO_OBJECT_ATTRIBUTES, &k))) { (void)WdfRegistryQueryULong(k, &num, &cuantas); WdfRegistryClose(k); }
    if (cuantas < 2) { NucleoLog("red: la tarjeta solo admite %u conexiones: sin Wi-Fi Direct", cuantas, 0); return; }
    const auto &v = VARIANTE[g_Variante - 1]; const ULONG nc = v.Claves == 2 ? 1 : v.Claves ? ARRAYSIZE(cl) : 0;
    RtlCopyMemory(w.DeviceAddress, g_Dir, 6); if (v.Local) w.DeviceAddress[0] |= 2;
    for (ULONG j = 0; j < ARRAYSIZE(dirs); j++) { RtlCopyMemory(dirs[j].Address, g_Dir, 6); dirs[j].Address[0] |= 2; dirs[j].Address[4] ^= (UCHAR)(0x80 + j); }
    RtlCopyMemory(g_DirAparato, w.DeviceAddress, 6); RtlCopyMemory(g_DirPapel, dirs[0].Address, 6);
    w.Size = sizeof(w); w.WFDRoleCount = v.Papeles; w.ConcurrentGOCount = v.Duenos; w.ConcurrentClientCount = v.Clientes;
    if (v.Servicios) { w.ServiceDiscoverySupported = w.ServiceNameDiscoverySupported = w.ServiceInformationDiscoverySupported = TRUE; w.ServiceNameAdvertisementsMaxBytesSupported = 500; w.ServiceInformationAdvertisementsMaxBytesSupported = 5000; }
    w.DiscoveryFilterListSize = v.Filtro; w.GOClientTableSize = v.Tabla; w.MaxVendorSpecificExtensionIESize = v.Campos;
    if (v.Claves) { w.ScanSSIDListSize = 1; w.DesiredSSIDListSize = 1; w.PrivacyExemptionListSize = 1; w.AssociationTableSize = v.Tabla; w.DefaultKeyTableSize = 4; w.WEPKeyValueMaxLength = 0x20; }
    w.NumSupportedUnicastAlgorithms = nc; w.UnicastAlgorithms = nc ? cl : NULL; w.NumSupportedMulticastDataAlgorithms = nc; w.MulticastDataAlgorithms = nc ? cl : NULL;
    w.NumInterfaceAddresses = v.Dirs; w.InterfaceAddressList = v.Dirs ? dirs : NULL;
    const NTSTATUS st = WifiDeviceSetWiFiDirectCapabilities(D, &w);
    NucleoLog("red: Wi-Fi Direct ofrecido a Windows, variante %u: %08X", g_Variante, (ULONG)st);      /* si no lo quiere, se sigue sin el */
}
static NTSTATUS Capacidades(WDFDEVICE D)
{
    NTSTATUS st; BOOLEAN antes, accion;
    if (!NucleoDirecto()) g_Variante = 0;
    antes = g_Variante && g_Variante <= ARRAYSIZE(VARIANTE) && VARIANTE[g_Variante - 1].Antes; accion = g_Variante && g_Variante <= ARRAYSIZE(VARIANTE) && VARIANTE[g_Variante - 1].Accion;
    if (antes) Ofrecer(D);
    WIFI_DEVICE_CAPABILITIES d = {}; d.Size = sizeof(d);
    d.HardwareRadioState = TRUE; d.SoftwareRadioState = TRUE; d.ActionFramesSupported = accion;
    RtlCopyMemory(d.FirmwareVersion, "HL.3.2.4", sizeof("HL.3.2.4"));
    d.NumRxStreams = 1; d.NumTxStreams = 1; d.SAEAuthenticationSupported = TRUE;
    d.BluetoothCoexistenceSupport = WDI_BLUETOOTH_COEXISTENCE_PERFORMANCE_MAINTAINED;
    st = WifiDeviceSetDeviceCapabilities(D, &d);
    if (!NT_SUCCESS(st)) { NucleoLog("red: capacidades (1): %08X", (ULONG)st, 0); return st; }

    DOT11_AUTH_CIPHER_PAIR uni[] = {
        { DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_NONE }, { DOT11_AUTH_ALGO_RSNA, DOT11_CIPHER_ALGO_CCMP }, { DOT11_AUTH_ALGO_RSNA_PSK, DOT11_CIPHER_ALGO_CCMP },
        { DOT11_AUTH_ALGO_80211_OPEN, DOT11_CIPHER_ALGO_WEP },       /* solo para el boton WPS: Windows entra con un perfil "abierto + WEP", y sin esto se rinde (1169) */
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
        { 112, 5560 }, { 116, 5580 }, { 120, 5600 }, { 124, 5620 }, { 128, 5640 }, { 132, 5660 }, { 136, 5680 }, { 140, 5700 },
        { 149, 5745 }, { 153, 5765 }, { 157, 5785 }, { 161, 5805 }, { 165, 5825 } };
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
    if (!NT_SUCCESS(st)) { NucleoLog("red: capacidades (4): %08X", (ULONG)st, 0); return st; }
    if (!antes) Ofrecer(D);
    return st;
}

static VOID EvtSumas(NETADAPTER, NETOFFLOAD O) { g_SumaIp = NetOffloadIsRxChecksumIPv4Enabled(O); g_SumaTcp = NetOffloadIsRxChecksumTcpEnabled(O) && NetOffloadIsRxChecksumUdpEnabled(O); }
static VOID EvtFiltro(NETADAPTER, NETRECEIVEFILTER) { }     /* a la radio solo llega lo nuestro y lo de todos: filtra Windows */
static VOID EvtTarjetaFuera(WDFOBJECT A) { if (g_Ada == static_cast<NETADAPTER>(A)) g_Ada = NULL; }
static VOID EvtPapelFuera(WDFOBJECT) { g_PPapel = SIN_PUERTO; }
static VOID EvtAparatoFuera(WDFOBJECT) { g_PAparato = SIN_PUERTO; }

static NTSTATUS EvtCrearTarjeta(WDFDEVICE, NETADAPTER_INIT *Init)
{
    NET_ADAPTER_DATAPATH_CALLBACKS cb; WDF_OBJECT_ATTRIBUTES a; NETADAPTER t; NTSTATUS st;
    const WIFI_ADAPTER_TYPE clase = WifiAdapterInitGetType(Init); const BOOLEAN papel = clase == WIFI_ADAPTER_WIFI_DIRECT_ROLE;
    if (clase != WIFI_ADAPTER_EXTENSIBLE_STATION && !papel) { NucleoLog("red: Windows pide una tarjeta de clase %u: no", clase, 0); return STATUS_NOT_SUPPORTED; }
    if (papel) { NET_ADAPTER_DATAPATH_CALLBACKS_INIT(&cb, EvtMudaTx, EvtMudaRx); } else { NET_ADAPTER_DATAPATH_CALLBACKS_INIT(&cb, EvtCrearTx, EvtCrearRx); }
    NetAdapterInitSetDatapathCallbacks(Init, &cb);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&a, ADAPTADOR); a.EvtCleanupCallback = papel ? EvtPapelFuera : EvtTarjetaFuera;
    st = NetAdapterCreate(Init, &a, &t);
    if (!NT_SUCCESS(st)) { NucleoLog("red: crear la tarjeta: %08X", (ULONG)st, 0); return st; }
    st = WifiAdapterInitialize(t);
    if (!NT_SUCCESS(st)) { NucleoLog("red: WifiAdapterInitialize: %08X", (ULONG)st, 0); return st; }

    NET_ADAPTER_LINK_LAYER_ADDRESS dir; NET_ADAPTER_LINK_LAYER_ADDRESS_INIT(&dir, 6, papel ? g_DirPapel : g_Dir);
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
    NET_ADAPTER_OFFLOAD_RX_CHECKSUM_CAPABILITIES sumas; NET_ADAPTER_OFFLOAD_RX_CHECKSUM_CAPABILITIES_INIT(&sumas, EvtSumas);
    NetAdapterOffloadSetRxChecksumCapabilities(t, &sumas);
    NET_ADAPTER_LINK_STATE e; NET_ADAPTER_LINK_STATE_INIT(&e, 433300000ull, MediaConnectStateConnected, MediaDuplexStateFull, NetAdapterPauseFunctionTypeUnsupported, NetAdapterAutoNegotiationFlagNone);
    NetAdapterSetLinkState(t, &e);              /* en Wi-Fi siempre "conectada": si hay red o no lo dice WiFiCx */
    if (papel) {
        g_PPapel = (USHORT)WifiAdapterGetPortId(t);
        st = NetAdapterStart(t);
        NucleoLog("red: tarjeta de Wi-Fi Direct: %08X (puerto %u)", (ULONG)st, g_PPapel);
        return st;
    }
    g_Ada = t;
    st = NetAdapterStart(t);
    if (!NT_SUCCESS(st)) g_Ada = NULL;
    NucleoLog("red: tarjeta en marcha: %08X (puerto %u)", (ULONG)st, WifiAdapterGetPortId(t));
    return st;
}
static NTSTATUS EvtCrearDirecto(WDFDEVICE, WIFIDIRECT_DEVICE_INIT *Init)
{
    NucleoLog("red: Windows pide la pieza de Wi-Fi Direct", 0, 0);
    WDF_OBJECT_ATTRIBUTES a; WIFIDIRECTDEVICE w; NTSTATUS st;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&a, APARATO); a.EvtCleanupCallback = EvtAparatoFuera;
    st = WifiDirectDeviceCreate(Init, &a, &w);
    if (NT_SUCCESS(st)) st = WifiDirectDeviceInitialize(w);
    if (NT_SUCCESS(st)) g_PAparato = (USHORT)WifiDirectDeviceGetPortId(w);
    NucleoLog("red: aparato de Wi-Fi Direct: %08X (puerto %u)", (ULONG)st, g_PAparato);
    return st;
}

/* ---------------- arranque ---------------- */
static NTSTATUS EvtPreparar(WDFDEVICE D, WDFCMRESLIST, WDFCMRESLIST)
{
    NTSTATUS st;
    KIRQL i;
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
static NTSTATUS EvtApagar(WDFDEVICE, WDF_POWER_DEVICE_STATE A) { NucleoLog("red: Windows deja la tarjeta (%u)", A, 0); NucleoApagar(); return STATUS_SUCCESS; }
static NTSTATUS EvtVolver(WDFDEVICE, WDF_POWER_DEVICE_STATE De) { if (De != WdfPowerDeviceD3Final) NucleoLog("red: Windows vuelve a la tarjeta (%u)", De, 0); return STATUS_SUCCESS; }

/* Con una UEFI nueva y una instalacion antigua podrian estar a la vez el dispositivo ACPI y el ROOT: solo vale uno */
static volatile LONG g_Una;
static VOID EvtFuera(WDFOBJECT) { InterlockedExchange(&g_Una, 0); }
static NTSTATUS EvtNuevo(WDFDRIVER, PWDFDEVICE_INIT Init)
{
    WDF_PNPPOWER_EVENT_CALLBACKS pp; WDF_OBJECT_ATTRIBUTES a; WDFDEVICE d; NTSTATUS st; WIFI_DEVICE_CONFIG c;
    st = NetDeviceInitConfig(Init); if (!NT_SUCCESS(st)) return st;
    st = WifiDeviceInitConfig(Init); if (!NT_SUCCESS(st)) return st;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&pp); pp.EvtDevicePrepareHardware = EvtPreparar; pp.EvtDeviceReleaseHardware = EvtSoltar; pp.EvtDeviceD0Exit = EvtApagar; pp.EvtDeviceD0Entry = EvtVolver;
    WdfDeviceInitSetPnpPowerEventCallbacks(Init, &pp);
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&a, TARJETA); a.EvtCleanupCallback = EvtFuera;
    if (InterlockedExchange(&g_Una, 1)) { NucleoLog("red: ya hay otro dispositivo T500Wifi; este se ignora", 0, 0); return STATUS_DEVICE_ALREADY_ATTACHED; }
    st = WdfDeviceCreate(&Init, &a, &d); if (!NT_SUCCESS(st)) { InterlockedExchange(&g_Una, 0); return st; }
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
