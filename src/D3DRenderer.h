#pragma once
#include <Windows.h>
#include <wrl/client.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <string>

struct FrameView
{
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    int width = 0;
    int height = 0;
    int64_t captureQpc = 0;
    bool reconnecting = false;
};

class D3DRenderer
{
public:
    bool Initialize(HWND hwnd, UINT adapterIndex);
    void Cleanup();
    bool Resize(UINT w, UINT h);
    bool RecreateForAdapter(HWND hwnd, UINT adapterIndex);
    const std::wstring& LastError() const { return lastError_; }

    bool Render(const FrameView& frame, bool lockAspect);
    bool Present();

    ID3D11Device* Device() const { return device_.Get(); }
    ID3D11DeviceContext* Context() const { return context_.Get(); }
    IDXGIFactory1* Factory() const { return factory_.Get(); }

    double RenderFps() const { return renderFps_; }

private:
    bool CreateDevice(UINT adapterIndex);
    bool CreateSwapChain(HWND hwnd);
    bool CreatePipeline();
    void UpdateRenderFps();

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory_;
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swapchain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv_;

    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> inputLayout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vb_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;

    UINT width_ = 1;
    UINT height_ = 1;

    int64_t fpsLastQpc_ = 0;
    int renderFrames_ = 0;
    double renderFps_ = 0.0;
    std::wstring lastError_;
};
