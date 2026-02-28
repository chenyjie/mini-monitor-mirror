#include "D3DRenderer.h"
#include "Util.h"
#include <algorithm>
#include <d3d11_4.h>
#include <d3dcompiler.h>

using Microsoft::WRL::ComPtr;

namespace
{
struct Vertex
{
    float x, y, z;
    float u, v;
};

constexpr const char* kVsSrc = R"(
struct VSIn { float3 pos : POSITION; float2 uv : TEXCOORD0; };
struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };
VSOut main(VSIn i){ VSOut o; o.pos=float4(i.pos,1); o.uv=i.uv; return o; }
)";

constexpr const char* kPsSrc = R"(
Texture2D tex0 : register(t0);
SamplerState samp0 : register(s0);
float4 main(float4 pos:SV_POSITION, float2 uv:TEXCOORD0) : SV_TARGET
{
    return tex0.Sample(samp0, uv);
}
)";
}

bool D3DRenderer::Initialize(HWND hwnd, UINT adapterIndex)
{
    lastError_.clear();
    const HRESULT hrFactory = CreateDXGIFactory1(IID_PPV_ARGS(factory_.ReleaseAndGetAddressOf()));
    if (FAILED(hrFactory))
    {
        lastError_ = util::FormatW(L"CreateDXGIFactory1 failed. hr=0x%08X", static_cast<unsigned>(hrFactory));
        return false;
    }
    if (!CreateDevice(adapterIndex)) return false;
    if (!CreateSwapChain(hwnd))
    {
        lastError_ = L"CreateSwapChainForHwnd failed.";
        return false;
    }
    if (!CreatePipeline())
    {
        lastError_ = L"Create D3D pipeline/shaders failed.";
        return false;
    }
    fpsLastQpc_ = util::QpcNow();
    return true;
}

bool D3DRenderer::CreateDevice(UINT adapterIndex)
{
    ComPtr<IDXGIAdapter1> adapter;
    const HRESULT hrEnum = factory_->EnumAdapters1(adapterIndex, adapter.GetAddressOf());
    if (hrEnum != S_OK)
    {
        lastError_ = util::FormatW(L"EnumAdapters1(%u) failed. hr=0x%08X", adapterIndex, static_cast<unsigned>(hrEnum));
        return false;
    }

    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#if defined(_DEBUG)
    const UINT debugFlags = flags | D3D11_CREATE_DEVICE_DEBUG;
#else
    const UINT debugFlags = flags;
#endif

    D3D_FEATURE_LEVEL level{};
    HRESULT hr = D3D11CreateDevice(
        adapter.Get(),
        D3D_DRIVER_TYPE_UNKNOWN,
        nullptr,
        debugFlags,
        nullptr,
        0,
        D3D11_SDK_VERSION,
        device_.ReleaseAndGetAddressOf(),
        &level,
        context_.ReleaseAndGetAddressOf());

    if (FAILED(hr))
    {
        hr = D3D11CreateDevice(
            adapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            flags,
            nullptr,
            0,
            D3D11_SDK_VERSION,
            device_.ReleaseAndGetAddressOf(),
            &level,
            context_.ReleaseAndGetAddressOf());
        if (FAILED(hr))
        {
            lastError_ = util::FormatW(L"D3D11CreateDevice failed. hr=0x%08X", static_cast<unsigned>(hr));
            return false;
        }
    }

    ComPtr<ID3D11Multithread> mt;
    if (SUCCEEDED(context_.As(&mt)))
    {
        // Capture thread + render loop both touch immediate context.
        mt->SetMultithreadProtected(TRUE);
    }
    return true;
}

bool D3DRenderer::CreateSwapChain(HWND hwnd)
{
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const LONG clientW = rc.right - rc.left;
    const LONG clientH = rc.bottom - rc.top;
    width_ = static_cast<UINT>(std::max<LONG>(1, clientW));
    height_ = static_cast<UINT>(std::max<LONG>(1, clientH));

    ComPtr<IDXGIFactory2> factory2;
    if (FAILED(factory_.As(&factory2))) return false;

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = width_;
    sd.Height = height_;
    sd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Scaling = DXGI_SCALING_STRETCH;

    if (FAILED(factory2->CreateSwapChainForHwnd(device_.Get(), hwnd, &sd, nullptr, nullptr, swapchain_.ReleaseAndGetAddressOf())))
        return false;

    ComPtr<ID3D11Texture2D> bb;
    if (FAILED(swapchain_->GetBuffer(0, IID_PPV_ARGS(bb.GetAddressOf())))) return false;
    if (FAILED(device_->CreateRenderTargetView(bb.Get(), nullptr, rtv_.ReleaseAndGetAddressOf()))) return false;
    return true;
}

