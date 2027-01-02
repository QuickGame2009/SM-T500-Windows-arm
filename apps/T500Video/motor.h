// motor.h - abre el video, saca el sonido por los altavoces y ensena cada imagen a su hora.  Todo en un hilo propio.
//
//   archivo o direccion -> lector de Media Foundation -> sonido ya descodificado -> WASAPI (es quien marca la hora)
//                                                     -> video H.264 tal cual -> Venus -> capa de la pantalla (t500video.h)
// Lo que Venus no puede lo descodifica Windows (NV12 en memoria) y va a la misma capa.  Si no hay capa, se dibuja en la ventana.
#pragma once
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <mferror.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <deque>
#include <mutex>
#include <string>
#include <vector>
#include "util.h"
#include "../../drivers/T500Venus/mft/hevc.h"
#ifdef VENUS_FALSO
#include VENUS_FALSO
#else
#include "../../drivers/T500Venus/mft/venus_cliente.h"
#endif

template <class T> struct Com {
    T *p = nullptr;
    ~Com() { Quita(); }
    Com() = default; Com(const Com &) = delete; Com &operator=(const Com &) = delete;
    void Quita() { if (p) { p->Release(); p = nullptr; } }
    T **operator&() { Quita(); return &p; }
    T *operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

inline LONGLONG Qpc() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
inline double Seg(LONGLONG q) { static const double f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return 1.0 / x.QuadPart; }(); return q * f; }
inline double Ahora() { return Seg(Qpc()); }

// Altavoz de Windows.  Sin ninguno (la tablet solo tiene Bluetooth) no pasa nada: Abrir falla y la hora la lleva el reloj.
class Altavoz {
    Com<IAudioClient> m_c; Com<IAudioRenderClient> m_r; Com<IAudioClock> m_k; Com<ISimpleAudioVolume> m_v;
    UINT32 m_cabe = 0; UINT64 m_frec = 1; bool m_suena = false; float m_vol = 1;
public:
    int hz = 0; HRESULT error = S_OK;
    bool Hay() const { return (bool)m_c; }
    void Cerrar() { if (m_c) m_c->Stop(); m_v.Quita(); m_k.Quita(); m_r.Quita(); m_c.Quita(); m_suena = false; }
    bool Abrir(int frec)
    {
        Com<IMMDeviceEnumerator> e; Com<IMMDevice> d; WAVEFORMATEX f = {};
        Cerrar(); hz = frec;
        f.wFormatTag = WAVE_FORMAT_IEEE_FLOAT; f.nChannels = 2; f.nSamplesPerSec = frec; f.wBitsPerSample = 32; f.nBlockAlign = 8; f.nAvgBytesPerSec = frec * 8;
        error = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void **)&e);
        if (SUCCEEDED(error)) error = e->GetDefaultAudioEndpoint(eRender, eConsole, &d);
        if (SUCCEEDED(error)) error = d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)&m_c);
        if (SUCCEEDED(error)) error = m_c->Initialize(AUDCLNT_SHAREMODE_SHARED, 0x80000000 | 0x08000000 /* que Windows convierta el formato */, 5000000, 0, &f, nullptr);
        if (SUCCEEDED(error)) error = m_c->GetBufferSize(&m_cabe);
        if (SUCCEEDED(error)) error = m_c->GetService(__uuidof(IAudioRenderClient), (void **)&m_r);
        if (SUCCEEDED(error)) error = m_c->GetService(__uuidof(IAudioClock), (void **)&m_k);
        if (SUCCEEDED(error)) error = m_k->GetFrequency(&m_frec);
        if (FAILED(error)) { Cerrar(); return false; }
        m_c->GetService(__uuidof(ISimpleAudioVolume), (void **)&m_v);
        Volumen(m_vol);
        return true;
    }
    void Volumen(float v) { m_vol = v; if (m_v) m_v->SetMasterVolume(v, nullptr); }
    void Vaciar() { if (m_c) { m_c->Stop(); m_c->Reset(); } m_suena = false; }
    void Suena(bool si) { if (m_c && si != m_suena) { if (si) error = m_c->Start(); else m_c->Stop(); m_suena = si; } }
    // Pasa lo que quepa de v (estereo).  false: el altavoz ya no esta (se ha apagado el Bluetooth...)
    bool Dar(std::vector<float> &v)
    {
        UINT32 hay = 0, n; BYTE *p;
        if (!m_c) return false;
        if (FAILED(error = m_c->GetCurrentPadding(&hay))) return false;
        n = (UINT32)std::min<size_t>(m_cabe - hay, v.size() / 2);
        if (!n) return true;
        if (FAILED(error = m_r->GetBuffer(n, &p))) return false;
        memcpy(p, v.data(), n * 8);
        if (FAILED(error = m_r->ReleaseBuffer(n, 0))) return false;
        v.erase(v.begin(), v.begin() + 2 * (size_t)n);
        return true;
    }
    double Tocado() { UINT64 p = 0, q = 0; if (!m_k || FAILED(m_k->GetPosition(&p, &q))) return 0; double s = (double)p / m_frec; if (m_suena && p) s += std::max(0.0, std::min(0.05, Ahora() - q * 1e-7)); return s; }
    double Pendiente() { UINT32 h = 0; return m_c && SUCCEEDED(m_c->GetCurrentPadding(&h)) ? (double)h / hz : 0; }
};

