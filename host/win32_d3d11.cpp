// Direct3D 11 presentation (win32_d3d11.h): the screen image stretched, or the paint's 3D flushes
// (runtime/hd3d.h) composed at the window's resolution with the 2D drawn around them.
#include "win32_d3d11.h"

#include "hd3d.h"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>
#include <cstring>
#include <map>
#include <memory>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace j2mehost::d3d {
namespace {

// Screen pixels in, the screen's size in the constant buffer. The 3D vertex's clip w is its view
// depth, so texture coordinates and lighting interpolate perspective-correctly (as the software
// renderer does over 1/z), and the depth after the divide is 1 - 1/z: nearer is smaller, equal
// passes (LESS_EQUAL), as the software depth test lets an equal 1/z draw.
const char kShaders[] = R"(
cbuffer Frame : register(b0) { float2 screenSize; float2 unused0; };
cbuffer Batch : register(b1) { int textured; int colorKey; int2 unused1; };
Texture2D<float4> tex : register(t0);
SamplerState samp : register(s0);

float2 toNdc(float2 p) { return float2(p.x / screenSize.x * 2.0 - 1.0, 1.0 - p.y / screenSize.y * 2.0); }

struct V2 { float2 pos : POSITION; float2 uv : TEXCOORD0; };
struct P2 { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
P2 vs2d(V2 i) { P2 o; o.pos = float4(toNdc(i.pos), 0.0, 1.0); o.uv = i.uv; return o; }
float4 ps2d(P2 i) : SV_Target { return tex.Sample(samp, i.uv); }

struct V3 { float2 pos : POSITION; float z : TEXCOORD1; float2 uv : TEXCOORD0; float light : TEXCOORD2; float4 color : COLOR; };
struct P3 { float4 pos : SV_Position; float2 uv : TEXCOORD0; float light : TEXCOORD1; float4 color : COLOR; };
P3 vs3d(V3 i) {
    P3 o;
    float w = max(i.z, 1.0);
    o.pos = float4(toNdc(i.pos) * w, w - 1.0, w);
    o.uv = i.uv;
    o.light = i.light;
    o.color = i.color;
    return o;
}
float4 ps3d(P3 i) : SV_Target {
    float3 c = i.color.rgb;
    if (textured != 0) {
        uint w, h;
        tex.GetDimensions(w, h);
        int2 t = clamp(int2(i.uv), int2(0, 0), int2(w, h) - 1);
        float4 s = tex.Load(int3(t, 0));
        if (colorKey != 0 && s.a < 0.5) discard;
        c = s.rgb;
    }
    if (i.light < 0.999) c *= max(i.light, 0.0);
    return float4(c, 1.0);
}
)";

struct V2 {
    float x, y, u, v;
};

struct Layer {
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11ShaderResourceView> srv;
    int w = 0, h = 0;
};

struct CachedTexture {
    ComPtr<ID3D11ShaderResourceView> srv;
    std::uint64_t lastUse = 0;
};

struct State {
    bool ready = false;
    HWND window = nullptr;
    ComPtr<ID3D11Device> dev;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGISwapChain> swap;
    ComPtr<ID3D11RenderTargetView> backRtv;
    int backW = 0, backH = 0;

    ComPtr<ID3D11VertexShader> vs2d, vs3d;
    ComPtr<ID3D11PixelShader> ps2d, ps3d;
    ComPtr<ID3D11InputLayout> layout2d, layout3d;
    ComPtr<ID3D11Buffer> cbFrame, cbBatch, vb2d, vb3d;
    UINT vb3dBytes = 0;
    ComPtr<ID3D11SamplerState> point, linear;
    ComPtr<ID3D11BlendState> opaque, premultiplied, half, add, sub;
    ComPtr<ID3D11DepthStencilState> depthWrite, depthTest, depthOff;
    ComPtr<ID3D11RasterizerState> raster, rasterMsaa;

    // the composed HD frame: rt (multisampled or not), resolved for sampling
    ComPtr<ID3D11Texture2D> rt, resolved, depth;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11ShaderResourceView> rtSrv;
    int rtW = 0, rtH = 0, rtSamples = 0;
    std::uint64_t composedSerial = 0;
    int composedSmooth = -1;

