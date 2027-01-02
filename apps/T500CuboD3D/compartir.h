// Dos programas con la misma imagen en la GPU: uno la crea y pinta la mitad, el otro la abre, la comprueba y pinta la otra mitad.
static const float RojoN[4] = { 1, .5f, 0, 1 }, AzulN[4] = { 0, .25f, 1, 1 };
static const unsigned ROJO = 0xFFFF8000, AZUL = 0xFF0040FF;        // en BGRA
static bool Casi(unsigned a, unsigned b) { for (int i = 0; i < 32; i += 8) if (abs((int)(a >> i & 255) - (int)(b >> i & 255)) > 1) return false; return true; }
static HRESULT Leer(ID3D11Device *d, ID3D11DeviceContext *c, ID3D11Texture2D *t, unsigned *px)       // 4 puntos
{
    D3D11_TEXTURE2D_DESC e; t->GetDesc(&e); e.Usage = D3D11_USAGE_STAGING; e.BindFlags = e.MiscFlags = 0; e.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *s; HRESULT h = d->CreateTexture2D(&e, nullptr, &s); if (FAILED(h)) return h;
    c->CopyResource(s, t); D3D11_MAPPED_SUBRESOURCE m; h = c->Map(s, 0, D3D11_MAP_READ, 0, &m);
    if (SUCCEEDED(h)) { const UINT x[4] = { 3, e.Width - 4, 5, e.Width - 6 }, y[4] = { 2, 3, e.Height - 3, e.Height - 4 }; for (int i = 0; i < 4; i++) px[i] = *(unsigned *)((char *)m.pData + y[i] * m.RowPitch + x[i] * 4); c->Unmap(s, 0); }
    s->Release(); return h;
}
// pinta la mitad de un color, con un triangulo grande y recorte, para que pase por la GPU de verdad
static HRESULT Mitad(ID3D11Device *d, ID3D11DeviceContext *c, ID3D11Texture2D *t, bool derecha, const float *col)
{
    static const char S[] = "cbuffer C : register(b0) { float4 k; }; float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); } float4 ps() : SV_Target { return k; }";
    ID3DBlob *v, *p, *er = nullptr; ID3D11VertexShader *vs; ID3D11PixelShader *ps; ID3D11Buffer *b; ID3D11RasterizerState *rs; ID3D11RenderTargetView *rt; HRESULT h; D3D11_TEXTURE2D_DESC e; t->GetDesc(&e);
#define SI(x) if (FAILED(h = (x))) { Apunta("  falla %s (%08lX)", #x, (unsigned long)h); return h; }
    SI(D3DCompile(S, sizeof(S) - 1, nullptr, nullptr, nullptr, "vs", PERFIL("vs_4_0"), 0, 0, &v, &er)); SI(D3DCompile(S, sizeof(S) - 1, nullptr, nullptr, nullptr, "ps", PERFIL("ps_4_0"), 0, 0, &p, &er));
    SI(d->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, &vs)); SI(d->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, &ps));
    const D3D11_BUFFER_DESC bu = { 16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER }; const D3D11_SUBRESOURCE_DATA da = { col }; SI(d->CreateBuffer(&bu, &da, &b));
    D3D11_RASTERIZER_DESC ra = {}; ra.FillMode = D3D11_FILL_SOLID; ra.CullMode = D3D11_CULL_NONE; ra.ScissorEnable = TRUE; ra.DepthClipEnable = TRUE; SI(d->CreateRasterizerState(&ra, &rs)); SI(d->CreateRenderTargetView(t, nullptr, &rt));
    const D3D11_VIEWPORT vp = { 0, 0, (float)e.Width, (float)e.Height, 0, 1 }; const D3D11_RECT r = { derecha ? (LONG)e.Width / 2 : 0, 0, derecha ? (LONG)e.Width : (LONG)e.Width / 2, (LONG)e.Height };
    c->OMSetRenderTargets(1, &rt, nullptr); c->RSSetViewports(1, &vp); c->RSSetScissorRects(1, &r); c->RSSetState(rs); c->IASetInputLayout(nullptr); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(vs, nullptr, 0); c->PSSetShader(ps, nullptr, 0); c->PSSetConstantBuffers(0, 1, &b);
    c->Draw(3, 0); c->ClearState(); c->Flush();
    v->Release(); p->Release(); vs->Release(); ps->Release(); b->Release(); rs->Release(); rt->Release();
    return S_OK;
}
static int Abre(unsigned long long asa, bool llave)       // el segundo programa
{
    ID3D11Device *d; ID3D11DeviceContext *c; ID3D11Texture2D *t; IDXGIKeyedMutex *k = nullptr; HRESULT h; unsigned px[4] = {};
    if (CreaTarjeta(&d, &c, false)) return 10;
    if (FAILED(h = d->OpenSharedResource((HANDLE)(uintptr_t)asa, __uuidof(ID3D11Texture2D), (void **)&t))) { Mal("el otro programa: abrir la imagen", h); return 11; }
    if (llave && (FAILED(h = t->QueryInterface(__uuidof(IDXGIKeyedMutex), (void **)&k)) || (h = k->AcquireSync(1, 5000)) != S_OK)) { Mal("el otro programa: coger la llave", h); return 12; }
    if (FAILED(h = Leer(d, c, t, px))) { Mal("el otro programa: leer", h); return 13; }
    const bool bien = Casi(px[0], ROJO) && Casi(px[2], ROJO);
    Apunta("  el otro programa ve %08X %08X: %s", px[0], px[2], bien ? "bien" : "MAL");
    if (FAILED(Mitad(d, c, t, true, AzulN))) return 14;
    if (k) k->ReleaseSync(2); else { D3D11_QUERY_DESC q = { D3D11_QUERY_EVENT }; ID3D11Query *y; if (SUCCEEDED(d->CreateQuery(&q, &y))) { c->End(y); BOOL v; while (c->GetData(y, &v, sizeof(v), 0) == S_FALSE) Sleep(1); } }
    return bien ? 0 : 15;
}
static int UnaVez(ID3D11Device *d, ID3D11DeviceContext *c, UINT an, UINT al, bool llave)
{
    ID3D11Texture2D *t; IDXGIResource *r; IDXGIKeyedMutex *k = nullptr; HANDLE asa = nullptr; HRESULT h; unsigned px[4] = {}; DWORD sal = 99;
    const D3D11_TEXTURE2D_DESC e = { an, al, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, (UINT)(llave ? D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX : D3D11_RESOURCE_MISC_SHARED) };
    Apunta("compartir %ux%u%s", an, al, llave ? " con llave" : "");
    if (FAILED(h = d->CreateTexture2D(&e, nullptr, &t))) return Mal("crear la imagen compartida", h);
    if (FAILED(h = t->QueryInterface(__uuidof(IDXGIResource), (void **)&r)) || FAILED(h = r->GetSharedHandle(&asa))) return Mal("GetSharedHandle", h);
    if (llave && (FAILED(h = t->QueryInterface(__uuidof(IDXGIKeyedMutex), (void **)&k)) || (h = k->AcquireSync(0, 1000)) != S_OK)) return Mal("coger la llave", h);
    if (FAILED(h = Mitad(d, c, t, false, RojoN))) return 1;
    if (k) k->ReleaseSync(1);
    char yo[MAX_PATH], l[3 * MAX_PATH]; GetModuleFileNameA(nullptr, yo, MAX_PATH); snprintf(l, sizeof(l), "\"%s\" /abre %llX%s%s%s%s", yo, (unsigned long long)(uintptr_t)asa, llave ? " /llave" : "", g_Sal[0] ? " /prueba \"" : "", g_Sal, g_Sal[0] ? "\"" : "");
    STARTUPINFOA si = { sizeof(si) }; PROCESS_INFORMATION pi; if (!CreateProcessA(nullptr, l, nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) return Mal("abrir el otro programa", GetLastError());
    if (WaitForSingleObject(pi.hProcess, 30000) != WAIT_OBJECT_0) { TerminateProcess(pi.hProcess, 98); WaitForSingleObject(pi.hProcess, 3000); }
    GetExitCodeProcess(pi.hProcess, &sal);
    if (k && (h = k->AcquireSync(2, 1000)) != S_OK) return Mal("recuperar la llave", h);
    if (FAILED(h = Leer(d, c, t, px))) return Mal("leer lo del otro", h);
    if (k) { k->ReleaseSync(0); k->Release(); }
    const bool bien = !sal && Casi(px[0], ROJO) && Casi(px[1], AZUL) && Casi(px[2], ROJO) && Casi(px[3], AZUL);
    Apunta("  de vuelta %08X %08X %08X %08X, salida %lu: %s", px[0], px[1], px[2], px[3], (unsigned long)sal, bien ? "BIEN" : "MAL");
    r->Release(); t->Release();
    return bien ? 0 : 1;
}
static int Compartir(ID3D11Device *d, ID3D11DeviceContext *c)
{
    int mal = 0;
    mal += UnaVez(d, c, 256, 256, false); mal += UnaVez(d, c, 1283, 717, false); mal += UnaVez(d, c, 2000, 1200, true);
    Apunta("COMPARTIR ENTRE PROGRAMAS: %d mal de 3", mal);
    return mal;
}
