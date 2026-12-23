// T500VenusMft.dll - descodificador de H.264 de Windows (MFT de Media Foundation) que usa Venus por el driver T500Venus.
//
// Windows y Firefox piden siempre el descodificador de Microsoft por su nombre (CLSID_CMSH264DecoderMFT) y no hacen caso de
// otro registrado aparte.  Por eso esta DLL se registra en ese CLSID (solo cambia el registro; msmpeg2vdec.dll no se toca) y
// crea un objeto doble: si Venus puede con el video, lo hace Venus; si no puede (10 bits, entrelazado, mas de 1080p), lo
// esta usando otro programa o falla, lo hace el de Microsoft, como antes.
//   Mft    el de Venus        Doble   el que elige
//
// Mft es sincrono: ProcessInput manda la imagen comprimida y vuelve; ProcessOutput recoge las que Venus haya acabado.
// Saltar a otro punto o vaciar = cerrar la sesion y abrir otra con la siguiente imagen.
//
// Hay que compilarla como ARM64X: los programas x64 emulados leen el mismo registro.
// Instalar: regsvr32 T500VenusMft.dll (como administrador).  Quitar: regsvr32 /u
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mftransform.h>
#include <new>
#include <cstdio>
#include <cstdarg>
#include <vector>
#include "h264.h"
#ifdef VENUS_FALSO
#include VENUS_FALSO
#else
#include "venus_cliente.h"
#endif

// {7B0D7A52-5500-4E1B-9A3E-54353056454E}
static const GUID CLSID_T500Venus = { 0x7B0D7A52, 0x5500, 0x4E1B, { 0x9A, 0x3E, 0x54, 0x35, 0x30, 0x56, 0x45, 0x4E } };
static const wchar_t TXT_CLSID[] = L"{7B0D7A52-5500-4E1B-9A3E-54353056454E}";
static const wchar_t TXT_H264[] = L"{34363248-0000-0010-8000-00AA00389B71}";
static const wchar_t NOMBRE[] = L"Venus H.264 (SM-T500)";

static HMODULE g_Dll;
static volatile LONG g_Vivos;

static const GUID *const SALIDAS[] = { &MFVideoFormat_NV12, &MFVideoFormat_YV12, &MFVideoFormat_IYUV, &MFVideoFormat_I420 };

template <class T> void Suelta(T *&p) { if (p) { p->Release(); p = nullptr; } }
struct Cerrojo { CRITICAL_SECTION &c; explicit Cerrojo(CRITICAL_SECTION &x) : c(x) { EnterCriticalSection(&c); } ~Cerrojo() { LeaveCriticalSection(&c); } };

class Mft final : public IMFTransform {
    volatile LONG m_ref = 1;
    CRITICAL_SECTION m_cs;
    IMFAttributes *m_attr = nullptr, *m_attrSal = nullptr;
    IMFMediaType *m_ent = nullptr, *m_sal = nullptr;
    UINT32 m_an = 0, m_al = 0;              // lo que se ve

    Venus m_v;
    bool m_abierta = false, m_finMandado = false;
    ULONG m_dados = 0;                      // paquetes en esta sesion
    Sps m_sps, m_spsNuevo;                  // el de la sesion y el del paquete que espera
    std::vector<uint8_t> m_cab;             // SPS + PPS, para empezar otra sesion en cualquier punto
    std::vector<uint8_t> m_pend;            // VENUS_DATOS + paquete que aun no ha cabido
    bool m_hayPend = false, m_pendIdr = false, m_pendSps = false;
    bool m_drenar = false, m_cambio = false, m_saltar = false;
    bool m_sale = false;                    // ya ha dado alguna imagen
    int m_fallos = 0;
    struct Hora { ULONG64 us; LONGLONG t, dur; bool hay; };
    std::vector<Hora> m_horas;
    std::vector<uint8_t> m_tmp;

    void CerrarSesion()
    {
        if (m_abierta) m_v.Cerrar();
        m_abierta = m_finMandado = false; m_dados = 0;
    }

    void Vaciar()
    {
        if (m_dados) CerrarSesion();        // sin datos, la sesion recien abierta sigue valiendo
        m_hayPend = m_drenar = m_saltar = false;
        m_horas.clear();
    }

    DWORD Abrir(UINT32 an, UINT32 al)
    {
        DWORD e = ERROR_BUSY;
        CerrarSesion();
        for (int i = 0; i < 12 && e == ERROR_BUSY; i++) { if (i) Sleep(25); e = m_v.Abrir(VENUS_H264, an, al); }
        m_abierta = !e;
        return e;
    }

    // Mira los trozos del paquete: guarda las cabeceras y dice si es un buen punto para empezar
    void Mirar(const uint8_t *d, size_t n, bool deCabecera)
    {
        std::vector<uint8_t> cab; bool idr = false; Sps s;
        CadaNal(d, n, [&](int tipo, const uint8_t *a, const uint8_t *b) {
            if (tipo == 7) { Sps x = LeeSps(a + 3, b); if (!s.codAn) s = x; }
            if (tipo == 5) idr = true;
            if (tipo == 7 || tipo == 8) { cab.push_back(0); cab.insert(cab.end(), a, b); while (cab.size() && !cab.back()) cab.pop_back(); }
        });
        if (s.codAn) m_cab = cab;
        if (deCabecera) { if (s.codAn) m_sps = s; return; }
        m_pendIdr = idr; m_pendSps = s.codAn != 0; m_spsNuevo = s;
    }

    bool OtroFormato() const
    {
        return m_pendSps && (m_spsNuevo.codAn != m_sps.codAn || m_spsNuevo.codAl != m_sps.codAl || m_spsNuevo.an != m_sps.an ||
                             m_spsNuevo.al != m_sps.al || m_spsNuevo.refs > m_sps.refs || m_spsNuevo.nivel > m_sps.nivel);
    }

