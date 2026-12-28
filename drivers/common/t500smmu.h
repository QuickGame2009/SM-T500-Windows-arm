/* t500smmu.h - T500Dsp, T500Wifi, T500Venus y T500Display buscan hueco (entrada y contexto) en el mismo SMMU, y al encender lo hacen casi a la vez.
 * Con esto lo buscan y lo cogen de uno en uno.  Solo a PASSIVE_LEVEL. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
NTSYSAPI NTSTATUS NTAPI ZwCreateEvent(PHANDLE H, ACCESS_MASK A, POBJECT_ATTRIBUTES O, EVENT_TYPE T, BOOLEAN Libre);
NTSYSAPI NTSTATUS NTAPI ZwSetEvent(HANDLE H, PLONG Antes);
NTSYSAPI NTSTATUS NTAPI ZwWaitForSingleObject(HANDLE H, BOOLEAN Avisos, PLARGE_INTEGER Tope);
#ifdef __cplusplus
}
#endif
static HANDLE SmmuTurno(VOID)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(L"\\KernelObjects\\T500Smmu"); OBJECT_ATTRIBUTES oa; HANDLE h; LARGE_INTEGER t;
    InitializeObjectAttributes(&oa, &n, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE | OBJ_OPENIF, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateEvent(&h, EVENT_ALL_ACCESS, &oa, SynchronizationEvent, TRUE))) return NULL;      /* sin turno, como antes */
    t.QuadPart = -20000000;             /* nadie tarda ni un milisegundo: a los 2 s se sigue igual */
    (VOID)ZwWaitForSingleObject(h, FALSE, &t);
    return h;
}
static VOID SmmuFin(HANDLE H) { if (H) { (VOID)ZwSetEvent(H, NULL); (VOID)ZwClose(H); } }
