#include "pch.h"
#include "GraphicsProbe.h"
#include "Logger.h"

#include <d3d11.h>
#include <dxgi1_3.h>
#include <windows.ui.xaml.media.dxinterop.h>
#include <wrl/client.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <thread>

namespace {

using Microsoft::WRL::ComPtr;

constexpr unsigned int kWidth = 1920;
constexpr unsigned int kHeight = 1080;
const FLOAT kColor[4] = {32.0f / 255.0f, 96.0f / 255.0f, 160.0f / 255.0f, 1.0f};

ComPtr<ID3D11Device> g_device;
ComPtr<ID3D11DeviceContext> g_context;
ComPtr<IDXGISwapChain1> g_swapchain;
ComPtr<ID3D11RenderTargetView> g_renderTarget;
std::atomic<unsigned long long> g_presentCount{0};
std::atomic<bool> g_running{false};

void check(HRESULT hr, const char* operation) {
    if (SUCCEEDED(hr)) return;
    char message[256];
    std::snprintf(message, sizeof(message), "%s failed hr=0x%08lX", operation, (unsigned long)hr);
    throw std::runtime_error(message);
}

void presentFrame() {
    g_context->ClearRenderTargetView(g_renderTarget.Get(), kColor);
    check(g_swapchain->Present(1, 0), "IDXGISwapChain1::Present");
    const unsigned long long count = g_presentCount.fetch_add(1) + 1;
    if (count == 1 || count % 60 == 0) {
        LOG("PRESENT count=%llu", (unsigned long long)count);
    }
}

void renderLoop() {
    try {
        while (g_running.load()) {
            presentFrame();
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    } catch (const std::exception& e) {
        g_running = false;
        LOG("DW1UWP-GRAPHICS-FATAL: render loop %s", e.what());
    } catch (...) {
        g_running = false;
        LOG("DW1UWP-GRAPHICS-FATAL: render loop unknown exception");
    }
}

GraphicsProbe::Result failure(const std::string& reason) {
    g_running = false;
    LOG("DW1UWP-GRAPHICS-FATAL: %s", reason.c_str());
    return {false, 0, reason};
}

}

namespace GraphicsProbe {

unsigned long long presentCount() {
    return g_presentCount.load();
}

Result start(winrt::Windows::UI::Xaml::Controls::SwapChainPanel const& panel) {
    try {
        g_presentCount = 0;
        g_running = false;

        const D3D_FEATURE_LEVEL levels[] = {
            D3D_FEATURE_LEVEL_11_1,
            D3D_FEATURE_LEVEL_11_0,
            D3D_FEATURE_LEVEL_10_1,
            D3D_FEATURE_LEVEL_10_0
        };
        D3D_FEATURE_LEVEL selected{};
        check(D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels,
            ARRAYSIZE(levels),
            D3D11_SDK_VERSION,
            g_device.GetAddressOf(),
            &selected,
            g_context.GetAddressOf()), "D3D11CreateDevice");
        LOG("D3D11-INIT featureLevel=0x%04x", (unsigned int)selected);

        ComPtr<IDXGIDevice> dxgiDevice;
        check(g_device.As(&dxgiDevice), "ID3D11Device::As(IDXGIDevice)");
        ComPtr<IDXGIAdapter> adapter;
        check(dxgiDevice->GetParent(IID_PPV_ARGS(&adapter)), "IDXGIDevice::GetParent(IDXGIAdapter)");
        ComPtr<IDXGIFactory2> factory;
        check(adapter->GetParent(IID_PPV_ARGS(&factory)), "IDXGIAdapter::GetParent(IDXGIFactory2)");

        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width = kWidth;
        desc.Height = kHeight;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.Scaling = DXGI_SCALING_STRETCH;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

        check(factory->CreateSwapChainForComposition(
            g_device.Get(), &desc, nullptr, g_swapchain.GetAddressOf()), "CreateSwapChainForComposition");

        ComPtr<ISwapChainPanelNative> panelNative;
        check(reinterpret_cast<IUnknown*>(winrt::get_abi(panel))->QueryInterface(IID_PPV_ARGS(&panelNative)),
            "SwapChainPanel::QueryInterface(ISwapChainPanelNative)");
        check(panelNative->SetSwapChain(g_swapchain.Get()), "ISwapChainPanelNative::SetSwapChain");

        ComPtr<ID3D11Texture2D> backBuffer;
        check(g_swapchain->GetBuffer(0, IID_PPV_ARGS(&backBuffer)), "IDXGISwapChain1::GetBuffer");
        check(g_device->CreateRenderTargetView(backBuffer.Get(), nullptr, g_renderTarget.GetAddressOf()),
            "ID3D11Device::CreateRenderTargetView");
        g_context->OMSetRenderTargets(1, g_renderTarget.GetAddressOf(), nullptr);
        LOG("SWAPCHAIN-OK width=%u height=%u bufferCount=2", kWidth, kHeight);

        presentFrame();

        char text[256];
        std::snprintf(text, sizeof(text),
            "DW1UWP-GRAPHICS-OK width=%u height=%u presentCount=1 color=RGB(32,96,160)",
            kWidth, kHeight);
        Result result{true, g_presentCount.load(), text};
        LOG("%s", result.text.c_str());

        g_running = true;
        std::thread(renderLoop).detach();
        return result;
    } catch (const winrt::hresult_error& e) {
        char reason[256];
        std::snprintf(reason, sizeof(reason), "WinRT hr=0x%08lX", (unsigned long)e.code().value);
        return failure(reason);
    } catch (const std::exception& e) {
        return failure(e.what());
    } catch (...) {
        return failure("unknown graphics exception");
    }
}

}