    HRESULT Fallo()
    {
        // Venus se ha atascado: empezar de nuevo en la proxima imagen completa.  Si se repite, o si no ha dado ni una, rendirse.
        CerrarSesion();
        m_horas.clear(); m_hayPend = false; m_saltar = true;
        return !m_sale || ++m_fallos > 3 ? MF_E_HW_MFT_FAILED_START_STREAMING : S_OK;
    }

    HRESULT MandarFin()
    {
        VENUS_DATOS f = { 0, VENUS_FIN, 0 };
        if (m_finMandado) return S_OK;
        DWORD e = m_v.Datos(&f, sizeof(f));
        if (e == ERROR_BUSY) return S_OK;
        if (e) return Fallo();
        m_finMandado = true;
        return S_OK;
    }

    // Manda a Venus lo que haya pendiente, si cabe.
    HRESULT Empujar()
    {
        if (m_finMandado) return S_OK;
        if (!m_hayPend) return m_drenar && m_dados ? MandarFin() : S_OK;
        if (m_saltar) {
            if (!m_pendIdr) { m_hayPend = false; return S_OK; }
            m_saltar = false;
        }
        if (OtroFormato()) {
            if (!m_spsNuevo.vale) return MF_E_UNSUPPORTED_FORMAT;
            if (m_dados) return MandarFin();            // primero, que salga lo anterior
            CerrarSesion();
        }
        if (m_pendSps) m_sps = m_spsNuevo;
        if (!m_abierta) {
            UINT32 an = m_sps.codAn ? m_sps.an : m_an, al = m_sps.codAn ? m_sps.al : m_al;
            if ((m_error = Abrir(an, al)) != 0) return MF_E_HW_MFT_FAILED_START_STREAMING;
            if (an != m_an || al != m_al) { m_an = an; m_al = al; m_cambio = true; }
        }
        if (!m_dados && !m_pendSps && !m_cab.empty()) {
            m_pend.insert(m_pend.begin() + sizeof(VENUS_DATOS), m_cab.begin(), m_cab.end());
            reinterpret_cast<VENUS_DATOS *>(m_pend.data())->Tam += (ULONG)m_cab.size();
            m_pendSps = true; m_spsNuevo = m_sps;       // ya las lleva: si no cabe, que no se pongan dos veces
        }
        DWORD e = m_v.Datos(m_pend.data(), (ULONG)m_pend.size());
        if (e == ERROR_BUSY) return S_OK;
        m_error = e;
        if (e) return Fallo();
        m_hayPend = false; m_dados++;
        return S_OK;
    }

    HRESULT Copiar(const VENUS_AVISO &a, IMFSample *s)
    {
        IMFMediaBuffer *b = nullptr; BYTE *p; DWORD cabe, tam = m_an * m_al * 3 / 2; GUID st = GUID_NULL; DWORD e;
        HRESULT hr = s->GetBufferByIndex(0, &b);
        if (FAILED(hr)) return hr;
        m_sal->GetGUID(MF_MT_SUBTYPE, &st);
        hr = b->Lock(&p, &cabe, nullptr);
        if (SUCCEEDED(hr)) {
            if (cabe < tam) hr = MF_E_BUFFERTOOSMALL;
            else if (st == MFVideoFormat_NV12) e = m_v.Imagen(a.Indice, m_an, p, tam), hr = e ? HRESULT_FROM_WIN32(e) : S_OK;
            else {
                m_tmp.resize(tam);
                e = m_v.Imagen(a.Indice, m_an, m_tmp.data(), tam);
                if (e) hr = HRESULT_FROM_WIN32(e);
                else {
                    size_t y = (size_t)m_an * m_al, c = y / 4; const uint8_t *uv = m_tmp.data() + y;
                    uint8_t *u = p + y, *v = u + c;
                    if (st == MFVideoFormat_YV12) { uint8_t *t = u; u = v; v = t; }
                    memcpy(p, m_tmp.data(), y);
                    for (size_t i = 0; i < c; i++) { u[i] = uv[2 * i]; v[i] = uv[2 * i + 1]; }
                }
            }
            b->Unlock();
            if (SUCCEEDED(hr)) hr = b->SetCurrentLength(tam);
        }
        b->Release();
        if (FAILED(hr)) return hr;
        m_sale = true;
        for (size_t i = 0; i < m_horas.size(); i++) if (m_horas[i].us == a.Ts) {
            if (m_horas[i].hay) { s->SetSampleTime(m_horas[i].t); if (m_horas[i].dur > 0) s->SetSampleDuration(m_horas[i].dur); }
            m_horas.erase(m_horas.begin() + i);
            break;
        }
        s->SetUINT32(MFSampleExtension_CleanPoint, TRUE);
        return S_OK;
    }

    HRESULT MiraEntrada(IMFMediaType *t, UINT32 *an, UINT32 *al, std::vector<uint8_t> *cab)
    {
        GUID g; UINT32 n = 0;
        if (FAILED(t->GetGUID(MF_MT_MAJOR_TYPE, &g)) || g != MFMediaType_Video || FAILED(t->GetGUID(MF_MT_SUBTYPE, &g)) || g != MFVideoFormat_H264) return MF_E_INVALIDMEDIATYPE;
        if (SUCCEEDED(t->GetUINT32(MF_MT_INTERLACE_MODE, &n)) && n != MFVideoInterlace_Unknown && n != MFVideoInterlace_Progressive && n != MFVideoInterlace_MixedInterlaceOrProgressive) { m_error = 100000 + n; return MF_E_INVALIDMEDIATYPE; }
        if (FAILED(MFGetAttributeSize(t, MF_MT_FRAME_SIZE, an, al))) *an = *al = 0;
        if (*an && (*an < 128 || *al < 128 || *an > 1920 || *al > 1920 || (*an + 15) / 16 * ((*al + 15) / 16) > 8160)) { m_error = *an * 10000 + *al; return MF_E_INVALIDMEDIATYPE; }
        if (SUCCEEDED(t->GetBlobSize(MF_MT_MPEG_SEQUENCE_HEADER, &n)) && n) {
            Sps s;
            cab->resize(n);
            t->GetBlob(MF_MT_MPEG_SEQUENCE_HEADER, cab->data(), n, nullptr);
            CadaNal(cab->data(), n, [&](int tipo, const uint8_t *a, const uint8_t *b) { if (tipo == 7 && !s.codAn) s = LeeSps(a + 3, b); });
            if (s.codAn) { if (!s.vale) { m_error = 200000 + s.perfil; return MF_E_INVALIDMEDIATYPE; } *an = s.an; *al = s.al; }
        }
        *an &= ~1u; *al &= ~1u;
        return S_OK;
    }

