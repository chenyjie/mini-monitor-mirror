#include "DxgiCapture.h"
#include "Util.h"
#include <algorithm>

using Microsoft::WRL::ComPtr;

bool DxgiCapture::Initialize(ID3D11Device* device, ID3D11DeviceContext* context, IDXGIFactory1* factory)
{
    device_ = device;
    context_ = context;
    factory_ = factory;
    return device_ && context_ && factory_;
}

std::vector<DisplayInfo> DxgiCapture::EnumerateDisplays(IDXGIFactory1* factory)
{
    std::vector<DisplayInfo> out;
    if (!factory) return out;

    int stable = 0;
    for (UINT ai = 0;; ++ai)
    {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(ai, adapter.GetAddressOf()) != S_OK) break;

        for (UINT oi = 0;; ++oi)
        {
            ComPtr<IDXGIOutput> output;
            if (adapter->EnumOutputs(oi, output.GetAddressOf()) != S_OK) break;

            DXGI_OUTPUT_DESC desc{};
            if (FAILED(output->GetDesc(&desc)) || !desc.AttachedToDesktop) continue;

            DisplayInfo di{};
            di.stableId = stable++;
            di.adapterIndex = ai;
            di.outputIndex = oi;
            di.deviceName = desc.DeviceName;
            di.name = util::FormatW(L"Display %d", di.stableId + 1);
            di.desktopRect = desc.DesktopCoordinates;
            di.width = di.desktopRect.right - di.desktopRect.left;
            di.height = di.desktopRect.bottom - di.desktopRect.top;
            di.isPrimary = (di.desktopRect.left == 0 && di.desktopRect.top == 0);

            DEVMODEW dm{};
            dm.dmSize = sizeof(dm);
            if (EnumDisplaySettingsW(desc.DeviceName, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1)
                di.refreshHz = static_cast<int>(dm.dmDisplayFrequency);

            out.push_back(di);
        }
    }

    return out;
}

bool DxgiCapture::Start(const DisplayInfo& display)
{
    Stop();
    current_ = display;
    running_ = true;
    reconnecting_ = true;
    fpsLastQpc_ = util::QpcNow();
    captureFrames_ = 0;
    worker_ = std::thread(&DxgiCapture::WorkerLoop, this);
    return true;
}

void DxgiCapture::Stop()
{
    running_ = false;
    if (worker_.joinable()) worker_.join();

    std::lock_guard<std::mutex> lock(mutex_);
    DestroyDuplicationLocked();
    slotTex_[0].Reset();
    slotTex_[1].Reset();
    slotSrv_[0].Reset();
    slotSrv_[1].Reset();
    latestIndex_ = -1;
    latestQpc_ = 0;
}

bool DxgiCapture::SwitchDisplay(const DisplayInfo& display)
{
    return Start(display);
}

bool DxgiCapture::CreateFrameSlotsLocked()
{
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(current_.width);
    td.Height = static_cast<UINT>(current_.height);
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.ArraySize = 1;
    td.MipLevels = 1;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;

    for (int i = 0; i < 2; ++i)
    {
        if (FAILED(device_->CreateTexture2D(&td, nullptr, slotTex_[i].ReleaseAndGetAddressOf()))) return false;
        if (FAILED(device_->CreateShaderResourceView(slotTex_[i].Get(), nullptr, slotSrv_[i].ReleaseAndGetAddressOf()))) return false;
    }
    return true;
}

bool DxgiCapture::CreateDuplicationLocked()
{
    DestroyDuplicationLocked();

    ComPtr<IDXGIAdapter1> adapter;
    if (factory_->EnumAdapters1(current_.adapterIndex, adapter.GetAddressOf()) != S_OK) return false;

    ComPtr<IDXGIOutput> output;
    if (adapter->EnumOutputs(current_.outputIndex, output.GetAddressOf()) != S_OK) return false;

    ComPtr<IDXGIOutput1> output1;
    if (FAILED(output.As(&output1))) return false;

    if (FAILED(output1->DuplicateOutput(device_.Get(), duplication_.ReleaseAndGetAddressOf())))
        return false;

    return CreateFrameSlotsLocked();
}

void DxgiCapture::DestroyDuplicationLocked()
{
    duplication_.Reset();
}

void DxgiCapture::WorkerLoop()
{
    while (running_)
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!duplication_ && !CreateDuplicationLocked())
            {
                reconnecting_ = true;
            }
            else
            {
                reconnecting_ = false;
            }
        }

        if (reconnecting_)
        {
            Sleep(700);
            continue;
        }

        DXGI_OUTDUPL_FRAME_INFO fi{};
        ComPtr<IDXGIResource> res;
        int timeout = 1000 / std::max(30, current_.refreshHz);
        timeout = std::max(5, std::min(33, timeout));
        const UINT timeoutMs = static_cast<UINT>(timeout);
        HRESULT hr = duplication_->AcquireNextFrame(timeoutMs, &fi, res.GetAddressOf());

        if (hr == DXGI_ERROR_WAIT_TIMEOUT) continue;
        if (hr == DXGI_ERROR_ACCESS_LOST || hr == DXGI_ERROR_INVALID_CALL)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            DestroyDuplicationLocked();
            reconnecting_ = true;
            Sleep(100);
            continue;
        }
        if (FAILED(hr)) continue;

        ComPtr<ID3D11Texture2D> frameTex;
        if (SUCCEEDED(res.As(&frameTex)))
        {
            int writeIndex = (latestIndex_.load() + 1) & 1;
            context_->CopyResource(slotTex_[writeIndex].Get(), frameTex.Get());
            latestIndex_ = writeIndex;
            latestQpc_ = util::QpcNow();

            ++captureFrames_;
            const int64_t now = util::QpcNow();
            if (util::QpcToSeconds(now - fpsLastQpc_) >= 1.0)
            {
                captureFps_ = static_cast<double>(captureFrames_) / util::QpcToSeconds(now - fpsLastQpc_);
                captureFrames_ = 0;
                fpsLastQpc_ = now;
            }
        }

        duplication_->ReleaseFrame();
    }
}

FrameView DxgiCapture::LatestFrame() const
{
    FrameView fv{};
    fv.reconnecting = reconnecting_.load();
    fv.captureQpc = latestQpc_.load();

    const int idx = latestIndex_.load();
    if (idx >= 0 && idx < 2)
    {
        fv.srv = slotSrv_[idx];
        fv.width = current_.width;
        fv.height = current_.height;
    }
    return fv;
}
