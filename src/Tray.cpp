#include "Tray.h"
#include <shellapi.h>

bool Tray::Create(HWND hwnd, UINT callbackMsg, const std::wstring& tip)
{
    nid_ = {};
    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = hwnd;
    nid_.uID = 1;
    nid_.uVersion = NOTIFYICON_VERSION_4;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = callbackMsg;
    nid_.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wcsncpy_s(nid_.szTip, tip.c_str(), _TRUNCATE);

    if (!Shell_NotifyIconW(NIM_ADD, &nid_)) return false;
    Shell_NotifyIconW(NIM_SETVERSION, &nid_);
    created_ = true;
    return true;
}

void Tray::Destroy(HWND hwnd)
{
    if (!created_) return;
    nid_.hWnd = hwnd;
    Shell_NotifyIconW(NIM_DELETE, &nid_);
    created_ = false;
}

void Tray::UpdateTip(HWND hwnd, const std::wstring& tip)
{
    if (!created_) return;
    nid_.hWnd = hwnd;
    nid_.uFlags = NIF_TIP;
    wcsncpy_s(nid_.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}
