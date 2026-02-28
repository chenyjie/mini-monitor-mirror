#include "Settings.h"
#include <ShlObj.h>
#include <Shlwapi.h>
#include <string>

std::wstring Settings::IniPath() const
{
    wchar_t appData[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, appData);
    std::wstring dir = std::wstring(appData) + L"\\MiniMonitorMirror";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\settings.ini";
}

bool Settings::Load()
{
    const std::wstring ini = IniPath();
    topMost = GetPrivateProfileIntW(L"General", L"TopMost", topMost ? 1 : 0, ini.c_str()) != 0;
    lockAspect = GetPrivateProfileIntW(L"General", L"LockAspect", lockAspect ? 1 : 0, ini.c_str()) != 0;
    showDebug = GetPrivateProfileIntW(L"General", L"ShowDebug", showDebug ? 1 : 0, ini.c_str()) != 0;
    clickThrough = GetPrivateProfileIntW(L"General", L"ClickThrough", clickThrough ? 1 : 0, ini.c_str()) != 0;
    opacity = GetPrivateProfileIntW(L"General", L"Opacity", opacity, ini.c_str());
    if (opacity < 60) opacity = 60;
    if (opacity > 100) opacity = 100;
    selectedDisplayStableId = GetPrivateProfileIntW(L"General", L"SelectedDisplayStableId", -1, ini.c_str());

    windowRect.left = GetPrivateProfileIntW(L"Window", L"Left", windowRect.left, ini.c_str());
    windowRect.top = GetPrivateProfileIntW(L"Window", L"Top", windowRect.top, ini.c_str());
    windowRect.right = GetPrivateProfileIntW(L"Window", L"Right", windowRect.right, ini.c_str());
    windowRect.bottom = GetPrivateProfileIntW(L"Window", L"Bottom", windowRect.bottom, ini.c_str());
    return true;
}

void Settings::Save() const
{
    const std::wstring ini = IniPath();
    WritePrivateProfileStringW(L"General", L"TopMost", topMost ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"General", L"LockAspect", lockAspect ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"General", L"ShowDebug", showDebug ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"General", L"ClickThrough", clickThrough ? L"1" : L"0", ini.c_str());
    WritePrivateProfileStringW(L"General", L"SelectedDisplayStableId", std::to_wstring(selectedDisplayStableId).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"General", L"Opacity", std::to_wstring(opacity).c_str(), ini.c_str());

    WritePrivateProfileStringW(L"Window", L"Left", std::to_wstring(windowRect.left).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Top", std::to_wstring(windowRect.top).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Right", std::to_wstring(windowRect.right).c_str(), ini.c_str());
    WritePrivateProfileStringW(L"Window", L"Bottom", std::to_wstring(windowRect.bottom).c_str(), ini.c_str());
}
