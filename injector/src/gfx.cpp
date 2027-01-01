#include "gfx.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

const char* kShader = R"(
struct Instance {
    float4 rect;
    float2 uv;
    uint fill;
    uint border;
    float radius;
    uint isGlyph;
    float power;
};

cbuffer Constants : register(b0) {
    float2 uScreen;
    float uBorderWidth;
    float uPad;
};

StructuredBuffer<Instance> gInstances : register(t0);
Texture2D<float4> gAtlas : register(t1);

struct PSIn {
    float4 pos : SV_Position;
    nointerpolation uint id : TEXCOORD0;
};

struct PSOut {
    float4 color : SV_Target0;
    float4 blend : SV_Target1;
};

float4 unpack(uint c) {
    float4 v = float4(c & 0xff, (c >> 8) & 0xff, (c >> 16) & 0xff, c >> 24) / 255.0;
    v.rgb = (v.rgb <= 0.04045) ? v.rgb / 12.92 : pow(max((v.rgb + 0.055) / 1.055, 0.0), 2.4);
    return v;
}

PSIn VSMain(uint vid : SV_VertexID, uint iid : SV_InstanceID) {
    float4 rect = gInstances[iid].rect;
    float2 p = rect.xy + float2(vid & 1, vid >> 1) * rect.zw;
    PSIn o;
    o.pos = float4(p.x / uScreen.x * 2.0 - 1.0, 1.0 - p.y / uScreen.y * 2.0, 0.0, 1.0);
    o.id = iid;
    return o;
}

PSOut PSMain(PSIn input) {
    Instance i = gInstances[input.id];
    float2 p = input.pos.xy;
    float4 fill = unpack(i.fill);
    PSOut o;

    if (i.isGlyph) {
        float3 cov = gAtlas.Load(int3(i.uv + p - i.rect.xy, 0)).rgb;
        float lum = dot(fill.rgb, float3(0.2126, 0.7152, 0.0722));
        cov = pow(max(cov, 0.0), lerp(0.72, 1.12, sqrt(lum))) * fill.a;
        float a = dot(cov, 1.0 / 3.0);
        o.color = float4(fill.rgb * cov, a);
        o.blend = float4(cov, a);
        return o;
    }

    float2 extent = i.rect.zw * 0.5;
    float r = min(i.radius, min(extent.x, extent.y));
    float2 d = abs(p - i.rect.xy - extent) - extent + r;
    float2 q = max(d, 0.0);
    float dist = pow(pow(q.x, i.power) + pow(q.y, i.power), 1.0 / i.power) + min(max(d.x, d.y), 0.0) - r;

    float4 color = float4(fill.rgb * fill.a, fill.a);
    float4 border = unpack(i.border);
    float4 edge = float4(border.rgb * border.a, border.a) + color * (1.0 - border.a);
    color = lerp(color, edge, saturate(dist + uBorderWidth + 0.5));
    color *= saturate(0.5 - dist);

    o.color = color;
    o.blend = color.aaaa;
    return o;
}
)";