    Layer screen;              // the screen image (and an HD frame's base)
    std::vector<Layer> above;  // one per flush: the 2D drawn after it
    std::map<std::uint64_t, CachedTexture> textures;
    std::uint64_t composes = 0;
    std::wstring shotPath;
} g;

using CompileFn = HRESULT(WINAPI*)(LPCVOID, SIZE_T, LPCSTR, const D3D_SHADER_MACRO*, ID3DInclude*, LPCSTR, LPCSTR, UINT, UINT,
                                   ID3DBlob**, ID3DBlob**);

bool compile(CompileFn fn, const char* entry, const char* target, ComPtr<ID3DBlob>& out, std::string& error) {
    ComPtr<ID3DBlob> errors;
    const HRESULT hr = fn(kShaders, sizeof(kShaders) - 1, "hd3d", nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                          out.GetAddressOf(), errors.GetAddressOf());
    if (FAILED(hr)) {
        error = std::string("shader ") + entry + ": " + (errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()) : "compile failed");
        return false;
    }
    return true;
}

bool makeBackBuffer() {
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(g.swap->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return false;
    if (FAILED(g.dev->CreateRenderTargetView(back.Get(), nullptr, g.backRtv.ReleaseAndGetAddressOf()))) return false;
    D3D11_TEXTURE2D_DESC d;
    back->GetDesc(&d);
    g.backW = static_cast<int>(d.Width);
    g.backH = static_cast<int>(d.Height);
    return true;
}

bool resizeBackBuffer(int w, int h) {
    if (w == g.backW && h == g.backH && g.backRtv) return true;
    g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
    g.backRtv.Reset();
    if (FAILED(g.swap->ResizeBuffers(0, static_cast<UINT>(w), static_cast<UINT>(h), DXGI_FORMAT_UNKNOWN, DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE))) return false;
    return makeBackBuffer();
}

D3D11_BLEND_DESC blendDesc(bool enable, D3D11_BLEND src, D3D11_BLEND dst, D3D11_BLEND_OP op) {
    D3D11_BLEND_DESC d = {};
    d.RenderTarget[0].BlendEnable = enable;
    d.RenderTarget[0].SrcBlend = src;
    d.RenderTarget[0].DestBlend = dst;
    d.RenderTarget[0].BlendOp = op;
    d.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    d.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
    d.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    d.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    return d;
}

// A texture the CPU fills (UpdateSubresource), B8G8R8A8 like the screen's 0xAARRGGBB.
bool makeLayer(Layer& l, int w, int h) {
    if (l.tex && l.w == w && l.h == h) return true;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = static_cast<UINT>(w);
    d.Height = static_cast<UINT>(h);
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    l.srv.Reset();
    if (FAILED(g.dev->CreateTexture2D(&d, nullptr, l.tex.ReleaseAndGetAddressOf()))) return false;
    if (FAILED(g.dev->CreateShaderResourceView(l.tex.Get(), nullptr, l.srv.GetAddressOf()))) return false;
    l.w = w;
    l.h = h;
    return true;
}

void upload(Layer& l, const std::uint32_t* pixels, int w, int h) {
    D3D11_BOX box = {0, 0, 0, static_cast<UINT>(w), static_cast<UINT>(h), 1};
    g.ctx->UpdateSubresource(l.tex.Get(), 0, &box, pixels, static_cast<UINT>(w) * 4, 0);
}

int supportedSamples(int wanted) {
    for (int s = std::clamp(wanted, 1, 8); s > 1; s /= 2) {
        UINT colour = 0, depth = 0;
        if (SUCCEEDED(g.dev->CheckMultisampleQualityLevels(DXGI_FORMAT_B8G8R8A8_UNORM, static_cast<UINT>(s), &colour)) && colour > 0 &&
            SUCCEEDED(g.dev->CheckMultisampleQualityLevels(DXGI_FORMAT_D32_FLOAT, static_cast<UINT>(s), &depth)) && depth > 0)
            return s;
    }
    return 1;
}

bool makeTarget(int w, int h, int samples) {
    if (g.rt && g.rtW == w && g.rtH == h && g.rtSamples == samples) return true;
    g.rt.Reset(); g.resolved.Reset(); g.depth.Reset(); g.rtv.Reset(); g.dsv.Reset(); g.rtSrv.Reset();
    g.composedSerial = 0;
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = static_cast<UINT>(w);
    d.Height = static_cast<UINT>(h);
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = static_cast<UINT>(samples);
    d.Usage = D3D11_USAGE_DEFAULT;
    d.BindFlags = D3D11_BIND_RENDER_TARGET | (samples == 1 ? D3D11_BIND_SHADER_RESOURCE : 0);
    if (FAILED(g.dev->CreateTexture2D(&d, nullptr, g.rt.GetAddressOf()))) return false;
    if (FAILED(g.dev->CreateRenderTargetView(g.rt.Get(), nullptr, g.rtv.GetAddressOf()))) return false;
    if (samples > 1) {
        D3D11_TEXTURE2D_DESC r = d;
        r.SampleDesc.Count = 1;
        r.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(g.dev->CreateTexture2D(&r, nullptr, g.resolved.GetAddressOf()))) return false;
        if (FAILED(g.dev->CreateShaderResourceView(g.resolved.Get(), nullptr, g.rtSrv.GetAddressOf()))) return false;
    } else if (FAILED(g.dev->CreateShaderResourceView(g.rt.Get(), nullptr, g.rtSrv.GetAddressOf()))) {
        return false;
    }
    D3D11_TEXTURE2D_DESC z = d;
    z.Format = DXGI_FORMAT_D32_FLOAT;
    z.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    if (FAILED(g.dev->CreateTexture2D(&z, nullptr, g.depth.GetAddressOf()))) return false;
    if (FAILED(g.dev->CreateDepthStencilView(g.depth.Get(), nullptr, g.dsv.GetAddressOf()))) return false;
    g.rtW = w;
    g.rtH = h;
    g.rtSamples = samples;
    return true;
}

