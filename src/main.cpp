#include "App.h"
#include <Windows.h>
#include <string>

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    SetProcessDPIAware();

    App app;
    if (!app.Initialize(hInstance))
    {
        const std::wstring msg = app.LastError().empty()
            ? L"Initialization failed. Check DXGI/Desktop Duplication availability."
            : (L"Initialization failed: " + app.LastError());
        MessageBoxW(nullptr, msg.c_str(), L"MiniMonitorMirror", MB_ICONERROR);
        return -1;
    }

    return app.Run();
}