struct Orden { enum Q { Abrir, Pausa, Ir, Velocidad, Repetir, Sitio, Cerrar, Fin } q; double v = 0; std::wstring t; };

class Motor {
    HANDLE m_hilo = nullptr, m_hay = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::mutex m_mx; std::deque<Orden> m_ord;       // m_mx: m_ord y todo lo publico
    // el archivo
    Com<IMFSourceReader> m_l; ULONG m_codec = 0; bool m_conVenus = false, m_finV = false, m_finA = false, m_hayA = false;
    std::vector<uint8_t> m_cab; Sps m_sps; int m_canales = 2, m_hzA = 48000; UINT32 m_colorFl = 0;
    LONG m_paso = 0; UINT32 m_alMem = 0;
    // Venus
    Venus m_v; bool m_venusAbierta = false, m_finMandado = false; std::vector<uint8_t> m_paq; bool m_hayPaq = false, m_primerPaq = true;
    // imagenes descodificadas por Windows
    struct Img { double t; std::vector<uint8_t> *d; };
    std::deque<Img> m_imgs; std::vector<std::vector<uint8_t> *> m_libres;
    // sonido
    Altavoz m_alt; Estirar m_est; std::vector<float> m_son; double m_sigA = 0, m_reintento = 0;
    // la hora
    bool m_primera = true, m_exacto = false; double m_t0 = 0, m_q0 = 0, m_objetivo = 0, m_desde = 0, m_kt = -1; bool m_relojSon = false;
    double m_vel = 1; bool m_pausa = false, m_rep = false, m_capa = true, m_enCapa = false, m_abierto = false; double m_ultCapa = 0;
    VIDEO_MOSTRAR m_puesto = {}; RECT m_r = {}; bool m_solo = false, m_visible = false; double m_latido = 0;

public:
    // Lo que mira la ventana (con Mirar)
    struct Vista {
        bool abierto = false, pausa = false, repetir = false, capa = false, venus = false, acabado = false, sonido = false; double pos = 0, dur = 0, vel = 1; UINT32 an = 0, al = 0; int giro = 0; double aspecto = 0;
        std::wstring error, nombre; ULONG vistas = 0, perdidas = 0; double hueco = 0; ULONG cambioTam = 0; DWORD errCapa = 0; HRESULT errSonido = 0;
    } v;
    std::vector<uint32_t> dib; int dibAn = 0, dibAl = 0; HWND ventana = nullptr;       // sin capa: la imagen ya en RGB
    bool cpuGira = false, sinCapa = false, sinVenus = false; DWORD codecs = 0;       // 1 HEVC, 2 VP9: los que Venus ha dado identicos en esta tablet (codecs.cmd)

    void Empezar(HWND h) { ventana = h; m_hilo = CreateThread(nullptr, 0, [](void *p) -> DWORD { static_cast<Motor *>(p)->Bucle(); return 0; }, this, 0, nullptr); }
    void Manda(Orden::Q q, double x = 0, const std::wstring &t = L"") { { std::lock_guard<std::mutex> g(m_mx); Orden o; o.q = q; o.v = x; o.t = t; m_ord.push_back(o); } SetEvent(m_hay); }
    void QuitaHueco() { std::lock_guard<std::mutex> g(m_mx); v.hueco = 0; }
    Vista Mirar() { std::lock_guard<std::mutex> g(m_mx); return v; }
    template <class F> void ConDib(F f) { std::lock_guard<std::mutex> g(m_mx); f(dib, dibAn, dibAl); }
    // Donde va el video, en puntos del escritorio.  Lo llama la ventana varias veces por segundo: si deja de hacerlo, se suelta la pantalla
    void Sitio(RECT r, bool visible, bool solo)
    {
        std::lock_guard<std::mutex> g(m_mx);
        const bool cambia = !EqualRect(&r, &m_rN) || visible != m_visN || solo != m_soloN;
        m_rN = r; m_visN = visible; m_soloN = solo; m_latN = Ahora();
        if (cambia) SetEvent(m_hay);
    }
    void Volumen(float x) { std::lock_guard<std::mutex> g(m_mx); m_volN = x; SetEvent(m_hay); }
    void Parar() { Manda(Orden::Fin); if (m_hilo) { WaitForSingleObject(m_hilo, 5000); CloseHandle(m_hilo); m_hilo = nullptr; } }

private:
    RECT m_rN = {}; bool m_visN = false, m_soloN = false; double m_latN = 0; float m_volN = 1, m_vol = -1;

    void Error(const std::wstring &t) { std::lock_guard<std::mutex> g(m_mx); v.error = t; }