void setScreenSize(float w, float h) {
    const float c[4] = {w, h, 0, 0};
    g.ctx->UpdateSubresource(g.cbFrame.Get(), 0, nullptr, c, 0, 0);
}

// A rectangle in screen pixels with texture coordinates, through the 2D pipeline.
void quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1) {
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g.ctx->Map(g.vb2d.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return;
    const V2 v[4] = {{x0, y0, u0, v0}, {x1, y0, u1, v0}, {x0, y1, u0, v1}, {x1, y1, u1, v1}};
    std::memcpy(m.pData, v, sizeof v);
    g.ctx->Unmap(g.vb2d.Get(), 0);
    const UINT stride = sizeof(V2), offset = 0;
    g.ctx->IASetInputLayout(g.layout2d.Get());
    g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    g.ctx->IASetVertexBuffers(0, 1, g.vb2d.GetAddressOf(), &stride, &offset);
    g.ctx->VSSetShader(g.vs2d.Get(), nullptr, 0);
    g.ctx->PSSetShader(g.ps2d.Get(), nullptr, 0);
    g.ctx->Draw(4, 0);
}

ID3D11ShaderResourceView* gpuTexture(const j2me::hd3d::TextureView& t) {
    auto it = g.textures.find(t.serial);
    if (it != g.textures.end()) {
        it->second.lastUse = g.composes;
        return it->second.srv.Get();
    }
    if (t.width <= 0 || t.height <= 0 || t.index == nullptr || t.palette == nullptr) return nullptr;
    // palette colours with the index-0 test in alpha (the colour key is per triangle)
    std::vector<std::uint32_t> rgba(static_cast<std::size_t>(t.width) * static_cast<std::size_t>(t.height));
    for (std::size_t i = 0; i < rgba.size(); ++i) {
        const std::uint8_t idx = t.index[i];
        rgba[i] = (t.palette[idx] & 0xffffffu) | (idx != 0 ? 0xff000000u : 0u);
    }
    D3D11_TEXTURE2D_DESC d = {};
    d.Width = static_cast<UINT>(t.width);
    d.Height = static_cast<UINT>(t.height);
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_IMMUTABLE;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init = {rgba.data(), static_cast<UINT>(t.width) * 4, 0};
    ComPtr<ID3D11Texture2D> tex;
    CachedTexture c;
    if (FAILED(g.dev->CreateTexture2D(&d, &init, tex.GetAddressOf())) ||
        FAILED(g.dev->CreateShaderResourceView(tex.Get(), nullptr, c.srv.GetAddressOf())))
        return nullptr;
    c.lastUse = g.composes;
    return g.textures.emplace(t.serial, c).first->second.srv.Get();
}

bool upload3d(const std::vector<j2me::hd3d::Vertex>& v) {
    const UINT bytes = static_cast<UINT>(v.size() * sizeof(j2me::hd3d::Vertex));
    if (bytes == 0) return false;
    if (bytes > g.vb3dBytes) {
        D3D11_BUFFER_DESC d = {};
        d.ByteWidth = std::max<UINT>(bytes * 2, 64 * 1024);
        d.Usage = D3D11_USAGE_DYNAMIC;
        d.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        if (FAILED(g.dev->CreateBuffer(&d, nullptr, g.vb3d.ReleaseAndGetAddressOf()))) { g.vb3dBytes = 0; return false; }
        g.vb3dBytes = d.ByteWidth;
    }
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g.ctx->Map(g.vb3d.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) return false;
    std::memcpy(m.pData, v.data(), bytes);
    g.ctx->Unmap(g.vb3d.Get(), 0);
    return true;
}

void setScissor(int x0, int y0, int x1, int y1) {
    const D3D11_RECT r = {x0, y0, x1, y1};
    g.ctx->RSSetScissorRects(1, &r);
}

// The HD frame into rt: base, then per flush its triangles and the 2D drawn after it.
void compose(const j2me::hd3d::Frame& f, bool smooth) {
    ++g.composes;
    const float sx = static_cast<float>(g.rtW) / static_cast<float>(f.width);
    const float sy = static_cast<float>(g.rtH) / static_cast<float>(f.height);
    const float black[4] = {0, 0, 0, 1};
    g.ctx->ClearRenderTargetView(g.rtv.Get(), black);
    g.ctx->OMSetRenderTargets(1, g.rtv.GetAddressOf(), g.dsv.Get());
    D3D11_VIEWPORT vp = {0, 0, static_cast<float>(g.rtW), static_cast<float>(g.rtH), 0, 1};
    g.ctx->RSSetViewports(1, &vp);
    g.ctx->RSSetState(g.rtSamples > 1 ? g.rasterMsaa.Get() : g.raster.Get());
    setScreenSize(static_cast<float>(f.width), static_cast<float>(f.height));
    ID3D11Buffer* cbs[2] = {g.cbFrame.Get(), g.cbBatch.Get()};
    g.ctx->VSSetConstantBuffers(0, 2, cbs);
    g.ctx->PSSetConstantBuffers(0, 2, cbs);
    ID3D11SamplerState* sampler = smooth ? g.linear.Get() : g.point.Get();
    g.ctx->PSSetSamplers(0, 1, &sampler);

    // the screen before the first flush
    makeLayer(g.screen, f.width, f.height);
    upload(g.screen, f.base.data(), f.width, f.height);
    setScissor(0, 0, g.rtW, g.rtH);
    g.ctx->OMSetBlendState(g.opaque.Get(), nullptr, 0xffffffff);
    g.ctx->OMSetDepthStencilState(g.depthOff.Get(), 0);
    g.ctx->PSSetShaderResources(0, 1, g.screen.srv.GetAddressOf());
    quad(0, 0, static_cast<float>(f.width), static_cast<float>(f.height), 0, 0, 1, 1);

    if (g.above.size() < f.flushes.size()) g.above.resize(f.flushes.size());
    std::vector<std::uint32_t> bordered;
    for (std::size_t i = 0; i < f.flushes.size(); ++i) {
        const j2me::hd3d::Flush& fl = f.flushes[i];
        if (!fl.vertices.empty() && fl.clipW > 0 && fl.clipH > 0 && upload3d(fl.vertices)) {
            g.ctx->ClearDepthStencilView(g.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
            setScissor(static_cast<int>(std::floor(fl.clipX * sx + 0.5f)), static_cast<int>(std::floor(fl.clipY * sy + 0.5f)),
                       static_cast<int>(std::floor((fl.clipX + fl.clipW) * sx + 0.5f)), static_cast<int>(std::floor((fl.clipY + fl.clipH) * sy + 0.5f)));
            const UINT stride = sizeof(j2me::hd3d::Vertex), offset = 0;
            g.ctx->IASetInputLayout(g.layout3d.Get());
            g.ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            g.ctx->IASetVertexBuffers(0, 1, g.vb3d.GetAddressOf(), &stride, &offset);
            g.ctx->VSSetShader(g.vs3d.Get(), nullptr, 0);
            g.ctx->PSSetShader(g.ps3d.Get(), nullptr, 0);
            const float halfFactor[4] = {0.5f, 0.5f, 0.5f, 0.5f};
            for (const j2me::hd3d::Batch& b : fl.batches) {
                ID3D11ShaderResourceView* srv = nullptr;
                if (b.texture >= 0 && static_cast<std::size_t>(b.texture) < f.textures.size()) srv = gpuTexture(f.textures[static_cast<std::size_t>(b.texture)]);
                const int flags[4] = {srv != nullptr ? 1 : 0, b.colorKey ? 1 : 0, 0, 0};
                g.ctx->UpdateSubresource(g.cbBatch.Get(), 0, nullptr, flags, 0, 0);
                g.ctx->PSSetShaderResources(0, 1, &srv);
                ID3D11BlendState* bs = b.blend == 1 ? g.half.Get() : b.blend == 2 ? g.add.Get() : b.blend == 3 ? g.sub.Get() : g.opaque.Get();
                g.ctx->OMSetBlendState(bs, halfFactor, 0xffffffff);
                g.ctx->OMSetDepthStencilState(b.blend == 0 ? g.depthWrite.Get() : g.depthTest.Get(), 0);
                g.ctx->Draw(b.count, b.first);
            }
        }
        if (!fl.above.empty()) {
            // with a transparent border, so linear filtering at its edges never reads a stale texel
            const int aw = fl.aboveX1 - fl.aboveX0, ah = fl.aboveY1 - fl.aboveY0;
            const int bw = aw + 2, bh = ah + 2;
            Layer& l = g.above[i];
            if (!makeLayer(l, std::max(bw, l.tex ? l.w : 0), std::max(bh, l.tex ? l.h : 0))) continue;
            bordered.assign(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh), 0u);
            for (int y = 0; y < ah; ++y)
                std::memcpy(bordered.data() + static_cast<std::size_t>(y + 1) * bw + 1, fl.above.data() + static_cast<std::size_t>(y) * aw,
                            static_cast<std::size_t>(aw) * 4);
            upload(l, bordered.data(), bw, bh);
            setScissor(0, 0, g.rtW, g.rtH);
            g.ctx->OMSetBlendState(g.premultiplied.Get(), nullptr, 0xffffffff);
            g.ctx->OMSetDepthStencilState(g.depthOff.Get(), 0);
            g.ctx->PSSetShaderResources(0, 1, l.srv.GetAddressOf());
            quad(static_cast<float>(fl.aboveX0 - 1), static_cast<float>(fl.aboveY0 - 1), static_cast<float>(fl.aboveX1 + 1),
                 static_cast<float>(fl.aboveY1 + 1), 0, 0, static_cast<float>(bw) / l.w, static_cast<float>(bh) / l.h);
        }
    }
    ID3D11ShaderResourceView* none = nullptr;
    g.ctx->PSSetShaderResources(0, 1, &none);
    g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
    if (g.rtSamples > 1) g.ctx->ResolveSubresource(g.resolved.Get(), 0, g.rt.Get(), 0, DXGI_FORMAT_B8G8R8A8_UNORM);
    // textures no frame used for a while
    for (auto it = g.textures.begin(); it != g.textures.end();)
        it = g.composes - it->second.lastUse > 600 ? g.textures.erase(it) : std::next(it);
}

void drawText(const std::wstring& text) {
    if (text.empty()) return;
    ComPtr<IDXGISurface1> surface;
    if (FAILED(g.swap->GetBuffer(0, IID_PPV_ARGS(surface.GetAddressOf())))) return;
    HDC dc = nullptr;
    if (FAILED(surface->GetDC(FALSE, &dc))) return;
    SetBkMode(dc, OPAQUE);
    SetBkColor(dc, RGB(0, 0, 0));
    SetTextColor(dc, RGB(255, 220, 120));
    RECT tr = {8, 8, g.backW - 8, g.backH - 8};
    DrawTextW(dc, text.c_str(), static_cast<int>(text.size()), &tr, DT_LEFT | DT_TOP | DT_NOPREFIX | DT_WORDBREAK);
    surface->ReleaseDC(nullptr);
}

void writeShot() {
    const std::wstring path = std::move(g.shotPath);
    g.shotPath.clear();
    ComPtr<ID3D11Texture2D> back, staging;
    if (FAILED(g.swap->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return;
    D3D11_TEXTURE2D_DESC d;
    back->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    d.MiscFlags = 0;
    if (FAILED(g.dev->CreateTexture2D(&d, nullptr, staging.GetAddressOf()))) return;
    g.ctx->CopyResource(staging.Get(), back.Get());
    D3D11_MAPPED_SUBRESOURCE m;
    if (FAILED(g.ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m))) return;
    std::string out = "P6\n" + std::to_string(d.Width) + " " + std::to_string(d.Height) + "\n255\n";
    out.reserve(out.size() + static_cast<std::size_t>(d.Width) * d.Height * 3);
    for (UINT y = 0; y < d.Height; ++y) {
        const std::uint8_t* row = static_cast<const std::uint8_t*>(m.pData) + static_cast<std::size_t>(y) * m.RowPitch;
        for (UINT x = 0; x < d.Width; ++x) {
            out.push_back(static_cast<char>(row[x * 4 + 2]));
            out.push_back(static_cast<char>(row[x * 4 + 1]));
            out.push_back(static_cast<char>(row[x * 4 + 0]));
        }
    }
    g.ctx->Unmap(staging.Get(), 0);
    if (FILE* f = _wfopen(path.c_str(), L"wb")) {
        std::fwrite(out.data(), 1, out.size(), f);
        std::fclose(f);
    }
}

void lost() {
    g.ready = false;
}

} // namespace

bool init(HWND window, std::string& error) {
    g = State();
    g.window = window;
    HMODULE compiler = LoadLibraryW(L"d3dcompiler_47.dll");
    const CompileFn compileFn = compiler ? reinterpret_cast<CompileFn>(GetProcAddress(compiler, "D3DCompile")) : nullptr;
    if (!compileFn) { error = "d3dcompiler_47.dll is not available"; return false; }

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, static_cast<UINT>(std::size(levels)),
                                   D3D11_SDK_VERSION, g.dev.GetAddressOf(), nullptr, g.ctx.GetAddressOf());
    if (FAILED(hr)) { error = "no Direct3D 11 device"; return false; }

    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory> factory;
    if (FAILED(g.dev.As(&dxgiDevice)) || FAILED(dxgiDevice->GetAdapter(adapter.GetAddressOf())) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) {
        error = "no DXGI factory";
        return false;
    }
    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 1;
    sd.OutputWindow = window;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_GDI_COMPATIBLE; // the overlay text is GDI on the back buffer
    if (FAILED(factory->CreateSwapChain(g.dev.Get(), &sd, g.swap.GetAddressOf()))) { error = "no swap chain"; return false; }
    factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES); // the host does fullscreen itself
    if (!makeBackBuffer()) { error = "no back buffer"; return false; }

    ComPtr<ID3DBlob> vs2d, ps2d, vs3d, ps3d;
    const char* vsTarget = g.dev->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0 ? "vs_5_0" : "vs_4_0";
    const char* psTarget = g.dev->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0 ? "ps_5_0" : "ps_4_0";
    if (!compile(compileFn, "vs2d", vsTarget, vs2d, error) || !compile(compileFn, "ps2d", psTarget, ps2d, error) ||
        !compile(compileFn, "vs3d", vsTarget, vs3d, error) || !compile(compileFn, "ps3d", psTarget, ps3d, error))
        return false;
    if (FAILED(g.dev->CreateVertexShader(vs2d->GetBufferPointer(), vs2d->GetBufferSize(), nullptr, g.vs2d.GetAddressOf())) ||
        FAILED(g.dev->CreatePixelShader(ps2d->GetBufferPointer(), ps2d->GetBufferSize(), nullptr, g.ps2d.GetAddressOf())) ||
        FAILED(g.dev->CreateVertexShader(vs3d->GetBufferPointer(), vs3d->GetBufferSize(), nullptr, g.vs3d.GetAddressOf())) ||
        FAILED(g.dev->CreatePixelShader(ps3d->GetBufferPointer(), ps3d->GetBufferSize(), nullptr, g.ps3d.GetAddressOf()))) {
        error = "shader creation failed";
        return false;
    }
    const D3D11_INPUT_ELEMENT_DESC in2d[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    static_assert(sizeof(j2me::hd3d::Vertex) == 28, "hd3d::Vertex layout");
    const D3D11_INPUT_ELEMENT_DESC in3d[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 2, DXGI_FORMAT_R32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_B8G8R8A8_UNORM, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (FAILED(g.dev->CreateInputLayout(in2d, 2, vs2d->GetBufferPointer(), vs2d->GetBufferSize(), g.layout2d.GetAddressOf())) ||
        FAILED(g.dev->CreateInputLayout(in3d, 5, vs3d->GetBufferPointer(), vs3d->GetBufferSize(), g.layout3d.GetAddressOf()))) {
        error = "input layout failed";
        return false;
    }

    D3D11_BUFFER_DESC cb = {};
    cb.ByteWidth = 16;
    cb.Usage = D3D11_USAGE_DEFAULT;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_BUFFER_DESC vb = {};
    vb.ByteWidth = sizeof(V2) * 4;
    vb.Usage = D3D11_USAGE_DYNAMIC;
    vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(g.dev->CreateBuffer(&cb, nullptr, g.cbFrame.GetAddressOf())) || FAILED(g.dev->CreateBuffer(&cb, nullptr, g.cbBatch.GetAddressOf())) ||
        FAILED(g.dev->CreateBuffer(&vb, nullptr, g.vb2d.GetAddressOf()))) {
        error = "buffer creation failed";
        return false;
    }

    D3D11_SAMPLER_DESC s = {};
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    s.MaxLOD = D3D11_FLOAT32_MAX;
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    g.dev->CreateSamplerState(&s, g.point.GetAddressOf());
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    g.dev->CreateSamplerState(&s, g.linear.GetAddressOf());

    D3D11_BLEND_DESC b = blendDesc(false, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD);
    g.dev->CreateBlendState(&b, g.opaque.GetAddressOf());
    b = blendDesc(true, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD);
    g.dev->CreateBlendState(&b, g.premultiplied.GetAddressOf());
    b = blendDesc(true, D3D11_BLEND_BLEND_FACTOR, D3D11_BLEND_INV_BLEND_FACTOR, D3D11_BLEND_OP_ADD); // (dst + src) / 2
    g.dev->CreateBlendState(&b, g.half.GetAddressOf());
    b = blendDesc(true, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD);
    g.dev->CreateBlendState(&b, g.add.GetAddressOf());
    b = blendDesc(true, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_REV_SUBTRACT); // dst - src
    g.dev->CreateBlendState(&b, g.sub.GetAddressOf());

    D3D11_DEPTH_STENCIL_DESC ds = {};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    g.dev->CreateDepthStencilState(&ds, g.depthWrite.GetAddressOf());
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    g.dev->CreateDepthStencilState(&ds, g.depthTest.GetAddressOf());
    ds.DepthEnable = FALSE;
    g.dev->CreateDepthStencilState(&ds, g.depthOff.GetAddressOf());

    // the software renderer culled back faces already; the clip is the scissor
    D3D11_RASTERIZER_DESC r = {};
    r.FillMode = D3D11_FILL_SOLID;
    r.CullMode = D3D11_CULL_NONE;
    r.DepthClipEnable = TRUE;
    r.ScissorEnable = TRUE;
    g.dev->CreateRasterizerState(&r, g.raster.GetAddressOf());
    r.MultisampleEnable = TRUE;
    g.dev->CreateRasterizerState(&r, g.rasterMsaa.GetAddressOf());

    if (!g.point || !g.linear || !g.opaque || !g.premultiplied || !g.half || !g.add || !g.sub || !g.depthWrite || !g.depthTest ||
        !g.depthOff || !g.raster || !g.rasterMsaa) {
        error = "pipeline state creation failed";
        return false;
    }
    g.ready = true;
    return true;
}