    HRESULT TipoSalida(DWORD i, IMFMediaType **pp)
    {
        IMFMediaType *t = nullptr; HRESULT hr; PROPVARIANT v;
        static const GUID *const copiar[] = { &MF_MT_FRAME_RATE, &MF_MT_YUV_MATRIX, &MF_MT_VIDEO_PRIMARIES, &MF_MT_TRANSFER_FUNCTION,
                                              &MF_MT_VIDEO_NOMINAL_RANGE, &MF_MT_VIDEO_CHROMA_SITING, &MF_MT_VIDEO_ROTATION };
        if (i >= ARRAYSIZE(SALIDAS)) return MF_E_NO_MORE_TYPES;
        hr = MFCreateMediaType(&t);
        if (FAILED(hr)) return hr;
        t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        t->SetGUID(MF_MT_SUBTYPE, *SALIDAS[i]);
        MFSetAttributeSize(t, MF_MT_FRAME_SIZE, m_an, m_al);
        MFSetAttributeRatio(t, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
        PropVariantInit(&v);
        if (SUCCEEDED(m_ent->GetItem(MF_MT_PIXEL_ASPECT_RATIO, &v))) { t->SetItem(MF_MT_PIXEL_ASPECT_RATIO, v); PropVariantClear(&v); }
        for (auto g : copiar) if (SUCCEEDED(m_ent->GetItem(*g, &v))) { t->SetItem(*g, v); PropVariantClear(&v); }
        t->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        t->SetUINT32(MF_MT_ALL_SAMPLES_INDEPENDENT, TRUE);
        t->SetUINT32(MF_MT_FIXED_SIZE_SAMPLES, TRUE);
        t->SetUINT32(MF_MT_SAMPLE_SIZE, m_an * m_al * 3 / 2);
        t->SetUINT32(MF_MT_DEFAULT_STRIDE, m_an);
        *pp = t;
        return S_OK;
    }

    ~Mft()
    {
        CerrarSesion();
        Suelta(m_ent); Suelta(m_sal); Suelta(m_attr); Suelta(m_attrSal);
        DeleteCriticalSection(&m_cs);
        InterlockedDecrement(&g_Vivos);
    }

public:
    DWORD m_error = 0;                      // el ultimo del driver, para el registro

    Mft()
    {
        InterlockedIncrement(&g_Vivos);
        InitializeCriticalSection(&m_cs);
        if (SUCCEEDED(MFCreateAttributes(&m_attr, 4))) {
            m_attr->SetGUID(MFT_TRANSFORM_CLSID_Attribute, CLSID_T500Venus);
            m_attr->SetString(MFT_FRIENDLY_NAME_Attribute, NOMBRE);
        }
        MFCreateAttributes(&m_attrSal, 1);
    }

    STDMETHODIMP QueryInterface(REFIID r, void **p) override
    {
        if (!p) return E_POINTER;
        *p = nullptr;
        if (r != IID_IUnknown && r != __uuidof(IMFTransform)) return E_NOINTERFACE;
        *p = static_cast<IMFTransform *>(this); AddRef();
        return S_OK;
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG n = InterlockedDecrement(&m_ref); if (!n) delete this; return n; }

    STDMETHODIMP GetStreamLimits(DWORD *a, DWORD *b, DWORD *c, DWORD *d) override { if (!a || !b || !c || !d) return E_POINTER; *a = *b = *c = *d = 1; return S_OK; }
    STDMETHODIMP GetStreamCount(DWORD *a, DWORD *b) override { if (!a || !b) return E_POINTER; *a = *b = 1; return S_OK; }
    STDMETHODIMP GetStreamIDs(DWORD, DWORD *, DWORD, DWORD *) override { return E_NOTIMPL; }
    STDMETHODIMP GetInputStreamInfo(DWORD id, MFT_INPUT_STREAM_INFO *i) override
    {
        if (!i) return E_POINTER;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        ZeroMemory(i, sizeof(*i));
        i->dwFlags = MFT_INPUT_STREAM_WHOLE_SAMPLES | MFT_INPUT_STREAM_SINGLE_SAMPLE_PER_BUFFER;
        return S_OK;
    }
    STDMETHODIMP GetOutputStreamInfo(DWORD id, MFT_OUTPUT_STREAM_INFO *i) override
    {
        if (!i) return E_POINTER;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        Cerrojo c(m_cs);
        i->dwFlags = MFT_OUTPUT_STREAM_WHOLE_SAMPLES | MFT_OUTPUT_STREAM_SINGLE_SAMPLE_PER_BUFFER | MFT_OUTPUT_STREAM_FIXED_SAMPLE_SIZE;
        i->cbSize = m_an * m_al * 3 / 2;
        i->cbAlignment = 0;
        return S_OK;
    }
    STDMETHODIMP GetAttributes(IMFAttributes **p) override { if (!p) return E_POINTER; if (!m_attr) return E_NOTIMPL; (*p = m_attr)->AddRef(); return S_OK; }
    STDMETHODIMP GetInputStreamAttributes(DWORD, IMFAttributes **) override { return E_NOTIMPL; }
    STDMETHODIMP GetOutputStreamAttributes(DWORD id, IMFAttributes **p) override { if (!p) return E_POINTER; if (id) return MF_E_INVALIDSTREAMNUMBER; if (!m_attrSal) return E_NOTIMPL; (*p = m_attrSal)->AddRef(); return S_OK; }
    STDMETHODIMP DeleteInputStream(DWORD) override { return E_NOTIMPL; }
    STDMETHODIMP AddInputStreams(DWORD, DWORD *) override { return E_NOTIMPL; }

    STDMETHODIMP GetInputAvailableType(DWORD id, DWORD i, IMFMediaType **pp) override
    {
        if (!pp) return E_POINTER;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        if (i) return MF_E_NO_MORE_TYPES;
        HRESULT hr = MFCreateMediaType(pp);
        if (SUCCEEDED(hr)) { (*pp)->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); (*pp)->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264); }
        return hr;
    }
    STDMETHODIMP GetOutputAvailableType(DWORD id, DWORD i, IMFMediaType **pp) override
    {
        if (!pp) return E_POINTER;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        Cerrojo c(m_cs);
        return m_ent ? TipoSalida(i, pp) : MF_E_TRANSFORM_TYPE_NOT_SET;
    }

    STDMETHODIMP SetInputType(DWORD id, IMFMediaType *t, DWORD fl) override
    {
        UINT32 an = 0, al = 0; std::vector<uint8_t> cab;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        if (fl & ~MFT_SET_TYPE_TEST_ONLY) return E_INVALIDARG;
        Cerrojo c(m_cs);
        if (!t) { if (!(fl & MFT_SET_TYPE_TEST_ONLY)) { Vaciar(); CerrarSesion(); Suelta(m_ent); Suelta(m_sal); } return S_OK; }
        HRESULT hr = MiraEntrada(t, &an, &al, &cab);
        if (FAILED(hr) || (fl & MFT_SET_TYPE_TEST_ONLY)) return hr;
        if (!an) { an = 1920; al = 1080; }
        Vaciar(); m_fallos = 0; m_cambio = m_sale = false;
        m_sps = Sps(); m_cab.clear();
        if (!cab.empty()) Mirar(cab.data(), cab.size(), true);
        // No se abre aun: el Reproductor multimedia crea dos descodificadores y solo usa el segundo.  Venus se coge con la primera
        // imagen; si entonces no se puede, Doble se la repite al de Microsoft.
        CerrarSesion();
        t->AddRef(); Suelta(m_ent); m_ent = t;
        if (an != m_an || al != m_al) Suelta(m_sal);
        m_an = an; m_al = al;
        return S_OK;
    }
    STDMETHODIMP SetOutputType(DWORD id, IMFMediaType *t, DWORD fl) override
    {
        GUID g; UINT32 an, al; bool ok = false;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        if (fl & ~MFT_SET_TYPE_TEST_ONLY) return E_INVALIDARG;
        Cerrojo c(m_cs);
        if (!t) { if (!(fl & MFT_SET_TYPE_TEST_ONLY)) Suelta(m_sal); return S_OK; }
        if (!m_ent) return MF_E_TRANSFORM_TYPE_NOT_SET;
        if (FAILED(t->GetGUID(MF_MT_MAJOR_TYPE, &g)) || g != MFMediaType_Video || FAILED(t->GetGUID(MF_MT_SUBTYPE, &g))) return MF_E_INVALIDMEDIATYPE;
        for (auto s : SALIDAS) if (g == *s) ok = true;
        if (!ok || (SUCCEEDED(MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &an, &al)) && (an != m_an || al != m_al))) return MF_E_INVALIDMEDIATYPE;
        if (fl & MFT_SET_TYPE_TEST_ONLY) return S_OK;
        t->AddRef(); Suelta(m_sal); m_sal = t;
        return S_OK;
    }
    STDMETHODIMP GetInputCurrentType(DWORD id, IMFMediaType **p) override { return Actual(id, m_ent, p); }
    STDMETHODIMP GetOutputCurrentType(DWORD id, IMFMediaType **p) override { return Actual(id, m_sal, p); }
    HRESULT Actual(DWORD id, IMFMediaType *&t, IMFMediaType **p)
    {
        if (!p) return E_POINTER;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        Cerrojo c(m_cs);
        if (!t) return MF_E_TRANSFORM_TYPE_NOT_SET;
        HRESULT hr = MFCreateMediaType(p);
        return FAILED(hr) ? hr : t->CopyAllItems(*p);
    }

    STDMETHODIMP GetInputStatus(DWORD id, DWORD *f) override
    {
        if (!f) return E_POINTER;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        Cerrojo c(m_cs);
        *f = m_hayPend || m_drenar ? 0 : MFT_INPUT_STATUS_ACCEPT_DATA;
        return S_OK;
    }
    STDMETHODIMP GetOutputStatus(DWORD *) override { return E_NOTIMPL; }
    STDMETHODIMP SetOutputBounds(LONGLONG, LONGLONG) override { return E_NOTIMPL; }
    STDMETHODIMP ProcessEvent(DWORD, IMFMediaEvent *) override { return E_NOTIMPL; }

    STDMETHODIMP ProcessMessage(MFT_MESSAGE_TYPE m, ULONG_PTR p) override
    {
        Cerrojo c(m_cs);
        switch (m) {
        case MFT_MESSAGE_COMMAND_FLUSH: Vaciar(); return S_OK;
        case MFT_MESSAGE_COMMAND_DRAIN: m_drenar = m_hayPend || m_dados; return S_OK;
        case MFT_MESSAGE_NOTIFY_END_STREAMING: Vaciar(); CerrarSesion(); return S_OK;
        case MFT_MESSAGE_SET_D3D_MANAGER: return p ? E_NOTIMPL : S_OK;
        default: return S_OK;
        }
    }

    STDMETHODIMP ProcessInput(DWORD id, IMFSample *s, DWORD fl) override
    {
        IMFMediaBuffer *b = nullptr; BYTE *p; DWORD n = 0; LONGLONG t = 0, dur = 0;
        if (!s) return E_POINTER;
        if (id) return MF_E_INVALIDSTREAMNUMBER;
        if (fl) return E_INVALIDARG;
        Cerrojo c(m_cs);
        if (!m_ent || !m_sal) return MF_E_TRANSFORM_TYPE_NOT_SET;
        if (m_hayPend || m_drenar) return MF_E_NOTACCEPTING;
        HRESULT hr = s->ConvertToContiguousBuffer(&b);
        if (FAILED(hr)) return hr;
        hr = b->Lock(&p, nullptr, &n);
        if (SUCCEEDED(hr)) {
            if (n) {
                Hora h;
                h.hay = SUCCEEDED(s->GetSampleTime(&t));
                if (FAILED(s->GetSampleDuration(&dur))) dur = 0;
                h.t = t; h.dur = dur; h.us = h.hay ? (ULONG64)t / 10 : m_horas.empty() ? 0 : m_horas.back().us + 1;
                m_horas.push_back(h);
                if (m_horas.size() > 200) m_horas.erase(m_horas.begin());
                VENUS_DATOS d = { h.us, 0, n };
                m_pend.resize(sizeof(d) + n);
                memcpy(m_pend.data(), &d, sizeof(d));
                memcpy(m_pend.data() + sizeof(d), p, n);
                Mirar(p, n, false);
                m_hayPend = true;
            }
            b->Unlock();
        }
        b->Release();
        return FAILED(hr) ? hr : Empujar();
    }

    STDMETHODIMP ProcessOutput(DWORD fl, DWORD n, MFT_OUTPUT_DATA_BUFFER *o, DWORD *est) override
    {
        if (!o || !est) return E_POINTER;
        if (n != 1 || (fl & ~MFT_PROCESS_OUTPUT_DISCARD_WHEN_NO_BUFFER)) return E_INVALIDARG;
        *est = 0; o->dwStatus = 0;
        Cerrojo c(m_cs);
        if (!m_ent || (!m_sal && !m_cambio)) return MF_E_TRANSFORM_TYPE_NOT_SET;
        ULONGLONG t0 = GetTickCount64();
        for (;;) {
            HRESULT hr = Empujar();
            if (FAILED(hr)) return hr;
            if (m_cambio) {             // el video mide otra cosa: que pidan otra vez el tipo de salida
                m_cambio = false; Suelta(m_sal);
                o->dwStatus = MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE;
                return MF_E_TRANSFORM_STREAM_CHANGE;
            }
            if (!m_abierta || !m_dados) {
                if (m_hayPend) { if (GetTickCount64() - t0 > 3000) return MF_E_HW_MFT_FAILED_START_STREAMING; Sleep(2); continue; }
                m_drenar = false;
                return MF_E_TRANSFORM_NEED_MORE_INPUT;
            }
            VENUS_AVISO a;
            bool esperar = m_hayPend || m_drenar;
            DWORD e = m_v.Esperar(esperar ? 20 : 0, &a);
            if (!e && a.Que == VENUS_LISTA) {
                if (!o->pSample) return E_INVALIDARG;
                m_fallos = 0;
                return Copiar(a, o->pSample);
            }
            if (!e && a.Que == VENUS_ACABADO) {
                CerrarSesion();
                m_horas.erase(m_horas.begin(), m_horas.end() - (m_hayPend ? 1 : 0));
                continue;
            }
            if (!e && !esperar) return MF_E_TRANSFORM_NEED_MORE_INPUT;
            if (e || GetTickCount64() - t0 > 3000) { hr = Fallo(); if (FAILED(hr)) return hr; }
        }
    }
};

