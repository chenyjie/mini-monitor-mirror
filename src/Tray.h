#pragma once
#include <Windows.h>
#include <shellapi.h>
#include <string>

class Tray
{
public:
    bool Create(HWND hwnd, UINT callbackMsg, const std::wstring& tip);
    void Destroy(HWND hwnd);
    void UpdateTip(HWND hwnd, const std::wstring& tip);

private:
    NOTIFYICONDATAW nid_{};
    bool created_ = false;
};
