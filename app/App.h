#pragma once

#include "dw1uwp.App.g.h"
#include "pch.h"

namespace winrt::dw1uwp::implementation {

struct App : AppT<App> {
    App();
    void OnLaunched(winrt::Windows::ApplicationModel::Activation::LaunchActivatedEventArgs const&);
};

}

namespace winrt::dw1uwp::factory_implementation {

struct App : AppT<App, implementation::App> {};

}
