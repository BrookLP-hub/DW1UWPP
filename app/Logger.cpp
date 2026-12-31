#include "pch.h"
#include "Logger.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <mutex>

namespace Log {

static HANDLE g_file = INVALID_HANDLE_VALUE;
static std::mutex g_mutex;

static void debugOutput(const char* text) {
    if (::IsDebuggerPresent()) {
        ::OutputDebugStringA(text);
    }
}

void init() {
    std::wstring dir;
    try {
        dir = std::wstring(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
    } catch (winrt::hresult_error& e) {
        char msg[256];
        std::snprintf(msg, sizeof(msg), "dw1uwp: LocalFolder unavailable hr=0x%08lX\n",
                      (unsigned long)e.code().value);
        debugOutput(msg);
        return;
    }
    const std::wstring path = dir + L"\\dw1.log";
    g_file = ::CreateFile2(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                           CREATE_ALWAYS, nullptr);
    if (g_file == INVALID_HANDLE_VALUE) {
        debugOutput("dw1uwp: CreateFile2(dw1.log) failed\n");
    }
}

static char* stamp(char buf[32]) {
    SYSTEMTIME st;
    ::GetSystemTime(&st);
    std::snprintf(buf, 32, "%02u:%02u:%02u.%03u ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return buf;
}

void line(const char* fmt, ...) {
    char stampBuf[32];
    char msg[2048];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    std::lock_guard<std::mutex> lock(g_mutex);
    std::string out;
    out.reserve(std::strlen(msg) + 40);
    out += stamp(stampBuf);
    out += msg;
    out += "\n";

    debugOutput(out.c_str());
    if (g_file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        ::WriteFile(g_file, out.data(), (DWORD)out.size(), &written, nullptr);
        ::FlushFileBuffers(g_file);
    }
}

void hex(const char* what, unsigned long value) {
    line("%s = 0x%08lX (%lu)", what, value, value);
}

}
