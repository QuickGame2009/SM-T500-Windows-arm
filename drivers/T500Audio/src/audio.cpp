/*
 * T500Audio - la tarjeta de sonido de Windows para el SM-T500: los altavoces.
 *
 * Es un driver PortCls / WaveRT: Windows deja el sonido en una memoria circular y T500Dsp lo va cogiendo de ahi, en trozos de 10 ms, y se lo manda
 * al ADSP (common/t500dsp.h).  Aqui solo se dice que hay, en que formato (48 kHz, 16 bits, estereo) y por donde va.
 * Dos piezas, como quiere Windows: "Onda" (por donde entra el sonido) y "Topologia" (a que sale: unos altavoces integrados).
 * El volumen y el silencio los hace Windows.
 */
#pragma warning(disable : 4505)       /* Espera, de t500log.h, aqui no se usa */
#include <ntddk.h>
#include <initguid.h>
#include <portcls.h>
#include <stdunk.h>
#include <ntstrsafe.h>
extern "C" {
#include "../../common/t500dsp.h"
#define T500_LOG L"\\SystemRoot\\T500Audio.log"
#include "../../common/t500log.h"
}
#define ETIQ 'uADT'

/* ---------------- memoria ---------------- */
void *__cdecl operator new(size_t N, POOL_FLAGS F, ULONG T) { return ExAllocatePool2(F, N, T); }
void __cdecl operator delete(void *P) { if (P) ExFreePoolWithTag(P, ETIQ); }
void __cdecl operator delete(void *P, size_t) { if (P) ExFreePoolWithTag(P, ETIQ); }

/* ---------------- T500Dsp ---------------- */
static T500DSP_SONIDO g_Dsp; static PFILE_OBJECT g_DspFo; static FAST_MUTEX g_DspCerrojo;
static BOOLEAN Dsp(VOID)                /* pedirle las funciones, la primera vez que haga falta: puede cargarse despues que nosotros */
{
    UNICODE_STRING n = RTL_CONSTANT_STRING(T500DSP_NOMBRE); PFILE_OBJECT fo; PDEVICE_OBJECT dev; IO_STATUS_BLOCK io = {}; KEVENT ev; PIRP irp; NTSTATUS st; T500DSP_SONIDO s = {}; BOOLEAN ok;
    ExAcquireFastMutex(&g_DspCerrojo);
    ok = g_DspFo != NULL;
    ExReleaseFastMutex(&g_DspCerrojo);
    if (ok) return TRUE;
    st = IoGetDeviceObjectPointer(&n, FILE_READ_DATA | FILE_WRITE_DATA, &fo, &dev);
    if (!NT_SUCCESS(st)) { Log("T500Dsp no esta (%08X)", st); return FALSE; }
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    irp = IoBuildDeviceIoControlRequest(IOCTL_T500DSP_SONIDO, dev, NULL, 0, &s, sizeof(s), TRUE, &ev, &io);
    if (!irp) { ObDereferenceObject(fo); return FALSE; }
    IoGetNextIrpStackLocation(irp)->FileObject = fo;
    st = IoCallDriver(dev, irp);
    if (st == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); st = io.Status; }
    if (!NT_SUCCESS(st) || s.Version != T500DSP_VERSION) { Log("T500Dsp contesta %08X, version %u", st, s.Version); ObDereferenceObject(fo); return FALSE; }
    ExAcquireFastMutex(&g_DspCerrojo);
    if (!g_DspFo) { g_Dsp = s; g_DspFo = fo; fo = NULL; }
    ExReleaseFastMutex(&g_DspCerrojo);
    if (fo) ObDereferenceObject(fo);
    return TRUE;
}

