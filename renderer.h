#pragma once
// renderer.h part 1: D3D11 device, overlay window, DirectComposition swap chain, texture.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_3.h>
#include <dcomp.h>
#include <wrl.h>
#include <vector>
#include <math.h>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dcomp.lib")

using Microsoft::WRL::ComPtr;

// Compiled shader bytes, made at build time by fxc (see build.yml).
extern const unsigned char g_vsBytes[];
extern const unsigned int g_vsLen;
extern const unsigned char g_psBytes[];
extern const unsigned int g_psLen;

static const int GRID_COLS = 24;
static const int GRID_ROWS = 40;

struct RVertex { float x, y, u, v; };

struct RConst { float screenW, screenH, pad0, pad1; };

struct Renderer {
    HWND wnd = nullptr;
    int W = 0, H = 0;      // overlay size in pixels (one monitor)
    int monX = 0, monY = 0;

    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain2> swap;
    ComPtr<IDCompositionDevice> dcomp;
    ComPtr<IDCompositionTarget> dcompTarget;
    ComPtr<IDCompositionVisual> dcompVisual;
    ComPtr<ID3D11RenderTargetView> rtv;

    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> vb, ib, cb;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11ShaderResourceView> srv;   // the captured window picture

    HANDLE frameWait = nullptr;
    int indexCount = 0;
    int texW = 0, texH = 0;

