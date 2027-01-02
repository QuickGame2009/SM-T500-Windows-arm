/* disco.h - T500Dsp: leer de C:\Windows\T500Dsp\sensores.  Lo incluye dsp.c.  Solo leer */
#pragma once
static HANDLE DiscoAbre(PCSTR R, BOOLEAN Carpeta)
{
    WCHAR w[300]; UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK io; HANDLE h;
    if (!NT_SUCCESS(RtlStringCbPrintfW(w, sizeof(w), L"\\SystemRoot\\T500Dsp\\sensores\\%S", R))) return NULL;
    for (WCHAR *p = w; *p; p++) if (*p == L'/') *p = L'\\';
    RtlInitUnicodeString(&us, w);
    InitializeObjectAttributes(&oa, &us, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, (Carpeta ? FILE_LIST_DIRECTORY : GENERIC_READ) | SYNCHRONIZE, &oa, &io, NULL, FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN,
                                 FILE_SYNCHRONOUS_IO_NONALERT | (Carpeta ? FILE_DIRECTORY_FILE : FILE_NON_DIRECTORY_FILE), NULL, 0))) return NULL;
    return h;
}
static BOOLEAN DiscoLee(PCSTR R, PUCHAR *D, ULONG *N, ULONG *Fecha)
{
    HANDLE h = DiscoAbre(R, FALSE); IO_STATUS_BLOCK io; FILE_STANDARD_INFORMATION fi; FILE_BASIC_INFORMATION fb; BOOLEAN ok = FALSE; LARGE_INTEGER cero; ULONG n; PUCHAR b;
    if (!h) return FALSE;
    cero.QuadPart = 0;
    if (NT_SUCCESS(ZwQueryInformationFile(h, &io, &fi, sizeof(fi), FileStandardInformation)) && fi.EndOfFile.QuadPart <= 0x100000 &&
        NT_SUCCESS(ZwQueryInformationFile(h, &io, &fb, sizeof(fb), FileBasicInformation))) {
        n = (ULONG)fi.EndOfFile.QuadPart; b = (PUCHAR)ExAllocatePool2(POOL_FLAG_PAGED, n + 1, 'psDT');
        if (b && (!n || (NT_SUCCESS(ZwReadFile(h, NULL, NULL, NULL, &io, b, n, &cero, NULL)) && io.Information == n))) {
            *D = b; *N = n; ok = TRUE;
            *Fecha = (ULONG)((fb.LastWriteTime.QuadPart - 116444736000000000ll) / 10000000);        /* segundos desde 1970: el ADSP la compara con la que tiene apuntada */
        } else if (b) ExFreePoolWithTag(b, 'psDT');
    }
    ZwClose(h);
    return ok;
}
static HANDLE DiscoCarpeta(PCSTR R) { return DiscoAbre(R, TRUE); }
static BOOLEAN DiscoSigue(HANDLE H, BOOLEAN Primera, PSTR Nombre, ULONG Cabe)      /* FALSE: no quedan */
{
    static union { FILE_DIRECTORY_INFORMATION I; UCHAR B[1200]; } u; IO_STATUS_BLOCK io;
    do {
        ULONG k, n;
        if (!NT_SUCCESS(ZwQueryDirectoryFile(H, NULL, NULL, NULL, &io, &u, sizeof(u), FileDirectoryInformation, TRUE, NULL, Primera))) return FALSE;
        Primera = FALSE; n = min(u.I.FileNameLength / 2, Cabe - 1);
        for (k = 0; k < n; k++) Nombre[k] = u.I.FileName[k] < 128 ? (CHAR)u.I.FileName[k] : '_';
        Nombre[n] = 0;
    } while (u.I.FileAttributes & FILE_ATTRIBUTE_DIRECTORY);        /* y ".", ".." */
    return TRUE;
}