/* ---------------- lo que se le cuenta a Windows ---------------- */
static KSDATARANGE_AUDIO g_RangoPcm = {
    { sizeof(KSDATARANGE_AUDIO), 0, 0, 0, STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO), STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM), STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) },
    2, 16, 16, 48000, 48000
};
static KSDATARANGE g_RangoPuente = { sizeof(KSDATARANGE), 0, 0, 0, STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO), STATICGUIDOF(KSDATAFORMAT_SUBTYPE_ANALOG), STATICGUIDOF(KSDATAFORMAT_SPECIFIER_NONE) };
static PKSDATARANGE g_RangosPcm[] = { PKSDATARANGE(&g_RangoPcm) }, g_RangosPuente[] = { &g_RangoPuente };

static const KSDATAFORMAT_WAVEFORMATEXTENSIBLE g_Formato = {
    { sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE), 0, 4, 0, STATICGUIDOF(KSDATAFORMAT_TYPE_AUDIO), STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM), STATICGUIDOF(KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) },
    { { WAVE_FORMAT_EXTENSIBLE, 2, 48000, 192000, 4, 16, sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX) }, { 16 }, KSAUDIO_SPEAKER_STEREO, STATICGUIDOF(KSDATAFORMAT_SUBTYPE_PCM) }
};
static NTSTATUS FormatoVale(const KSDATAFORMAT *F)
{
    const WAVEFORMATEX *w = (const WAVEFORMATEX *)(F + 1);
    if (F->FormatSize < sizeof(KSDATAFORMAT) + sizeof(PCMWAVEFORMAT) || !IsEqualGUIDAligned(F->MajorFormat, KSDATAFORMAT_TYPE_AUDIO) || !IsEqualGUIDAligned(F->SubFormat, KSDATAFORMAT_SUBTYPE_PCM) ||
        !IsEqualGUIDAligned(F->Specifier, KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) || w->nChannels != 2 || w->nSamplesPerSec != 48000 || w->wBitsPerSample != 16 || w->nBlockAlign != 4) return STATUS_NO_MATCH;
    if (w->wFormatTag == WAVE_FORMAT_PCM) return STATUS_SUCCESS;
    if (w->wFormatTag != WAVE_FORMAT_EXTENSIBLE || F->FormatSize < sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE)) return STATUS_NO_MATCH;
    return IsEqualGUIDAligned(((const WAVEFORMATEXTENSIBLE *)w)->SubFormat, KSDATAFORMAT_SUBTYPE_PCM) ? STATUS_SUCCESS : STATUS_NO_MATCH;
}

static NTSTATUS Apoyo(PPCPROPERTY_REQUEST R, ULONG Que)         /* que se puede hacer con una propiedad */
{
    if (R->ValueSize >= sizeof(KSPROPERTY_DESCRIPTION)) {
        PKSPROPERTY_DESCRIPTION d = PKSPROPERTY_DESCRIPTION(R->Value);
        RtlZeroMemory(d, sizeof(*d)); d->AccessFlags = Que; d->DescriptionSize = sizeof(*d); d->PropTypeSet.Set = KSPROPTYPESETID_General; d->PropTypeSet.Id = VT_ILLEGAL;
        R->ValueSize = sizeof(*d);
        return STATUS_SUCCESS;
    }
    if (R->ValueSize >= sizeof(ULONG)) { *PULONG(R->Value) = Que; R->ValueSize = sizeof(ULONG); return STATUS_SUCCESS; }
    if (R->ValueSize) return STATUS_BUFFER_TOO_SMALL;
    R->ValueSize = sizeof(KSPROPERTY_DESCRIPTION);
    return STATUS_BUFFER_OVERFLOW;
}