    // ---- la hora del video ----
    double Hora()
    {
        if (m_primera) return m_objetivo;
        if (m_relojSon) return m_t0 + m_alt.Tocado() * m_vel;
        return m_pausa ? m_t0 : m_t0 + (Ahora() - m_q0) * m_vel;
    }
    void RelojPropio(double t) { m_relojSon = false; m_t0 = t; m_q0 = Ahora(); }

    // ---- abrir y saltar ----
    void Tirar()                        // lo que habia a medias
    {
        if (m_venusAbierta) { m_v.Cerrar(); m_venusAbierta = false; }
        for (auto &i : m_imgs) m_libres.push_back(i.d);
        m_imgs.clear();
        m_hayPaq = m_finMandado = m_finV = m_finA = false; m_primerPaq = m_primera = true; m_kt = -1;
        m_alt.Vaciar(); m_son.clear(); m_est.Poner(m_vel, m_hzA);
    }

    void Cerrar()
    {
        Tirar();
        if (m_enCapa) { m_v.Quitar(); m_enCapa = false; }
        m_l.Quita(); m_abierto = false; m_alt.Cerrar();
        for (auto d : m_libres) delete d;
        m_libres.clear();
        std::lock_guard<std::mutex> g(m_mx);
        const bool rep = v.repetir; const double vel = v.vel; v = Vista(); v.repetir = rep; v.vel = vel; dib.clear(); dibAn = dibAl = 0;
    }