// {62CE7E72-4C71-4D20-B15D-452831A87D9D}
static const GUID CLSID_Microsoft = { 0x62CE7E72, 0x4C71, 0x4D20, { 0xB1, 0x5D, 0x45, 0x28, 0x31, 0xA8, 0x7D, 0x9D } };

#ifdef VENUS_FALSO
static HRESULT CrearMicrosoft(IMFTransform **p);
#else
static HRESULT CrearMicrosoft(IMFTransform **p)
{
    typedef HRESULT(STDAPICALLTYPE *DGCO)(REFCLSID, REFIID, void **);
    wchar_t ruta[MAX_PATH]; IClassFactory *f = nullptr;
    UINT n = GetSystemDirectoryW(ruta, MAX_PATH - 20);
    if (!n || n > MAX_PATH - 20) return E_FAIL;
    wcscat(ruta, L"\\msmpeg2vdec.dll");
    HMODULE h = LoadLibraryW(ruta);                 // se queda cargada: hay objetos suyos vivos
    DGCO d = h ? (DGCO)(void *)GetProcAddress(h, "DllGetClassObject") : nullptr;
    if (!d) return HRESULT_FROM_WIN32(GetLastError());
    HRESULT hr = d(CLSID_Microsoft, IID_IClassFactory, (void **)&f);
    if (SUCCEEDED(hr)) { hr = f->CreateInstance(nullptr, __uuidof(IMFTransform), (void **)p); f->Release(); }
    return hr;
}
#endif

