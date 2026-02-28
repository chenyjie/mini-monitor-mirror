#include "App.h"
#include "Util.h"
#include <algorithm>
#include <cmath>
#include <windowsx.h>

bool App::Initialize(HINSTANCE hInst)
{
    initError_.clear();
    hInst_ = hInst;
    settings_.Load();

    if (!window_.Create(hInst_, this, L"MiniMonitorMirror", settings_.windowRect))
    {
        initError_ = util::FormatW(L"CreateWindow failed. Win32=%lu", GetLastError());
        return false;
    }
    window_.Show(SW_SHOW);
    // Requirement #2: hide title bar by default; show it only on hover.
    ApplyTitleBar(false);
    SetTimer(window_.Handle(), ID_TIMER_HOVER, 100, nullptr);

    renderer_ = std::make_unique<D3DRenderer>();
    capture_ = std::make_unique<DxgiCapture>();
    if (!renderer_ || !capture_)
    {
        initError_ = L"Failed to allocate renderer/capture objects.";
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIFactory1> enumFactory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(enumFactory.GetAddressOf()))))
    {
        initError_ = L"CreateDXGIFactory1 failed while enumerating displays.";
        return false;
    }
    displays_ = DxgiCapture::EnumerateDisplays(enumFactory.Get());
    if (displays_.empty())
    {
        initError_ = L"No attached desktop outputs found (EnumOutputs returned empty).";
        return false;
    }

    if (!SelectDefaultDisplay())
    {
        initError_ = L"Failed to select default display.";
        return false;
    }

    // Try preferred display first, then fallback to all others.
    bool started = false;
    std::wstring attempts;
    for (int pass = 0; pass < 2 && !started; ++pass)
    {
        for (int i = 0; i < static_cast<int>(displays_.size()) && !started; ++i)
        {
            if ((pass == 0 && i != selectedDisplayIndex_) || (pass == 1 && i == selectedDisplayIndex_))
                continue;
            selectedDisplayIndex_ = i;
            if (StartCaptureForSelected())
            {
                started = true;
                break;
            }
            attempts += util::FormatW(L"[Display %d (%s) failed: %s] ",
                i + 1, displays_[i].deviceName.c_str(), initError_.c_str());
        }
    }
    if (!started)
    {
        initError_ = L"Failed to initialize D3D11/DXGI Desktop Duplication on all displays. " + attempts;
        return false;
    }

    if (!tray_.Create(window_.Handle(), WM_TRAY, L"MiniMonitorMirror"))
    {
        // Non-fatal: app can still run without tray.
        initError_ = L"Tray icon creation failed (non-fatal).";
    }
    hotkey_.Register(window_.Handle()); // Non-fatal if occupied by other app.

    ApplyTopMost();
    ApplyClickThrough();
    ApplyOpacity();

    titleLastQpc_ = util::QpcNow();
    running_ = true;
    return true;
}

bool App::SelectDefaultDisplay()
{
    if (displays_.empty()) return false;

    for (size_t i = 0; i < displays_.size(); ++i)
    {
        if (displays_[i].stableId == settings_.selectedDisplayStableId)
        {
            selectedDisplayIndex_ = static_cast<int>(i);
            return true;
        }
    }

    auto it = std::find_if(displays_.begin(), displays_.end(), [](const DisplayInfo& d) { return !d.isPrimary; });
    selectedDisplayIndex_ = (it != displays_.end()) ? static_cast<int>(it - displays_.begin()) : 0;
    return true;
}

