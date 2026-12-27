// prueba.cpp - comprueba con la biblioteca oficial de Microsoft (WificxTLVGenParse) los mensajes que escribe wdi.h, sacados del simulador,
// y escribe otros como los de Windows para darselos a wdi.h.  Se ejecuta en GitHub Actions; no va en la tablet.
#include <ntddk.h>
#include <ntddndis.h>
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
    while (Lee(h, 8)) {
        const ULONG n = h[1]; Lee(d, n);
        const ULONG vs[] = { 0x00010015, 0x00010100, 0x00010109, WDI_VERSION_LATEST };
        for (ULONG v : vs) {
            TLV_CONTEXT c{}; c.PeerVersion = v; NDIS_STATUS nd = -1;
            switch (h[0]) {
            MIRA(1, WDI_INDICATION_BSS_ENTRY_LIST_PARAMETERS, ParseWdiIndicationBssEntryListFromIhv, CleanupParsedWdiIndicationBssEntryListFromIhv)
            MIRA(2, WDI_INDICATION_ASSOCIATION_RESULT_LIST, ParseWdiIndicationAssociationResultFromIhv, CleanupParsedWdiIndicationAssociationResultFromIhv)
            MIRA(3, WDI_INDICATION_DISASSOCIATION_PARAMETERS, ParseWdiIndicationDisassociationFromIhv, CleanupParsedWdiIndicationDisassociationFromIhv)
            MIRA(4, WDI_INDICATION_LINK_STATE_CHANGE_PARAMETERS, ParseWdiIndicationLinkStateChangeFromIhv, CleanupParsedWdiIndicationLinkStateChangeFromIhv)
            MIRA(5, WDI_INDICATION_RADIO_STATUS_PARAMETERS, ParseWdiIndicationRadioStatusFromIhv, CleanupParsedWdiIndicationRadioStatusFromIhv)
            MIRA(6, WDI_INDICATION_SAE_AUTH_PARAMS_NEEDED_PARAMETERS, ParseWdiIndicationSaeAuthParamsNeededFromIhv, CleanupParsedWdiIndicationSaeAuthParamsNeededFromIhv)
            MIRA(7, WDI_GET_STATISTICS_PARAMETERS, ParseWdiGetStatisticsFromIhv, CleanupParsedWdiGetStatisticsFromIhv)
            }
            Di("aviso %lu, %lu bytes, version %lx: %08lx\n", h[0], n, v, (ULONG)nd);
            if (nd) mal++;
        }
    }
    Di("mal: %d\n", mal);
    return mal != 0;
}
