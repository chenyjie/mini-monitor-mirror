#pragma once
#include <Windows.h>
#include <string>

class App;

class Window
{
public:
    bool Create(HINSTANCE hInst, App* app, const wchar_t* title, const RECT& rc);
    void Show(int cmdShow);
    HWND Handle() const { return hwnd_; }

private:
    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    HWND hwnd_ = nullptr;
};