template <class I>
struct Unowned : I {
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** out) override {
        if (riid == __uuidof(IUnknown) || riid == __uuidof(I)) {
            *out = static_cast<I*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
};

struct FontStream : Unowned<IDWriteFontFileStream> {
    const uint8_t* data = nullptr;
    UINT64 size = 0;

    HRESULT STDMETHODCALLTYPE ReadFileFragment(const void** start, UINT64 offset, UINT64 length, void** context) override {
        if (offset > size || length > size - offset) return E_FAIL;
        *start = data + offset;
        *context = nullptr;
        return S_OK;
    }
    void STDMETHODCALLTYPE ReleaseFileFragment(void*) override {}
    HRESULT STDMETHODCALLTYPE GetFileSize(UINT64* out) override { *out = size; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetLastWriteTime(UINT64* out) override { *out = 0; return S_OK; }
};

struct FontLoader : Unowned<IDWriteFontFileLoader> {
    FontStream stream;

    HRESULT STDMETHODCALLTYPE CreateStreamFromKey(const void*, UINT32, IDWriteFontFileStream** out) override {
        *out = &stream;
        return S_OK;
    }
};

struct FontEnumerator : Unowned<IDWriteFontFileEnumerator> {
    IDWriteFactory* factory = nullptr;
    IDWriteFontFileLoader* loader = nullptr;
    int index = 0;

    HRESULT STDMETHODCALLTYPE MoveNext(WINBOOL* hasFile) override {
        *hasFile = index++ == 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentFontFile(IDWriteFontFile** out) override {
        const uint32_t key = 1;
        return factory->CreateCustomFontFileReference(&key, sizeof(key), loader, out);
    }
};

struct CollectionLoader : Unowned<IDWriteFontCollectionLoader> {
    FontEnumerator files;

    HRESULT STDMETHODCALLTYPE CreateEnumeratorFromKey(IDWriteFactory* factory, const void*, UINT32,
                                                     IDWriteFontFileEnumerator** out) override {
        files.factory = factory;
        files.index = 0;
        *out = &files;
        return S_OK;
    }
};

FontLoader gFontLoader;
CollectionLoader gCollectionLoader;

struct PlacedGlyph {
    IDWriteFontFace* face;
    uint16_t index;
    float x, y, em;
};

struct GlyphCollector : Unowned<IDWriteTextRenderer> {
    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, WINBOOL* disabled) override {
        *disabled = FALSE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* m) override {
        *m = {1, 0, 0, 1, 0, 0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* ppd) override {
        *ppd = 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void* context, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE,
                                           const DWRITE_GLYPH_RUN* run, const DWRITE_GLYPH_RUN_DESCRIPTION*,
                                           IUnknown*) override {
        auto& out = *static_cast<std::vector<PlacedGlyph>*>(context);
        const bool rtl = run->bidiLevel & 1;
        for (UINT32 i = 0; i < run->glyphCount; ++i) {
            const float advance = run->glyphAdvances ? run->glyphAdvances[i] : 0.0f;
            const DWRITE_GLYPH_OFFSET offset = run->glyphOffsets ? run->glyphOffsets[i] : DWRITE_GLYPH_OFFSET{};
            if (rtl) x -= advance;
            const float gx = x + (rtl ? -offset.advanceOffset : offset.advanceOffset);
            out.push_back({run->fontFace, run->glyphIndices[i], gx, y - offset.ascenderOffset, run->fontEmSize});
            if (!rtl) x += advance;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, WINBOOL, WINBOOL, IUnknown*) override { return S_OK; }
};

}

bool GfxContext::Init(HWND hwnd, float dpiScale) {
    scale_ = dpiScale;
    RECT rc;
    GetClientRect(hwnd, &rc);
    widthPx_ = std::max<LONG>(1, rc.right);
    heightPx_ = std::max<LONG>(1, rc.bottom);
    ready_ = CreateDevice(hwnd) && CreateRenderTarget() && CreatePipeline() && CreateFonts();
    return ready_;
}

bool GfxContext::CreateDevice(HWND hwnd) {
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0};
    auto create = [&](D3D_DRIVER_TYPE type) {
        return SUCCEEDED(D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                           levels, 1, D3D11_SDK_VERSION, device_.Put(), nullptr, ctx_.Put()));
    };
    if (!create(D3D_DRIVER_TYPE_HARDWARE) && !create(D3D_DRIVER_TYPE_WARP)) return false;

    ComPtr<IDXGIDevice1> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    if (FAILED(device_->QueryInterface(__uuidof(IDXGIDevice1), reinterpret_cast<void**>(dxgiDevice.Put())))) return false;
    if (FAILED(dxgiDevice->GetAdapter(adapter.Put()))) return false;
    if (FAILED(adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(factory.Put())))) return false;
    dxgiDevice->SetMaximumFrameLatency(1);
    factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Width = widthPx_;
    desc.Height = heightPx_;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc = {1, 0};
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_NONE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    return SUCCEEDED(factory->CreateSwapChainForHwnd(device_.Get(), hwnd, &desc, nullptr, nullptr, swapChain_.Put()));
}