static NTSTATUS PropFormato(PPCPROPERTY_REQUEST R)              /* te vale este formato? */
{
    ULONG pin;
    if (R->Verb & KSPROPERTY_TYPE_BASICSUPPORT) return Apoyo(R, R->PropertyItem->Flags);
    if (!(R->Verb & KSPROPERTY_TYPE_SET)) return STATUS_INVALID_DEVICE_REQUEST;
    if (R->InstanceSize < sizeof(KSP_PIN) - RTL_SIZEOF_THROUGH_FIELD(KSP_PIN, Property)) return STATUS_INVALID_PARAMETER;
    pin = CONTAINING_RECORD(R->Instance, KSP_PIN, PinId)->PinId;
    if (pin) return pin == 1 ? STATUS_NOT_SUPPORTED : STATUS_INVALID_PARAMETER;
    if (!R->ValueSize) { R->ValueSize = sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE); return STATUS_BUFFER_OVERFLOW; }
    if (R->ValueSize < sizeof(KSDATAFORMAT_WAVEFORMATEX)) return STATUS_BUFFER_TOO_SMALL;
    { const KSDATAFORMAT *f = (const KSDATAFORMAT *)R->Value; return f->FormatSize > R->ValueSize ? STATUS_INVALID_PARAMETER : FormatoVale(f); }
}
static PCPROPERTY_ITEM g_PropOnda[] = { { &KSPROPSETID_Pin, KSPROPERTY_PIN_PROPOSEDATAFORMAT, KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT, PropFormato } };
DEFINE_PCAUTOMATION_TABLE_PROP(g_AutoOnda, g_PropOnda);

static NTSTATUS PropConector(PPCPROPERTY_REQUEST R)             /* que clase de salida es: altavoces de dentro */
{
    ULONG pin; const BOOLEAN dos = R->PropertyItem->Id == KSPROPERTY_JACK_DESCRIPTION2; const ULONG n = sizeof(KSMULTIPLE_ITEM) + (dos ? (ULONG)sizeof(KSJACK_DESCRIPTION2) : (ULONG)sizeof(KSJACK_DESCRIPTION)); PKSMULTIPLE_ITEM m;
    if (R->InstanceSize < sizeof(ULONG)) return STATUS_INVALID_PARAMETER;
    pin = *PULONG(R->Instance);
    if (pin != 1) return STATUS_INVALID_PARAMETER;
    if (R->Verb & KSPROPERTY_TYPE_BASICSUPPORT) return Apoyo(R, KSPROPERTY_TYPE_BASICSUPPORT | KSPROPERTY_TYPE_GET);
    if (!(R->Verb & KSPROPERTY_TYPE_GET)) return STATUS_INVALID_DEVICE_REQUEST;
    if (!R->ValueSize) { R->ValueSize = n; return STATUS_BUFFER_OVERFLOW; }
    if (R->ValueSize < n) return STATUS_BUFFER_TOO_SMALL;
    m = PKSMULTIPLE_ITEM(R->Value); m->Size = n; m->Count = 1;
    if (dos) RtlZeroMemory(m + 1, sizeof(KSJACK_DESCRIPTION2));
    else {
        PKSJACK_DESCRIPTION j = PKSJACK_DESCRIPTION(m + 1);
        RtlZeroMemory(j, sizeof(*j));
        j->ChannelMapping = KSAUDIO_SPEAKER_STEREO; j->ConnectionType = eConnTypeUnknown; j->GeoLocation = eGeoLocFront; j->GenLocation = eGenLocPrimaryBox; j->PortConnection = ePortConnIntegratedDevice; j->IsConnected = TRUE;
    }
    R->ValueSize = n;
    return STATUS_SUCCESS;
}
static PCPROPERTY_ITEM g_PropTopo[] = {
    { &KSPROPSETID_Jack, KSPROPERTY_JACK_DESCRIPTION, KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT, PropConector },
    { &KSPROPSETID_Jack, KSPROPERTY_JACK_DESCRIPTION2, KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT, PropConector }
};
DEFINE_PCAUTOMATION_TABLE_PROP(g_AutoTopo, g_PropTopo);

