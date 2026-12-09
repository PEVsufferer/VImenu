#pragma once

#include <Windows.h>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace vcl {

struct ProcessInfo {
    DWORD pid = 0;
    std::wstring name;   // exe file name
    std::wstring title;  // main visible window title, if any
    std::wstring path;   // full image path (windowed / DX12 processes)
    bool is64Bit = true;
    bool windowed = false;
    bool d3d12 = false;    // d3d12.dll or d3d12core.dll loaded
    bool dxgi = false;     // dxgi.dll loaded
    bool vimenu = false;  // VImenu.asi already loaded
};

// Returns true for system shell host / background OS services that should never clutter the picker.
bool IsSystemShellProcess(std::wstring_view exeName);

// Enumerates running user-mode processes and scans modules on 64-bit windowed processes.
// Call from a worker thread.
std::vector<ProcessInfo> SnapshotProcesses();

// Indices into `all` matching `query` (case-insensitive substring of name, title or PID).
// Always 64-bit only. When dx12Only is true, additionally requires a DX12 non-shell process.
// Sorted: DX12 first, then DXGI, then windowed, then by name/PID.
std::vector<size_t> FilterProcesses(const std::vector<ProcessInfo>& all, std::wstring_view query, bool dx12Only);

// Rows for the launcher's Active Processes list: 64-bit, non-shell; unless showAll, only DX12 or windowed apps.
// Sorted like FilterProcesses.
std::vector<size_t> ListProcesses(const std::vector<ProcessInfo>& all, bool showAll);

// STATE column text: INJECTED, DX12, WINDOW or "-".
std::wstring StateLabel(const ProcessInfo& p);

// Returns the preferred injection target: first non-injected DX12 process (excluding shells),
// else first DX12 process, or SIZE_MAX if none.
size_t FindPreferredTarget(const std::vector<ProcessInfo>& procs);


} // namespace vcl