bool GfxContext::CreateRenderTarget() {
    ComPtr<ID3D11Texture2D> buffer;
    if (FAILED(swapChain_->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(buffer.Put())))) return false;
    D3D11_RENDER_TARGET_VIEW_DESC desc = {};
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    return SUCCEEDED(device_->CreateRenderTargetView(buffer.Get(), &desc, rtv_.Put()));
}

bool GfxContext::CreatePipeline() {
    ComPtr<ID3DBlob> vsCode, psCode;
    auto compile = [](const char* entry, const char* target, ID3DBlob** out) {
        return SUCCEEDED(D3DCompile(kShader, std::strlen(kShader), nullptr, nullptr, nullptr,
                                    entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, nullptr));
    };
    if (!compile("VSMain", "vs_5_0", vsCode.Put()) || !compile("PSMain", "ps_5_0", psCode.Put())) return false;
    if (FAILED(device_->CreateVertexShader(vsCode->GetBufferPointer(), vsCode->GetBufferSize(), nullptr, vs_.Put()))) return false;
    if (FAILED(device_->CreatePixelShader(psCode->GetBufferPointer(), psCode->GetBufferSize(), nullptr, ps_.Put()))) return false;

    D3D11_BLEND_DESC blend = {};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = D3D11_BLEND_INV_SRC1_COLOR;
    target.DestBlendAlpha = D3D11_BLEND_INV_SRC1_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device_->CreateBlendState(&blend, blend_.Put()))) return false;

    D3D11_BUFFER_DESC buffer = {};
    buffer.ByteWidth = 16;
    buffer.Usage = D3D11_USAGE_DYNAMIC;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    buffer.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&buffer, nullptr, constants_.Put()))) return false;

    buffer.ByteWidth = UINT(kMaxInstances * sizeof(Instance));
    buffer.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    buffer.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
    buffer.StructureByteStride = sizeof(Instance);
    if (FAILED(device_->CreateBuffer(&buffer, nullptr, instanceBuf_.Put()))) return false;
    if (FAILED(device_->CreateShaderResourceView(instanceBuf_.Get(), nullptr, instanceSrv_.Put()))) return false;

    D3D11_TEXTURE2D_DESC atlas = {};
    atlas.Width = atlas.Height = kAtlasSize;
    atlas.MipLevels = atlas.ArraySize = 1;
    atlas.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    atlas.SampleDesc = {1, 0};
    atlas.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(device_->CreateTexture2D(&atlas, nullptr, atlas_.Put()))) return false;
    return SUCCEEDED(device_->CreateShaderResourceView(atlas_.Get(), nullptr, atlasSrv_.Put()));
}

bool GfxContext::CreateFonts() {
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_.Put())))) return false;

    ComPtr<IDWriteFontCollection> system;
    UINT32 index = 0;
    WINBOOL exists = FALSE;
    if (SUCCEEDED(dwrite_->GetSystemFontCollection(system.Put())) &&
        SUCCEEDED(system->FindFamilyName(L"Segoe Fluent Icons", &index, &exists)) && exists) {
        iconFamily_ = L"Segoe Fluent Icons";
    }

    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(101), MAKEINTRESOURCEW(10));
    HGLOBAL memory = resource ? LoadResource(nullptr, resource) : nullptr;
    if (!memory) return true;

    gFontLoader.stream.data = static_cast<const uint8_t*>(LockResource(memory));
    gFontLoader.stream.size = SizeofResource(nullptr, resource);
    gCollectionLoader.files.loader = &gFontLoader;
    if (FAILED(dwrite_->RegisterFontFileLoader(&gFontLoader)) ||
        FAILED(dwrite_->RegisterFontCollectionLoader(&gCollectionLoader))) return true;

    const uint32_t key = 1;
    ComPtr<IDWriteFontFamily> family;
    ComPtr<IDWriteLocalizedStrings> names;
    wchar_t name[128] = {};
    if (SUCCEEDED(dwrite_->CreateCustomFontCollection(&gCollectionLoader, &key, sizeof(key), uiFonts_.Put())) &&
        SUCCEEDED(uiFonts_->GetFontFamily(0, family.Put())) &&
        SUCCEEDED(family->GetFamilyNames(names.Put())) &&
        SUCCEEDED(names->GetString(0, name, 128))) {
        uiFamily_ = name;
    } else {
        uiFonts_.Reset();
    }
    return true;
}

