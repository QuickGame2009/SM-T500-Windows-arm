// probar-video.exe - descodifica un video dos veces, con Venus y con el descodificador de Microsoft, y compara velocidad y CPU.
//   probar-video video.mp4 [suma]     suma: CRC32 de todas las imagenes en NV12 segun ffmpeg, para comprobar que son identicas
// Lo que sale en pantalla se guarda tambien en resultado.txt
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mferror.h>
#include <mfreadwrite.h>
#include <mftransform.h>
#include <cstdio>
#include <cstdarg>
#include <cstdint>

static const GUID CLSID_T500Venus = { 0x7B0D7A52, 0x5500, 0x4E1B, { 0x9A, 0x3E, 0x54, 0x35, 0x30, 0x56, 0x45, 0x4E } };
static FILE *g_Res;
static uint32_t g_T[8][256];

static void Di(const char *f, ...)
{
    va_list a;
    va_start(a, f); vprintf(f, a); va_end(a);
    if (g_Res) { va_start(a, f); vfprintf(g_Res, f, a); va_end(a); fflush(g_Res); }
}

static uint32_t Crc(uint32_t c, const uint8_t *p, size_t n)
{
    for (; n >= 8; n -= 8, p += 8) {
        uint32_t a, b; memcpy(&a, p, 4); memcpy(&b, p + 4, 4); a ^= c;
        c = g_T[7][a & 255] ^ g_T[6][a >> 8 & 255] ^ g_T[5][a >> 16 & 255] ^ g_T[4][a >> 24] ^ g_T[3][b & 255] ^ g_T[2][b >> 8 & 255] ^ g_T[1][b >> 16 & 255] ^ g_T[0][b >> 24];
    }
    while (n--) c = g_T[0][(c ^ *p++) & 255] ^ c >> 8;
    return c;
}

static double Cpu()
{
    FILETIME a, b, k, u; ULARGE_INTEGER x, y;
    GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
    x.LowPart = k.dwLowDateTime; x.HighPart = k.dwHighDateTime; y.LowPart = u.dwLowDateTime; y.HighPart = u.dwHighDateTime;
    return (x.QuadPart + y.QuadPart) / 1e7;
}