class Doble final : public IMFTransform {
    volatile LONG m_ref = 1;
    CRITICAL_SECTION m_cs;
    IMFTransform *m_ms = nullptr, *m_act = nullptr;
    Mft *m_venus = nullptr;
    IMFMediaType *m_ent = nullptr;
    GUID m_subSal = GUID_NULL;
    std::vector<IMFSample *> m_dados;       // lo que se ha dado a Venus antes de su primera imagen: si falla, se repite con Microsoft
    size_t m_rep = 0;                       // por donde va la repeticion
    bool m_sale = false, m_repetir = false, m_drenar = false;
    // Medidas: solo si el driver dice que se quieren (Parameters\\Notas)
    Venus m_v; bool m_notas = false; char m_quien[40];
    LONGLONG m_f = 1, m_t0 = 0, m_ult = 0, m_dentro = 0, m_hueco = 0, m_video = 0, m_video0 = 0; unsigned m_n = 0;
    bool m_avisar = false;                  // se ha pasado al de Microsoft a mitad: que pidan otra vez el tipo de salida

    void Olvidar() { for (auto x : m_dados) x->Release(); m_dados.clear(); m_rep = 0; m_repetir = false; }

    ~Doble() { Olvidar(); Suelta(m_venus); Suelta(m_ms); Suelta(m_ent); DeleteCriticalSection(&m_cs); InterlockedDecrement(&g_Vivos); }