static PCPIN_DESCRIPTOR g_PinOnda[] = {
    { 1, 1, 0, NULL, { 0, NULL, 0, NULL, SIZEOF_ARRAY(g_RangosPcm), g_RangosPcm, KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_SINK, &KSCATEGORY_AUDIO, NULL, 0 } },
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, SIZEOF_ARRAY(g_RangosPuente), g_RangosPuente, KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, NULL, 0 } }
};
static PCPIN_DESCRIPTOR g_PinTopo[] = {
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, SIZEOF_ARRAY(g_RangosPuente), g_RangosPuente, KSPIN_DATAFLOW_IN, KSPIN_COMMUNICATION_NONE, &KSCATEGORY_AUDIO, NULL, 0 } },
    { 0, 0, 0, NULL, { 0, NULL, 0, NULL, SIZEOF_ARRAY(g_RangosPuente), g_RangosPuente, KSPIN_DATAFLOW_OUT, KSPIN_COMMUNICATION_NONE, &KSNODETYPE_SPEAKER, NULL, 0 } }
};
static PCCONNECTION_DESCRIPTOR g_Directo[] = { { PCFILTER_NODE, 0, PCFILTER_NODE, 1 } };
static PCFILTER_DESCRIPTOR g_FiltroOnda = { 0, &g_AutoOnda, sizeof(PCPIN_DESCRIPTOR), SIZEOF_ARRAY(g_PinOnda), g_PinOnda, sizeof(PCNODE_DESCRIPTOR), 0, NULL, SIZEOF_ARRAY(g_Directo), g_Directo, 0, NULL };
static PCFILTER_DESCRIPTOR g_FiltroTopo = { 0, &g_AutoTopo, sizeof(PCPIN_DESCRIPTOR), SIZEOF_ARRAY(g_PinTopo), g_PinTopo, sizeof(PCNODE_DESCRIPTOR), 0, NULL, SIZEOF_ARRAY(g_Directo), g_Directo, 0, NULL };

