#include "processes.h"

#include <TlHelp32.h>

#include <algorithm>
#include <cwctype>
#include <unordered_map>

namespace vcl {

namespace {

bool EqualsI(std::wstring_view a, std::wstring_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::towlower(a[i]) != std::towlower(b[i])) {
            return false;
        }
    }
    return true;
}

BOOL CALLBACK CollectWindow(HWND hwnd, LPARAM param) {
    auto* titles = reinterpret_cast<std::unordered_map<DWORD, std::wstring>*>(param);
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr ||
        (GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0) {
        return TRUE;
    }
    wchar_t title[256]{};
    if (GetWindowTextW(hwnd, title, 256) == 0) {
        return TRUE;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    titles->try_emplace(pid, title);
    return TRUE;
}

bool CheckIs64Bit(HANDLE hProc) {
    BOOL wow64 = FALSE;
    if (!IsWow64Process(hProc, &wow64)) {
        return false;
    }
    return wow64 == FALSE;
}

void ScanModules(ProcessInfo& p) {
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, p.pid);
    if (snap == INVALID_HANDLE_VALUE) {
        return;
    }
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    for (BOOL ok = Module32FirstW(snap, &me); ok; ok = Module32NextW(snap, &me)) {
        if (_wcsicmp(me.szModule, L"d3d12.dll") == 0 || _wcsicmp(me.szModule, L"d3d12core.dll") == 0) {
            p.d3d12 = true;
        } else if (_wcsicmp(me.szModule, L"dxgi.dll") == 0) {
            p.dxgi = true;
        } else if (_wcsicmp(me.szModule, L"VImenu.asi") == 0) {
            p.vimenu = true;
        }
    }
    CloseHandle(snap);
}

bool ContainsI(const std::wstring& hay, std::wstring_view needle) {
    if (needle.empty()) {
        return true;
    }
    auto it = std::search(hay.begin(), hay.end(), needle.begin(), needle.end(),
        [](wchar_t a, wchar_t b) { return std::towlower(a) == std::towlower(b); });
    return it != hay.end();
}

int Rank(const ProcessInfo& p) {
    if (p.d3d12) return 0;
    if (p.dxgi) return 1;
    if (p.windowed) return 2;
    return 3;
}

void SortRows(const std::vector<ProcessInfo>& all, std::vector<size_t>& idx) {
    std::stable_sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
        const int ra = Rank(all[a]);
        const int rb = Rank(all[b]);
        if (ra != rb) {
            return ra < rb;
        }
        const int c = _wcsicmp(all[a].name.c_str(), all[b].name.c_str());
        return c != 0 ? c < 0 : all[a].pid < all[b].pid;
    });
}

} // namespace

bool IsSystemShellProcess(std::wstring_view exeName) {
    static constexpr std::wstring_view kShellExes[] = {
        L"VImenuLauncher.exe",
        L"svchost.exe",
        L"explorer.exe",
        L"dwm.exe",
        L"csrss.exe",
        L"winlogon.exe",
        L"RuntimeBroker.exe",
        L"ApplicationFrameHost.exe",
        L"TextInputHost.exe",
        L"ShellExperienceHost.exe",
        L"SearchHost.exe",
        L"StartMenuExperienceHost.exe",
        L"SystemSettings.exe",
        L"LockApp.exe",
        L"conhost.exe",
        L"dllhost.exe",
        L"wininit.exe",
        L"services.exe",
        L"lsass.exe",
        L"fontdrvhost.exe",
        L"sihost.exe",
        L"ctfmon.exe",
        L"taskhostw.exe",
        L"WmiPrvSE.exe",
    };
    for (const std::wstring_view s : kShellExes) {
        if (EqualsI(exeName, s)) {
            return true;
        }
    }
    return false;
}

std::vector<ProcessInfo> SnapshotProcesses() {
    std::unordered_map<DWORD, std::wstring> titles;
    EnumWindows(&CollectWindow, reinterpret_cast<LPARAM>(&titles));

    std::vector<ProcessInfo> out;
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return out;
    }
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    const DWORD self = GetCurrentProcessId();
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (pe.th32ProcessID <= 4 || pe.th32ProcessID == self) {
            continue;
        }
        ProcessInfo p;
        p.pid = pe.th32ProcessID;
        p.name = pe.szExeFile;

        const auto t = titles.find(p.pid);
        if (t != titles.end()) {
            p.windowed = true;
            p.title = t->second;
        }

        if (!IsSystemShellProcess(p.name)) {
            if (const HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.pid)) {
                p.is64Bit = CheckIs64Bit(h);
                wchar_t path[MAX_PATH]{};
                DWORD len = MAX_PATH;
                if (QueryFullProcessImageNameW(h, 0, path, &len)) {
                    p.path = path;
                }
                CloseHandle(h);
            } else {
                p.is64Bit = false;  // inaccessible: cannot be injected, hide from the 64-bit list
            }
            if (p.windowed && p.is64Bit) {
                ScanModules(p);
            }
        }
        out.push_back(std::move(p));
    }
    CloseHandle(snap);
    return out;
}

std::vector<size_t> FilterProcesses(const std::vector<ProcessInfo>& all, std::wstring_view query, bool dx12Only) {
    std::vector<size_t> idx;
    for (size_t i = 0; i < all.size(); ++i) {
        const ProcessInfo& p = all[i];
        if (!p.is64Bit || (dx12Only && (!p.d3d12 || IsSystemShellProcess(p.name)))) {
            continue;
        }
        if (ContainsI(p.name, query) || ContainsI(p.title, query) || ContainsI(std::to_wstring(p.pid), query)) {
            idx.push_back(i);
        }
    }
    SortRows(all, idx);
    return idx;
}

std::vector<size_t> ListProcesses(const std::vector<ProcessInfo>& all, bool showAll) {
    std::vector<size_t> idx;
    for (size_t i = 0; i < all.size(); ++i) {
        const ProcessInfo& p = all[i];
        if (p.is64Bit && !IsSystemShellProcess(p.name) && (showAll || p.d3d12 || p.windowed)) {
            idx.push_back(i);
        }
    }
    SortRows(all, idx);
    return idx;
}

size_t FindPreferredTarget(const std::vector<ProcessInfo>& procs) {
    // First non-injected 64-bit DX12 process (excluding system shells), else first DX12 process.
    size_t dx12Fallback = SIZE_MAX;
    for (size_t i = 0; i < procs.size(); ++i) {
        const ProcessInfo& p = procs[i];
        if (!p.is64Bit || !p.d3d12 || IsSystemShellProcess(p.name)) {
            continue;
        }
        if (!p.vimenu) {
            return i;
        }
        if (dx12Fallback == SIZE_MAX) {
            dx12Fallback = i;
        }
    }
    return dx12Fallback;
}

std::wstring StateLabel(const ProcessInfo& p) {
    if (p.vimenu) return L"INJECTED";
    if (p.d3d12) return L"DX12";
    if (p.windowed) return L"WINDOW";
    return L"-";
}

} // namespace vcl