    static LONGLONG Ya() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }

    void Nota(const char *f, ...)
    {
        char b[200]; va_list a;
        if (!m_notas) return;
        int n = snprintf(b, sizeof(b), "%s: ", m_quien);
        va_start(a, f); vsnprintf(b + n, sizeof(b) - n, f, a); va_end(a);
        if (m_v.Nota(b)) m_notas = false;
    }

    void Empieza(HRESULT porque)
    {
        wchar_t w[MAX_PATH]; LARGE_INTEGER f; size_t i;
        DWORD n = GetModuleFileNameW(nullptr, w, MAX_PATH);
        const wchar_t *p = w + (n < MAX_PATH ? n : 0);
        while (p > w && p[-1] != L'\\') p--;
        for (i = 0; p[i] && i < sizeof(m_quien) - 1; i++) m_quien[i] = p[i] < 127 ? (char)p[i] : '?';
        m_quien[i] = 0;
        QueryPerformanceFrequency(&f); m_f = f.QuadPart; m_t0 = m_ult = 0; m_dentro = m_hueco = 0; m_n = 0;
        m_notas = true;
        if (ConVenus()) Nota("video nuevo: para VENUS"); else Nota("video nuevo: lo descodifica MICROSOFT, con la CPU (Venus dijo %08lX, %lu)", (unsigned long)porque, (unsigned long)(m_venus ? m_venus->m_error : 0));
    }

    // Tras cada imagen; una linea por segundo
    void Cuenta(LONGLONG antes, IMFSample *s)
    {
        LONGLONG t = Ya(), v = 0;
        m_dentro += t - antes;
        if (!s) return;
        s->GetSampleTime(&v);
        if (m_ult && t - m_ult > m_hueco) m_hueco = t - m_ult;
        if (!m_t0) { m_t0 = t; m_video0 = v; }
        m_ult = t; m_n++; if (v > m_video) m_video = v;
        if (t - m_t0 < m_f) return;
        Nota("%s: %u imagenes en %u ms; la mayor espera entre dos, %u ms; descodificar ocupa %u ms; va por el segundo %u.%u", ConVenus() ? "VENUS" : "MICROSOFT", m_n,
             (unsigned)((t - m_t0) * 1000 / m_f), (unsigned)(m_hueco * 1000 / m_f), (unsigned)(m_dentro * 1000 / m_f), (unsigned)(v / 10000000), (unsigned)(v / 1000000 % 10));
        m_t0 = t; m_n = 0; m_hueco = m_dentro = 0;
    }

    bool ConVenus() const { return m_venus && m_act == m_venus; }

    static bool Fatal(HRESULT h) { return h == MF_E_HW_MFT_FAILED_START_STREAMING || h == MF_E_UNSUPPORTED_FORMAT; }

    // Venus se ha quedado sin poder seguir: el resto del video, con la CPU.
    HRESULT PasarAMicrosoft()
    {
        IMFMediaType *t = nullptr; GUID g;
        m_venus->SetInputType(0, nullptr, 0);
        m_act = m_ms;
        Nota("VENUS no puede (error %lu): sigue MICROSOFT, con la CPU", (unsigned long)m_venus->m_error);
        HRESULT hr = m_ms->SetInputType(0, m_ent, 0);
        if (FAILED(hr)) return hr;
        hr = MF_E_INVALIDMEDIATYPE;
        for (DWORD i = 0; FAILED(hr) && SUCCEEDED(m_ms->GetOutputAvailableType(0, i, &t)); i++) {
            if (SUCCEEDED(t->GetGUID(MF_MT_SUBTYPE, &g)) && g == m_subSal) hr = m_ms->SetOutputType(0, t, 0);
            t->Release();
        }
        m_avisar = true; m_repetir = !m_dados.empty(); m_rep = 0;
        return hr;
    }

