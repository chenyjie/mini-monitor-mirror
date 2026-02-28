#pragma once
#include <Windows.h>
#include <wrl/client.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <atomic>
#include <thread>
#include <vector>
#include <string>
#include <mutex>
#include "D3DRenderer.h"

struct DisplayInfo
{
    int stableId = -1;
    UINT adapterIndex = 0;
    UINT outputIndex = 0;
    std::wstring name;
    std::wstring deviceName;
    bool isPrimary = false;
    RECT desktopRect{};
    int width = 0;
    int height = 0;
    int refreshHz = 60;
};

class DxgiCapture
{
public:
    bool Initialize(ID3D11Device* device, ID3D11DeviceContext* context, IDXGIFactory1* factory);
    static std::vector<DisplayInfo> EnumerateDisplays(IDXGIFactory1* factory);

    bool Start(const DisplayInfo& display);
    void Stop();
    bool SwitchDisplay(const DisplayInfo& display);

    FrameView LatestFrame() const;

    double CaptureFps() const { return captureFps_; }
    DisplayInfo CurrentDisplay() const { return current_; }

private:
    void WorkerLoop();
    bool CreateDuplicationLocked();
    bool CreateFrameSlotsLocked();
    void DestroyDuplicationLocked();

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory_;

    DisplayInfo current_{};
    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> duplication_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> slotTex_[2];
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> slotSrv_[2];

    std::atomic<int> latestIndex_{ -1 };
    std::atomic<int64_t> latestQpc_{ 0 };
    std::atomic<bool> reconnecting_{ true };

    std::atomic<bool> running_{ false };
    std::thread worker_;
    mutable std::mutex mutex_;

    int64_t fpsLastQpc_ = 0;
    int captureFrames_ = 0;
    std::atomic<double> captureFps_{ 0.0 };
};