void GfxContext::Shutdown() {
    ready_ = false;
    glyphs_.clear();
    uiFonts_.Reset();
    if (dwrite_) {
        dwrite_->UnregisterFontCollectionLoader(&gCollectionLoader);
        dwrite_->UnregisterFontFileLoader(&gFontLoader);
        dwrite_.Reset();
    }
}

void GfxContext::Resize(uint32_t widthPx, uint32_t heightPx) {
    if (!ready_ || !widthPx || !heightPx) return;
    widthPx_ = widthPx;
    heightPx_ = heightPx;
    ctx_->OMSetRenderTargets(0, nullptr, nullptr);
    rtv_.Reset();
    swapChain_->ResizeBuffers(0, widthPx_, heightPx_, DXGI_FORMAT_UNKNOWN, 0);
    CreateRenderTarget();
}

void GfxContext::BeginFrame(uint32_t clearColor) {
    instances_.clear();
    float color[4] = {0, 0, 0, 1};
    for (int i = 0; i < 3; ++i) {
        const float c = ((clearColor >> (i * 8)) & 0xFF) / 255.0f;
        color[i] = c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
    }
    ctx_->ClearRenderTargetView(rtv_.Get(), color);
}

void GfxContext::EndFrame() {
    D3D11_MAPPED_SUBRESOURCE map = {};
    if (SUCCEEDED(ctx_->Map(constants_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        const float data[4] = {float(widthPx_), float(heightPx_), std::max(1.0f, std::round(scale_)), 0.0f};
        std::memcpy(map.pData, data, sizeof(data));
        ctx_->Unmap(constants_.Get(), 0);
    }

    const size_t count = std::min(instances_.size(), kMaxInstances);
    if (count && SUCCEEDED(ctx_->Map(instanceBuf_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &map))) {
        std::memcpy(map.pData, instances_.data(), count * sizeof(Instance));
        ctx_->Unmap(instanceBuf_.Get(), 0);
    }

    const D3D11_VIEWPORT viewport = {0, 0, float(widthPx_), float(heightPx_), 0, 1};
    ID3D11RenderTargetView* target = rtv_.Get();
    ID3D11Buffer* constants = constants_.Get();
    ID3D11ShaderResourceView* srvs[] = {instanceSrv_.Get(), atlasSrv_.Get()};

    ctx_->RSSetViewports(1, &viewport);
    ctx_->OMSetRenderTargets(1, &target, nullptr);
    ctx_->OMSetBlendState(blend_.Get(), nullptr, 0xFFFFFFFF);
    ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx_->VSSetShader(vs_.Get(), nullptr, 0);
    ctx_->VSSetConstantBuffers(0, 1, &constants);
    ctx_->VSSetShaderResources(0, 1, srvs);
    ctx_->PSSetShader(ps_.Get(), nullptr, 0);
    ctx_->PSSetConstantBuffers(0, 1, &constants);
    ctx_->PSSetShaderResources(0, 2, srvs);
    ctx_->DrawInstanced(4, UINT(count), 0, 0);
    swapChain_->Present(1, 0);
}

void GfxContext::DrawRect(float x, float y, float w, float h, uint32_t fill, float radius, uint32_t border, float power) {
    const float left = std::round(x * scale_);
    const float top = std::round(y * scale_);
    const float right = std::round((x + w) * scale_);
    const float bottom = std::round((y + h) * scale_);
    instances_.push_back({{left, top, right - left, bottom - top}, {}, fill, border, radius * scale_, 0, power});
}

void GfxContext::DrawText(const std::wstring& text, float x, float y, float w, float h,
                          float sizeDip, uint32_t color, FontKind kind) {
    const bool icon = kind == FontKind::Icon;
    ComPtr<IDWriteTextFormat> format;
    if (FAILED(dwrite_->CreateTextFormat(icon ? iconFamily_.c_str() : uiFamily_.c_str(),
                                         icon ? nullptr : uiFonts_.Get(), DWRITE_FONT_WEIGHT_NORMAL,
                                         DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                         sizeDip, L"en-US", format.Put()))) return;
    format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_->CreateTextLayout(text.c_str(), UINT32(text.size()), format.Get(), w, h, layout.Put()))) return;

    std::vector<PlacedGlyph> placed;
    GlyphCollector collector;
    layout->Draw(&placed, &collector, x, y);

    for (const auto& p : placed) {
        const float px = p.x * scale_ + 0.125f;
        const float left = std::floor(px);
        const Glyph& g = GetGlyph(p.face, p.index, p.em * scale_, int((px - left) * 4.0f) & 3);
        if (g.w <= 0.0f) continue;
        instances_.push_back({{left + g.x, std::round(p.y * scale_) + g.y, g.w, g.h}, {g.u, g.v}, color, 0, 0.0f, 1, 2.0f});
    }
}

