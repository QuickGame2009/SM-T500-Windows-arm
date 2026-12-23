/* t500prueba.h - cargar un driver de prueba solo hasta reiniciar.
 * El programa de pruebas apunta en Parameters\Bueno la ruta del driver instalado y pone en ImagePath la del de prueba.  Este, nada mas
 * empezar, deja ImagePath como estaba: pase lo que pase despues, al reiniciar vuelve el instalado. */
#pragma once
static BOOLEAN T500DePrueba(_In_ PCUNICODE_STRING Servicio)
{
    static UCHAR b[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 1024];
    static WCHAR ruta[300];
    KEY_VALUE_PARTIAL_INFORMATION *v = (KEY_VALUE_PARTIAL_INFORMATION *)b;
    UNICODE_STRING us, bueno, imagen;
    OBJECT_ATTRIBUTES oa;
    HANDLE hs, hp;
    ULONG n;
    BOOLEAN si = FALSE;
    RtlInitUnicodeString(&bueno, L"Bueno");
    RtlInitUnicodeString(&imagen, L"ImagePath");
    if (!NT_SUCCESS(RtlStringCbPrintfW(ruta, sizeof(ruta), L"%wZ\\Parameters", Servicio))) return FALSE;
    RtlInitUnicodeString(&us, ruta);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwOpenKey(&hp, KEY_READ | KEY_WRITE, &oa))) return FALSE;
    if (NT_SUCCESS(ZwQueryValueKey(hp, &bueno, KeyValuePartialInformation, v, sizeof(b), &n)) && v->DataLength > 2) {
        InitializeObjectAttributes(&oa, (PUNICODE_STRING)Servicio, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
        if (NT_SUCCESS(ZwOpenKey(&hs, KEY_READ | KEY_WRITE, &oa))) {
            if (NT_SUCCESS(ZwSetValueKey(hs, &imagen, 0, REG_EXPAND_SZ, v->Data, v->DataLength))) {
                si = TRUE;
                ZwDeleteValueKey(hp, &bueno);
                ZwFlushKey(hs);
            }
            ZwClose(hs);
        }
    }
    ZwClose(hp);
    return si;
}
