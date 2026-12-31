#include "pch.h"

#include "App.h"
#include "Logger.h"
#include "RuntimeProbe.h"

#include <string>
#include <thread>

using namespace winrt;
using namespace winrt::Windows::UI::Xaml;

namespace {

winrt::Windows::UI::Xaml::Controls::TextBlock g_status{nullptr};
winrt::Windows::UI::Core::CoreDispatcher g_dispatcher{nullptr};

LONG WINAPI logUnhandledException(EXCEPTION_POINTERS* exception) {
    const EXCEPTION_RECORD& record = *exception->ExceptionRecord;
    LOG("[crash] unhandled exception code=0x%08lX address=%p flags=0x%08lX",
        record.ExceptionCode, record.ExceptionAddress, record.ExceptionFlags);
    return EXCEPTION_CONTINUE_SEARCH;
}

std::string narrow(const std::wstring& w) {
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    std::string s((size_t)(n > 0 ? n - 1 : 0), '\0');
    if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), n, nullptr, nullptr);
    return s;
}

void setStatus(const std::string& value) {
    try {
        if (!g_status || !g_dispatcher) return;
        const auto text = winrt::to_hstring(value);
        g_dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::Normal, [text]() {
            if (g_status) g_status.Text(text);
        });
    } catch (...) {
    }
}

}

namespace winrt::dw1uwp::implementation {

App::App() = default;

void App::OnLaunched(
    winrt::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const&) {
    LOG("=== DW1UWP activation start ===");

    auto window = Window::Current();
    winrt::Windows::UI::Xaml::Controls::TextBlock statusText;
    statusText.Text(L"DW1UWP runtime probe\nActivating...");
    statusText.FontSize(28);
    window.Content(statusText);
    window.Activate();
    g_status = statusText;
    g_dispatcher = window.Dispatcher();
    LOG("DW1UWP-STAGE activation-complete");

    std::wstring pkgRoot;
    std::wstring localState;
    try {
        pkgRoot = std::wstring(winrt::Windows::ApplicationModel::Package::Current().InstalledLocation().Path());
        LOG("[fs] package root: %s", narrow(pkgRoot).c_str());
        localState = std::wstring(winrt::Windows::Storage::ApplicationData::Current().LocalFolder().Path());
        LOG("[fs] localState: %s", narrow(localState).c_str());
    } catch (winrt::hresult_error& e) {
        LOG("[fs] WinRT path query threw hr=0x%08lX", (unsigned long)e.code().value);
    }

    std::thread([localState]() { RuntimeProbe::run(localState, &setStatus); }).detach();
}

}

int __stdcall wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    winrt::init_apartment();
    Log::init();
    ::SetUnhandledExceptionFilter(&logUnhandledException);
    LOG("[app] wWinMain - Application::Start next");
    Application::Start([](auto&&) { winrt::make<winrt::dw1uwp::implementation::App>(); });
    LOG("[app] wWinMain - Application::Start returned");
    return 0;
}
