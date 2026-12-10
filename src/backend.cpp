#include "backend.h"

#include "version.h"

#include <Windows.h>

#include <atomic>

namespace vc {

namespace {

// Set by vise_plugin_init (VISE's loader thread), read by the render and script threads.
std::atomic<const vise_host_api_v1*> g_viseHost{ nullptr };
std::atomic<rage::ScriptTickCallback> g_viseOnTick{ nullptr };
vise_handle_t g_viseTick{};

void VISE_CALL OnViseTick(void* /*user*/, double dtSeconds) {
    const vise_host_api_v1* host = g_viseHost.load(std::memory_order_acquire);
    const rage::ScriptTickCallback onTick = g_viseOnTick.load(std::memory_order_acquire);
    if (host && onTick) {
        onTick(host, static_cast<float>(dtSeconds));
    }
}

class StandaloneBackend final : public IGameBackend {
public:
    const char* Name() const noexcept override { return "Standalone ASI"; }
    void Start(rage::ScriptTickCallback onTick) override { rage::Start(onTick); }
    rage::RuntimeStatus Status() const override { return rage::GetStatus(); }
    void ShutdownForProcessExit() noexcept override { rage::ShutdownForProcessExit(); }
};

class ViseBackend final : public IGameBackend {
public:
    const char* Name() const noexcept override { return "VISE"; }

    void Start(rage::ScriptTickCallback onTick) override {
        // VISE exposes no image base, so the engine-routine features use the standalone locator.
        imageBase_ = rage::FindImageBase();
        g_viseOnTick.store(onTick, std::memory_order_release);
    }

    rage::RuntimeStatus Status() const override {
        rage::RuntimeStatus s{};
        s.state = rage::RuntimeStatus::State::Attached;
        s.imageBase = imageBase_;
        s.statusText = "Attached through VISE";
        return s;
    }

    void ShutdownForProcessExit() noexcept override { g_viseOnTick.store(nullptr, std::memory_order_release); }

private:
    uint64_t imageBase_ = 0u;
};

StandaloneBackend g_standalone;
ViseBackend g_vise;

} // namespace

IGameBackend& DetectRuntime() noexcept {
    if (g_viseHost.load(std::memory_order_acquire)) {
        return g_vise;
    }
    return g_standalone;
}

void WaitForViseHost(unsigned long timeoutMs) noexcept {
    if (!GetModuleHandleW(L"vise_core.dll")) {
        return;
    }
    const ULONGLONG deadline = GetTickCount64() + timeoutMs;
    while (!g_viseHost.load(std::memory_order_acquire) && GetTickCount64() < deadline) {
        Sleep(50);
    }
}

} // namespace vc

// VISE plugin entry points. A host without natives or ticks is ignored, leaving Standalone mode.
VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info) {
    if (!info) {
        return VISE_ERR_INVALID_ARG;
    }
    if (!vise_host_compatible(host)) {
        return VISE_ERR_ABI_MISMATCH;
    }
    static constexpr char kName[] = "VImenu";
    static constexpr char kVersion[] = VIMENU_VERSION_STRING;
    info->size = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = VISE_ABI_MINOR;
    info->name = { kName, sizeof(kName) - 1 };
    info->version = { kVersion, sizeof(kVersion) - 1 };
    info->author = { kName, sizeof(kName) - 1 };

    if (host->invoke_native && host->register_tick &&
        host->register_tick(host->ctx, &vc::OnViseTick, nullptr, &vc::g_viseTick) == VISE_OK) {
        vc::g_viseHost.store(host, std::memory_order_release);
    }
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host) {
    vc::g_viseOnTick.store(nullptr, std::memory_order_release);
    if (vc::g_viseHost.exchange(nullptr) && host && host->unregister_tick) {
        host->unregister_tick(host->ctx, vc::g_viseTick);
    }
}
