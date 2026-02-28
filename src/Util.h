#pragma once
#include <Windows.h>
#include <string>

namespace util
{
int64_t QpcNow();
double QpcToMs(int64_t delta);
double QpcToSeconds(int64_t delta);
std::wstring FormatW(const wchar_t* fmt, ...);
std::wstring BoolToOnOff(bool v);
}