public:
    Doble() { InterlockedIncrement(&g_Vivos); InitializeCriticalSection(&m_cs); }

    HRESULT Preparar()
    {
        IMFAttributes *a = nullptr;
        HRESULT hr = CrearMicrosoft(&m_ms);
        if (FAILED(hr)) return hr;
        m_act = m_ms;
        m_venus = new (std::nothrow) Mft();
        // Las imagenes van siempre por memoria normal: que nadie le ofrezca Direct3D
        if (SUCCEEDED(m_ms->GetAttributes(&a)) && a) { a->DeleteItem(MF_SA_D3D_AWARE); a->DeleteItem(MF_SA_D3D11_AWARE); a->Release(); }
        return S_OK;
    }

    STDMETHODIMP QueryInterface(REFIID r, void **p) override
    {
        if (!p) return E_POINTER;
        *p = nullptr;
        if (r == IID_IUnknown || r == __uuidof(IMFTransform) || (r == CLSID_T500Venus && ConVenus())) {     // lo ultimo, para probar-video
            *p = static_cast<IMFTransform *>(this); AddRef();
            return S_OK;
        }
        return m_ms->QueryInterface(r, p);          // ICodecAPI y demas ajustes: los del de Microsoft
    }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&m_ref); }
    STDMETHODIMP_(ULONG) Release() override { LONG n = InterlockedDecrement(&m_ref); if (!n) delete this; return n; }

    STDMETHODIMP GetStreamLimits(DWORD *a, DWORD *b, DWORD *c, DWORD *d) override { return m_act->GetStreamLimits(a, b, c, d); }
    STDMETHODIMP GetStreamCount(DWORD *a, DWORD *b) override { return m_act->GetStreamCount(a, b); }
    STDMETHODIMP GetStreamIDs(DWORD a, DWORD *b, DWORD c, DWORD *d) override { return m_act->GetStreamIDs(a, b, c, d); }
    STDMETHODIMP GetInputStreamInfo(DWORD i, MFT_INPUT_STREAM_INFO *p) override { return m_act->GetInputStreamInfo(i, p); }
    STDMETHODIMP GetOutputStreamInfo(DWORD i, MFT_OUTPUT_STREAM_INFO *p) override { return m_act->GetOutputStreamInfo(i, p); }
    STDMETHODIMP GetAttributes(IMFAttributes **p) override { return m_ms->GetAttributes(p); }
    STDMETHODIMP GetInputStreamAttributes(DWORD i, IMFAttributes **p) override { return m_ms->GetInputStreamAttributes(i, p); }
    STDMETHODIMP GetOutputStreamAttributes(DWORD i, IMFAttributes **p) override { return m_ms->GetOutputStreamAttributes(i, p); }
    STDMETHODIMP DeleteInputStream(DWORD i) override { return m_ms->DeleteInputStream(i); }
    STDMETHODIMP AddInputStreams(DWORD n, DWORD *p) override { return m_ms->AddInputStreams(n, p); }
    STDMETHODIMP GetInputAvailableType(DWORD i, DWORD n, IMFMediaType **p) override { return m_ms->GetInputAvailableType(i, n, p); }
    STDMETHODIMP GetOutputAvailableType(DWORD i, DWORD n, IMFMediaType **p) override { Cerrojo c(m_cs); return m_act->GetOutputAvailableType(i, n, p); }

    STDMETHODIMP SetInputType(DWORD i, IMFMediaType *t, DWORD fl) override
    {
        Cerrojo c(m_cs);
        if (fl & MFT_SET_TYPE_TEST_ONLY) return m_ms->SetInputType(i, t, fl);
        m_avisar = false; Olvidar(); m_sale = m_drenar = false;
        if (!t) {
            if (m_venus) m_venus->SetInputType(0, nullptr, 0);
            m_act = m_ms; Suelta(m_ent);
            return m_ms->SetInputType(i, nullptr, fl);
        }
        HRESULT hr = E_FAIL, hv; wchar_t x[4];
        if (m_venus && !i && !GetEnvironmentVariableW(L"T500VENUS_NO", x, 4)) hr = m_venus->SetInputType(0, t, 0);
        hv = hr;
        if (SUCCEEDED(hr)) m_act = m_venus;
        else {
            if (m_venus) m_venus->SetInputType(0, nullptr, 0);
            m_act = m_ms;
            hr = m_ms->SetInputType(i, t, fl);
        }
        if (SUCCEEDED(hr)) { t->AddRef(); Suelta(m_ent); m_ent = t; Empieza(hv); }
        return hr;
    }
    STDMETHODIMP SetOutputType(DWORD i, IMFMediaType *t, DWORD fl) override
    {
        Cerrojo c(m_cs);
        HRESULT hr = m_act->SetOutputType(i, t, fl);
        if (SUCCEEDED(hr) && t && !(fl & MFT_SET_TYPE_TEST_ONLY)) t->GetGUID(MF_MT_SUBTYPE, &m_subSal);
        return hr;
    }
    STDMETHODIMP GetInputCurrentType(DWORD i, IMFMediaType **p) override { Cerrojo c(m_cs); return m_act->GetInputCurrentType(i, p); }
    STDMETHODIMP GetOutputCurrentType(DWORD i, IMFMediaType **p) override { Cerrojo c(m_cs); return m_act->GetOutputCurrentType(i, p); }
    STDMETHODIMP GetInputStatus(DWORD i, DWORD *f) override { Cerrojo c(m_cs); return m_act->GetInputStatus(i, f); }
    STDMETHODIMP GetOutputStatus(DWORD *f) override { Cerrojo c(m_cs); return m_act->GetOutputStatus(f); }
    STDMETHODIMP SetOutputBounds(LONGLONG a, LONGLONG b) override { return m_act->SetOutputBounds(a, b); }
    STDMETHODIMP ProcessEvent(DWORD i, IMFMediaEvent *e) override { Cerrojo c(m_cs); return m_act->ProcessEvent(i, e); }
    STDMETHODIMP ProcessMessage(MFT_MESSAGE_TYPE m, ULONG_PTR p) override
    {
        if (m == MFT_MESSAGE_SET_D3D_MANAGER && p) return E_NOTIMPL;
        Cerrojo c(m_cs);
        if (m == MFT_MESSAGE_COMMAND_FLUSH) Nota("salto o vaciado");
        if (m == MFT_MESSAGE_COMMAND_FLUSH || m == MFT_MESSAGE_NOTIFY_END_STREAMING) { Olvidar(); m_drenar = false; }
        if (m == MFT_MESSAGE_COMMAND_DRAIN) { m_drenar = true; if (m_repetir) return S_OK; }    // cuando acabe la repeticion
        return m_act->ProcessMessage(m, p);
    }
    STDMETHODIMP ProcessInput(DWORD i, IMFSample *s, DWORD fl) override
    {
        Cerrojo c(m_cs);
        if (m_repetir) return MF_E_NOTACCEPTING;
        m_drenar = false;
        LONGLONG t0 = m_notas ? Ya() : 0;
        HRESULT hr = m_act->ProcessInput(i, s, fl);
        if (m_notas) Cuenta(t0, nullptr);
        if (!ConVenus() || (FAILED(hr) && !Fatal(hr))) return hr;
        if (!m_sale && s) { s->AddRef(); m_dados.push_back(s); if (m_dados.size() > 64) { Olvidar(); m_sale = true; } }
        return FAILED(hr) ? PasarAMicrosoft() : hr;
    }
    STDMETHODIMP ProcessOutput(DWORD fl, DWORD n, MFT_OUTPUT_DATA_BUFFER *o, DWORD *est) override
    {
        Cerrojo c(m_cs);
        LONGLONG t0 = m_notas ? Ya() : 0;
        if (!m_avisar) {
            HRESULT hr = m_act->ProcessOutput(fl, n, o, est);
            while (m_repetir && hr == MF_E_TRANSFORM_NEED_MORE_INPUT) {
                hr = m_ms->ProcessInput(0, m_dados[m_rep], 0);
                if (++m_rep >= m_dados.size()) { Olvidar(); if (m_drenar) m_ms->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0); }
                if (SUCCEEDED(hr)) hr = m_ms->ProcessOutput(fl, n, o, est);
            }
            if (m_notas) Cuenta(t0, hr == S_OK && o ? o->pSample : nullptr);
            if (hr == S_OK && !m_sale) { m_sale = true; if (ConVenus()) Olvidar(); }
            if (!ConVenus() || !Fatal(hr)) return hr;
            hr = PasarAMicrosoft();
            if (FAILED(hr)) return hr;
        }
        if (n != 1 || !o || !est) return E_INVALIDARG;
        m_avisar = false; *est = 0; o->dwStatus = MFT_OUTPUT_DATA_BUFFER_FORMAT_CHANGE;
        return MF_E_TRANSFORM_STREAM_CHANGE;
    }
};