static HRESULT Pasada(const wchar_t *video, bool venus, bool sumar, uint32_t espera, bool hayEspera)
{
    IMFSourceReader *r = nullptr; IMFSourceReaderEx *rx = nullptr; IMFMediaType *t = nullptr;
    HRESULT hr; UINT32 w = 0, h = 0, vis = 0, crc = ~0u, n = 0; const char *quien = "desconocido"; LARGE_INTEGER f, t0, t1; double c0;
    const DWORD V = (DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM;
    SetEnvironmentVariableW(L"T500VENUS_NO", venus ? nullptr : L"1");       // lo mira T500VenusMft.dll
    hr = MFCreateSourceReaderFromURL(video, nullptr, &r);
    if (FAILED(hr)) { Di("No puedo abrir el video (%08lX)\n", (unsigned long)hr); return hr; }
    r->SetStreamSelection((DWORD)MF_SOURCE_READER_ALL_STREAMS, FALSE); r->SetStreamSelection(V, TRUE);
    MFCreateMediaType(&t); t->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); t->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    hr = r->SetCurrentMediaType(V, nullptr, t); t->Release(); t = nullptr;
    if (FAILED(hr)) { Di("Ningun descodificador lo acepta (%08lX)\n", (unsigned long)hr); r->Release(); return hr; }
    if (SUCCEEDED(r->QueryInterface(__uuidof(IMFSourceReaderEx), (void **)&rx))) {
        IMFTransform *m = nullptr; GUID cat; IUnknown *u = nullptr;
        for (DWORD i = 0; SUCCEEDED(rx->GetTransformForStream(V, i, &cat, &m)); i++) {
            if (cat == MFT_CATEGORY_VIDEO_DECODER) {
                quien = "Microsoft (CPU)";
                if (SUCCEEDED(m->QueryInterface(CLSID_T500Venus, (void **)&u))) { quien = "VENUS"; u->Release(); u = nullptr; }
            }
            m->Release(); m = nullptr;
        }
        rx->Release();
    }
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0); c0 = Cpu();
    for (;;) {
        DWORD fl = 0; LONGLONG ts; IMFSample *s = nullptr;
        hr = r->ReadSample(V, 0, nullptr, &fl, &ts, &s);
        if (FAILED(hr)) { Di("Error a las %u imagenes: %08lX\n", n, (unsigned long)hr); break; }
        if (!w || (fl & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED)) { r->GetCurrentMediaType(V, &t); MFGetAttributeSize(t, MF_MT_FRAME_SIZE, &w, &h); vis = h; MFVideoArea ar; if (SUCCEEDED(t->GetBlob(MF_MT_MINIMUM_DISPLAY_APERTURE, (UINT8 *)&ar, sizeof(ar), nullptr)) && (UINT32)ar.Area.cy <= h) vis = ar.Area.cy; t->Release(); t = nullptr; }
        if (s) {
            n++;
            if (sumar) {
                IMFMediaBuffer *b; BYTE *p; DWORD tam;
                if (SUCCEEDED(s->ConvertToContiguousBuffer(&b))) { if (SUCCEEDED(b->Lock(&p, nullptr, &tam))) { if ((size_t)w * h * 3 / 2 <= tam) { crc = Crc(crc, p, (size_t)w * vis); crc = Crc(crc, p + (size_t)w * h, (size_t)w * vis / 2); } b->Unlock(); } b->Release(); }
            }
            s->Release();
        }
        if (fl & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) break;
    }
    QueryPerformanceCounter(&t1);
    double seg = (double)(t1.QuadPart - t0.QuadPart) / f.QuadPart, cpu = Cpu() - c0;
    if (sumar) Di("  Comprobar: %s, %u imagenes, suma %08X%s\n", quien, n, ~crc, !hayEspera ? "" : ~crc == espera ? "  IDENTICAS A LAS DE FFMPEG" : "  DISTINTAS DE LAS DE FFMPEG");
    else Di("  %s: %ux%u, %u imagenes en %.2f s = %.1f por segundo; CPU: %.2f s (%.0f %% de un nucleo a 30 por segundo)\n", quien, w, h, n, seg, n / seg, cpu, n ? cpu / n * 30 * 100 : 0);
    r->Release();
    return hr;
}

int wmain(int c, wchar_t **v)
{
    IMFActivate **l = nullptr; UINT32 n = 0; MFT_REGISTER_TYPE_INFO e = { MFMediaType_Video, MFVideoFormat_H264 };
    if (c < 2) { puts("probar-video video.mp4 [suma]"); return 1; }
    for (uint32_t i = 0; i < 256; i++) { uint32_t x = i; for (int k = 0; k < 8; k++) x = x >> 1 ^ (0xEDB88320 & (0 - (x & 1))); g_T[0][i] = x; }
    for (int k = 1; k < 8; k++) for (int i = 0; i < 256; i++) g_T[k][i] = g_T[k - 1][i] >> 8 ^ g_T[0][g_T[k - 1][i] & 255];
    g_Res = _wfopen(L"resultado.txt", L"w");
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    MFStartup(MF_VERSION);
    { wchar_t d[MAX_PATH] = L"?"; DWORD z = sizeof(d);
      RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Classes\\CLSID\\{62CE7E72-4C71-4D20-B15D-452831A87D9D}\\InprocServer32", nullptr, RRF_RT_ANY, nullptr, d, &z);
      Di("El descodificador de H.264 de Windows es: %ls\n", d); }
    Di("Descodificadores, por orden:\n");
    if (SUCCEEDED(MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER, MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_ASYNCMFT | MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER, &e, nullptr, &l, &n))) {
        for (UINT32 i = 0; i < n; i++) { wchar_t *s = nullptr; UINT32 q; if (SUCCEEDED(l[i]->GetAllocatedString(MFT_FRIENDLY_NAME_Attribute, &s, &q))) { Di("  %u. %ls\n", i + 1, s); CoTaskMemFree(s); } l[i]->Release(); }
        CoTaskMemFree(l);
    }
    Di("Velocidad:\n");
    HRESULT hr = Pasada(v[1], true, false, 0, false);
    Pasada(v[1], true, true, c > 2 ? wcstoul(v[2], nullptr, 16) : 0, c > 2);
    Pasada(v[1], false, false, 0, false);
    MFShutdown();
    if (g_Res) fclose(g_Res);
    return FAILED(hr);
}
