#include "pch.h"
#include "RuntimeProbe.h"
#include "DiscProbe.h"
#include "GraphicsProbe.h"
#include "Logger.h"

#include <cstdio>
#include <exception>
#include <string>

namespace {

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n : 0), '\0');
    if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}

void status(RuntimeProbe::StatusHandler handler, const std::string& text) {
    if (handler) handler(text);
}

bool writeResult(const std::wstring& localState, const std::string& text) {
    if (localState.empty()) return false;
    const std::wstring path = localState + L"\\dw1-result.txt";
    HANDLE file = ::CreateFile2(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                CREATE_ALWAYS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        LOGERR("CreateFile2(dw1-result.txt)");
        return false;
    }
    const std::string out = text + "\n";
    DWORD written = 0;
    const BOOL ok = ::WriteFile(file, out.data(), (DWORD)out.size(), &written, nullptr);
    ::FlushFileBuffers(file);
    ::CloseHandle(file);
    if (!ok || written != out.size()) {
        LOGERR("WriteFile(dw1-result.txt)");
        return false;
    }
    return true;
}

void fail(const std::wstring& localState, RuntimeProbe::StatusHandler handler,
          const std::string& reason) {
    const std::string marker = "DW1UWP-FATAL: " + reason;
    LOG("%s", marker.c_str());
    writeResult(localState, marker);
    status(handler, marker);
    LOG("=== DW1UWP runtime probe end: FAIL ===");
}

bool probeLocalState(const std::wstring& localState) {
    const std::wstring path = localState + L"\\dw1-write-test.tmp";
    const char payload[] = "dw1uwp-localstate-ok\n";
    char readBack[sizeof(payload)]{};

    HANDLE file = ::CreateFile2(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                CREATE_ALWAYS, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        LOGERR("CreateFile2(dw1-write-test.tmp) write");
        return false;
    }
    DWORD written = 0;
    const BOOL writeOk = ::WriteFile(file, payload, (DWORD)sizeof(payload), &written, nullptr);
    ::FlushFileBuffers(file);
    ::CloseHandle(file);
    if (!writeOk || written != sizeof(payload)) {
        LOGERR("WriteFile(dw1-write-test.tmp)");
        return false;
    }

    file = ::CreateFile2(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                         OPEN_EXISTING, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        LOGERR("CreateFile2(dw1-write-test.tmp) read");
        return false;
    }
    DWORD read = 0;
    const BOOL readOk = ::ReadFile(file, readBack, (DWORD)sizeof(readBack), &read, nullptr);
    ::CloseHandle(file);
    if (!readOk || read != sizeof(payload) || std::string(readBack, read) != std::string(payload, sizeof(payload))) {
        LOGERR("ReadFile(dw1-write-test.tmp)");
        return false;
    }
    return true;
}

}

namespace RuntimeProbe {

void run(const std::wstring& localState, const GraphicsProbe::Result& graphics,
         StatusHandler statusHandler) {
    std::wstring stateDir = localState;
    try {
        LOG("=== DW1UWP runtime probe start ===");
        status(statusHandler, "DW1UWP runtime probe running");

        if (stateDir.empty()) {
            stateDir = std::wstring(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
        }
        LOG("[fs] localState: %s", narrow(stateDir).c_str());
        if (!graphics.ok) {
            fail(stateDir, statusHandler,
                 graphics.text.empty() ? "graphics initialization failed" : graphics.text);
            return;
        }
        LOG("DW1UWP-STAGE graphics-pass presentCount=%llu",
            (unsigned long long)graphics.presentCount);
        status(statusHandler, "DW1UWP: checking LocalState");
        if (!probeLocalState(stateDir)) {
            fail(stateDir, statusHandler, "LocalState write/read check failed");
            return;
        }
        LOG("DW1UWP-STAGE localstate-pass");

        status(statusHandler, "DW1UWP: verifying SLUS-01032 disc");
        const auto disc = DiscProbe::verify(stateDir);
        if (!disc.ok) {
            fail(stateDir, statusHandler, "disc verification failed: " + disc.error);
            return;
        }
        LOG("DW1UWP-STAGE disc-pass");

        MEMORYSTATUSEX ms{};
        ms.dwLength = sizeof(ms);
        if (!::GlobalMemoryStatusEx(&ms)) {
            fail(stateDir, statusHandler, "GlobalMemoryStatusEx failed");
            return;
        }
        Log::hex("[mem] dwMemoryLoad(%)", ms.dwMemoryLoad);
        LOG("[mem] ullTotalPhys(MB)=%llu", (unsigned long long)(ms.ullTotalPhys / (1024 * 1024)));
        LOG("[mem] ullAvailPhys(MB)=%llu", (unsigned long long)(ms.ullAvailPhys / (1024 * 1024)));

        const unsigned long long limit = winrt::Windows::System::MemoryManager::AppMemoryUsageLimit();
        const unsigned long long usage = winrt::Windows::System::MemoryManager::AppMemoryUsage();
        LOG("[mem] AppMemoryUsageLimit(MB)=%llu", limit / (1024 * 1024));
        LOG("[mem] AppMemoryUsage(MB)=%llu", usage / (1024 * 1024));
        LOG("DW1UWP-STAGE memory-pass");

        status(statusHandler, "DW1UWP: enumerating gamepads");
        const auto gamepads = winrt::Windows::Gaming::Input::Gamepad::Gamepads();
        const unsigned int gamepadCount = (unsigned int)gamepads.Size();
        LOG("[input] gamepads=%u", gamepadCount);
        LOG("DW1UWP-STAGE input-enumeration-pass");

        char marker[512];
        std::snprintf(marker, sizeof(marker),
                      "DW1UWP-RUNTIME-OK memoryLimitMB=%llu gamepads=%u localState=PASS disc=PASS graphics=PASS presentCount=%llu",
                      limit / (1024 * 1024), gamepadCount,
                      GraphicsProbe::presentCount());
        LOG("%s", marker);
        if (!writeResult(stateDir, marker)) {
            fail(stateDir, statusHandler, "could not write final result file");
            return;
        }
        status(statusHandler, marker);
        LOG("=== DW1UWP runtime probe end: PASS ===");
    } catch (const winrt::hresult_error& e) {
        char reason[256];
        std::snprintf(reason, sizeof(reason), "WinRT hr=0x%08lX", (unsigned long)e.code().value);
        fail(stateDir, statusHandler, reason);
    } catch (const std::exception& e) {
        fail(stateDir, statusHandler, e.what());
    } catch (...) {
        fail(stateDir, statusHandler, "unknown native exception");
    }
}

}