bool App::StartCaptureForSelected()
{
    if (selectedDisplayIndex_ < 0 || selectedDisplayIndex_ >= static_cast<int>(displays_.size())) return false;
    const DisplayInfo& d = displays_[selectedDisplayIndex_];

    UINT adapterIndex = d.adapterIndex;
    Microsoft::WRL::ComPtr<IDXGIFactory1> freshFactory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(freshFactory.GetAddressOf()))))
    {
        auto freshDisplays = DxgiCapture::EnumerateDisplays(freshFactory.Get());
        for (const auto& fd : freshDisplays)
        {
            if (fd.deviceName == d.deviceName)
            {
                adapterIndex = fd.adapterIndex;
                break;
            }
        }
    }

    if (!renderer_->RecreateForAdapter(window_.Handle(), adapterIndex))
    {
        initError_ = util::FormatW(L"Renderer init failed on adapter %u for %s. %s",
            adapterIndex, d.deviceName.c_str(), renderer_->LastError().c_str());
        return false;
    }
    if (!capture_->Initialize(renderer_->Device(), renderer_->Context(), renderer_->Factory()))
    {
        initError_ = L"Capture object initialize failed.";
        return false;
    }
    if (!capture_->Start(d))
    {
        initError_ = L"Capture thread start failed.";
        return false;
    }
    FitWindowToCaptureAspect();
    return true;
}

