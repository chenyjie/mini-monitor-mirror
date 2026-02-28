#include "Hotkey.h"

bool Hotkey::Register(HWND hwnd)
{
    return RegisterHotKey(hwnd, kHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'M') != FALSE;
}

void Hotkey::Unregister(HWND hwnd)
{
    UnregisterHotKey(hwnd, kHotkeyId);
}
