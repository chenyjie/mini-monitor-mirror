#pragma once
#include <Windows.h>
#include <memory>
#include <string>
#include <vector>
#include "Window.h"
#include "Tray.h"
#include "Hotkey.h"
#include "Settings.h"
#include "D3DRenderer.h"
#include "DxgiCapture.h"

class App
{
public:
    bool Initialize(HINSTANCE hInst);
    int Run();
    void Shutdown();
    const std::wstring& LastError() const { return initError_; }

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    enum : UINT
    {
        WM_TRAY = WM_APP + 1,
        ID_TIMER_HOVER = 3001,
        ID_MENU_SHOW_HIDE = 1001,
        ID_MENU_TOPMOST = 1002,
        ID_MENU_LOCK_ASPECT = 1003,
        ID_MENU_SHOW_DEBUG = 1004,
        ID_MENU_CLICK_THROUGH = 1005,
        ID_MENU_OPACITY_100 = 1010,
        ID_MENU_OPACITY_90 = 1011,
        ID_MENU_OPACITY_80 = 1012,
        ID_MENU_OPACITY_70 = 1013,
        ID_MENU_OPACITY_60 = 1014,
        ID_MENU_EXIT = 1099,
        ID_MENU_DISPLAY_BASE = 2000
    };

    void BuildAndShowMenu(POINT pt);
    void OnCommand(UINT id);
    void ToggleVisible();
    void SetVisible(bool visible);
    void ApplyTopMost();
    void ApplyClickThrough();
    void ApplyOpacity();
    void RefreshWindowTitle();
    bool SelectDefaultDisplay();
    bool StartCaptureForSelected();
    void OnSizing(RECT* rc, UINT edge);
    void FitWindowToCaptureAspect();
    void ApplyTitleBar(bool visible);
    void UpdateTitleBarByCursor();

    HINSTANCE hInst_ = nullptr;
    Window window_;
    Tray tray_;
    Hotkey hotkey_;
    Settings settings_;

    std::unique_ptr<D3DRenderer> renderer_;
    std::unique_ptr<DxgiCapture> capture_;
    std::vector<DisplayInfo> displays_;
    int selectedDisplayIndex_ = -1;

    bool running_ = false;
    bool windowVisible_ = true;
    bool titleBarVisible_ = true;
    int64_t titleLastQpc_ = 0;
    std::wstring initError_;
};