// ---------------- COM ----------------
class Fabrica : public IClassFactory {
public:
    STDMETHODIMP QueryInterface(REFIID r, void **p) override { if (!p) return E_POINTER; if (r == IID_IUnknown || r == IID_IClassFactory) { *p = this; return S_OK; } *p = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }
    STDMETHODIMP LockServer(BOOL b) override { if (b) InterlockedIncrement(&g_Vivos); else InterlockedDecrement(&g_Vivos); return S_OK; }
    STDMETHODIMP CreateInstance(IUnknown *ext, REFIID r, void **p) override
    {
        if (!p) return E_POINTER;
        *p = nullptr;
        if (ext) return CLASS_E_NOAGGREGATION;
        Doble *m = new (std::nothrow) Doble();
        if (!m) return E_OUTOFMEMORY;
        HRESULT hr = m->Preparar();
        if (SUCCEEDED(hr)) hr = m->QueryInterface(r, p);
        m->Release();
        return hr;
    }
};
static Fabrica g_Fabrica;

STDAPI DllGetClassObject(REFCLSID c, REFIID r, void **p) { return c == CLSID_Microsoft ? g_Fabrica.QueryInterface(r, p) : CLASS_E_CLASSNOTAVAILABLE; }
STDAPI DllCanUnloadNow() { return g_Vivos ? S_FALSE : S_OK; }
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, void *) { if (r == DLL_PROCESS_ATTACH) { g_Dll = h; DisableThreadLibraryCalls(h); } return TRUE; }

// ---------------- instalar ----------------
static const wchar_t K_NUESTRA[] = L"SOFTWARE\\Classes\\CLSID\\{7B0D7A52-5500-4E1B-9A3E-54353056454E}";     // de la primera version
static const wchar_t K_MS[] = L"SOFTWARE\\Classes\\CLSID\\{62CE7E72-4C71-4D20-B15D-452831A87D9D}\\InprocServer32";
static const wchar_t K_PREF[] = L"SOFTWARE\\Classes\\MediaFoundation\\Transforms\\Preferred";
static const wchar_t DLL_MS[] = L"%SystemRoot%\\System32\\msmpeg2vdec.dll";

// Esas claves son de TrustedInstaller: se abren con el privilegio de restaurar copias, sin cambiarles los permisos
static LONG Abre(const wchar_t *clave, HKEY *k)
{
    HANDLE t; DWORD que = 0;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &t)) {
        for (auto n : { L"SeRestorePrivilege", L"SeBackupPrivilege" }) {
            TOKEN_PRIVILEGES p = { 1 };
            p.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            if (LookupPrivilegeValueW(nullptr, n, &p.Privileges[0].Luid)) AdjustTokenPrivileges(t, FALSE, &p, 0, nullptr, nullptr);
        }
        CloseHandle(t);
    }
    LONG e = RegCreateKeyExW(HKEY_LOCAL_MACHINE, clave, 0, nullptr, REG_OPTION_BACKUP_RESTORE, KEY_READ | KEY_WRITE, nullptr, k, &que);
    return e;
}

// La primera version se ponia en la lista de preferidos y se registraba aparte: quitarlo
static void QuitarVersion1()
{
    wchar_t ant[64] = L"", v[64] = L""; DWORD n = sizeof(ant), m = sizeof(v); HKEY k;
    if (!Abre(K_PREF, &k)) {
        if (!RegGetValueW(k, nullptr, TXT_H264, RRF_RT_REG_SZ, nullptr, v, &m) && !_wcsicmp(v, TXT_CLSID)) {
            if (!RegGetValueW(HKEY_LOCAL_MACHINE, K_NUESTRA, L"Anterior", RRF_RT_REG_SZ, nullptr, ant, &n) && ant[0])
                RegSetValueExW(k, TXT_H264, 0, REG_SZ, (const BYTE *)ant, (DWORD)(wcslen(ant) + 1) * sizeof(wchar_t));
            else RegDeleteValueW(k, TXT_H264);
        }
        RegCloseKey(k);
    }
    MFTUnregister(CLSID_T500Venus);
}

static LONG PonMs(const wchar_t *v)
{
    HKEY k; LONG e = Abre(K_MS, &k);
    if (e) return e;
    e = RegSetValueExW(k, nullptr, 0, REG_EXPAND_SZ, (const BYTE *)v, (DWORD)(wcslen(v) + 1) * sizeof(wchar_t));
    RegCloseKey(k);
    return e;
}

STDAPI DllRegisterServer()
{
    wchar_t ruta[MAX_PATH];
    if (!GetModuleFileNameW(g_Dll, ruta, MAX_PATH)) return HRESULT_FROM_WIN32(GetLastError());
    QuitarVersion1();
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, K_NUESTRA);
    return HRESULT_FROM_WIN32(PonMs(ruta));
}

STDAPI DllUnregisterServer()
{
    QuitarVersion1();
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, K_NUESTRA);
    return HRESULT_FROM_WIN32(PonMs(DLL_MS));
}
