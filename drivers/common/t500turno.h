/* t500turno.h - turnos entre nuestros drivers: cada uno es un .sys aparte, asi que el candado es un aviso con nombre que abren todos.  Solo a PASSIVE_LEVEL. */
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
/* NULL = sin turno: se sigue igual.  *Tarde = TRUE si es porque en Ms milisegundos no ha llegado */
static HANDLE TurnoPedir(PUNICODE_STRING Nombre, ULONG Ms, BOOLEAN *Tarde)
{
    OBJECT_ATTRIBUTES oa; HANDLE h; LARGE_INTEGER t;
    InitializeObjectAttributes(&oa, Nombre, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE | OBJ_OPENIF, NULL, NULL);
    KeEnterCriticalRegion();            /* que no paren este hilo con el turno cogido */
    if (!NT_SUCCESS(ZwCreateEvent(&h, EVENT_ALL_ACCESS, &oa, SynchronizationEvent, TRUE))) { KeLeaveCriticalRegion(); return NULL; }
    t.QuadPart = -10000ll * Ms;
    if (ZwWaitForSingleObject(h, FALSE, &t) == STATUS_TIMEOUT) { if (Tarde) *Tarde = TRUE; (VOID)ZwClose(h); KeLeaveCriticalRegion(); return NULL; }
    return h;
}
static VOID TurnoFin(HANDLE H) { if (H) { (VOID)ZwSetEvent(H, NULL); (VOID)ZwClose(H); KeLeaveCriticalRegion(); } }
