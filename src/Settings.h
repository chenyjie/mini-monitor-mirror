#pragma once
#include <Windows.h>
#include <string>

class Settings
{
public:
    bool Load();
    void Save() const;

    bool topMost = false;
    bool lockAspect = true;
    bool showDebug = true;
    bool clickThrough = false;
    int opacity = 100; // 60~100
    int selectedDisplayStableId = -1;
    RECT windowRect{ 100, 100, 900, 600 };

private:
    std::wstring IniPath() const;
};
