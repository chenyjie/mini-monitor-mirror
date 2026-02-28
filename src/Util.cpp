#include "Util.h"
#include <cstdarg>
#include <vector>

namespace
{
int64_t QpcFreq()
{
    static int64_t freq = [] {
        LARGE_INTEGER li{};
        QueryPerformanceFrequency(&li);
        return li.QuadPart;
    }();
    return freq;
}
}

namespace util
{
int64_t QpcNow()
{
    LARGE_INTEGER li{};
    QueryPerformanceCounter(&li);
    return li.QuadPart;
}

double QpcToMs(int64_t delta)
{
    return (1000.0 * static_cast<double>(delta)) / static_cast<double>(QpcFreq());
}

double QpcToSeconds(int64_t delta)
{
    return static_cast<double>(delta) / static_cast<double>(QpcFreq());
}

std::wstring FormatW(const wchar_t* fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    const int len = _vscwprintf(fmt, args);
    va_end(args);
    if (len <= 0) return L"";
    std::vector<wchar_t> buf(static_cast<size_t>(len) + 1);
    va_start(args, fmt);
    _vsnwprintf_s(buf.data(), buf.size(), _TRUNCATE, fmt, args);
    va_end(args);
    return std::wstring(buf.data());
}

std::wstring BoolToOnOff(bool v)
{
    return v ? L"ON" : L"OFF";
}
}
