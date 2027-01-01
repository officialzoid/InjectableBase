#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <dwrite.h>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>

template <typename T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(const ComPtr& o) : ptr_(o.ptr_) { if (ptr_) ptr_->AddRef(); }
    ~ComPtr() { Reset(); }
    ComPtr& operator=(const ComPtr&) = delete;
    T* Get() const { return ptr_; }
    T* operator->() const { return ptr_; }
    T** Put() { Reset(); return &ptr_; }
    explicit operator bool() const { return ptr_ != nullptr; }
    void Reset() { if (ptr_) { ptr_->Release(); ptr_ = nullptr; } }

private:
    T* ptr_ = nullptr;
};

constexpr uint32_t Rgb(uint32_t rgb) {
    return ((rgb >> 16) & 0xFF) | (rgb & 0xFF00) | ((rgb & 0xFF) << 16) | 0xFF000000;
}

enum class FontKind { UI, Icon };

class GfxContext {
public:
    bool Init(HWND hwnd, float dpiScale);
    void Shutdown();
    bool IsReady() const { return ready_; }
    void Resize(uint32_t widthPx, uint32_t heightPx);
    void SetDpiScale(float dpiScale) { scale_ = dpiScale; }
    float WidthDip() const { return widthPx_ / scale_; }
    float HeightDip() const { return heightPx_ / scale_; }

    void BeginFrame(uint32_t clearColor);
    void EndFrame();
    void DrawRect(float x, float y, float w, float h, uint32_t fill,
                  float radius = 0.0f, uint32_t border = 0, float power = 2.0f);
    void DrawText(const std::wstring& text, float x, float y, float w, float h,
                  float sizeDip, uint32_t color, FontKind kind = FontKind::UI);

private:
    struct Instance {
        float rect[4];
        float uv[2];
        uint32_t fill;
        uint32_t border;
        float radius;
        uint32_t isGlyph;
        float power;
    };

    struct Glyph {
        ComPtr<IDWriteFontFace> face;
        float x = 0, y = 0, w = 0, h = 0, u = 0, v = 0;
    };

    static constexpr int kAtlasSize = 1024;
    static constexpr size_t kMaxInstances = 4096;

    bool CreateDevice(HWND hwnd);
    bool CreateRenderTarget();
    bool CreatePipeline();
    bool CreateFonts();
    const Glyph& GetGlyph(IDWriteFontFace* face, uint16_t index, float emPx, int phase);

    bool ready_ = false;
    uint32_t widthPx_ = 1;
    uint32_t heightPx_ = 1;
    float scale_ = 1.0f;

    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> ctx_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<ID3D11RenderTargetView> rtv_;
    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> ps_;
    ComPtr<ID3D11BlendState> blend_;
    ComPtr<ID3D11Buffer> constants_;
    ComPtr<ID3D11Buffer> instanceBuf_;
    ComPtr<ID3D11ShaderResourceView> instanceSrv_;
    ComPtr<ID3D11Texture2D> atlas_;
    ComPtr<ID3D11ShaderResourceView> atlasSrv_;

    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IDWriteFontCollection> uiFonts_;
    std::wstring uiFamily_ = L"Segoe UI";
    std::wstring iconFamily_ = L"Segoe MDL2 Assets";

    std::vector<Instance> instances_;
    std::map<std::tuple<IDWriteFontFace*, uint16_t, uint32_t, int>, Glyph> glyphs_;
    int atlasX_ = 0;
    int atlasY_ = 0;
    int atlasRowH_ = 0;
};
