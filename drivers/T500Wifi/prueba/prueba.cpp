// prueba.cpp - comprueba con la biblioteca oficial de Microsoft (WificxTLVGenParse) los mensajes que escribe wdi.h, sacados del simulador,
// y escribe otros como los de Windows para darselos a wdi.h.  Se ejecuta en GitHub Actions; no va en la tablet.
#include <windows.h>
#include <ndis/types.h>
#include <ndis/status.h>
#include <ntddndis.h>
#include <stdio.h>
#include <stdlib.h>
#include <new>
#include "dot11wificxintf.h"
#include "dot11wificxtypes.hpp"
#include "TLVGeneratorParser.hpp"
void *__cdecl operator new(size_t n, ULONG_PTR) noexcept { return calloc(1, n); }
void __cdecl operator delete(void *p, ULONG_PTR) noexcept { free(p); }
void __cdecl operator delete[](void *p, ULONG_PTR) noexcept { free(p); }
static int mal;
#define MIRA(que, T, F, C) case que: { T p{}; nd = F(n, d, &c, &p); C(&p); break; }
static void Saca(const char *q, ULONG n, const UINT8 *d) { printf("SACA %s ", q); for (ULONG i = 0; i < n; i++) printf("%02x", d[i]); puts(""); }
int main(int, char **a)
{
    FILE *f = fopen(a[1], "rb"); static UINT8 d[70000]; ULONG h[2];
    printf("version %x\n", WDI_VERSION_LATEST);
    while (fread(h, 8, 1, f) == 1) {
        const ULONG n = h[1]; fread(d, n, 1, f);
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
            printf("aviso %lu, %lu bytes, version %lx: %08lx\n", h[0], n, v, (ULONG)nd);
            if (nd) mal++;
        }
    }
    printf("mal: %d\n", mal);
    return mal != 0;
}