void App::FitWindowToCaptureAspect()
{
    if (!settings_.lockAspect) return;
    if (selectedDisplayIndex_ < 0 || selectedDisplayIndex_ >= static_cast<int>(displays_.size())) return;
    const DisplayInfo& d = displays_[selectedDisplayIndex_];
    if (d.width <= 0 || d.height <= 0) return;

    RECT wr{};
    RECT cr{};
    if (!GetWindowRect(window_.Handle(), &wr) || !GetClientRect(window_.Handle(), &cr)) return;

    const int ncW = (wr.right - wr.left) - (cr.right - cr.left);
    const int ncH = (wr.bottom - wr.top) - (cr.bottom - cr.top);
    const LONG clientW = std::max<LONG>(1, cr.right - cr.left);
    const double aspect = static_cast<double>(d.width) / static_cast<double>(d.height);
    const int targetClientH = std::max(1, static_cast<int>(std::lround(static_cast<double>(clientW) / aspect)));
    const int targetW = static_cast<int>(clientW) + ncW;
    const int targetH = targetClientH + ncH;

    SetWindowPos(window_.Handle(), nullptr, 0, 0, targetW, targetH,
        SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void App::Shutdown()
{
    settings_.selectedDisplayStableId = (selectedDisplayIndex_ >= 0) ? displays_[selectedDisplayIndex_].stableId : -1;
    GetWindowRect(window_.Handle(), &settings_.windowRect);
    settings_.Save();

    KillTimer(window_.Handle(), ID_TIMER_HOVER);
    hotkey_.Unregister(window_.Handle());
    tray_.Destroy(window_.Handle());

    if (capture_) capture_->Stop();
    if (renderer_) renderer_->Cleanup();
}

void App::ApplyTitleBar(bool visible)
{
    if (!window_.Handle()) return;
    if (titleBarVisible_ == visible) return;

    RECT wr{};
    RECT cr{};
    if (!GetWindowRect(window_.Handle(), &wr) || !GetClientRect(window_.Handle(), &cr)) return;
    const LONG desiredClientW = std::max<LONG>(1, cr.right - cr.left);
    const LONG desiredClientH = std::max<LONG>(1, cr.bottom - cr.top);
    const LONG_PTR exStyle = GetWindowLongPtrW(window_.Handle(), GWL_EXSTYLE);

    LONG_PTR style = GetWindowLongPtrW(window_.Handle(), GWL_STYLE);
    if (visible)
    {
        style |= (WS_CAPTION | WS_THICKFRAME);
    }
    else
    {
        style &= ~(WS_CAPTION | WS_THICKFRAME);
    }
    SetWindowLongPtrW(window_.Handle(), GWL_STYLE, style);

    RECT want{ 0, 0, desiredClientW, desiredClientH };
    AdjustWindowRectEx(&want, static_cast<DWORD>(style), FALSE, static_cast<DWORD>(exStyle));
    const int outW = static_cast<int>(std::max<LONG>(1, want.right - want.left));
    const int outH = static_cast<int>(std::max<LONG>(1, want.bottom - want.top));

    SetWindowPos(window_.Handle(), nullptr, wr.left, wr.top, outW, outH,
        SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    if (renderer_) renderer_->Resize(static_cast<UINT>(desiredClientW), static_cast<UINT>(desiredClientH));
    titleBarVisible_ = visible;
}

void App::UpdateTitleBarByCursor()
{
    if (!windowVisible_ || !window_.Handle()) return;
    POINT pt{};
    if (!GetCursorPos(&pt)) return;
    RECT wr{};
    if (!GetWindowRect(window_.Handle(), &wr)) return;
    const bool hover = PtInRect(&wr, pt) != FALSE;
    ApplyTitleBar(hover);
}

int App::Run()
{
    MSG msg{};
    while (running_)
    {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                running_ = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (!running_) break;

        if (windowVisible_)
        {
            const FrameView frame = capture_->LatestFrame();
            renderer_->Render(frame, settings_.lockAspect);
            renderer_->Present();
            RefreshWindowTitle();
        }
        else
        {
            WaitMessage();
        }
    }
    Shutdown();
    return 0;
}

void App::RefreshWindowTitle()
{
    const int64_t now = util::QpcNow();
    if (util::QpcToMs(now - titleLastQpc_) < 250.0) return;
    titleLastQpc_ = now;

    if (!settings_.showDebug)
    {
        SetWindowTextW(window_.Handle(), L"MiniMonitorMirror");
        return;
    }

    const DisplayInfo d = capture_->CurrentDisplay();
    const FrameView fv = capture_->LatestFrame();
    const double latencyMs = fv.captureQpc > 0 ? util::QpcToMs(now - fv.captureQpc) : 0.0;

    const std::wstring title = util::FormatW(
        L"MiniMonitorMirror | CapFPS: %.1f | RenFPS: %.1f | Lat: %.1fms | %s %dx%d @%dHz%s",
        capture_->CaptureFps(),
        renderer_->RenderFps(),
        latencyMs,
        d.name.c_str(),
        d.width, d.height, d.refreshHz,
        fv.reconnecting ? L" | Reconnecting..." : L"");

    SetWindowTextW(window_.Handle(), title.c_str());
}

void App::ToggleVisible()
{
    SetVisible(!windowVisible_);
}

void App::SetVisible(bool visible)
{
    windowVisible_ = visible;
    ShowWindow(window_.Handle(), visible ? SW_SHOW : SW_HIDE);
}

void App::ApplyTopMost()
{
    SetWindowPos(window_.Handle(),
        settings_.topMost ? HWND_TOPMOST : HWND_NOTOPMOST,
        0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void App::ApplyClickThrough()
{
    LONG_PTR ex = GetWindowLongPtrW(window_.Handle(), GWL_EXSTYLE);
    ex |= WS_EX_LAYERED;
    if (settings_.clickThrough) ex |= WS_EX_TRANSPARENT;
    else ex &= ~WS_EX_TRANSPARENT;
    SetWindowLongPtrW(window_.Handle(), GWL_EXSTYLE, ex);
}

void App::ApplyOpacity()
{
    LONG_PTR ex = GetWindowLongPtrW(window_.Handle(), GWL_EXSTYLE);
    ex |= WS_EX_LAYERED;
    SetWindowLongPtrW(window_.Handle(), GWL_EXSTYLE, ex);
    BYTE alpha = static_cast<BYTE>((settings_.opacity * 255) / 100);
    SetLayeredWindowAttributes(window_.Handle(), 0, alpha, LWA_ALPHA);
}

void App::BuildAndShowMenu(POINT pt)
{
    HMENU menu = CreatePopupMenu();
    HMENU displayMenu = CreatePopupMenu();

    for (size_t i = 0; i < displays_.size(); ++i)
    {
        const auto& d = displays_[i];
        const std::wstring txt = util::FormatW(L"%s (%dx%d @%dHz)%s",
            d.name.c_str(), d.width, d.height, d.refreshHz, d.isPrimary ? L" [Primary]" : L"");
        AppendMenuW(displayMenu, MF_STRING | ((static_cast<int>(i) == selectedDisplayIndex_) ? MF_CHECKED : 0),
            ID_MENU_DISPLAY_BASE + static_cast<UINT>(i), txt.c_str());
    }

    AppendMenuW(menu, MF_STRING, ID_MENU_SHOW_HIDE, windowVisible_ ? L"Hide" : L"Show");
    AppendMenuW(menu, MF_STRING | (settings_.topMost ? MF_CHECKED : 0), ID_MENU_TOPMOST, L"Always on Top");
    AppendMenuW(menu, MF_STRING | (settings_.lockAspect ? MF_CHECKED : 0), ID_MENU_LOCK_ASPECT, L"Lock Aspect Ratio");
    AppendMenuW(menu, MF_STRING | (settings_.showDebug ? MF_CHECKED : 0), ID_MENU_SHOW_DEBUG, L"Show Debug Info");
    AppendMenuW(menu, MF_STRING | (settings_.clickThrough ? MF_CHECKED : 0), ID_MENU_CLICK_THROUGH, L"Click-through");

    HMENU opacityMenu = CreatePopupMenu();
    AppendMenuW(opacityMenu, MF_STRING | (settings_.opacity == 100 ? MF_CHECKED : 0), ID_MENU_OPACITY_100, L"100%");
    AppendMenuW(opacityMenu, MF_STRING | (settings_.opacity == 90 ? MF_CHECKED : 0), ID_MENU_OPACITY_90, L"90%");
    AppendMenuW(opacityMenu, MF_STRING | (settings_.opacity == 80 ? MF_CHECKED : 0), ID_MENU_OPACITY_80, L"80%");
    AppendMenuW(opacityMenu, MF_STRING | (settings_.opacity == 70 ? MF_CHECKED : 0), ID_MENU_OPACITY_70, L"70%");
    AppendMenuW(opacityMenu, MF_STRING | (settings_.opacity == 60 ? MF_CHECKED : 0), ID_MENU_OPACITY_60, L"60%");
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(opacityMenu), L"Opacity");

    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(displayMenu), L"Select Capture Display");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_MENU_EXIT, L"Exit");

    SetForegroundWindow(window_.Handle());
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, window_.Handle(), nullptr);
    if (cmd) OnCommand(cmd);

    DestroyMenu(menu);
}

void App::OnCommand(UINT id)
{
    if (id == ID_MENU_SHOW_HIDE) ToggleVisible();
    else if (id == ID_MENU_TOPMOST) { settings_.topMost = !settings_.topMost; ApplyTopMost(); }
    else if (id == ID_MENU_LOCK_ASPECT) settings_.lockAspect = !settings_.lockAspect;
    else if (id == ID_MENU_SHOW_DEBUG) settings_.showDebug = !settings_.showDebug;
    else if (id == ID_MENU_CLICK_THROUGH) { settings_.clickThrough = !settings_.clickThrough; ApplyClickThrough(); }
    else if (id == ID_MENU_OPACITY_100) { settings_.opacity = 100; ApplyOpacity(); }
    else if (id == ID_MENU_OPACITY_90) { settings_.opacity = 90; ApplyOpacity(); }
    else if (id == ID_MENU_OPACITY_80) { settings_.opacity = 80; ApplyOpacity(); }
    else if (id == ID_MENU_OPACITY_70) { settings_.opacity = 70; ApplyOpacity(); }
    else if (id == ID_MENU_OPACITY_60) { settings_.opacity = 60; ApplyOpacity(); }
    else if (id == ID_MENU_EXIT) { running_ = false; PostQuitMessage(0); }
    else if (id >= ID_MENU_DISPLAY_BASE && id < ID_MENU_DISPLAY_BASE + 256)
    {
        const int idx = static_cast<int>(id - ID_MENU_DISPLAY_BASE);
        if (idx >= 0 && idx < static_cast<int>(displays_.size()) && idx != selectedDisplayIndex_)
        {
            selectedDisplayIndex_ = idx;
            StartCaptureForSelected();
        }
    }
}

void App::OnSizing(RECT* rc, UINT edge)
{
    if (!settings_.lockAspect) return;

    FrameView fv = capture_->LatestFrame();
    if (fv.width <= 0 || fv.height <= 0) return;
    const double aspect = static_cast<double>(fv.width) / static_cast<double>(fv.height);

    RECT wr{};
    RECT cr{};
    if (!GetWindowRect(window_.Handle(), &wr) || !GetClientRect(window_.Handle(), &cr)) return;
    const int ncW = (wr.right - wr.left) - (cr.right - cr.left);
    const int ncH = (wr.bottom - wr.top) - (cr.bottom - cr.top);

    int outW = rc->right - rc->left;
    int outH = rc->bottom - rc->top;
    if (outW <= ncW || outH <= ncH) return;

    int clientW = outW - ncW;
    int clientH = outH - ncH;

    switch (edge)
    {
    case WMSZ_LEFT:
    case WMSZ_RIGHT:
    case WMSZ_BOTTOMLEFT:
    case WMSZ_BOTTOMRIGHT:
    case WMSZ_TOPLEFT:
    case WMSZ_TOPRIGHT:
        clientH = std::max(1, static_cast<int>(std::lround(static_cast<double>(clientW) / aspect)));
        outH = clientH + ncH;
        rc->bottom = rc->top + outH;
        break;
    case WMSZ_TOP:
    case WMSZ_BOTTOM:
        clientW = std::max(1, static_cast<int>(std::lround(static_cast<double>(clientH) * aspect)));
        outW = clientW + ncW;
        rc->right = rc->left + outW;
        break;
    default:
        break;
    }
}

LRESULT App::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_NCHITTEST:
        if (!titleBarVisible_ && !settings_.clickThrough)
        {
            const LRESULT base = DefWindowProcW(hwnd, msg, wParam, lParam);
            if (base == HTCLIENT)
            {
                POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
                RECT wr{};
                GetWindowRect(hwnd, &wr);
                const int border = 8;
                const bool left = pt.x < wr.left + border;
                const bool right = pt.x >= wr.right - border;
                const bool top = pt.y < wr.top + border;
                const bool bottom = pt.y >= wr.bottom - border;

                if (top && left) return HTTOPLEFT;
                if (top && right) return HTTOPRIGHT;
                if (bottom && left) return HTBOTTOMLEFT;
                if (bottom && right) return HTBOTTOMRIGHT;
                if (left) return HTLEFT;
                if (right) return HTRIGHT;
                if (top) return HTTOP;
                if (bottom) return HTBOTTOM;
                return HTCAPTION; // Drag window from client area when title bar is hidden.
            }
            return base;
        }
        break;

    case WM_TIMER:
        if (wParam == ID_TIMER_HOVER) UpdateTitleBarByCursor();
        return 0;

    case WM_MOUSEMOVE:
    case WM_NCMOUSEMOVE:
        UpdateTitleBarByCursor();
        break;

    case WM_SIZE:
        if (renderer_) renderer_->Resize(LOWORD(lParam), HIWORD(lParam));
        return 0;

    case WM_SIZING:
        OnSizing(reinterpret_cast<RECT*>(lParam), static_cast<UINT>(wParam));
        return TRUE;

    case WM_HOTKEY:
        if (wParam == Hotkey::kHotkeyId) ToggleVisible();
        return 0;

    case WM_COMMAND:
        OnCommand(LOWORD(wParam));
        return 0;

    case WM_CONTEXTMENU:
    {
        POINT pt{ GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        if (pt.x == -1 && pt.y == -1) GetCursorPos(&pt);
        BuildAndShowMenu(pt);
        return 0;
    }

    case WM_TRAY:
        if (LOWORD(lParam) == WM_LBUTTONUP) ToggleVisible();
        else if (LOWORD(lParam) == WM_RBUTTONUP || LOWORD(lParam) == WM_CONTEXTMENU)
        {
            POINT pt{};
            GetCursorPos(&pt);
            BuildAndShowMenu(pt);
        }
        return 0;

    case WM_CLOSE:
        running_ = false;
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
