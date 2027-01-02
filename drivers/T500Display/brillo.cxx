// brillo.cxx — la barra de brillo de Windows (Configuracion, el panel rapido y las teclas), por DXGK_BRIGHTNESS_INTERFACE.
//
// Aqui no se habla con el panel: solo se deja el valor en HKLM\SOFTWARE\T500Brillo\Brillo, como el regulador de la bandeja (T500Brillo.exe).
// T500Plataforma (brillo.c) lo mira cada 200 ms y lo manda por el DSI; asi hay uno solo hablando con el panel, y los tres mandos van a la vez.

#include "BDD.hxx"

static const WCHAR g_Clave[] = L"\\Registry\\Machine\\SOFTWARE\\T500Brillo";
static LONG g_Pedidos;

static ULONG Lee()
{
    ULONG v = 0xFFFFFFFF, nada = 0xFFFFFFFF;
    RTL_QUERY_REGISTRY_TABLE q[2] = {};
    q[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_TYPECHECK;
    q[0].Name = const_cast<PWSTR>(L"Brillo");
    q[0].EntryContext = &v;
    q[0].DefaultType = (REG_DWORD << RTL_QUERY_REGISTRY_TYPECHECK_SHIFT) | REG_NONE;
    q[0].DefaultData = &nada;
    q[0].DefaultLength = sizeof(nada);
    if (!NT_SUCCESS(RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, g_Clave, q, NULL, NULL)) || v > 100) return 0xFFFFFFFF;
    return v;
}

static VOID IfRef(PVOID) {}
static VOID IfDeref(PVOID) {}

static NTSTATUS GetPossibleBrightness(PVOID, ULONG BufferSize, PUCHAR LevelCount, PUCHAR Levels)
{
    if (!LevelCount || !Levels) return STATUS_INVALID_PARAMETER;
    if (BufferSize < 101) return STATUS_BUFFER_TOO_SMALL;
    for (UCHAR i = 0; i <= 100; i++) Levels[i] = i;
    *LevelCount = 101;
    return STATUS_SUCCESS;
}

static NTSTATUS SetBrightness(PVOID, UCHAR Brightness)
{
    ULONG v = Brightness > 100 ? 100 : Brightness;
    NTSTATUS s = STATUS_SUCCESS;
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_STATE;
    if (Lee() != v)
    {
        s = RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, g_Clave, L"Brillo", REG_DWORD, &v, sizeof(v));
        if (s == STATUS_OBJECT_NAME_NOT_FOUND && NT_SUCCESS(RtlCreateRegistryKey(RTL_REGISTRY_ABSOLUTE, const_cast<PWSTR>(g_Clave))))
            s = RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, g_Clave, L"Brillo", REG_DWORD, &v, sizeof(v));
    }
    if (InterlockedIncrement(&g_Pedidos) <= 20 || !NT_SUCCESS(s)) T5Log("brillo: Windows pide %u %%: %08X", v, s);
    return s;
}

static NTSTATUS GetBrightness(PVOID, PUCHAR Brightness)
{
    const ULONG v = Lee();
    if (!Brightness) return STATUS_INVALID_PARAMETER;
    *Brightness = v > 100 ? 50 : (UCHAR)v;
    return STATUS_SUCCESS;
}

NTSTATUS BddDdiQueryInterface(_In_ CONST PVOID MiniportDeviceContext, _In_ PQUERY_INTERFACE QueryInterface)
{
    if (!QueryInterface || !QueryInterface->InterfaceType || !QueryInterface->Interface) return STATUS_NOT_SUPPORTED;
    if (RtlCompareMemory(QueryInterface->InterfaceType, &GUID_DEVINTERFACE_BRIGHTNESS, sizeof(GUID)) == sizeof(GUID) &&
        QueryInterface->Size >= sizeof(DXGK_BRIGHTNESS_INTERFACE))
    {
        DXGK_BRIGHTNESS_INTERFACE* bi = (DXGK_BRIGHTNESS_INTERFACE*)QueryInterface->Interface;
        bi->Size = sizeof(DXGK_BRIGHTNESS_INTERFACE);
        bi->Version = 1;
        bi->Context = MiniportDeviceContext;
        bi->InterfaceReference = IfRef;
        bi->InterfaceDereference = IfDeref;
        bi->GetPossibleBrightness = GetPossibleBrightness;
        bi->SetBrightness = SetBrightness;
        bi->GetBrightness = GetBrightness;
        T5Log("brillo: Windows ha pedido la barra de brillo; ahora %u %%", Lee());
        return STATUS_SUCCESS;
    }
    return STATUS_NOT_SUPPORTED;
}