bool ready() { return g.ready; }

bool present(const gameapi::Frame& frame, const Picture& picture, const PresentOptions& options, const std::wstring& text) {
    if (!g.ready) return false;
    RECT rc;
    GetClientRect(g.window, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) return true;
    if (!resizeBackBuffer(rc.right, rc.bottom)) { lost(); return false; }

    // the paint's HD frame, unless the setting is the original resolution or the screen changed size since
    std::shared_ptr<const j2me::hd3d::Frame> hd;
    if (options.resolution3d != 1) {
        hd = j2me::hd3d::current();
        if (hd && (hd->width != frame.width || hd->height != frame.height)) hd.reset();
    }
    ID3D11ShaderResourceView* picture2d = nullptr;
    bool pictureSmooth = options.smooth;
    if (hd && picture.w > 0 && picture.h > 0) {
        int w = picture.w, h = picture.h;
        if (options.resolution3d >= 2) w = hd->width * options.resolution3d, h = hd->height * options.resolution3d;
        w = std::clamp(w, 1, D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION);
        h = std::clamp(h, 1, D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION);
        const int samples = supportedSamples(options.antialias);
        if (!makeTarget(w, h, samples)) { lost(); return false; }
        if (hd->serial != g.composedSerial || g.composedSmooth != (options.smooth ? 1 : 0)) {
            compose(*hd, options.smooth);
            g.composedSerial = hd->serial;
            g.composedSmooth = options.smooth ? 1 : 0;
        }
        picture2d = g.rtSrv.Get();
        // the composed picture is already the picture's size (native) or larger than the window (a multiple): filter when it is resampled
        pictureSmooth = (w != picture.w || h != picture.h) ? (options.smooth || w > picture.w) : false;
    } else if (frame.pixels && frame.width > 0 && frame.height > 0) {
        if (!makeLayer(g.screen, frame.width, frame.height)) { lost(); return false; }
        upload(g.screen, frame.pixels, frame.width, frame.height);
        g.composedSerial = 0;
        picture2d = g.screen.srv.Get();
    }

    const float black[4] = {0, 0, 0, 1};
    g.ctx->OMSetRenderTargets(1, g.backRtv.GetAddressOf(), nullptr);
    g.ctx->ClearRenderTargetView(g.backRtv.Get(), black);
    if (picture2d != nullptr && picture.w > 0 && picture.h > 0) {
        D3D11_VIEWPORT vp = {0, 0, static_cast<float>(g.backW), static_cast<float>(g.backH), 0, 1};
        g.ctx->RSSetViewports(1, &vp);
        g.ctx->RSSetState(g.raster.Get());
        setScissor(0, 0, g.backW, g.backH);
        setScreenSize(static_cast<float>(g.backW), static_cast<float>(g.backH));
        ID3D11Buffer* cbs[2] = {g.cbFrame.Get(), g.cbBatch.Get()};
        g.ctx->VSSetConstantBuffers(0, 2, cbs);
        g.ctx->PSSetConstantBuffers(0, 2, cbs);
        ID3D11SamplerState* sampler = pictureSmooth ? g.linear.Get() : g.point.Get();
        g.ctx->PSSetSamplers(0, 1, &sampler);
        g.ctx->OMSetBlendState(g.opaque.Get(), nullptr, 0xffffffff);
        g.ctx->OMSetDepthStencilState(g.depthOff.Get(), 0);
        g.ctx->PSSetShaderResources(0, 1, &picture2d);
        quad(static_cast<float>(picture.x), static_cast<float>(picture.y), static_cast<float>(picture.x + picture.w),
             static_cast<float>(picture.y + picture.h), 0, 0, 1, 1);
        ID3D11ShaderResourceView* none = nullptr;
        g.ctx->PSSetShaderResources(0, 1, &none);
    }
    g.ctx->OMSetRenderTargets(0, nullptr, nullptr);
    drawText(text);
    if (!g.shotPath.empty()) writeShot();
    const HRESULT hr = g.swap->Present(0, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) { lost(); return false; }
    return true;
}

void requestShot(const std::wstring& path) { g.shotPath = path; }

void shutdown() {
    if (g.ctx) g.ctx->ClearState();
    g = State();
}

} // namespace j2mehost::d3d
