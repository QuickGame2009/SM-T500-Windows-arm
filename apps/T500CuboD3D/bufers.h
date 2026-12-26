// /bufers: lo que hacen los juegos con los vertices (crear, llenar, dibujar y tirar bufers grandes).  Para ver si la memoria vuelve
#pragma once
#include <vector>
static int Bufers(ID3D11Device *d, ID3D11DeviceContext *c)
{
    static const char *N[] = { "crear con datos", "crear y subir", "uno que se renueva", "crear, abrir y tirar", "pasar por otro", "subir a trozos", "varios por imagen", "sin vaciar nunca" };
    static const char hl[] = "cbuffer c:register(b0){float4 k[4];} float4 v(float3 p:POSITION,float2 u:TEXCOORD):SV_Position{return float4(p.xy*k[0].x+u,0,1);} float4 p():SV_Target{return k[1];}";
    const UINT V = 84000 * 20, I = 126000 * 2; std::vector<char> dv(V), di(I); ID3DBlob *b, *e; ID3D11VertexShader *vs; ID3D11PixelShader *ps; ID3D11InputLayout *il; ID3D11Texture2D *t; ID3D11RenderTargetView *rv; ID3D11Buffer *cb; int mal = 0; HRESULT h;
    h = D3DCompile(hl, sizeof(hl) - 1, nullptr, nullptr, nullptr, "v", "vs_4_0", 0, 0, &b, &e); if (FAILED(h)) return Mal("vs", h);
    const D3D11_INPUT_ELEMENT_DESC el[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 }, { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    d->CreateVertexShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &vs); d->CreateInputLayout(el, 2, b->GetBufferPointer(), b->GetBufferSize(), &il);
    h = D3DCompile(hl, sizeof(hl) - 1, nullptr, nullptr, nullptr, "p", "ps_4_0", 0, 0, &b, &e); if (FAILED(h)) return Mal("ps", h); d->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, &ps);
    D3D11_TEXTURE2D_DESC q = {}; q.Width = 1000; q.Height = 600; q.MipLevels = q.ArraySize = q.SampleDesc.Count = 1; q.Format = DXGI_FORMAT_R8G8B8A8_UNORM; q.BindFlags = D3D11_BIND_RENDER_TARGET; d->CreateTexture2D(&q, nullptr, &t); d->CreateRenderTargetView(t, nullptr, &rv);
    D3D11_BUFFER_DESC k = { 64, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 }; d->CreateBuffer(&k, nullptr, &cb);
    const D3D11_VIEWPORT vp = { 0, 0, 1000, 600, 0, 1 }; c->RSSetViewports(1, &vp); c->IASetInputLayout(il); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST); c->VSSetShader(vs, nullptr, 0); c->PSSetShader(ps, nullptr, 0); c->VSSetConstantBuffers(0, 1, &cb); c->PSSetConstantBuffers(0, 1, &cb);
    for (int f = 0; f < (int)(sizeof(N) / sizeof(*N)); f++) {
        fprintf(stderr, "== %s\n", N[f]); fflush(stderr); ID3D11Buffer *fijo = nullptr, *paso = nullptr; D3D11_MAPPED_SUBRESOURCE m; int fallos = 0;
        D3D11_BUFFER_DESC z = { V, D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 }; if (f == 2) d->CreateBuffer(&z, nullptr, &fijo);
        z.Usage = D3D11_USAGE_STAGING; z.BindFlags = 0; if (f == 4) d->CreateBuffer(&z, nullptr, &paso);
        for (int n = 0; n < 200; n++) {
            const float neg[4] = {}; c->OMSetRenderTargets(1, &rv, nullptr); c->ClearRenderTargetView(rv, neg);
            for (int r = 0; r < (f == 6 ? 6 : 1); r++) {
                if (SUCCEEDED(c->Map(cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memset(m.pData, 0, 64); c->Unmap(cb, 0); }
                ID3D11Buffer *v = fijo, *i = nullptr; D3D11_BUFFER_DESC bv = { V, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 }, bi = { I, D3D11_USAGE_DEFAULT, D3D11_BIND_INDEX_BUFFER, 0, 0, 0 }; D3D11_SUBRESOURCE_DATA sv = { dv.data(), 0, 0 }, si = { di.data(), 0, 0 };
                if (f == 3) { bv.Usage = D3D11_USAGE_DYNAMIC; bv.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE; }
                if (!v && FAILED(d->CreateBuffer(&bv, f == 0 || f >= 6 ? &sv : nullptr, &v))) { fallos++; continue; }
                if (FAILED(d->CreateBuffer(&bi, &si, &i))) fallos++;
                if (f == 1) c->UpdateSubresource(v, 0, nullptr, dv.data(), 0, 0);
                if (f == 2 || f == 3) { if (SUCCEEDED(c->Map(v, 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { memcpy(m.pData, dv.data(), V); c->Unmap(v, 0); } else fallos++; }
                if (f == 4) { if (SUCCEEDED(c->Map(paso, 0, D3D11_MAP_WRITE, 0, &m))) { memcpy(m.pData, dv.data(), V); c->Unmap(paso, 0); } else fallos++; c->CopyResource(v, paso); }
                const UINT s = 20, o = 0; c->IASetVertexBuffers(0, 1, &v, &s, &o); c->IASetIndexBuffer(i, DXGI_FORMAT_R16_UINT, 0); c->DrawIndexed(300, 0, 0);
                if (f == 5) for (UINT x = 0; x < 4; x++) { D3D11_BOX w = { x * V / 4, 0, 0, (x + 1) * V / 4, 1, 1 }; c->UpdateSubresource(v, 0, &w, dv.data(), 0, 0); c->DrawIndexed(300, 0, 0); }
                if (v != fijo) v->Release(); if (i) i->Release();
            }
            if (f != 7) c->Flush();
        }
        if (fijo) fijo->Release(); if (paso) paso->Release(); if (fallos) mal++; Apunta("  %-24s %d fallos", N[f], fallos);
    }
    // presentando en una ventana, sin Flush: los juegos no lo llaman
    for (int modo = 0; modo < 4; modo++) {
        static const char *M[] = { "presentar copiando", "presentar cambiando", "presentar, y ademas Flush", "presentar y cambiar la salida" }; fprintf(stderr, "== %s\n", M[modo]); fflush(stderr);
        IDXGIDevice *dx; IDXGIAdapter *aa; IDXGIFactory2 *fa; IDXGISwapChain1 *sc = nullptr; d->QueryInterface(__uuidof(IDXGIDevice), (void **)&dx); dx->GetAdapter(&aa); aa->GetParent(__uuidof(IDXGIFactory2), (void **)&fa); MSG g;
        WNDCLASSA wc = {}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "T500Bufers"; wc.hInstance = GetModuleHandleA(nullptr); RegisterClassA(&wc); HWND w = CreateWindowA("T500Bufers", "bufers", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 700, 500, nullptr, nullptr, wc.hInstance, nullptr);
        DXGI_SWAP_CHAIN_DESC1 sd = {}; sd.Width = 640; sd.Height = 400; sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM; sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = modo == 1 ? 2 : 1; sd.SwapEffect = modo == 1 ? DXGI_SWAP_EFFECT_FLIP_DISCARD : DXGI_SWAP_EFFECT_DISCARD;
        h = fa->CreateSwapChainForHwnd(d, w, &sd, nullptr, nullptr, &sc); if (FAILED(h)) { Apunta("  %s: sin ventana %08lX", M[modo], (unsigned long)h); DestroyWindow(w); continue; }
        for (int n = 0; n < 300; n++) {
            while (PeekMessageA(&g, nullptr, 0, 0, PM_REMOVE)) DispatchMessageA(&g);
            ID3D11Texture2D *bb; ID3D11RenderTargetView *bv2; sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb); d->CreateRenderTargetView(bb, nullptr, &bv2); const float neg[4] = {}; c->OMSetRenderTargets(1, &bv2, nullptr); c->ClearRenderTargetView(bv2, neg);
            ID3D11Buffer *v; D3D11_BUFFER_DESC bv = { V, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 }; D3D11_SUBRESOURCE_DATA sv = { dv.data(), 0, 0 }; if (FAILED(d->CreateBuffer(&bv, &sv, &v))) { mal++; break; }
            const UINT s = 20, o = 0; c->IASetVertexBuffers(0, 1, &v, &s, &o); c->Draw(300, 0); v->Release(); bv2->Release(); bb->Release(); if (modo == 3) c->OMSetRenderTargets(0, nullptr, nullptr); h = sc->Present(0, 0); if (modo == 2) c->Flush(); if (n == 299) Apunta("  %s: presentar %08lX", M[modo], (unsigned long)h);
        }
        c->OMSetRenderTargets(0, nullptr, nullptr); sc->Release(); c->Flush(); DestroyWindow(w);
    }
    // como Unity: cada imagen lleva un aviso; lo que se tira se suelta cuando ese aviso dice que la GPU ha terminado, y se pregunta una vez por imagen
    for (int modo = 0; modo < 2; modo++) {
        fprintf(stderr, "== como un juego, %s\n", modo ? "pidiendo el dato" : "sin pedir el dato"); fflush(stderr);
        struct Una { ID3D11Query *q; ID3D11Buffer *b; }; std::vector<Una> cola; size_t mas = 0; const D3D11_QUERY_DESC qd = { D3D11_QUERY_EVENT, 0 };
        for (int n = 0; n < 300; n++) {
            Una u = {}; const float neg[4] = {}; c->OMSetRenderTargets(1, &rv, nullptr); c->ClearRenderTargetView(rv, neg);
            D3D11_BUFFER_DESC bv = { V / 4, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 }; D3D11_SUBRESOURCE_DATA sv = { dv.data(), 0, 0 }; if (FAILED(d->CreateBuffer(&bv, &sv, &u.b))) break;
            const UINT s = 20, o = 0; c->IASetVertexBuffers(0, 1, &u.b, &s, &o); c->Draw(300, 0); d->CreateQuery(&qd, &u.q); c->End(u.q); c->Flush(); cola.push_back(u); Sleep(2);
            BOOL si = FALSE; if (c->GetData(cola[0].q, modo ? &si : nullptr, modo ? sizeof(si) : 0, D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK) { cola[0].q->Release(); cola[0].b->Release(); cola.erase(cola.begin()); }
            if (cola.size() > mas) mas = cola.size();
        }
        Apunta("  como un juego (%d)        guardados a la vez: %d de 300%s", modo, (int)mas, mas > 20 ? "  MAL" : ""); if (mas > 20) mal++;
        for (auto &x : cola) { x.q->Release(); x.b->Release(); }
    }
    ID3D11Buffer *nada = nullptr; const UINT cero = 0; c->IASetVertexBuffers(0, 1, &nada, &cero, &cero); c->IASetIndexBuffer(nullptr, DXGI_FORMAT_R16_UINT, 0); fprintf(stderr, "== fin\n"); c->Flush(); Sleep(2500); c->Flush();
    Apunta("BUFERS: %d mal", mal); return mal;
}
