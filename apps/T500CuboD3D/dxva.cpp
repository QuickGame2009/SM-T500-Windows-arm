// T500Dxva - descodifica un video como lo hacen los navegadores (ID3D11VideoDecoder, con FFmpeg) y compara cada imagen con la de la CPU.
// T500Dxva video [/adreno] [/n 100] [/sin]       sin /adreno usa libgallium_d3d10.dll; /sin, sin comparar: solo cuanto tarda
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
#include <libavutil/pixdesc.h>
}
extern "C" void ff_aom_uninit_film_grain_params(void *) {}      // solo lo usa HEVC, que aqui no esta
static double Hora() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / f.QuadPart; }
static AVPixelFormat Elige(AVCodecContext *, const AVPixelFormat *p) { for (; *p != AV_PIX_FMT_NONE; p++) if (*p == AV_PIX_FMT_D3D11) return *p; puts("FFmpeg no quiere usar la tarjeta"); return AV_PIX_FMT_NONE; }
static int Mal(const char *q, HRESULT h) { printf("MAL %s: %08lX\n", q, (unsigned long)h); return 1; }

int main(int n, char **a)
{
    const char *video = n > 1 ? a[1] : ""; bool adreno = false, sin = false; int cuantas = 100; HRESULT h;
    for (int i = 2; i < n; i++) { if (!strcmp(a[i], "/adreno")) adreno = true; else if (!strcmp(a[i], "/sin")) sin = true; else if (!strcmp(a[i], "/n") && i + 1 < n) cuantas = atoi(a[++i]); }
    setvbuf(stdout, nullptr, _IONBF, 0); av_log_set_level(AV_LOG_VERBOSE);
    ID3D11Device *d; ID3D11DeviceContext *c; D3D_FEATURE_LEVEL sale; const D3D_FEATURE_LEVEL f[] = { D3D_FEATURE_LEVEL_11_0 }; HMODULE m = adreno ? nullptr : LoadLibraryA("libgallium_d3d10.dll");
    h = D3D11CreateDevice(nullptr, adreno ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_SOFTWARE, m, D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT, f, 1, D3D11_SDK_VERSION, &d, &sale, &c); if (FAILED(h)) return Mal("crear el dispositivo", h);
    ID3D11VideoDevice *vd; h = d->QueryInterface(__uuidof(ID3D11VideoDevice), (void **)&vd); if (FAILED(h)) return Mal("ID3D11VideoDevice", h);
    printf("nivel %X, %u codecs\n", (unsigned)sale, vd->GetVideoDecoderProfileCount());
    AVFormatContext *fc = nullptr; if (avformat_open_input(&fc, video, nullptr, nullptr) < 0 || avformat_find_stream_info(fc, nullptr) < 0) return Mal(video, 0);
    const AVCodec *co; const int s = av_find_best_stream(fc, AVMEDIA_TYPE_VIDEO, -1, -1, &co, 0); if (s < 0) return Mal("video", 0);
    AVBufferRef *hw = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA); ((AVD3D11VADeviceContext *)((AVHWDeviceContext *)hw->data)->hwctx)->device = d; d->AddRef(); if (av_hwdevice_ctx_init(hw) < 0) return Mal("FFmpeg", 0);
    AVCodecContext *cc[2]; for (int i = 0; i < 2; i++) { cc[i] = avcodec_alloc_context3(co); avcodec_parameters_to_context(cc[i], fc->streams[s]->codecpar); if (!i) { cc[i]->hw_device_ctx = av_buffer_ref(hw); cc[i]->get_format = Elige; cc[i]->thread_count = 1; cc[i]->extra_hw_frames = 4; } if (avcodec_open2(cc[i], co, nullptr) < 0) return Mal("abrir el codec", 0); }
    AVPacket *p = av_packet_alloc(); std::deque<AVFrame *> q[2]; int hechas = 0, malas = 0, peor = 0; double suma = 0, t0 = Hora(), leer = 0; ID3D11Texture2D *le = nullptr; bool fin = false;
    while (hechas < cuantas && !fin) {
        const int r = av_read_frame(fc, p); fin = r < 0; if (!fin && p->stream_index != s) { av_packet_unref(p); continue; }
        for (int i = 0; i < (sin ? 1 : 2); i++) { if (avcodec_send_packet(cc[i], fin ? nullptr : p) < 0) { printf("MAL: no acepta los datos (%d)\n", i); if (!i) return 1; } for (;;) { AVFrame *fr = av_frame_alloc(); if (avcodec_receive_frame(cc[i], fr) < 0) { av_frame_free(&fr); break; } q[i].push_back(fr); } }
        av_packet_unref(p);
        while (!q[0].empty() && (sin || !q[1].empty()) && hechas < cuantas) {
            AVFrame *g = q[0].front(), *b = sin ? nullptr : q[1].front(); q[0].pop_front(); if (!sin) q[1].pop_front();
            if (g->format != AV_PIX_FMT_D3D11) { puts("MAL: la ha descodificado la CPU"); return 1; }
            ID3D11Texture2D *t = (ID3D11Texture2D *)g->data[0]; const double t1 = Hora();
            if (!le) { D3D11_TEXTURE2D_DESC de; t->GetDesc(&de); printf("textura %ux%u x%u\n", de.Width, de.Height, de.ArraySize); de.ArraySize = 1; de.Usage = D3D11_USAGE_STAGING; de.BindFlags = de.MiscFlags = 0; de.CPUAccessFlags = D3D11_CPU_ACCESS_READ; h = d->CreateTexture2D(&de, nullptr, &le); if (FAILED(h)) return Mal("textura para leer", h); }
            c->CopySubresourceRegion(le, 0, 0, 0, 0, t, (UINT)(intptr_t)g->data[1], nullptr); D3D11_MAPPED_SUBRESOURCE mp; h = c->Map(le, 0, D3D11_MAP_READ, 0, &mp); if (FAILED(h)) return Mal("leer", h);
            leer += Hora() - t1; D3D11_TEXTURE2D_DESC de; le->GetDesc(&de);
            if (sin) { if (hechas < 12) printf("imagen %d: %u\n", hechas, *(unsigned char *)mp.pData); }
            else {
                int mx = 0; double e = 0; const unsigned char *Y = (unsigned char *)mp.pData, *C = Y + (size_t)mp.RowPitch * de.Height;
                for (int y = 0; y < b->height; y++) for (int x = 0; x < b->width; x++) { const int z = abs(Y[y * mp.RowPitch + x] - b->data[0][y * b->linesize[0] + x]); mx = z > mx ? z : mx; e += z * z; }
                for (int y = 0; y < b->height / 2; y++) for (int x = 0; x < b->width / 2; x++) { const int z = abs(C[y * mp.RowPitch + x * 2] - b->data[1][y * b->linesize[1] + x]), w = abs(C[y * mp.RowPitch + x * 2 + 1] - b->data[2][y * b->linesize[2] + x]); mx = z > mx ? z : mx; mx = w > mx ? w : mx; e += z * z + w * w; }
                e /= b->width * b->height * 1.5; if (mx) { if (malas++ < 8) printf("imagen %d DISTINTA: hasta %d, error medio %.3f\n", hechas, mx, e); } peor = mx > peor ? mx : peor; suma += e;
            }
            c->Unmap(le, 0); hechas++; av_frame_free(&g); av_frame_free(&b);
        }
    }
    const double t = Hora() - t0;
    printf("%s: %d imagenes, %d distintas (como mucho %d), %.1f por segundo, leer %.1f ms\n", !sin && malas ? "MAL" : hechas ? "BIEN" : "MAL", hechas, malas, peor, hechas / t, hechas ? leer * 1000 / hechas : 0.);
    avcodec_free_context(&cc[0]); return malas || !hechas;
}
