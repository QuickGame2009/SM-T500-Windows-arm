/* t500rpm.h - pedir alimentaciones al driver T500Rpm (el unico que habla con el RPM) desde otro driver.
 * Se abre y se cierra en cada peticion, para no impedir que T500Rpm se descargue.  A PASSIVE_LEVEL. */
#pragma once
#define T500RPM_NOMBRE L"\\Device\\T500Rpm"
#define IOCTL_T500RPM_LDO CTL_CODE(FILE_DEVICE_UNKNOWN, 0x900, METHOD_BUFFERED, FILE_ANY_ACCESS)
#define T500RPM_FIJO 0x100      /* sumado a Id: que nadie mas lo pueda apagar (On = 1) o que ya se pueda (On = 0) */
typedef struct _T500RPM_LDO {
    ULONG Id;       /* numero de LDO del PM6125 */
    ULONG On;
    ULONG Uv;       /* microvoltios */
    ULONG Ma;       /* carga prevista en mA; 0 = no decir nada */
} T500RPM_LDO;

/* Forma general, para lo que no es un LDO (tensiones generales del chip, relojes).  T500Rpm solo acepta lo que este
 * ACTIVADO en su tabla g_Recursos (hoy, solo el reloj del bus multimedia); lo demas contesta STATUS_ACCESS_DENIED. */
#define IOCTL_T500RPM_RECURSO CTL_CODE(FILE_DEVICE_UNKNOWN, 0x901, METHOD_BUFFERED, FILE_ANY_ACCESS)
typedef struct _T500RPM_RECURSO {
    ULONG Tipo;     /* cuatro letras del RPM: "rwcx", "rwmx"... */
    ULONG Id;
    ULONG Clave;    /* "vlvl" = nivel de tension; "swen" = encendido */
    ULONG Valor;
} T500RPM_RECURSO;

#ifndef T500RPM_SOLO_DEFINICIONES
static NTSTATUS RpmEnviar(ULONG Codigo, PVOID Datos, ULONG Tam)
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(T500RPM_NOMBRE);
    PFILE_OBJECT fo;
    PDEVICE_OBJECT dev;
    IO_STATUS_BLOCK io;
    KEVENT ev;
    PIRP irp;
    NTSTATUS st = IoGetDeviceObjectPointer(&n, FILE_READ_DATA | FILE_WRITE_DATA, &fo, &dev);
    if (!NT_SUCCESS(st)) return STATUS_DEVICE_NOT_READY;
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    irp = IoBuildDeviceIoControlRequest(Codigo, dev, Datos, Tam, NULL, 0, FALSE, &ev, &io);
    if (irp) {
        IoGetNextIrpStackLocation(irp)->FileObject = fo;
        st = IoCallDriver(dev, irp);
        if (st == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); st = io.Status; }
    } else st = STATUS_INSUFFICIENT_RESOURCES;
    ObDereferenceObject(fo);
    return st;
}

#ifdef T500RPM_CON_RECURSOS
static NTSTATUS RpmRecurso(ULONG Tipo, ULONG Id, ULONG Clave, ULONG Valor)
{
    T500RPM_RECURSO p;
    p.Tipo = Tipo; p.Id = Id; p.Clave = Clave; p.Valor = Valor;
    return RpmEnviar(IOCTL_T500RPM_RECURSO, &p, sizeof(p));
}
#endif

#ifndef T500RPM_SIN_LDO
static NTSTATUS RpmLdo(ULONG Id, BOOLEAN On, ULONG Uv, ULONG Ma)
{
    T500RPM_LDO p;
    p.Id = Id; p.On = On; p.Uv = Uv; p.Ma = Ma;
    return RpmEnviar(IOCTL_T500RPM_LDO, &p, sizeof(p));
}

/* Como RpmLdo, pero esperando hasta Seg segundos a que T500Rpm este listo (al arrancar puede cargarse despues). */
static NTSTATUS RpmLdoEspera(ULONG Id, BOOLEAN On, ULONG Uv, ULONG Ma, ULONG Seg, volatile LONG *Parar)
{
    NTSTATUS st = STATUS_DEVICE_NOT_READY;
    for (ULONG i = 0; i < Seg * 5 && !*Parar; i++) {
        LARGE_INTEGER d;
        st = RpmLdo(Id, On, Uv, Ma);
        if (st != STATUS_DEVICE_NOT_READY) break;
        d.QuadPart = -200 * 10000;
        KeDelayExecutionThread(KernelMode, FALSE, &d);
    }
    return st;
}
#endif
#endif
