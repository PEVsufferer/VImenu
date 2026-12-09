#include "dxgi_hook.h"

#include <Windows.h>

namespace {

DWORD WINAPI InitThreadProc(LPVOID param) {
    vc::DxgiHook::Install(static_cast<HMODULE>(param));
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID /*lpReserved*/) {
    switch (ul_reason_for_call) {
        case DLL_PROCESS_ATTACH: {
            DisableThreadLibraryCalls(hModule);
            // Pin the module: hooks and a subclassed WndProc point into our code, so we must
            // never be unmapped. DLL_PROCESS_DETACH then only happens at process exit.
            HMODULE pinned = nullptr;
            GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                reinterpret_cast<LPCWSTR>(&InitThreadProc),
                &pinned);
            if (HANDLE thread = CreateThread(nullptr, 0, InitThreadProc, hModule, 0, nullptr)) {
                CloseHandle(thread);
            }
            break;
        }
        case DLL_PROCESS_DETACH:
            // Loader lock is held: no thread joins, no GPU fence waits, no D3D12 releases.
            vc::DxgiHook::ShutdownForProcessExit();
            break;
        default:
            break;
    }
    return TRUE;
}