const GfxContext::Glyph& GfxContext::GetGlyph(IDWriteFontFace* face, uint16_t index, float emPx, int phase) {
    const auto key = std::make_tuple(face, index, uint32_t(std::round(emPx * 4.0f)), phase);
    if (auto found = glyphs_.find(key); found != glyphs_.end()) return found->second;

    Glyph glyph;
    face->AddRef();
    *glyph.face.Put() = face;

    const float advance = 0.0f;
    const DWRITE_GLYPH_OFFSET offset = {};
    DWRITE_GLYPH_RUN run = {};
    run.fontFace = face;
    run.fontEmSize = std::get<2>(key) * 0.25f;
    run.glyphCount = 1;
    run.glyphIndices = &index;
    run.glyphAdvances = &advance;
    run.glyphOffsets = &offset;

    ComPtr<IDWriteGlyphRunAnalysis> analysis;
    RECT rc = {};
    if (SUCCEEDED(dwrite_->CreateGlyphRunAnalysis(&run, 1.0f, nullptr, DWRITE_RENDERING_MODE_CLEARTYPE_NATURAL_SYMMETRIC,
                                                  DWRITE_MEASURING_MODE_NATURAL, phase * 0.25f, 0.0f, analysis.Put())) &&
        SUCCEEDED(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_CLEARTYPE_3x1, &rc))) {
        const int w = rc.right - rc.left;
        const int h = rc.bottom - rc.top;
        std::vector<uint8_t> coverage(size_t(std::max(0, w)) * std::max(0, h) * 3);
        if (w > 0 && h > 0 && w < kAtlasSize && h < kAtlasSize &&
            SUCCEEDED(analysis->CreateAlphaTexture(DWRITE_TEXTURE_CLEARTYPE_3x1, &rc, coverage.data(), UINT32(coverage.size())))) {
            if (atlasX_ + w > kAtlasSize) {
                atlasX_ = 0;
                atlasY_ += atlasRowH_;
                atlasRowH_ = 0;
            }
            if (atlasY_ + h > kAtlasSize) {
                glyphs_.clear();
                atlasX_ = atlasY_ = atlasRowH_ = 0;
            }

            std::vector<uint32_t> pixels(size_t(w) * h);
            for (size_t i = 0; i < pixels.size(); ++i) {
                pixels[i] = coverage[i * 3] | (coverage[i * 3 + 1] << 8) | (coverage[i * 3 + 2] << 16);
            }
            const D3D11_BOX box = {UINT(atlasX_), UINT(atlasY_), 0, UINT(atlasX_ + w), UINT(atlasY_ + h), 1};
            ctx_->UpdateSubresource(atlas_.Get(), 0, &box, pixels.data(), UINT(w) * 4, 0);

            glyph.x = float(rc.left);
            glyph.y = float(rc.top);
            glyph.w = float(w);
            glyph.h = float(h);
            glyph.u = float(atlasX_);
            glyph.v = float(atlasY_);
            atlasX_ += w;
            atlasRowH_ = std::max(atlasRowH_, h);
        }
    }
    return glyphs_.emplace(key, glyph).first->second;
}
