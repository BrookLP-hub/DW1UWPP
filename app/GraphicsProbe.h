#pragma once

#include <string>
#include <winrt/Windows.UI.Xaml.Controls.h>

namespace GraphicsProbe {

struct Result {
    bool ok;
    unsigned long long presentCount;
    std::string text;
};

Result start(winrt::Windows::UI::Xaml::Controls::SwapChainPanel const& panel);
unsigned long long presentCount();

}