    HRESULT TipoVideo()                 // elige Venus o Windows.  Al volver, el lector ya da H.264 tal cual o NV12
    {
        Com<IMFMediaType> n, t; GUID g; UINT32 x = 0, an = 0, al = 0, pn = 1, pd = 1; HRESULT hr;
        hr = m_l->GetNativeMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, &n);
        if (FAILED(hr)) return hr;
        n->GetGUID(MF_MT_SUBTYPE, &g);
        MFGetAttributeSize(n.p, MF_MT_FRAME_SIZE, &an, &al);
        MFGetAttributeRatio(n.p, MF_MT_PIXEL_ASPECT_RATIO, &pn, &pd);
        m_codec = 0; m_cab.clear(); m_sps = Sps();
        if (g == MFVideoFormat_H264 && SUCCEEDED(n->GetBlobSize(MF_MT_MPEG_SEQUENCE_HEADER, &x)) && x) {
            m_cab.resize(x); n->GetBlob(MF_MT_MPEG_SEQUENCE_HEADER, m_cab.data(), x, nullptr);
            CadaNal(m_cab.data(), x, [&](int tipo, const uint8_t *a, const uint8_t *b) { if (tipo == 7 && !m_sps.codAn) m_sps = LeeSps(a + 3, b); });
            if (m_sps.vale) m_codec = VENUS_H264;
        } else if (g == MFVideoFormat_HEVC || g == MFVideoFormat_HEVC_ES || g.Data1 == MAKEFOURCC('h', 'v', 'c', '1') || g.Data1 == MAKEFOURCC('h', 'e', 'v', '1')) {
            if (SUCCEEDED(n->GetBlobSize(MF_MT_MPEG_SEQUENCE_HEADER, &x)) && x) { m_cab.resize(x); n->GetBlob(MF_MT_MPEG_SEQUENCE_HEADER, m_cab.data(), x, nullptr); m_sps = SpsHevcDe(m_cab.data(), x); }
            if (!m_sps.codAn) { m_cab.clear(); DelTipo(an, al); }      // sin cabeceras aparte: van dentro del video
            if (m_sps.vale) m_codec = VENUS_HEVC;
        } else if (g.Data1 == MAKEFOURCC('V', 'P', '9', '0')) {
            DelTipo(an, al);
            if (m_sps.vale) m_codec = VENUS_VP9;
        }
#ifdef PRUEBA_CAB
        if (!m_codec) { FILE *f = _wfopen(L"cab.bin", L"rb"); m_cab.resize(4096); m_cab.resize(fread(m_cab.data(), 1, 4096, f)); fclose(f); CadaNal(m_cab.data(), m_cab.size(), [&](int tipo, const uint8_t *a, const uint8_t *b) { if (tipo == 7) m_sps = LeeSps(a + 3, b); }); m_codec = m_sps.vale ? VENUS_H264 : 0; }
#endif
        m_conVenus = m_codec && (m_codec == VENUS_H264 || (codecs & (m_codec == VENUS_HEVC ? 1u : 2u))) && !sinVenus && !m_sinVenus;
        if (m_conVenus && !AbrirVenus()) m_conVenus = false;
        if (m_conVenus) { hr = m_l->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, n.p); if (FAILED(hr)) m_conVenus = false; else { an = m_sps.an & ~1u; al = m_sps.al & ~1u; } }
        if (!m_conVenus) {
            if (m_venusAbierta) { m_v.Cerrar(); m_venusAbierta = false; }
            MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
            hr = m_l->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, t.p);
            if (FAILED(hr)) return hr;
            if (!Tamano(&an, &al)) return MF_E_INVALIDMEDIATYPE;
        }
        // colores: los que diga el archivo; si no dice nada, por el tamano, como todos los reproductores
        m_colorFl = 0;
        if (FAILED(n->GetUINT32(MF_MT_YUV_MATRIX, &x)) || !x) x = al >= 720 || an >= 1280 ? MFVideoTransferMatrix_BT709 : MFVideoTransferMatrix_BT601;
        if (x == MFVideoTransferMatrix_BT601) m_colorFl |= VID_BT601;
        if (SUCCEEDED(n->GetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, &x)) && x == MFNominalRange_0_255) m_colorFl |= VID_COMPLETO;
        x = 0; n->GetUINT32(MF_MT_VIDEO_ROTATION, &x);
        const int q = x / 90 & 3;
        m_colorFl |= VID_GIRO(q);
        std::lock_guard<std::mutex> l(m_mx);
        v.an = an; v.al = al; v.giro = q; v.venus = m_conVenus; v.cambioTam++;
        v.aspecto = an && al && pn && pd ? (double)an * pn / ((double)al * pd) : 16.0 / 9;
        if (q & 1) v.aspecto = 1 / v.aspecto;
        return S_OK;
    }

    bool Tamano(UINT32 *an, UINT32 *al)     // de lo que da el descodificador de Windows
    {
        Com<IMFMediaType> t; UINT32 a = 0, b = 0, p = 0; MFVideoArea z = {};
        if (FAILED(m_l->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, &t)) || FAILED(MFGetAttributeSize(t.p, MF_MT_FRAME_SIZE, &a, &b))) return false;
        m_paso = SUCCEEDED(t->GetUINT32(MF_MT_DEFAULT_STRIDE, &p)) ? (LONG)p : (LONG)a; m_alMem = b;
        if (SUCCEEDED(t->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8 *)&z, sizeof(z), nullptr)) && z.Area.cx > 0 && z.Area.cy > 0 && (UINT32)z.Area.cx <= a && (UINT32)z.Area.cy <= b) { a = z.Area.cx; b = z.Area.cy; }
        *an = a & ~1u; *al = b & ~1u;
        return a >= 16 && b >= 16 && m_paso >= (LONG)a;
    }

    void DelTipo(UINT32 an, UINT32 al)
    {
        m_sps.an = m_sps.codAn = an; m_sps.al = m_sps.codAl = al;
        m_sps.vale = an >= 128 && al >= 128 && an <= 1920 && al <= 1920 && (an + 15) / 16 * ((al + 15) / 16) <= 8160;
    }

    bool AbrirVenus()
    {
        DWORD e = ERROR_BUSY;
        for (int i = 0; i < 12 && e == ERROR_BUSY; i++) { if (i) Sleep(25); e = m_v.Abrir(m_codec, m_sps.an & ~1u, m_sps.al & ~1u); }
        return m_venusAbierta = !e;
    }

    void AbrirArchivo(const std::wstring &ruta)
    {
        Com<IMFAttributes> a; Com<IMFMediaType> t; PROPVARIANT p; HRESULT hr;
        Cerrar();
        m_vel = Mirar().vel; m_capa = true; m_sinVenus = false;
        MFCreateAttributes(&a, 2);
        a->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, TRUE);
        hr = MFCreateSourceReaderFromURL(ruta.c_str(), a.p, &m_l);
        if (FAILED(hr)) { wchar_t b[300]; swprintf(b, 300, L"No se puede abrir el video (%08X)", (unsigned)hr); Error(b); return; }
        m_l->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE);
        m_l->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE);
        hr = TipoVideo();
        if (FAILED(hr)) { wchar_t b[300]; swprintf(b, 300, L"Este formato de video no se puede reproducir (%08X)", (unsigned)hr); m_l.Quita(); Error(b); return; }
        // sonido: que Windows lo descodifique a numeros con decimales
        MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio); t->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float);
        m_hayA = SUCCEEDED(m_l->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE)) && SUCCEEDED(m_l->SetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, t.p));
        if (m_hayA) TipoSonido(); else m_l->SetStreamSelection((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, FALSE);
        double dur = 0;
        PropVariantInit(&p);
        if (SUCCEEDED(m_l->GetPresentationAttribute((DWORD)MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &p))) { dur = p.vt == VT_UI8 ? p.uhVal.QuadPart * 1e-7 : 0; PropVariantClear(&p); }
        m_abierto = true; m_pausa = false; m_objetivo = m_desde = m_antes = 0; m_exacto = false; m_primera = true; m_primerPaq = true;
        if (m_hayA) m_alt.Abrir(m_hzA);
        m_est.Poner(m_vel, m_hzA);
        std::lock_guard<std::mutex> g(m_mx);
        v.abierto = true; v.dur = dur; v.pausa = false; v.sonido = m_alt.Hay(); v.errSonido = m_hayA ? m_alt.error : S_FALSE;
        size_t b = ruta.find_last_of(L"\\/"); v.nombre = b == std::wstring::npos ? ruta : ruta.substr(b + 1);
    }

    void TipoSonido()
    {
        Com<IMFMediaType> t; UINT32 x;
        if (FAILED(m_l->GetCurrentMediaType((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, &t))) return;
        if (SUCCEEDED(t->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &x)) && x) m_canales = x;
        if (SUCCEEDED(t->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &x)) && x) m_hzA = x;
    }

    void Ir(double t, bool exacto)
    {
        PROPVARIANT p;
        if (!m_abierto) return;
        t = std::max(0.0, std::min(t, std::max(0.0, v.dur - 0.05)));
        m_antes = Hora();
        Tirar();
        PropVariantInit(&p); p.vt = VT_I8; p.hVal.QuadPart = (LONGLONG)(t * 1e7);
        const HRESULT hr = m_l->SetCurrentPosition(GUID_NULL, p);
        if (FAILED(hr)) { Error(L"No se puede saltar en este video"); }
        m_objetivo = t; m_exacto = exacto;
        std::lock_guard<std::mutex> g(m_mx); v.acabado = false; v.pos = t;
    }

    void Ordenes()
    {
        for (;;) {
            Orden o; float vol;
            { std::lock_guard<std::mutex> g(m_mx); vol = m_volN; m_r = m_rN; m_visible = m_visN; m_solo = m_soloN; m_latido = m_latN; if (m_ord.empty()) o.q = Orden::Sitio; else { o = m_ord.front(); m_ord.pop_front(); } }
            if (vol != m_vol) { m_vol = vol; m_alt.Volumen(vol); }
            switch (o.q) {
            case Orden::Sitio: return;
            case Orden::Abrir: AbrirArchivo(o.t); if (m_abierto && o.v > 0) Ir(o.v, false); break;
            case Orden::Cerrar: Cerrar(); break;
            case Orden::Fin: Cerrar(); m_fin = true; return;
            case Orden::Pausa: {
                const bool p = o.v != 0; bool acabado;
                if (!m_abierto) break;
                { std::lock_guard<std::mutex> g(m_mx); acabado = v.acabado; v.pausa = p; }
                if (!p && acabado) { m_pausa = false; Ir(0, false); break; }
                if (p != m_pausa) {
                    const double t = Hora();
                    m_pausa = p;
                    if (m_relojSon) m_alt.Suena(!p); else if (!m_primera) RelojPropio(t);
                }
                break;
            }
            case Orden::Ir: Ir(o.v, o.t == L"exacto"); break;
            case Orden::Velocidad: { const double t = Hora(); m_vel = o.v; { std::lock_guard<std::mutex> g(m_mx); v.vel = o.v; } if (m_abierto) Ir(t, true); break; }
            case Orden::Repetir: { m_rep = o.v != 0; std::lock_guard<std::mutex> g(m_mx); v.repetir = m_rep; break; }
            }
        }
    }
    bool m_fin = false, m_sinVenus = false; double m_antes = 0;     // m_antes: por donde iba antes de saltar

    // ---- sonido ----
    void LeerSonido()
    {
        DWORD fl = 0; LONGLONG ts = 0; Com<IMFSample> s; Com<IMFMediaBuffer> b; BYTE *p; DWORD n;
        const HRESULT hr = m_l->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &fl, &ts, &s);
        if (FAILED(hr) || (fl & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) { m_finA = true; return; }
        if (fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) TipoSonido();
        if (!s || FAILED(s->ConvertToContiguousBuffer(&b)) || FAILED(b->Lock(&p, nullptr, &n))) return;
        const float *f = (const float *)p; size_t k = n / 4 / m_canales, i = 0; double t = ts * 1e-7;
        std::vector<float> e;
        if (t < m_sigA - 0.001) i = std::min(k, (size_t)((m_sigA - t) * m_hzA));                 // de antes de donde se empieza
        else if (t > m_sigA + 0.04 && t < m_sigA + 30) e.assign(2 * (size_t)((t - m_sigA) * m_hzA), 0.f);    // un hueco: silencio
        for (; i < k; i++) {
            const float *q = f + i * m_canales; float l = q[0], r = m_canales > 1 ? q[1] : q[0];
            if (m_canales > 2) { l = 0.6f * l + 0.4f * q[2]; r = 0.6f * r + 0.4f * q[2]; }
            if (m_canales > 5) { l += 0.4f * q[4]; r += 0.4f * q[5]; }
            e.push_back(std::max(-1.f, std::min(1.f, l))); e.push_back(std::max(-1.f, std::min(1.f, r)));
        }
        b->Unlock();
        m_sigA += (double)(e.size() / 2) / m_hzA;
        m_est.Dar(e.data(), e.size() / 2); m_est.Sacar(m_son);
    }

    void Sonido()
    {
        if (!m_hayA || m_primera || m_pausa) return;
        if (!m_alt.Hay()) {
            // puede que se conecte un altavoz Bluetooth a mitad
            if (Ahora() > m_reintento) {
                m_reintento = Ahora() + 2;
                if (m_alt.Abrir(m_hzA)) { m_alt.Volumen(m_vol); { std::lock_guard<std::mutex> g(m_mx); v.sonido = true; v.errSonido = 0; } Ir(Hora(), true); }
            }
            for (int i = 0; i < 40 && !m_finA && m_sigA < Hora(); i++) LeerSonido();     // sin altavoz: tirarlo, que no se acumule
            m_son.clear();
            return;
        }
        for (int i = 0; i < 40 && !m_finA && m_son.size() / 2 < (size_t)m_hzA / 3; i++) LeerSonido();
        if (!m_alt.Dar(m_son)) {
            const double t = Hora();
            m_alt.Cerrar(); m_reintento = Ahora() + 1;
            { std::lock_guard<std::mutex> g(m_mx); v.sonido = false; v.errSonido = m_alt.error; }
            RelojPropio(t);
            return;
        }
        if (m_relojSon) { if (m_finA && m_son.empty() && m_alt.Pendiente() <= 0) RelojPropio(Hora()); }      // el sonido acaba antes que el video
        else if (!m_finA || m_alt.Pendiente() > 0) { if (m_empiezaSon) { m_empiezaSon = false; m_alt.Suena(true); m_relojSon = true; } }
    }
    bool m_empiezaSon = false;

    void Empezar(double t)              // la primera imagen ya esta puesta: a partir de aqui corre el tiempo
    {
        m_primera = false; m_desde = t; m_sigA = t; m_est.Poner(m_vel, m_hzA); m_son.clear(); m_alt.Vaciar();
        RelojPropio(t);
        m_empiezaSon = m_hayA;
        m_ultImg = Ahora();
    }

    // ---- video ----
    // Desde que instante se ensena tras un salto: lo pedido si el punto de entrada (kt) queda cerca; si no, el propio punto de entrada
    double Desde() const { return m_exacto || m_objetivo - m_kt <= 2.5 || (m_objetivo > m_antes && m_kt <= m_antes) ? m_objetivo - 0.001 : m_kt; }

    int m_paqs = 0; double m_tPaq = 0;
    bool LeerPaquete()                  // comprimido, tal cual
    {
        DWORD fl = 0; LONGLONG ts = 0; Com<IMFSample> s; Com<IMFMediaBuffer> b; BYTE *p; DWORD n;
        const HRESULT hr = m_l->ReadSample((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &fl, &ts, &s);
        if (FAILED(hr) || (fl & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) { m_finV = true; return false; }
        if (!s || FAILED(s->ConvertToContiguousBuffer(&b)) || FAILED(b->Lock(&p, nullptr, &n))) return false;
        if (m_kt < 0) m_kt = ts * 1e-7;
        VENUS_DATOS d = { (ULONG64)std::max(0LL, ts) / 10, 0, 0 };
        const size_t c = m_primerPaq ? m_cab.size() : 0;
        d.Tam = (ULONG)(c + n);
        m_paq.resize(sizeof(d) + d.Tam);
        memcpy(m_paq.data(), &d, sizeof(d)); if (c) memcpy(m_paq.data() + sizeof(d), m_cab.data(), c); memcpy(m_paq.data() + sizeof(d) + c, p, n);
        const bool raro = m_codec == VENUS_VP9 && m_primerPaq && !Vp9Vale(p, n);
        b->Unlock();
        if (raro) { VenusFalla(); return false; }
        if (m_primerPaq) { m_paqs = 0; m_tPaq = Ahora(); }
        m_primerPaq = false; m_hayPaq = true; m_paqs++;
        return true;
    }

    void VenusFalla()                   // que siga Windows desde donde iba
    {
        const double t = m_primera ? m_objetivo : Hora();
        m_v.Cerrar(); m_venusAbierta = false; m_sinVenus = true;
        const HRESULT hr = TipoVideo();
        if (FAILED(hr)) { Cerrar(); Error(m_codec == VENUS_HEVC ? L"Venus no puede con este HEVC (10 bits o demasiado grande)\ny Windows no trae descodificador" : L"El video no se puede descodificar"); return; }
        Ir(t, true);
    }

    // Da a Venus lo que quepa y mira si hay imagen.  Espera como mucho ms.
    bool MirarVenus(int ms, VENUS_AVISO *a)
    {
        DWORD e;
        if (!m_venusAbierta && !AbrirVenus()) { VenusFalla(); return false; }
        for (int i = 0; i < 8 && !m_finMandado; i++) {
            if (!m_hayPaq && !m_finV) LeerPaquete();
            if (!m_abierto || !m_conVenus) return false;
            if (m_hayPaq) { e = m_v.Datos(m_paq.data(), (ULONG)m_paq.size()); if (e == ERROR_BUSY) break; if (e) { VenusFalla(); return false; } m_hayPaq = false; }
            else if (m_finV) { VENUS_DATOS f = { 0, VENUS_FIN, 0 }; e = m_v.Datos(&f, sizeof(f)); if (e == ERROR_BUSY) break; if (e) { VenusFalla(); return false; } m_finMandado = true; }
            else break;
        }
        e = m_v.Esperar(ms, a);
        if (e || (a->Que == VENUS_NADA && m_primera && m_paqs >= 4 && Ahora() - m_tPaq > 5 && !a->Huecos)) { VenusFalla(); return false; }       // o no da ni una imagen
        return a->Que == VENUS_LISTA;
    }

    void LeerNv12()                     // descodificada por Windows
    {
        DWORD fl = 0; LONGLONG ts = 0; Com<IMFSample> s; Com<IMFMediaBuffer> b; BYTE *p; DWORD n; UINT32 an, al;
        const HRESULT hr = m_l->ReadSample((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &fl, &ts, &s);
        if (FAILED(hr) || (fl & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR))) { m_finV = true; return; }
        if (fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) { if (!Tamano(&an, &al)) { m_finV = true; return; } std::lock_guard<std::mutex> g(m_mx); if (an != v.an || al != v.al) { v.an = an; v.al = al; v.cambioTam++; } }
        if (!s) return;
        const double t = ts * 1e-7;
        if (m_kt < 0) m_kt = t;
        if (m_primera && t < Desde()) return;
        if (FAILED(s->ConvertToContiguousBuffer(&b)) || FAILED(b->Lock(&p, nullptr, &n))) return;
        an = v.an; al = v.al;
        const size_t paso = (an + 63) & ~63u, tam = paso * al * 3 / 2;
        if (n >= (size_t)m_paso * m_alMem + (size_t)m_paso * (al / 2 - 1) + an) {
            std::vector<uint8_t> *d;
            if (m_libres.empty()) d = new std::vector<uint8_t>; else { d = m_libres.back(); m_libres.pop_back(); }
            d->resize(tam + 64);
            uint8_t *q = Alineada(*d);
            for (UINT32 y = 0; y < al; y++) memcpy(q + paso * y, p + (size_t)m_paso * y, an);
            for (UINT32 y = 0; y < al / 2; y++) memcpy(q + paso * (al + y), p + (size_t)m_paso * (m_alMem + y), an);
            m_imgs.push_back({ t, d });
        }
        b->Unlock();
    }
    static uint8_t *Alineada(std::vector<uint8_t> &d) { return (uint8_t *)(((uintptr_t)d.data() + 63) & ~(uintptr_t)63); }

    // Ensena una imagen: la Indice de Venus o la de d
    void Ensenar(ULONG indice, std::vector<uint8_t> *d)
    {
        VIDEO_MOSTRAR m = {}; DWORD e = 0; const UINT32 an = v.an, al = v.al;
        const bool vivo = Ahora() - m_latido < 3;
        m.Version = T500VIDEO_VERSION; m.Flags = m_colorFl | (m_solo ? VID_SOLO : 0) | (cpuGira ? VID_CPU : 0) | (d ? 0 : VID_VENUS); m.Indice = indice;
        m.X = m_r.left; m.Y = m_r.top; m.An = m_r.right - m_r.left; m.Al = m_r.bottom - m_r.top;
        if (!m_visible || !vivo) {
            if (m_enCapa) { m_v.Quitar(); m_enCapa = false; }
            if (!d) m_v.Imagen(indice, 0, nullptr, 0);
            return;
        }
        if (m_capa && !sinCapa) {
            if (d) { m.Ancho = an; m.Alto = al; m.Paso = (an + 63) & ~63u; e = m_v.Mostrar(m, Alineada(*d), m.Paso * al * 3 / 2); }
            else e = m_v.Mostrar(m);
            if (!e) { m_enCapa = true; m_puesto = m; m_ultCapa = Ahora(); { std::lock_guard<std::mutex> g(m_mx); v.capa = true; } return; }
            m_capa = false; m_enCapa = false;
            std::lock_guard<std::mutex> g(m_mx); v.capa = false; v.errCapa = e;
        }
        std::vector<uint8_t> t; const ULONG paso = (an + 63) & ~63u;
        if (!d) { t.resize((size_t)paso * al * 3 / 2 + 64); if (m_v.Imagen(indice, paso, Alineada(t), paso * al * 3 / 2)) return; d = &t; }
        Dibujar(Alineada(*d), paso, an, al);
    }

    // Sin capa: a RGB y al tamano de la ventana, con la CPU
    void Dibujar(const uint8_t *p, ULONG paso, UINT32 an, UINT32 al)
    {
        const int w = std::max(1L, m_r.right - m_r.left), h = std::max(1L, m_r.bottom - m_r.top), q = m_colorFl >> 8 & 3; std::vector<uint32_t> s((size_t)w * h);
        const bool b6 = m_colorFl & VID_BT601; const int cr = b6 ? 409 : 459, cgb = b6 ? 100 : 55, cgr = b6 ? 208 : 136, cb = b6 ? 516 : 541; const uint8_t *uv = p + (size_t)paso * al;
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
            const UINT32 a = q & 1 ? (q == 1 ? y : h - 1 - y) * an / h : (q ? w - 1 - x : x) * an / w, b = q & 1 ? (q == 1 ? w - 1 - x : x) * al / w : (q ? h - 1 - y : y) * al / h;
            const int Y = 298 * (p[(size_t)paso * b + a] - 16) + 128; const uint8_t *c = uv + (size_t)paso * (b / 2) + (a & ~1u); const int U = c[0] - 128, V = c[1] - 128;
            auto T = [](int k) { k >>= 8; return (uint32_t)(k < 0 ? 0 : k > 255 ? 255 : k); };
            s[(size_t)w * y + x] = T(Y + cr * V) << 16 | T(Y - cgb * U - cgr * V) << 8 | T(Y + cb * U);
        }
        { std::lock_guard<std::mutex> g(m_mx); dib.swap(s); dibAn = w; dibAl = h; }
        PostMessageW(ventana, WM_APP, 0, 0);
    }

    // La misma imagen en otro sitio, y senales de vida mientras no hay imagenes nuevas
    void Mantener()
    {
        if (!m_enCapa) return;
        if (!m_visible || Ahora() - m_latido > 3) { m_v.Quitar(); m_enCapa = false; return; }
        VIDEO_MOSTRAR m = m_puesto;
        m.X = m_r.left; m.Y = m_r.top; m.An = m_r.right - m_r.left; m.Al = m_r.bottom - m_r.top; m.Flags = (m.Flags & ~VID_SOLO) | (m_solo ? VID_SOLO : 0);
        if (memcmp(&m, &m_puesto, sizeof(m)) || Ahora() - m_ultCapa > 0.5) { if (!m_v.Sitio(m)) m_puesto = m; m_ultCapa = Ahora(); }
    }
    double m_ultImg = 0;

    void Contar(bool vista, double tarde)
    {
        const double t = Ahora(); (void)tarde;
        std::lock_guard<std::mutex> g(m_mx);
        if (vista) { v.vistas++; if (!m_primera) v.hueco = std::max(v.hueco, t - m_ultImg); m_ultImg = t; } else v.perdidas++;
    }

    void Bucle()
    {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED); MFStartup(MF_VERSION);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
        while (!m_fin) {
            Ordenes();
            if (m_fin) break;
            if (!m_abierto) { WaitForSingleObject(m_hay, 200); continue; }
            Mantener();
            { const double h = Hora(); std::lock_guard<std::mutex> g(m_mx); v.pos = v.dur > 0 ? std::min(h, v.dur) : h; }
            if (m_pausa && !m_primera) { WaitForSingleObject(m_hay, 50); continue; }
            Sonido();
            bool hay = false; double ts = 0; ULONG ind = 0; bool acabado = false;
            if (m_conVenus) {
                VENUS_AVISO a = {};
                hay = MirarVenus(m_primera ? 20 : 2, &a);
                if (!m_abierto || !m_conVenus) continue;
                if (hay) { ts = a.Ts * 1e-6; ind = a.Indice; }
                acabado = a.Que == VENUS_ACABADO;
            } else {
                if (!m_finV && m_imgs.size() < 4) LeerNv12();
                hay = !m_imgs.empty();
                if (hay) ts = m_imgs.front().t;
                acabado = m_finV && !hay;
            }
            if (hay) {
                std::vector<uint8_t> *d = m_conVenus ? nullptr : m_imgs.front().d;
                bool quitar = false; const double falta = m_primera ? 0 : (ts - Hora()) / m_vel;
                if (m_primera && ts < Desde()) quitar = true;                           // de camino al punto pedido
                else if (falta > 0.010) { WaitForSingleObject(m_hay, (DWORD)std::min(5.0, (falta - 0.009) * 1000)); continue; }
                else if (falta < -0.070 && m_seguidas < 4) { quitar = true; m_seguidas++; Contar(false, -falta); }     // llega tarde
                if (quitar) { if (!d) m_v.Imagen(ind, 0, nullptr, 0); }
                else { Ensenar(ind, d); m_seguidas = 0; Contar(true, -falta); if (m_primera) { Empezar(ts); if (m_pausa) m_empiezaSon = m_hayA; } }
                if (d) { m_libres.push_back(d); m_imgs.pop_front(); }
            } else if (acabado && (m_primera || !m_relojSon || Hora() >= v.dur - 0.05 || (m_finA && m_son.empty() && m_alt.Pendiente() <= 0))) {
                if (m_rep && v.vistas) { Ir(0, false); continue; }
                if (m_primera) Empezar(m_objetivo);
                m_alt.Suena(false); RelojPropio(v.dur); m_pausa = true;
                std::lock_guard<std::mutex> g(m_mx); v.acabado = v.pausa = true; v.pos = v.dur;
            } else if (!m_conVenus || acabado) WaitForSingleObject(m_hay, 2);
        }
        MFShutdown(); CoUninitialize();
    }
    int m_seguidas = 0;
};
