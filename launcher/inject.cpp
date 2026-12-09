#include "inject.h"

#include <TlHelp32.h>

#include <algorithm>
#include <filesystem>

namespace vcl {

namespace {

std::wstring LastError(const wchar_t* what) {
    const DWORD code = GetLastError();
    wchar_t* text = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<LPWSTR>(&text), 0, nullptr);
    std::wstring msg = std::wstring(what) + L" failed (" + std::to_wstring(code) + L")";
    if (text) {
        msg += L": ";
        msg += text;
        LocalFree(text);
        while (!msg.empty() && (msg.back() == L'\n' || msg.back() == L'\r' || msg.back() == L' ')) {
            msg.pop_back();
        }
    }
    return msg;
}

bool IsModuleLoaded(DWORD pid, const std::wstring& dllPath) {
    const std::wstring name = std::filesystem::path(dllPath).filename().wstring();
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
    if (snap == INVALID_HANDLE_VALUE) {
        return false;
    }
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    bool found = false;
    for (BOOL ok = Module32FirstW(snap, &me); ok && !found; ok = Module32NextW(snap, &me)) {
        found = _wcsicmp(me.szModule, name.c_str()) == 0;
    }
    CloseHandle(snap);
    return found;
}

// CreateRemoteThread(LoadLibraryW, "<dll path>"). kernel32 is mapped at the same address
// in every process of a boot session, so our LoadLibraryW address is valid in the target.
bool InjectHandle(HANDLE process, const std::wstring& dllPath, std::wstring& message) {
    USHORT processMachine = IMAGE_FILE_MACHINE_UNKNOWN;
    USHORT nativeMachine = IMAGE_FILE_MACHINE_UNKNOWN;
    if (IsWow64Process2(process, &processMachine, &nativeMachine) && processMachine != IMAGE_FILE_MACHINE_UNKNOWN) {
        message = L"The target is a 32-bit process; VImenu is x64 only.";
        return false;
    }

    const SIZE_T bytes = (dllPath.size() + 1) * sizeof(wchar_t);
    void* remote = VirtualAllocEx(process, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        message = LastError(L"VirtualAllocEx");
        return false;
    }
    bool ok = false;
    if (!WriteProcessMemory(process, remote, dllPath.c_str(), bytes, nullptr)) {
        message = LastError(L"WriteProcessMemory");
    } else {
        const auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW")));
        const HANDLE thread = CreateRemoteThread(process, nullptr, 0, loadLibrary, remote, 0, nullptr);
        if (!thread) {
            message = LastError(L"CreateRemoteThread");
        } else {
            DWORD exitCode = 0;
            if (WaitForSingleObject(thread, 15000) != WAIT_OBJECT_0) {
                message = L"Timed out waiting for LoadLibraryW in the target.";
            } else if (!GetExitCodeThread(thread, &exitCode) || exitCode == 0) {
                message = L"LoadLibraryW returned NULL in the target (file blocked, missing dependency, "
                          L"or the process refuses foreign DLLs).";
            } else {
                ok = true;
            }
            CloseHandle(thread);
        }
    }
    // The path buffer must outlive the remote thread; it has finished or timed out here.
    if (ok || message.find(L"Timed out") == std::wstring::npos) {
        VirtualFreeEx(process, remote, 0, MEM_RELEASE);
    }
    return ok;
}

bool CheckDll(const std::wstring& dllPath, std::wstring& message) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(dllPath, ec)) {
        message = L"VImenu.asi not found: " + dllPath + L" (keep it next to VImenuLauncher.exe).";
        return false;
    }
    return true;
}

} // namespace

std::wstring DefaultDllPath() {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    return (std::filesystem::path(self).parent_path() / L"VImenu.asi").wstring();
}

bool LaunchWithDll(const std::wstring& exePath, const std::wstring& args, const std::wstring& dllPath,
    DWORD& pid, std::wstring& message) {
    pid = 0;
    if (!CheckDll(dllPath, message)) {
        return false;
    }
    std::error_code ec;
    const std::filesystem::path exe = std::filesystem::absolute(exePath, ec);
    if (!std::filesystem::is_regular_file(exe, ec)) {
        message = L"Game executable not found: " + exePath;
        return false;
    }

    std::wstring cmdLine = L"\"" + exe.wstring() + L"\"";
    if (!args.empty()) {
        cmdLine += L" " + args;
    }
    const std::wstring workDir = exe.parent_path().wstring();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe.c_str(), cmdLine.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr,
            workDir.c_str(), &si, &pi)) {
        message = LastError(L"CreateProcess");
        return false;
    }

    std::wstring why;
    const bool injected = InjectHandle(pi.hProcess, dllPath, why);
    if (!injected) {
        TerminateProcess(pi.hProcess, 1);  // it never ran: do not leave a suspended orphan
        message = L"Injection failed, game not started. " + why;
    } else {
        ResumeThread(pi.hThread);
        pid = pi.dwProcessId;
        message = L"Started " + exe.filename().wstring() + L" (PID " + std::to_wstring(pid) + L") with VImenu.";
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return injected;
}

bool InjectIntoProcess(DWORD pid, const std::wstring& dllPath, std::wstring& message) {
    if (!CheckDll(dllPath, message)) {
        return false;
    }
    if (IsModuleLoaded(pid, dllPath)) {
        message = L"VImenu is already loaded in PID " + std::to_wstring(pid) + L".";
        return false;
    }
    const HANDLE process = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION | PROCESS_VM_OPERATION |
        PROCESS_VM_WRITE | PROCESS_VM_READ, FALSE, pid);
    if (!process) {
        message = LastError(L"OpenProcess") + L" (an elevated game needs an elevated launcher)";
        return false;
    }
    std::wstring why;
    const bool ok = InjectHandle(process, dllPath, why);
    CloseHandle(process);
    message = ok ? L"VImenu loaded into PID " + std::to_wstring(pid) + L"." : why;
    return ok;
}

std::vector<ProcessEntry> ListProcesses() {
    std::vector<ProcessEntry> out;
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return out;
    }
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    const DWORD self = GetCurrentProcessId();
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        if (pe.th32ProcessID > 4 && pe.th32ProcessID != self) {
            out.push_back({ pe.th32ProcessID, pe.szExeFile });
        }
    }
    CloseHandle(snap);
    std::sort(out.begin(), out.end(), [](const ProcessEntry& a, const ProcessEntry& b) {
        const int c = _wcsicmp(a.name.c_str(), b.name.c_str());
        return c != 0 ? c < 0 : a.pid < b.pid;
    });
    return out;
}

} // namespace vcl