/* ---------------- un flujo abierto ---------------- */
#define EVENTOS 8
class CFlujo : public IMiniportWaveRTStreamNotification, public CUnknown
{
    PPORTWAVERTSTREAM m_Puerto; PMDL m_Mdl; PVOID m_Dir; ULONG m_Tam; BOOLEAN m_Abierto; KSSTATE m_Estado; KSPIN_LOCK m_Cerrojo; PKEVENT m_Ev[EVENTOS];
    static VOID Aviso(PVOID C)
    {
        CFlujo *f = (CFlujo *)C;
        KeAcquireSpinLockAtDpcLevel(&f->m_Cerrojo);
        for (ULONG i = 0; i < EVENTOS; i++) if (f->m_Ev[i]) KeSetEvent(f->m_Ev[i], 0, FALSE);
        KeReleaseSpinLockFromDpcLevel(&f->m_Cerrojo);
    }
    NTSTATUS Memoria(ULONG Pide, ULONG Avisos, PMDL *Mdl, PULONG Tam, PULONG Off, MEMORY_CACHING_TYPE *Cache)
    {
        const ULONG n = Avisos ? Avisos : 1; ULONG t; PHYSICAL_ADDRESS alto;
        if (m_Mdl || !Pide || Pide > 0x200000 || n > 16) return STATUS_INVALID_PARAMETER;
        t = (Pide + n - 1) / n; t = (t + T500DSP_TROZO - 1) / T500DSP_TROZO * T500DSP_TROZO * n;        /* trozos enteros entre aviso y aviso */
        while (t < 4 * T500DSP_TROZO) t += T500DSP_TROZO * n;                                           /* y al menos 40 ms */
        alto.QuadPart = 0xFFFFFFFF;
        if (!Dsp()) return STATUS_DEVICE_NOT_READY;
        m_Mdl = m_Puerto->AllocatePagesForMdl(alto, ROUND_TO_PAGES(t));
        if (!m_Mdl) return STATUS_INSUFFICIENT_RESOURCES;
        if (MmGetMdlByteCount(m_Mdl) >= t) m_Dir = m_Puerto->MapAllocatedPages(m_Mdl, MmCached);
        if (m_Dir) { RtlZeroMemory(m_Dir, t); m_Abierto = g_Dsp.Abrir((PUCHAR)m_Dir, t, Avisos ? t / n : 0, Avisos ? Aviso : NULL, this); }
        if (!m_Abierto) { const NTSTATUS st = m_Dir ? STATUS_DEVICE_BUSY : STATUS_INSUFFICIENT_RESOURCES; Suelta(); return st; }
        m_Tam = t;
        *Mdl = m_Mdl; *Tam = t; *Off = 0; *Cache = MmCached;
        return STATUS_SUCCESS;
    }
    VOID Suelta(VOID)
    {
        if (m_Abierto) { g_Dsp.Cerrar(this); m_Abierto = FALSE; }
        if (m_Dir) { m_Puerto->UnmapAllocatedPages(m_Dir, m_Mdl); m_Dir = NULL; }
        if (m_Mdl) { m_Puerto->FreePagesFromMdl(m_Mdl); m_Mdl = NULL; }
    }
public:
    DECLARE_STD_UNKNOWN();
    CFlujo(PPORTWAVERTSTREAM P) : CUnknown(NULL), m_Puerto(P), m_Mdl(NULL), m_Dir(NULL), m_Tam(0), m_Abierto(FALSE), m_Estado(KSSTATE_STOP) { KeInitializeSpinLock(&m_Cerrojo); RtlZeroMemory(m_Ev, sizeof(m_Ev)); P->AddRef(); }
    ~CFlujo() { Suelta(); m_Puerto->Release(); }
    IMP_IMiniportWaveRTStream;
    IMP_IMiniportWaveRTStreamNotification;
};
STDMETHODIMP_(NTSTATUS) CFlujo::NonDelegatingQueryInterface(REFIID I, PVOID *O)
{
    if (IsEqualGUIDAligned(I, IID_IUnknown)) *O = PVOID(PUNKNOWN(PMINIPORTWAVERTSTREAM(this)));
    else if (IsEqualGUIDAligned(I, IID_IMiniportWaveRTStream)) *O = PVOID(PMINIPORTWAVERTSTREAM(this));
    else if (IsEqualGUIDAligned(I, IID_IMiniportWaveRTStreamNotification)) *O = PVOID(PMINIPORTWAVERTSTREAMNOTIFICATION(this));
    else { *O = NULL; return STATUS_INVALID_PARAMETER; }
    PUNKNOWN(*O)->AddRef();
    return STATUS_SUCCESS;
}
STDMETHODIMP_(NTSTATUS) CFlujo::AllocateAudioBuffer(ULONG Pide, PMDL *M, ULONG *T, ULONG *O, MEMORY_CACHING_TYPE *C) { return Memoria(Pide, 0, M, T, O, C); }
STDMETHODIMP_(NTSTATUS) CFlujo::AllocateBufferWithNotification(ULONG N, ULONG Pide, PMDL *M, ULONG *T, ULONG *O, MEMORY_CACHING_TYPE *C) { return N ? Memoria(Pide, N, M, T, O, C) : STATUS_INVALID_PARAMETER; }
STDMETHODIMP_(VOID) CFlujo::FreeAudioBuffer(PMDL, ULONG) { Suelta(); }
STDMETHODIMP_(VOID) CFlujo::FreeBufferWithNotification(PMDL, ULONG) { Suelta(); }
STDMETHODIMP_(NTSTATUS) CFlujo::RegisterNotificationEvent(PKEVENT E)
{
    KIRQL q; NTSTATUS st = STATUS_INSUFFICIENT_RESOURCES;
    KeAcquireSpinLock(&m_Cerrojo, &q);
    for (ULONG i = 0; i < EVENTOS; i++) if (!m_Ev[i]) { m_Ev[i] = E; st = STATUS_SUCCESS; break; }
    KeReleaseSpinLock(&m_Cerrojo, q);
    return st;
}
STDMETHODIMP_(NTSTATUS) CFlujo::UnregisterNotificationEvent(PKEVENT E)
{
    KIRQL q; NTSTATUS st = STATUS_NOT_FOUND;
    KeAcquireSpinLock(&m_Cerrojo, &q);
    for (ULONG i = 0; i < EVENTOS; i++) if (m_Ev[i] == E) { m_Ev[i] = NULL; st = STATUS_SUCCESS; break; }
    KeReleaseSpinLock(&m_Cerrojo, q);
    return st;
}
STDMETHODIMP_(VOID) CFlujo::GetHWLatency(KSRTAUDIO_HWLATENCY *L) { L->FifoSize = 2 * T500DSP_TROZO; L->ChipsetDelay = T500DSP_COLA * 100000; L->CodecDelay = 0; }
STDMETHODIMP_(NTSTATUS) CFlujo::GetPositionRegister(KSRTAUDIO_HWREGISTER *) { return STATUS_NOT_IMPLEMENTED; }
STDMETHODIMP_(NTSTATUS) CFlujo::GetClockRegister(KSRTAUDIO_HWREGISTER *) { return STATUS_NOT_IMPLEMENTED; }
STDMETHODIMP_(NTSTATUS) CFlujo::SetFormat(KSDATAFORMAT *) { return STATUS_NOT_SUPPORTED; }
#pragma code_seg()
STDMETHODIMP_(NTSTATUS) CFlujo::GetPosition(KSAUDIO_POSITION *P)
{
    P->PlayOffset = P->WriteOffset = m_Abierto && m_Tam ? g_Dsp.Posicion(this) % m_Tam : 0;
    return STATUS_SUCCESS;
}
STDMETHODIMP_(NTSTATUS) CFlujo::SetState(KSSTATE E)
{
    if (!m_Abierto) { m_Estado = E; return E == KSSTATE_RUN ? STATUS_INVALID_DEVICE_STATE : STATUS_SUCCESS; }
    if (E == KSSTATE_RUN) { if (m_Estado != KSSTATE_RUN) g_Dsp.Marcha(this, TRUE); }
    else {
        if (m_Estado == KSSTATE_RUN) g_Dsp.Marcha(this, FALSE);
        if (E == KSSTATE_STOP) g_Dsp.AlPrincipio(this);
    }
    m_Estado = E;
    return STATUS_SUCCESS;
}