bool D3DRenderer::CreatePipeline()
{
    ComPtr<ID3DBlob> vsBlob, psBlob, err;
    if (FAILED(D3DCompile(kVsSrc, strlen(kVsSrc), nullptr, nullptr, nullptr, "main", "vs_5_0", 0, 0, vsBlob.GetAddressOf(), err.GetAddressOf())))
        return false;
    if (FAILED(D3DCompile(kPsSrc, strlen(kPsSrc), nullptr, nullptr, nullptr, "main", "ps_5_0", 0, 0, psBlob.GetAddressOf(), err.GetAddressOf())))
        return false;

    if (FAILED(device_->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, vs_.ReleaseAndGetAddressOf())))
        return false;
    if (FAILED(device_->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, ps_.ReleaseAndGetAddressOf())))
        return false;

    D3D11_INPUT_ELEMENT_DESC il[] = {
        {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
        {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}
    };
    if (FAILED(device_->CreateInputLayout(il, ARRAYSIZE(il), vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), inputLayout_.ReleaseAndGetAddressOf())))
        return false;

    D3D11_BUFFER_DESC bd{};
    bd.ByteWidth = sizeof(Vertex) * 6;
    bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device_->CreateBuffer(&bd, nullptr, vb_.ReleaseAndGetAddressOf()))) return false;

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    if (FAILED(device_->CreateSamplerState(&sd, sampler_.ReleaseAndGetAddressOf()))) return false;

    return true;
}

bool D3DRenderer::Resize(UINT w, UINT h)
{
    width_ = std::max(1u, w);
    height_ = std::max(1u, h);
    if (!swapchain_) return false;
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    rtv_.Reset();
    if (FAILED(swapchain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, 0))) return false;
    ComPtr<ID3D11Texture2D> bb;
    if (FAILED(swapchain_->GetBuffer(0, IID_PPV_ARGS(bb.GetAddressOf())))) return false;
    if (FAILED(device_->CreateRenderTargetView(bb.Get(), nullptr, rtv_.ReleaseAndGetAddressOf()))) return false;
    return true;
}

bool D3DRenderer::Render(const FrameView& frame, bool lockAspect)
{
    (void)lockAspect;
    if (!rtv_) return false;

    const float clearColor[4] = { 0, 0, 0, 1 };
    context_->OMSetRenderTargets(1, rtv_.GetAddressOf(), nullptr);
    context_->ClearRenderTargetView(rtv_.Get(), clearColor);

    if (!frame.srv) return true;

    float vpX = 0, vpY = 0, vpW = static_cast<float>(width_), vpH = static_cast<float>(height_);

    D3D11_VIEWPORT vp{};
    vp.TopLeftX = vpX;
    vp.TopLeftY = vpY;
    vp.Width = std::max(1.0f, vpW);
    vp.Height = std::max(1.0f, vpH);
    vp.MinDepth = 0.f;
    vp.MaxDepth = 1.f;
    context_->RSSetViewports(1, &vp);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context_->Map(vb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        // Full mapping without crop. Window aspect is maintained by sizing logic.
        float u0 = 0.0f, u1 = 1.0f, v0 = 0.0f, v1 = 1.0f;
        auto* v = reinterpret_cast<Vertex*>(mapped.pData);
        v[0] = { -1, -1, 0, u0, v1 };
        v[1] = { -1,  1, 0, u0, v0 };
        v[2] = {  1,  1, 0, u1, v0 };
        v[3] = { -1, -1, 0, u0, v1 };
        v[4] = {  1,  1, 0, u1, v0 };
        v[5] = {  1, -1, 0, u1, v1 };
        context_->Unmap(vb_.Get(), 0);
    }

    const UINT stride = sizeof(Vertex), offset = 0;
    context_->IASetVertexBuffers(0, 1, vb_.GetAddressOf(), &stride, &offset);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->IASetInputLayout(inputLayout_.Get());
    context_->VSSetShader(vs_.Get(), nullptr, 0);
    context_->PSSetShader(ps_.Get(), nullptr, 0);
    context_->PSSetShaderResources(0, 1, frame.srv.GetAddressOf());
    context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());
    context_->Draw(6, 0);

    ID3D11ShaderResourceView* nullSrv = nullptr;
    context_->PSSetShaderResources(0, 1, &nullSrv);

    UpdateRenderFps();
    return true;
}

bool D3DRenderer::Present()
{
    if (!swapchain_) return false;
    // VSync=1 keeps render cadence stable and avoids busy loop.
    return SUCCEEDED(swapchain_->Present(1, 0));
}

void D3DRenderer::UpdateRenderFps()
{
    ++renderFrames_;
    const int64_t now = util::QpcNow();
    if (util::QpcToSeconds(now - fpsLastQpc_) >= 1.0)
    {
        renderFps_ = static_cast<double>(renderFrames_) / util::QpcToSeconds(now - fpsLastQpc_);
        renderFrames_ = 0;
        fpsLastQpc_ = now;
    }
}

bool D3DRenderer::RecreateForAdapter(HWND hwnd, UINT adapterIndex)
{
    Cleanup();
    return Initialize(hwnd, adapterIndex);
}

void D3DRenderer::Cleanup()
{
    if (context_) context_->ClearState();
    sampler_.Reset();
    vb_.Reset();
    inputLayout_.Reset();
    ps_.Reset();
    vs_.Reset();
    rtv_.Reset();
    swapchain_.Reset();
    context_.Reset();
    device_.Reset();
    factory_.Reset();
}
