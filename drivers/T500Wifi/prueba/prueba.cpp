// prueba.cpp - comprueba con la biblioteca oficial de Microsoft (WificxTLVGenParse) los mensajes que escribe wdi.h, sacados del simulador,
// y escribe otros como los de Windows para darselos a wdi.h.  Se ejecuta en GitHub Actions; no va en la tablet.
#include <ntddk.h>
#include <ndis.h>
#include "dot11wificxintf.h"
#include "dot11wificxtypes.hpp"
#include "TLVGeneratorParser.hpp"
extern "C" { int Lee(void *d, ULONG n); void Di(const char *f, ...); void *Pide(size_t n); void Suelta(void *p); }       // cosas.c
void *__cdecl operator new(size_t n, ULONG_PTR) noexcept { return Pide(n); }
void __cdecl operator delete(void *p, ULONG_PTR) noexcept { Suelta(p); }
void __cdecl operator delete[](void *p, ULONG_PTR) noexcept { Suelta(p); }
void __cdecl operator delete[](void *p) noexcept { Suelta(p); }
static int mal;
#define MIRA(que, T, F, C) case que: { T p{}; nd = F(n, d, &c, &p); C(&p); break; }
static void Saca(const char *q, ULONG n, const UINT8 *d) { Di("SACA %s ", q); for (ULONG i = 0; i < n; i++) Di("%02x", d[i]); Di("\n"); }
extern "C" int Probar()
{
    static UINT8 d[70000]; ULONG h[2];
    Di("version %x\n", WDI_VERSION_LATEST);
#define NUM(x) Di("numero %s = %d\n", #x, (int)x)
    NUM(WDI_SET_ADAPTER_CONFIGURATION); NUM(WDI_TASK_SET_RADIO_STATE); NUM(WDI_TASK_SCAN); NUM(WDI_TASK_DOT11_RESET); NUM(WDI_SET_P2P_LISTEN_STATE); NUM(WDI_SET_ADVERTISEMENT_INFORMATION); NUM(WDI_TASK_CHANGE_OPERATION_MODE); NUM(WDI_SET_POWER_STATE);
    while (Lee(h, 8)) {
        const ULONG n = h[1]; Lee(d, n);
        const ULONG vs[] = { WDI_VERSION_LATEST };
        for (ULONG v : vs) {
            TLV_CONTEXT c{}; c.PeerVersion = v; NDIS_STATUS nd = -1;
            switch (h[0]) {
            MIRA(1, WDI_INDICATION_BSS_ENTRY_LIST_PARAMETERS, ParseWdiIndicationBssEntryListFromIhv, CleanupParsedWdiIndicationBssEntryListFromIhv)
            MIRA(2, WDI_INDICATION_ASSOCIATION_RESULT_LIST, ParseWdiIndicationAssociationResultFromIhv, CleanupParsedWdiIndicationAssociationResultFromIhv)
            MIRA(3, WDI_INDICATION_DISASSOCIATION_PARAMETERS, ParseWdiIndicationDisassociationFromIhv, CleanupParsedWdiIndicationDisassociationFromIhv)
            MIRA(4, WDI_INDICATION_LINK_STATE_CHANGE_PARAMETERS, ParseWdiIndicationLinkStateChangeFromIhv, CleanupParsedWdiIndicationLinkStateChangeFromIhv)
            MIRA(5, WDI_INDICATION_RADIO_STATUS_PARAMETERS, ParseWdiIndicationRadioStatusFromIhv, CleanupParsedWdiIndicationRadioStatusFromIhv)
            MIRA(6, WDI_INDICATION_SAE_AUTH_PARAMS_NEEDED_PARAMETERS, ParseWdiIndicationSaeAuthParamsNeededFromIhv, CleanupParsedWdiIndicationSaeAuthParamsNeededFromIhv)
            MIRA(8, WDI_INDICATION_ROAMING_NEEDED_PARAMETERS, ParseWdiIndicationRoamingNeededFromIhv, CleanupParsedWdiIndicationRoamingNeededFromIhv)
            MIRA(14, WDI_INDICATION_P2P_SEND_REQUEST_ACTION_FRAME_COMPLETE_PARAMETERS, ParseWdiIndicationP2pSendRequestActionFrameCompleteFromIhv, CleanupParsedWdiIndicationP2pSendRequestActionFrameCompleteFromIhv)
            MIRA(2000, WDI_INDICATION_P2P_ACTION_FRAME_RECEIVED_PARAMETERS, ParseWdiIndicationP2pActionFrameReceivedFromIhv, CleanupParsedWdiIndicationP2pActionFrameReceivedFromIhv)
            MIRA(15, WDI_INDICATION_P2P_SEND_RESPONSE_ACTION_FRAME_COMPLETE_PARAMETERS, ParseWdiIndicationP2pSendResponseActionFrameCompleteFromIhv, CleanupParsedWdiIndicationP2pSendResponseActionFrameCompleteFromIhv)
            MIRA(18, WDI_INDICATION_SEND_AP_ASSOCIATION_RESPONSE_COMPLETE_PARAMETERS, ParseWdiIndicationSendApAssociationResponseCompleteFromIhv, CleanupParsedWdiIndicationSendApAssociationResponseCompleteFromIhv)
            MIRA(2100, WDI_INDICATION_AP_ASSOCIATION_REQUEST_RECEIVED_PARAMETERS, ParseWdiIndicationApAssociationRequestReceivedFromIhv, CleanupParsedWdiIndicationApAssociationRequestReceivedFromIhv)
            MIRA(2200, WDI_INDICATION_P2P_GROUP_OPERATING_CHANNEL_PARAMETERS, ParseWdiIndicationP2pGroupOperatingChannelFromIhv, CleanupParsedWdiIndicationP2pGroupOperatingChannelFromIhv)
            MIRA(7, WDI_GET_STATISTICS_PARAMETERS, ParseWdiGetStatisticsFromIhv, CleanupParsedWdiGetStatisticsFromIhv)
            }
            Di("aviso %lu, %lu bytes, version %lx: %08lx\n", h[0], n, v, (ULONG)nd);
            if (nd) mal++;
        }
    }
    /* ordenes como las de Windows, con datos inventados: la salida se le da a wdi.h en el simulador */
    {
        TLV_CONTEXT c{}; c.PeerVersion = WDI_VERSION_LATEST; ULONG n; UINT8 *o; NDIS_STATUS nd;
        UINT8 ssid[] = { 'm', 'i', ' ', 'c', 'a', 's', 'a' }, ie[] = { 127, 2, 0, 8 }, pmk[16] = { 1, 2, 3 }, baliza[60] = { 1 };
        WDI_MAC_ADDRESS ap = { { 0x10, 0x20, 0x30, 0x40, 0x50, 0x60 } };
        {
            WDI_TASK_CONNECT_PARAMETERS p{}; auto &q = p.ConnectParameters;
            WDI_SSID s1; s1.SimpleAssign(ssid, 7); WDI_AUTH_ALGORITHM al[] = { WDI_AUTH_ALGO_RSNA_PSK }; WDI_CIPHER_ALGORITHM mu[] = { WDI_CIPHER_ALGO_CCMP, WDI_CIPHER_ALGO_TKIP }, un[] = { WDI_CIPHER_ALGO_CCMP };
            q.ConnectionSettings.MFPEnabled = 1;
            q.SSIDList.SimpleAssign(&s1, 1); q.AuthenticationAlgorithms.SimpleAssign(al, 1); q.MulticastCipherAlgorithms.SimpleAssign(mu, 2); q.UnicastCipherAlgorithms.SimpleAssign(un, 1);
            q.Optional.AssociationRequestVendorIE_IsPresent = 1; q.AssociationRequestVendorIE.SimpleAssign(ie, 4);
            WDI_CONNECT_BSS_ENTRY_CONTAINER e{}; e.BSSID = ap; e.SignalInfo.RSSI = -50; e.SignalInfo.LinkQuality = 90; e.ChannelInfo.ChannelNumber = 36; e.ChannelInfo.BandId = WDI_BAND_ID_5000;
            e.Optional.BeaconFrame_IsPresent = 1; e.BeaconFrame.SimpleAssign(baliza, 60);
            e.Optional.PMKID_IsPresent = 1; e.PMKID.SimpleAssign(pmk, 16);
            p.PreferredBSSEntryList.SimpleAssign(&e, 1);
            nd = GenerateWdiTaskConnectToIhv(&p, 0, &c, &n, &o); if (nd) { Di("conectar: %x\n", nd); mal++; } else { Saca("conectar", n, o); FreeGenerated(o); }
        }
        {
            WDI_INDICATION_ROAMING_NEEDED_PARAMETERS p{};
            nd = GenerateWdiIndicationRoamingNeededFromIhv(&p, 0, &c, &n, &o); if (nd) { Di("mejor: %x\n", nd); mal++; } else { Saca("mejor", n, o); FreeGenerated(o); }
        }
        {
            WDI_SCAN_PARAMETERS p{}; WDI_SSID s1; s1.SimpleAssign(ssid, 7);
            for (int i = 0; i < 6; i++) p.BSSID.Address[i] = 0xFF;
            p.SSIDList.SimpleAssign(&s1, 1); p.ScanModeParameters.ScanRepeatCount = 1;
            nd = GenerateWdiTaskScanToIhv(&p, 0, &c, &n, &o); if (nd) { Di("buscar: %x\n", nd); mal++; } else { Saca("buscar", n, o); FreeGenerated(o); }
        }
        {
            WDI_SET_ADD_CIPHER_KEYS_PARAMETERS p{}; WDI_SET_ADD_CIPHER_KEYS_CONTAINER k[2] = {}; UINT8 cl[16], tk[16], mi[16], pn[6] = {};
            for (int i = 0; i < 16; i++) { cl[i] = 0x33; tk[i] = (UINT8)i; mi[i] = (UINT8)(0x80 + i); }
            k[0].Optional.PeerMacAddress_IsPresent = 1; k[0].PeerMacAddress = ap; k[0].CipherKeyTypeInfo.CipherAlgorithm = WDI_CIPHER_ALGO_CCMP; k[0].CipherKeyTypeInfo.Direction = WDI_CIPHER_KEY_DIRECTION_BOTH; k[0].CipherKeyTypeInfo.KeyType = WDI_CIPHER_KEY_TYPE_PAIRWISE_KEY;
            k[0].Optional.CCMPKey_IsPresent = 1; k[0].CCMPKey.SimpleAssign(cl, 16);
            k[1].Optional.CipherKeyID_IsPresent = 1; k[1].CipherKeyID.CipherKeyID = 2; k[1].CipherKeyTypeInfo.CipherAlgorithm = WDI_CIPHER_ALGO_TKIP; k[1].CipherKeyTypeInfo.Direction = WDI_CIPHER_KEY_DIRECTION_INBOUND; k[1].CipherKeyTypeInfo.KeyType = WDI_CIPHER_KEY_TYPE_GROUP_KEY;
            k[1].Optional.TKIPInfo_IsPresent = 1; k[1].TKIPInfo.TKIPKey.SimpleAssign(tk, 16); k[1].TKIPInfo.TKIPMIC.SimpleAssign(mi, 16);
            p.SetCipherKey.SimpleAssign(k, 2); (void)pn;
            nd = GenerateWdiSetAddCipherKeysToIhv(&p, 0, &c, &n, &o); if (nd) { Di("claves: %x\n", nd); mal++; } else { Saca("claves", n, o); FreeGenerated(o); }
        }
    }
    Di("mal: %d\n", mal);
    return mal != 0;
}