/* ---------------- onda ---------------- */
class COnda : public IMiniportWaveRT, public CUnknown
{
public:
    DECLARE_STD_UNKNOWN();
    COnda() : CUnknown(NULL) {}
    ~COnda() {}
    IMP_IMiniportWaveRT;
};
STDMETHODIMP_(NTSTATUS) COnda::NonDelegatingQueryInterface(REFIID I, PVOID *O)
{
    if (IsEqualGUIDAligned(I, IID_IUnknown)) *O = PVOID(PUNKNOWN(PMINIPORTWAVERT(this)));
    else if (IsEqualGUIDAligned(I, IID_IMiniport)) *O = PVOID(PMINIPORT(this));
    else if (IsEqualGUIDAligned(I, IID_IMiniportWaveRT)) *O = PVOID(PMINIPORTWAVERT(this));
    else { *O = NULL; return STATUS_INVALID_PARAMETER; }
    PUNKNOWN(*O)->AddRef();
    return STATUS_SUCCESS;
}
STDMETHODIMP_(NTSTATUS) COnda::Init(PUNKNOWN, PRESOURCELIST, PPORTWAVERT) { return STATUS_SUCCESS; }
STDMETHODIMP_(NTSTATUS) COnda::GetDescription(PPCFILTER_DESCRIPTOR *D) { *D = &g_FiltroOnda; return STATUS_SUCCESS; }
STDMETHODIMP_(NTSTATUS) COnda::GetDeviceDescription(PDEVICE_DESCRIPTION D)
{
    RtlZeroMemory(D, sizeof(*D));
    D->Version = DEVICE_DESCRIPTION_VERSION1; D->Master = TRUE; D->ScatterGather = TRUE; D->Dma32BitAddresses = TRUE; D->InterfaceType = Internal; D->MaximumLength = 0x7FFFFFFF;
    return STATUS_SUCCESS;
}
STDMETHODIMP_(NTSTATUS) COnda::DataRangeIntersection(ULONG Pin, PKSDATARANGE Suyo, PKSDATARANGE, ULONG Cabe, PVOID F, PULONG N)
{
    if (Pin || !(IsEqualGUIDAligned(Suyo->MajorFormat, KSDATAFORMAT_TYPE_AUDIO) || IsEqualGUIDAligned(Suyo->MajorFormat, KSDATAFORMAT_TYPE_WILDCARD)) ||
        !(IsEqualGUIDAligned(Suyo->SubFormat, KSDATAFORMAT_SUBTYPE_PCM) || IsEqualGUIDAligned(Suyo->SubFormat, KSDATAFORMAT_SUBTYPE_WILDCARD)) ||
        !(IsEqualGUIDAligned(Suyo->Specifier, KSDATAFORMAT_SPECIFIER_WAVEFORMATEX) || IsEqualGUIDAligned(Suyo->Specifier, KSDATAFORMAT_SPECIFIER_WILDCARD))) return STATUS_NO_MATCH;
    if (Suyo->FormatSize >= sizeof(KSDATARANGE_AUDIO) && IsEqualGUIDAligned(Suyo->Specifier, KSDATAFORMAT_SPECIFIER_WAVEFORMATEX)) {
        const KSDATARANGE_AUDIO *a = (const KSDATARANGE_AUDIO *)Suyo;
        if (a->MaximumChannels < 2 || a->MinimumBitsPerSample > 16 || a->MaximumBitsPerSample < 16 || a->MinimumSampleFrequency > 48000 || a->MaximumSampleFrequency < 48000) return STATUS_NO_MATCH;
    }
    *N = sizeof(g_Formato);
    if (!Cabe) return STATUS_BUFFER_OVERFLOW;
    if (Cabe < sizeof(g_Formato)) return STATUS_BUFFER_TOO_SMALL;
    RtlCopyMemory(F, &g_Formato, sizeof(g_Formato));
    return STATUS_SUCCESS;
}
STDMETHODIMP_(NTSTATUS) COnda::NewStream(PMINIPORTWAVERTSTREAM *S, PPORTWAVERTSTREAM P, ULONG Pin, BOOLEAN Graba, PKSDATAFORMAT F)
{
    CFlujo *f; NTSTATUS st = FormatoVale(F); static LONG veces;
    *S = NULL;
    if (Pin || Graba) return STATUS_INVALID_PARAMETER;
    if (!NT_SUCCESS(st)) return st;
    f = new (POOL_FLAG_NON_PAGED, ETIQ) CFlujo(P);
    if (!f) return STATUS_INSUFFICIENT_RESOURCES;
    f->AddRef();
    *S = PMINIPORTWAVERTSTREAM(f);
    if (InterlockedIncrement(&veces) <= 5) Log("flujo abierto (%d)", veces);
    return STATUS_SUCCESS;
}

