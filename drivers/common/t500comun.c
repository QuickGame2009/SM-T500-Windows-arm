/* t500comun.c — utilidades compartidas por T500Pmic y T500Plataforma. */
#include <ntddk.h>

NTSYSAPI NTSTATUS NTAPI ZwOpenEvent(PHANDLE EventHandle, ACCESS_MASK DesiredAccess, POBJECT_ATTRIBUTES ObjectAttributes);

/* ¿Sigue cargado un HimaxSpiTouch antiguo (anterior al 14-dic) que también maneja el PMIC, la CPU y el
 * brillo?  Ese, y solo ese, crea el evento \BaseNamedObjects\HimaxUsbRescan.  Si existe, los drivers nuevos
 * no arrancan su parte hasta el siguiente reinicio, para no escribir el mismo hardware dos a la vez. */
BOOLEAN T500OtroDuenoPmic(VOID)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\BaseNamedObjects\\HimaxUsbRescan");
    OBJECT_ATTRIBUTES oa; HANDLE h;
    InitializeObjectAttributes(&oa, &n, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(ZwOpenEvent(&h, SYNCHRONIZE, &oa))) { ZwClose(h); return TRUE; }
    return FALSE;
}
