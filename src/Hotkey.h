#pragma once
#include <Windows.h>

class Hotkey
{
public:
    bool Register(HWND hwnd);
    void Unregister(HWND hwnd);

    static constexpr int kHotkeyId = 1;
};