/* ---------------- topologia ---------------- */
class CTopo : public IMiniportTopology, public CUnknown
{
public:
    DECLARE_STD_UNKNOWN();
    CTopo() : CUnknown(NULL) {}
    ~CTopo() {}
    IMP_IMiniportTopology;
};
STDMETHODIMP_(NTSTATUS) CTopo::NonDelegatingQueryInterface(REFIID I, PVOID *O)
{
    if (IsEqualGUIDAligned(I, IID_IUnknown)) *O = PVOID(PUNKNOWN(PMINIPORTTOPOLOGY(this)));
    else if (IsEqualGUIDAligned(I, IID_IMiniport)) *O = PVOID(PMINIPORT(this));
    else if (IsEqualGUIDAligned(I, IID_IMiniportTopology)) *O = PVOID(PMINIPORTTOPOLOGY(this));
    else { *O = NULL; return STATUS_INVALID_PARAMETER; }
    PUNKNOWN(*O)->AddRef();
    return STATUS_SUCCESS;
}
STDMETHODIMP_(NTSTATUS) CTopo::Init(PUNKNOWN, PRESOURCELIST, PPORTTOPOLOGY) { return STATUS_SUCCESS; }
STDMETHODIMP_(NTSTATUS) CTopo::GetDescription(PPCFILTER_DESCRIPTOR *D) { *D = &g_FiltroTopo; return STATUS_SUCCESS; }
STDMETHODIMP_(NTSTATUS) CTopo::DataRangeIntersection(ULONG, PKSDATARANGE, PKSDATARANGE, ULONG, PVOID, PULONG) { return STATUS_NOT_IMPLEMENTED; }