    // ---- overlay window: topmost, click through, never takes focus ----
    static LRESULT CALLBACK OverlayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCHITTEST) return HTTRANSPARENT;
        if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return DefWindowProcW(h, m, w, l);
    }

    bool CreateOverlay(HINSTANCE inst, RECT mon) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSW wc = {};
            wc.lpfnWndProc = OverlayProc;
            wc.hInstance = inst;
            wc.lpszClassName = L"MWIRendererOverlay";
            wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
            RegisterClassW(&wc);
            reg = true;
        }
        monX = mon.left; monY = mon.top;
        W = mon.right - mon.left;
        H = mon.bottom - mon.top;
        wnd = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
            WS_EX_TRANSPARENT | WS_EX_NOREDIRECTIONBITMAP,
            L"MWIRendererOverlay", L"", WS_POPUP,
            monX, monY, W, H, nullptr, nullptr, inst, nullptr);
        return wnd != nullptr;
    }

    // ---- device, swap chain, composition ----
    bool InitDevice() {
        UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL fl[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags,
                fl, 2, D3D11_SDK_VERSION, &dev, nullptr, &ctx)))
            return false;

        ComPtr<IDXGIDevice> dxgiDev;
        dev.As(&dxgiDev);
        ComPtr<IDXGIAdapter> adapter;
        dxgiDev->GetAdapter(&adapter);
        ComPtr<IDXGIFactory2> factory;
        adapter->GetParent(IID_PPV_ARGS(&factory));

        DXGI_SWAP_CHAIN_DESC1 sd = {};
        sd.Width = W;
        sd.Height = H;
        sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        sd.SampleDesc.Count = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.BufferCount = 2;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        sd.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
        sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;

        ComPtr<IDXGISwapChain1> sc1;
        if (FAILED(factory->CreateSwapChainForComposition(dev.Get(), &sd, nullptr, &sc1)))
            return false;
        sc1.As(&swap);
        swap->SetMaximumFrameLatency(1);
        frameWait = swap->GetFrameLatencyWaitableObject();

        if (FAILED(DCompositionCreateDevice(dxgiDev.Get(), IID_PPV_ARGS(&dcomp))))
            return false;
        dcomp->CreateTargetForHwnd(wnd, TRUE, &dcompTarget);
        dcomp->CreateVisual(&dcompVisual);
        dcompVisual->SetContent(swap.Get());
        dcompTarget->SetRoot(dcompVisual.Get());
        dcomp->Commit();

        ComPtr<ID3D11Texture2D> back;
        swap->GetBuffer(0, IID_PPV_ARGS(&back));
        dev->CreateRenderTargetView(back.Get(), nullptr, &rtv);
        return true;
    }

    // ---- shaders, buffers, states ----
    bool InitPipeline() {
        if (FAILED(dev->CreateVertexShader(g_vsBytes, g_vsLen, nullptr, &vs))) return false;
        if (FAILED(dev->CreatePixelShader(g_psBytes, g_psLen, nullptr, &ps))) return false;

        D3D11_INPUT_ELEMENT_DESC el[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8,  D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        if (FAILED(dev->CreateInputLayout(el, 2, g_vsBytes, g_vsLen, &layout))) return false;

        // Vertex buffer: rebuilt every frame, so it is dynamic.
        const int nv = (GRID_COLS + 1) * (GRID_ROWS + 1);
        D3D11_BUFFER_DESC bd = {};
        bd.ByteWidth = nv * sizeof(RVertex);
        bd.Usage = D3D11_USAGE_DYNAMIC;
        bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(dev->CreateBuffer(&bd, nullptr, &vb))) return false;

        // Index buffer: the grid never changes, so it is built once.
        std::vector<unsigned int> idx;
        for (int r = 0; r < GRID_ROWS; r++)
            for (int c = 0; c < GRID_COLS; c++) {
                unsigned int a = r * (GRID_COLS + 1) + c;
                unsigned int b = a + 1;
                unsigned int d = a + (GRID_COLS + 1);
                unsigned int e = d + 1;
                idx.push_back(a); idx.push_back(b); idx.push_back(d);
                idx.push_back(b); idx.push_back(e); idx.push_back(d);
            }
        indexCount = (int)idx.size();
        D3D11_BUFFER_DESC id = {};
        id.ByteWidth = (UINT)(idx.size() * sizeof(unsigned int));
        id.Usage = D3D11_USAGE_IMMUTABLE;
        id.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA isd = { idx.data(), 0, 0 };
        if (FAILED(dev->CreateBuffer(&id, &isd, &ib))) return false;

        D3D11_BUFFER_DESC cbd = {};
        cbd.ByteWidth = sizeof(RConst);
        cbd.Usage = D3D11_USAGE_DEFAULT;
        cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        RConst k = { (float)W, (float)H, 0, 0 };
        D3D11_SUBRESOURCE_DATA ksd = { &k, 0, 0 };
        if (FAILED(dev->CreateBuffer(&cbd, &ksd, &cb))) return false;

        D3D11_SAMPLER_DESC sm = {};
        sm.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sm.AddressU = sm.AddressV = sm.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        if (FAILED(dev->CreateSamplerState(&sm, &sampler))) return false;

        // The picture is premultiplied alpha, so blend one / inverse source alpha.
        D3D11_BLEND_DESC bl = {};
        bl.RenderTarget[0].BlendEnable = TRUE;
        bl.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
        bl.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        bl.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
        bl.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        bl.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
        bl.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        if (FAILED(dev->CreateBlendState(&bl, &blend))) return false;
        return true;
    }

    bool Init(HINSTANCE inst, RECT mon) {
        return CreateOverlay(inst, mon) && InitDevice() && InitPipeline();
    }

    // ---- the captured window picture, BGRA, 4 bytes per pixel ----
    bool SetPicture(const void* bgra, int w, int h, int stride) {
        srv.Reset();
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = w;
        td.Height = h;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA sd = { bgra, (UINT)stride, 0 };
        ComPtr<ID3D11Texture2D> tex;
        if (FAILED(dev->CreateTexture2D(&td, &sd, &tex))) return false;
        if (FAILED(dev->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return false;
        texW = w; texH = h;
        return true;
    }

    // Part 2 adds: BuildMesh, Draw, Present, Show and Hide.
};

// ===== renderer.h part 2: easing, genie mesh, draw, play =====

static float Clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
static float Lerp(float a, float b, float t) { return a + (b - a) * t; }
static float Smooth(float t) { t = Clamp01(t); return t * t * (3 - 2 * t); }

// easing: 0 smooth, 1 springy, 2 liquid
static float EaseValue(int style, float t) {
    t = Clamp01(t);
    if (style == 1) {                       // springy: small overshoot, then settle
        float c1 = 1.2f, c3 = c1 + 1.0f, u = t - 1.0f;
        return 1.0f + c3 * u * u * u + c1 * u * u;
    }
    if (style == 2) return Smooth(Smooth(t)); // liquid: slow, quick, soft end
    float u = 1.0f - t;                     // smooth: fast start, soft end
    return 1.0f - u * u * u;
}

// style: 0 genie flow, 1 expand as a flat box
// Rows next to the icon leave first, the far rows follow.
static void RendererBuildMesh(Renderer& r, float p, const RECT& icon, const RECT& win,
                              int style, int easing, RVertex* v) {
    float ix = (icon.left + icon.right) * 0.5f - r.monX;
    float iy = (icon.top + icon.bottom) * 0.5f - r.monY;
    float iw = (float)(icon.right - icon.left);
    float wl = (float)(win.left - r.monX), wt = (float)(win.top - r.monY);
    float ww = (float)(win.right - win.left), wh = (float)(win.bottom - win.top);
    float wx = wl + ww * 0.5f;

    bool iconAbove = iy < wt + wh * 0.5f;   // dock on the top edge: window grows downward
    float nearY = iconAbove ? wt : wt + wh;
    float farY  = iconAbove ? wt + wh : wt;
    const float delay = 0.6f;

    for (int j = 0; j <= GRID_ROWS; j++) {
        float s = (float)j / GRID_ROWS;     // 0 at the icon side, 1 at the far side
        float q = (style == 0) ? Clamp01(p * (1.0f + delay) - s * delay) : Clamp01(p);
        float e = EaseValue(easing, q);
        float y = Lerp(iy, Lerp(nearY, farY, s), e);
        float wf = (style == 0) ? e * e : e; // the stream stays narrow for longer
        float wd = Lerp(iw, ww, wf);
        float cx = Lerp(ix, wx, e);
        float tv = iconAbove ? s : 1.0f - s;
        for (int i = 0; i <= GRID_COLS; i++) {
            float c = (float)i / GRID_COLS;
            v->x = cx - wd * 0.5f + wd * c;
            v->y = y;
            v->u = c;
            v->v = tv;
            v++;
        }
    }
}

// Draws one frame. p is progress from 0 (at the icon) to 1 (full window).
// Returns false if the GPU device was lost.
static bool RendererDraw(Renderer& r, float p, const RECT& icon, const RECT& win,
                         int style, int easing) {
    if (!r.srv) return false;
    WaitForSingleObjectEx(r.frameWait, 100, TRUE);

    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(r.ctx->Map(r.vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    RendererBuildMesh(r, p, icon, win, style, easing, (RVertex*)m.pData);
    r.ctx->Unmap(r.vb.Get(), 0);

    RConst k = { (float)r.W, (float)r.H, Clamp01(p / 0.1f), 0 };   // quick fade in
    r.ctx->UpdateSubresource(r.cb.Get(), 0, nullptr, &k, 0, 0);

    float clear[4] = { 0, 0, 0, 0 };
    r.ctx->OMSetRenderTargets(1, r.rtv.GetAddressOf(), nullptr);
    r.ctx->ClearRenderTargetView(r.rtv.Get(), clear);
    D3D11_VIEWPORT vp = { 0, 0, (float)r.W, (float)r.H, 0, 1 };
    r.ctx->RSSetViewports(1, &vp);
    r.ctx->OMSetBlendState(r.blend.Get(), nullptr, 0xffffffff);

    UINT stride = sizeof(RVertex), off = 0;
    r.ctx->IASetInputLayout(r.layout.Get());
    r.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    r.ctx->IASetVertexBuffers(0, 1, r.vb.GetAddressOf(), &stride, &off);
    r.ctx->IASetIndexBuffer(r.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
    r.ctx->VSSetShader(r.vs.Get(), nullptr, 0);
    r.ctx->PSSetShader(r.ps.Get(), nullptr, 0);
    r.ctx->VSSetConstantBuffers(0, 1, r.cb.GetAddressOf());
    r.ctx->PSSetConstantBuffers(0, 1, r.cb.GetAddressOf());
    r.ctx->PSSetShaderResources(0, 1, r.srv.GetAddressOf());
    r.ctx->PSSetSamplers(0, 1, r.sampler.GetAddressOf());
    r.ctx->DrawIndexed(r.indexCount, 0, 0);

    HRESULT hr = r.swap->Present(1, 0);
    return !(hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET);
}

static void RendererShow(Renderer& r) {
    SetWindowPos(r.wnd, HWND_TOPMOST, r.monX, r.monY, r.W, r.H,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void RendererHide(Renderer& r) { ShowWindow(r.wnd, SW_HIDE); }

// Plays the whole animation. opening true: icon to window. false: window back to icon.
// Returns false if the device was lost, so the caller can rebuild it and skip this one.
static bool RendererPlay(Renderer& r, const RECT& icon, const RECT& win,
                         int style, int easing, int ms, bool opening) {
    RendererShow(r);
    LARGE_INTEGER f, t0, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    for (;;) {
        QueryPerformanceCounter(&t);
        float x = (float)((t.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart) / ms;
        if (x > 1.0f) x = 1.0f;
        if (!RendererDraw(r, opening ? x : 1.0f - x, icon, win, style, easing))
            return false;
        if (x >= 1.0f) break;
    }
    return true;   // caller shows the real window, then calls RendererHide
}