/* ---------------- arranque ---------------- */
static NTSTATUS Pieza(PDEVICE_OBJECT D, PIRP Irp, PCWSTR Nombre, REFCLSID Clase, PUNKNOWN Mini, PRESOURCELIST Rec, PUNKNOWN *Sale)
{
    PPORT p = NULL; NTSTATUS st = PcNewPort(&p, Clase);
    *Sale = NULL;
    if (NT_SUCCESS(st)) {
        st = p->Init(D, Irp, Mini, NULL, Rec);
        if (NT_SUCCESS(st)) st = PcRegisterSubdevice(D, (PWSTR)Nombre, p);
        if (NT_SUCCESS(st)) st = p->QueryInterface(IID_IUnknown, (PVOID *)Sale);
        p->Release();
    }
    if (!NT_SUCCESS(st)) Log("%ws: %08X", Nombre, st);
    return st;
}
static NTSTATUS StartDevice(PDEVICE_OBJECT D, PIRP Irp, PRESOURCELIST Rec)
{
    PUNKNOWN onda = NULL, topo = NULL; NTSTATUS st = STATUS_INSUFFICIENT_RESOURCES;
    COnda *o = new (POOL_FLAG_NON_PAGED, ETIQ) COnda; CTopo *t = new (POOL_FLAG_NON_PAGED, ETIQ) CTopo;
    if (o) o->AddRef();
    if (t) t->AddRef();
    if (o && t) st = Pieza(D, Irp, L"Topologia", CLSID_PortTopology, PUNKNOWN(PMINIPORTTOPOLOGY(t)), Rec, &topo);
    if (NT_SUCCESS(st)) st = Pieza(D, Irp, L"Onda", CLSID_PortWaveRT, PUNKNOWN(PMINIPORTWAVERT(o)), Rec, &onda);
    if (NT_SUCCESS(st)) st = PcRegisterPhysicalConnection(D, onda, 1, topo, 0);
    if (onda) onda->Release();
    if (topo) topo->Release();
    if (o) o->Release();
    if (t) t->Release();
    Log("======== T500Audio: %08X", st);
    return st;
}
extern "C" DRIVER_ADD_DEVICE AddDevice;
extern "C" NTSTATUS AddDevice(PDRIVER_OBJECT Drv, PDEVICE_OBJECT Pdo) { return PcAddAdapterDevice(Drv, Pdo, PCPFNSTARTDEVICE(StartDevice), 4, 0); }
static PDRIVER_UNLOAD g_PcFuera;
static VOID Fuera(PDRIVER_OBJECT Drv) { if (g_PcFuera) g_PcFuera(Drv); if (g_DspFo) { ObDereferenceObject(g_DspFo); g_DspFo = NULL; } }
extern "C" DRIVER_INITIALIZE DriverEntry;
extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT Drv, PUNICODE_STRING Ruta)
{
    NTSTATUS st;
    ExInitializeFastMutex(&g_DspCerrojo);
    st = PcInitializeAdapterDriver(Drv, Ruta, PDRIVER_ADD_DEVICE(AddDevice));
    if (NT_SUCCESS(st)) { g_PcFuera = Drv->DriverUnload; Drv->DriverUnload = Fuera; }
    return st;
}
