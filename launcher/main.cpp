// VImenuLauncher: retro-synthwave DX12 injector & CLI.
//   GUI:  VImenuLauncher.exe
//   CLI:  VImenuLauncher.exe <path\to\game.exe> [game args...]
//         VImenuLauncher.exe --pid <pid>
//         VImenuLauncher.exe --pick
#include "cli.h"
#include "inject.h"
#include "processes.h"
#include "targets.h"
#include "ui.h"
#include "../src/config.h"
#include "../src/version.h"

#include <Windows.h>
#include <Xinput.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cwchar>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace {

// ------------------------------------------------------------------ CLI

void Print(const std::wstring& text) {
    const std::wstring line = text + L"\r\n";
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    bool console = false;
    if (out == nullptr || out == INVALID_HANDLE_VALUE) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            console = out != INVALID_HANDLE_VALUE;
        }
    }
    if (out == nullptr || out == INVALID_HANDLE_VALUE) {
        MessageBoxW(nullptr, text.c_str(), L"VImenu Launcher", MB_OK);
        return;
    }
    DWORD written = 0;
    if (console || GetFileType(out) == FILE_TYPE_CHAR) {
        WriteConsoleW(out, line.c_str(), static_cast<DWORD>(line.size()), &written, nullptr);
    } else {
        const int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), utf8.data(), n, nullptr, nullptr);
        WriteFile(out, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    }
    if (console) {
        CloseHandle(out);
    }
}

int RunConsolePicker() {
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        AllocConsole();
    }
    HANDLE out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    auto writeLine = [&](const std::wstring& s) {
        const std::wstring line = s + L"\r\n";
        if (out != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteConsoleW(out, line.c_str(), static_cast<DWORD>(line.size()), &written, nullptr);
        }
    };
    auto pauseExit = [&](int code) {
        writeLine(L"\r\nPress Enter to exit...");
        if (in != INVALID_HANDLE_VALUE) {
            wchar_t buf[8]{};
            DWORD read = 0;
            ReadConsoleW(in, buf, 8, &read, nullptr);
        }
        if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
        if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
        return code;
    };

    const std::wstring dll = vcl::DefaultDllPath();
    const std::vector<vcl::ProcessInfo> all = vcl::SnapshotProcesses();
    const std::vector<size_t> rows = vcl::FilterProcesses(all, L"", true);
    const size_t preferred = vcl::FindPreferredTarget(all);

    writeLine(L"VImenu Launcher v1.0 - Detected DirectX 12 Processes:");
    if (rows.empty()) {
        writeLine(L"  No active DirectX 12 processes found.");
        return pauseExit(1);
    }

    size_t defaultChoice = 1;
    for (size_t i = 0; i < rows.size(); ++i) {
        const vcl::ProcessInfo& p = all[rows[i]];
        if (rows[i] == preferred) {
            defaultChoice = i + 1;
        }
        std::wstring line = L"  [" + std::to_wstring(i + 1) + L"] " + p.name +
                            L" (PID " + std::to_wstring(p.pid) + L") - DirectX 12";
        if (p.vimenu) {
            line += L" [already loaded]";
        }
        writeLine(line);
    }
    writeLine(L"\r\nSelect number (Enter = " + std::to_wstring(defaultChoice) + L"):");

    wchar_t input[32]{};
    DWORD read = 0;
    if (in != INVALID_HANDLE_VALUE) {
        ReadConsoleW(in, input, 31, &read, nullptr);
    }
    while (read > 0 && (input[read - 1] == L'\r' || input[read - 1] == L'\n' || input[read - 1] == L' ')) {
        input[--read] = L'\0';
    }

    size_t choice = 0;
    if (read == 0) {
        choice = defaultChoice;
    } else {
        wchar_t* end = nullptr;
        choice = static_cast<size_t>(std::wcstoul(input, &end, 10));
        if (end == input || *end != L'\0') {
            choice = 0;
        }
    }
    if (choice == 0 || choice > rows.size()) {
        writeLine(L"Invalid selection.");
        return pauseExit(1);
    }

    const vcl::ProcessInfo& target = all[rows[choice - 1]];
    std::wstring message;
    const bool ok = vcl::InjectIntoProcess(target.pid, dll, message);
    writeLine(target.name + L": " + message);
    if (!ok) {
        return pauseExit(1);
    }
    if (out != INVALID_HANDLE_VALUE) CloseHandle(out);
    if (in != INVALID_HANDLE_VALUE) CloseHandle(in);
    return 0;
}

int RunCli(int argc, wchar_t** argv) {
    const std::wstring first = argv[1];
    if (first == L"--help" || first == L"-h" || first == L"/?") {
        Print(L"VImenuLauncher v1.0\r\n"
              L"  VImenuLauncher.exe                          open the Vice-Neon launcher\r\n"
              L"  VImenuLauncher.exe --pick                   interactive DX12 process picker\r\n"
              L"  VImenuLauncher.exe <game.exe> [args...]     start a game with VImenu\r\n"
              L"  VImenuLauncher.exe --pid <pid>              load VImenu into a running process\r\n"
              L"VImenu.asi must be next to VImenuLauncher.exe.");
        return 0;
    }
    if (first == L"--pick") {
        return RunConsolePicker();
    }
    const std::wstring dll = vcl::DefaultDllPath();
    std::wstring message;
    bool ok = false;
    if (first == L"--pid") {
        wchar_t* end = nullptr;
        const unsigned long pid = argc >= 3 ? std::wcstoul(argv[2], &end, 10) : 0;
        if (pid == 0 || (end && *end != L'\0')) {
            Print(L"Usage: VImenuLauncher.exe --pid <pid>");
            return 2;
        }
        ok = vcl::InjectIntoProcess(static_cast<DWORD>(pid), dll, message);
    } else {
        DWORD pid = 0;
        const std::wstring args(vcl::SkipArgs(GetCommandLineW(), 2));
        ok = vcl::LaunchWithDll(first, args, dll, pid, message);
    }
    Print(message);
    return ok ? 0 : 1;
}

// ------------------------------------------------------------------ GUI

namespace fs = std::filesystem;
namespace col = vcl::ui::col;
using vcl::ui::Contains;
using vcl::ui::Font;
using vcl::ui::Hex;
using vcl::ui::Rect;

enum class Tone { Info, Ok, Warn, Error };
enum class CaptureKind { None, Keyboard, Gamepad };

constexpr UINT kMsgProcs = WM_APP + 1;
constexpr UINT kMsgActions = WM_APP + 2;
constexpr UINT_PTR kProcTimer = 1;
constexpr UINT_PTR kPadCaptureTimer = 2;
constexpr float kPad = 16.0f;
constexpr float kHeaderH = 44.0f;
constexpr float kWinBtnW = 42.0f;

using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

struct ControlRow {
    const wchar_t* action;
    uint32_t vc::ControlsConfig::* keyField;
    uint32_t vc::ControlsConfig::* padField;
    bool isChordPad;
    const wchar_t* fixedPadLabel;
};

constexpr ControlRow kControlRows[] = {
    { L"Toggle Menu",    &vc::ControlsConfig::keyToggleMenu, &vc::ControlsConfig::padToggleMenu, true,  nullptr },
    { L"Chord Modifier", nullptr,                            &vc::ControlsConfig::padChordMod,   false, nullptr },
    { L"Noclip Toggle",  &vc::ControlsConfig::keyNoclip,     nullptr,                            false, nullptr },
};

struct LogLine {
    std::wstring tag;
    std::wstring text;
    std::wstring time;  // HH:MM:SS
};

struct Mouse {
    float x = -1e6f;
    float y = -1e6f;
    bool clicked = false;
    bool dbl = false;
    bool ignoreNextUp = false;
    float wheel = 0.0f;
};

struct App {
    HWND hwnd = nullptr;
    float dpi = 96.0f;
    vcl::ui::Canvas canvas;
    Mouse mouse;
    bool hand = false;
    D2D1_RECT_F hitClip{};

    std::wstring dllPath;
    fs::path moduleDir;
    vc::ControlsConfig controls{};
    vc::Config cfg{};  // VImenu.ini as last read; feeds the SETTINGS card
    bool showControls = false;
    CaptureKind captureKind = CaptureKind::None;
    int captureRow = -1;
    float controlsScroll = 0.0f;
    std::wstring controlsSavedBadge;
    XInputGetStateFn xiGetState = nullptr;
    uint16_t padCaptureBaseline = 0;

    std::vector<vcl::ProcessInfo> procs;
    bool procBusy = false;
    DWORD selectedPid = 0;
    float listScroll = 0.0f;
    bool autoAttach = false;
    bool showAll = false;      // list every accessible 64-bit process, not just DX12
    bool previewMode = false;  // clean sample process list for UI preview / docs capture
    std::unordered_set<DWORD> autoAttachedPids;

    std::vector<vcl::Target> targets;  // saved games, most recent first
    fs::path targetsIni;
    std::deque<LogLine> log;  // newest last
    bool waitLogged = false;
    std::vector<std::function<void()>> actions;
};
App g;

float Scale() {
    return g.dpi / 96.0f;
}

void Log(const wchar_t* tag, std::wstring text) {
    if (!g.log.empty() && g.log.back().text == text) {
        return;
    }
    SYSTEMTIME st{};
    GetLocalTime(&st);
    wchar_t now[16]{};
    swprintf_s(now, L"%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
    g.log.push_back({ tag, std::move(text), now });
    while (g.log.size() > 100) {
        g.log.pop_front();
    }
}

void SetStatus(std::wstring text, Tone tone) {
    constexpr const wchar_t* kTags[] = { L"INFO", L"OK", L"WARN", L"ERR" };
    Log(kTags[static_cast<int>(tone)], std::move(text));
}

void Defer(std::function<void()> f) {
    g.actions.push_back(std::move(f));
}

bool FileExists(const std::wstring& path) {
    std::error_code ec;
    return fs::is_regular_file(path, ec);
}

bool Hot(const D2D1_RECT_F& r) {
    return Contains(r, g.mouse.x, g.mouse.y) && Contains(g.hitClip, g.mouse.x, g.mouse.y);
}

bool TakeClick(const D2D1_RECT_F& r) {
    if (g.mouse.clicked && Hot(r)) {
        g.mouse.clicked = false;
        return true;
    }
    return false;
}

bool SecondaryButton(const D2D1_RECT_F& r, const std::wstring& label, bool enabled = true) {
    const bool hot = enabled && Hot(r);
    g.hand = g.hand || hot;
    g.canvas.Fill(r, enabled ? (hot ? col::Hover : col::Card) : col::Input, 6.0f);
    g.canvas.Stroke(r, hot ? col::Cyan : col::Border, 6.0f);
    g.canvas.Text(label, r, Font::Label, enabled ? col::Text : col::Faint, DWRITE_TEXT_ALIGNMENT_CENTER);
    return enabled && TakeClick(r);
}

// Magenta-outlined button for REFRESH (matches reference image 2).
bool RefreshButton(const D2D1_RECT_F& r, const std::wstring& label, bool enabled) {
    vcl::ui::Canvas& c = g.canvas;
    const bool hot = enabled && Hot(r);
    g.hand = g.hand || hot;
    if (enabled) {
        c.Glow(r, col::Accent, 5.0f, hot ? 6.0f : 3.5f);
    }
    c.Fill(r, enabled ? (hot ? Hex(0x3D184A) : Hex(0x271330)) : col::Input, 5.0f);
    c.Stroke(r, enabled ? (hot ? col::AccentHover : col::Accent) : col::Faint, 5.0f, 1.5f);
    c.Text(label, r, Font::Badge, enabled ? col::Text : col::Faint, DWRITE_TEXT_ALIGNMENT_CENTER);
    return enabled && TakeClick(r);
}

// Full-width bright magenta primary action button: [ INJECT VImenu.asi ].
bool NeonButton(const D2D1_RECT_F& r, const std::wstring& label, bool enabled) {
    vcl::ui::Canvas& c = g.canvas;
    const bool hot = enabled && Hot(r);
    g.hand = g.hand || hot;
    if (enabled) {
        c.Glow(r, col::Accent, 7.0f, hot ? 9.0f : 6.0f);
        c.FillGradientH(r, hot ? Hex(0xFF42BE) : Hex(0xE824A4), hot ? Hex(0xEA2CA8) : Hex(0xD41B92), 7.0f);
        c.Stroke(r, hot ? Hex(0xFF88D8) : Hex(0xFF5EC8), 7.0f, 1.2f);
    } else {
        c.Fill(r, Hex(0x42183C), 7.0f);
        c.Stroke(r, Hex(0x742A66), 7.0f, 1.2f);
    }
    c.Text(label, r, Font::Button, enabled ? col::Text : Hex(0xA88CA6), DWRITE_TEXT_ALIGNMENT_CENTER);
    return enabled && TakeClick(r);
}

// Full-width bright cyan action button: [ LAUNCH GAME & INJECT ] with dark high-contrast text.
bool GradientButton(const D2D1_RECT_F& r, const std::wstring& label, bool enabled) {
    vcl::ui::Canvas& c = g.canvas;
    const bool hot = enabled && Hot(r);
    g.hand = g.hand || hot;
    if (enabled) {
        c.Glow(r, col::Cyan, 7.0f, hot ? 9.0f : 6.0f);
        c.FillGradientH(r, hot ? Hex(0x52F0FF) : Hex(0x1CDCF0), hot ? Hex(0x28E2F4) : Hex(0x10C4DC), 7.0f);
        c.Stroke(r, hot ? Hex(0x98F8FF) : Hex(0x68EEFF), 7.0f, 1.2f);
    } else {
        c.Fill(r, col::Input, 7.0f);
        c.Stroke(r, col::Faint, 7.0f, 1.5f);
    }
    c.Text(label, r, Font::Button, enabled ? col::DarkText : col::Faint, DWRITE_TEXT_ALIGNMENT_CENTER);
    return enabled && TakeClick(r);
}

// Glowing cyan pill switch when ON, dark charcoal-slate switch when OFF.
bool ToggleSwitch(const D2D1_RECT_F& track, bool on) {
    vcl::ui::Canvas& c = g.canvas;
    const bool hot = Hot(track);
    g.hand = g.hand || hot;
    const float rad = (track.bottom - track.top) * 0.5f;
    if (on) {
        c.Glow(track, col::Cyan, rad, 4.0f);
        c.Fill(track, Hex(0x145E72), rad);
        c.Stroke(track, hot ? col::CyanHover : col::Cyan, rad, 1.5f);
    } else {
        c.Fill(track, hot ? col::Hover : Hex(0x242838), rad);
        c.Stroke(track, Hex(0x4E546E), rad, 1.2f);
    }
    const float k = (track.bottom - track.top) - 6.0f;
    const float kx = on ? track.right - 3.0f - k : track.left + 3.0f;
    c.Fill(Rect(kx, track.top + 3.0f, k, k), on ? col::CyanHover : Hex(0xB4BACF), k * 0.5f);
    return TakeClick(track);
}

// Retro synthwave V-emblem with sunset sun, palm tree silhouette, and pink cursive VImenu wordmark.
void DrawLogo(const D2D1_RECT_F& r, bool wordmark) {
    vcl::ui::Canvas& c = g.canvas;
    const float w = r.right - r.left;
    const float h = r.bottom - r.top;
    auto P = [&](float x, float y) { return D2D1::Point2F(r.left + w * x, r.top + h * y); };

    // Sunset circle behind the upper opening of the V.
    if (wordmark) {
        c.Circle(r.left + w * 0.50f, r.top + h * 0.34f, std::min(w, h) * 0.28f, Hex(0xFFE870), Hex(0xFF6B78));
    } else {
        c.Circle(r.left + w * 0.50f, r.top + h * 0.36f, std::min(w, h) * 0.26f, Hex(0xFFE870), Hex(0xFF6B78));
    }

    // Outer cyan-to-magenta metallic V.
    const D2D1_POINT_2F v[] = { P(0.06f, 0.14f), P(0.32f, 0.14f), P(0.50f, 0.62f), P(0.68f, 0.14f), P(0.94f, 0.14f),
                                P(0.56f, 0.94f), P(0.44f, 0.94f) };
    c.Polygon(v, static_cast<UINT32>(std::size(v)), Hex(0x28E8FF), Hex(0xE828A8));
    const D2D1_POINT_2F inner[] = { P(0.14f, 0.19f), P(0.28f, 0.19f), P(0.50f, 0.74f), P(0.72f, 0.19f), P(0.86f, 0.19f),
                                    P(0.53f, 0.87f), P(0.47f, 0.87f) };
    c.Polygon(inner, static_cast<UINT32>(std::size(inner)), Hex(0x163858), Hex(0x4E1656));

    // Silhouetted palm tree rising from the center of the V.
    const D2D1_COLOR_F palm = Hex(0x281040);
    const float lw = wordmark ? 3.2f : 1.3f;
    const D2D1_POINT_2F t0 = P(0.50f, 0.64f), t1 = P(0.51f, 0.44f), top = P(0.50f, 0.28f);
    c.Line(t0.x, t0.y, t1.x, t1.y, palm, lw);
    c.Line(t1.x, t1.y, top.x, top.y, palm, lw * 0.85f);
    constexpr float kFronds[][4] = { { 0.38f, 0.21f, 0.28f, 0.30f }, { 0.43f, 0.15f, 0.35f, 0.19f },
                                     { 0.57f, 0.15f, 0.65f, 0.19f }, { 0.62f, 0.21f, 0.72f, 0.30f },
                                     { 0.58f, 0.29f, 0.66f, 0.38f }, { 0.42f, 0.29f, 0.34f, 0.38f } };
    for (const auto& f : kFronds) {
        const D2D1_POINT_2F m = P(f[0], f[1]), e = P(f[2], f[3]);
        c.Line(top.x, top.y, m.x, m.y, palm, lw * 0.8f);
        c.Line(m.x, m.y, e.x, e.y, palm, lw * 0.55f);
    }

    if (!wordmark) {
        return;
    }

    // Pink/magenta cursive VImenu wordmark with cyan outer glow and dark outline.
    const D2D1_RECT_F word = D2D1::RectF(r.left - 12.0f, r.top + h * 0.52f, r.right + 12.0f, r.top + h * 0.98f);
    c.Text(L"VImenu", D2D1::RectF(word.left - 1.5f, word.top - 1.5f, word.right - 1.5f, word.bottom - 1.5f),
           Font::Script, Hex(0x18E4FF, 0.55f), DWRITE_TEXT_ALIGNMENT_CENTER);
    c.Text(L"VImenu", D2D1::RectF(word.left + 1.5f, word.top + 1.5f, word.right + 1.5f, word.bottom + 1.5f),
           Font::Script, Hex(0x120820), DWRITE_TEXT_ALIGNMENT_CENTER);
    c.TextGradientH(L"VImenu", word, Font::Script, Hex(0xFF72DA), col::Accent, DWRITE_TEXT_ALIGNMENT_CENTER);
}

void RefreshProcesses() {
    if (g.procBusy || g.previewMode) {
        return;
    }
    g.procBusy = true;
    const HWND hwnd = g.hwnd;
    std::thread([hwnd] {
        auto* result = new std::vector<vcl::ProcessInfo>(vcl::SnapshotProcesses());
        if (!PostMessageW(hwnd, kMsgProcs, 0, reinterpret_cast<LPARAM>(result))) {
            delete result;
        }
    }).detach();
}

std::vector<size_t> VisibleRows() {
    return vcl::ListProcesses(g.procs, g.showAll);
}

const vcl::ProcessInfo* FindSelectedProcess(const std::vector<size_t>& rows) {
    for (const size_t idx : rows) {
        if (g.procs[idx].pid == g.selectedPid) {
            return &g.procs[idx];
        }
    }
    return nullptr;  // nothing selected (or it vanished / is filtered out)
}

void InjectIntoSelected(DWORD pid, const std::wstring& name) {
    std::wstring message;
    const bool ok = vcl::InjectIntoProcess(pid, g.dllPath, message);
    Tone tone = ok ? Tone::Ok : Tone::Error;
    if (!ok && (message.find(L"already loaded") != std::wstring::npos ||
                message.find(L"OpenProcess") != std::wstring::npos)) {
        tone = Tone::Warn;
    }
    SetStatus(name + L" (PID " + std::to_wstring(pid) + L"): " + message, tone);
    if (ok) {
        Log(L"HOOK", L"scrThread_interp hook loads inside " + name);
    }
    RefreshProcesses();
}

// Picks a game exe and remembers it (most recent first). Returns false when cancelled.
bool ChooseGame() {
    wchar_t file[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g.hwnd;
    ofn.lpstrFilter = L"Game executable (*.exe)\0*.exe\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Choose the game to launch with VImenu";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    vcl::TouchTarget(g.targets, file);
    if (!vcl::SaveTargets(g.targetsIni, g.targets)) {
        Log(L"WARN", L"Could not save VImenuLauncher.ini");
    }
    Log(L"INFO", L"Game set: " + fs::path(file).filename().wstring());
    return true;
}

// Starts the most recent game suspended with VImenu.asi loaded (asks for one first if none).
void LaunchGame() {
    if (g.targets.empty() && !ChooseGame()) {
        return;
    }
    const vcl::Target t = g.targets.front();
    DWORD pid = 0;
    std::wstring message;
    const bool ok = vcl::LaunchWithDll(t.path, t.args, g.dllPath, pid, message);
    SetStatus(message, ok ? Tone::Ok : Tone::Error);
    if (ok) {
        g.autoAttachedPids.insert(pid);
        Log(L"HOOK", L"scrThread_interp hook loads with the game");
    }
    RefreshProcesses();
}

void CancelCapture() {
    if (g.captureKind == CaptureKind::Gamepad && g.hwnd) {
        KillTimer(g.hwnd, kPadCaptureTimer);
    }
    g.captureKind = CaptureKind::None;
    g.captureRow = -1;
}

void EnsureLauncherXInput() {
    if (g.xiGetState) {
        return;
    }
    constexpr const wchar_t* kDlls[] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
    for (const wchar_t* dll : kDlls) {
        if (const HMODULE mod = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            if (auto* fn = reinterpret_cast<XInputGetStateFn>(GetProcAddress(mod, "XInputGetState"))) {
                g.xiGetState = fn;
                return;
            }
        }
    }
}

uint16_t SnapshotLauncherPadButtons() {
    EnsureLauncherXInput();
    if (!g.xiGetState) {
        return 0;
    }
    uint16_t mask = 0;
    for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
        XINPUT_STATE st{};
        if (g.xiGetState(slot, &st) == ERROR_SUCCESS) {
            mask = static_cast<uint16_t>(mask | st.Gamepad.wButtons);
        }
    }
    return mask;
}

void SaveControlsNow(const std::wstring& badgeText = L"Saved to VImenu.ini") {
    if (vc::SaveControls(g.moduleDir, g.controls)) {
        g.controlsSavedBadge = badgeText;
    } else {
        g.controlsSavedBadge = L"Failed to write VImenu.ini";
    }
}

uint32_t ResolveExtendedVk(WPARAM w, LPARAM l) {
    if (w == VK_SHIFT) {
        const UINT scancode = static_cast<UINT>((l >> 16) & 0xFF);
        const UINT mapped = MapVirtualKeyW(scancode, MAPVK_VSC_TO_VK_EX);
        return (mapped == VK_RSHIFT) ? VK_RSHIFT : VK_LSHIFT;
    }
    if (w == VK_CONTROL) {
        return (l & (1LL << 24)) ? VK_RCONTROL : VK_LCONTROL;
    }
    if (w == VK_MENU) {
        return (l & (1LL << 24)) ? VK_RMENU : VK_LMENU;
    }
    return static_cast<uint32_t>(w);
}

void PollPadCapture() {
    if (g.captureKind != CaptureKind::Gamepad || g.captureRow < 0 ||
        g.captureRow >= static_cast<int>(std::size(kControlRows))) {
        CancelCapture();
        return;
    }
    EnsureLauncherXInput();
    if (!g.xiGetState) {
        return;
    }
    uint32_t captured = 0;
    for (DWORD slot = 0; slot < XUSER_MAX_COUNT && captured == 0; ++slot) {
        XINPUT_STATE st{};
        if (g.xiGetState(slot, &st) != ERROR_SUCCESS) {
            continue;
        }
        const uint16_t newlyPressed = static_cast<uint16_t>(st.Gamepad.wButtons & ~g.padCaptureBaseline);
        if (newlyPressed != 0) {
            // Isolate lowest set bit so a single button code is stored.
            captured = static_cast<uint32_t>(newlyPressed & static_cast<uint16_t>(-static_cast<int16_t>(newlyPressed)));
            break;
        }
    }
    if (captured != 0) {
        const ControlRow& row = kControlRows[g.captureRow];
        if (row.padField) {
            g.controls.*(row.padField) = captured;
            SaveControlsNow();
        }
        CancelCapture();
        if (g.hwnd) {
            InvalidateRect(g.hwnd, nullptr, FALSE);
        }
    }
}

void PaintControlsTab(float y, float W, float H) {
    vcl::ui::Canvas& c = g.canvas;

    // Header row + Saved badge
    c.Text(L"Click any Keyboard or Controller cell to rebind (Esc cancels)",
           Rect(kPad, y + 2.0f, W - kPad * 2.0f - 180.0f, 22.0f), Font::Small, col::Muted);
    if (!g.controlsSavedBadge.empty()) {
        const bool isErr = g.controlsSavedBadge.find(L"Failed") != std::wstring::npos;
        c.Text(g.controlsSavedBadge, Rect(W - kPad - 220.0f, y + 2.0f, 220.0f, 22.0f),
               Font::Badge, isErr ? col::Red : col::Green, DWRITE_TEXT_ALIGNMENT_TRAILING);
    }
    y += 28.0f;

    // Table container
    const float tableH = std::max(180.0f, H - y - 104.0f);
    const D2D1_RECT_F tableRect = Rect(kPad, y, W - kPad * 2.0f, tableH);
    c.Fill(tableRect, col::Input, 8.0f);
    c.Stroke(tableRect, col::Border, 8.0f);

    const float colW = tableRect.right - tableRect.left;
    const float actionW = colW * 0.40f;
    const float kbW = colW * 0.30f;
    const float padW = colW - actionW - kbW;
    constexpr float kHdrH = 30.0f;
    constexpr float kRowH = 36.0f;

    // Column header bar
    const D2D1_RECT_F hdrRect = Rect(tableRect.left, tableRect.top, colW, kHdrH);
    c.Fill(hdrRect, col::Card, 8.0f);
    c.Line(tableRect.left, hdrRect.bottom, tableRect.right, hdrRect.bottom, col::Border);
    c.Text(L"ACTION", Rect(tableRect.left + 14.0f, hdrRect.top, actionW - 14.0f, kHdrH), Font::Badge, col::Cyan);
    c.Text(L"KEYBOARD BINDING", Rect(tableRect.left + actionW + 6.0f, hdrRect.top, kbW - 12.0f, kHdrH),
           Font::Badge, col::Cyan, DWRITE_TEXT_ALIGNMENT_CENTER);
    c.Text(L"CONTROLLER BINDING", Rect(tableRect.left + actionW + kbW + 6.0f, hdrRect.top, padW - 12.0f, kHdrH),
           Font::Badge, col::Cyan, DWRITE_TEXT_ALIGNMENT_CENTER);

    const D2D1_RECT_F bodyRect = D2D1::RectF(tableRect.left, hdrRect.bottom, tableRect.right, tableRect.bottom);
    const float bodyH = bodyRect.bottom - bodyRect.top;
    const float contentH = static_cast<float>(std::size(kControlRows)) * kRowH + 8.0f;
    const float maxScroll = std::max(0.0f, contentH - bodyH);
    if (g.mouse.wheel != 0.0f && Hot(bodyRect)) {
        g.controlsScroll -= g.mouse.wheel;
        g.mouse.wheel = 0.0f;
    }
    g.controlsScroll = std::clamp(g.controlsScroll, 0.0f, maxScroll);

    const std::wstring modPrefix = vc::FriendlyPadName(g.controls.padChordMod) + L" + ";

    c.PushClip(bodyRect);
    g.hitClip = bodyRect;
    float ry = bodyRect.top + 4.0f - g.controlsScroll;
    for (int i = 0; i < static_cast<int>(std::size(kControlRows)); ++i) {
        const ControlRow& row = kControlRows[i];
        if ((i & 1) == 1) {
            c.Fill(Rect(bodyRect.left + 2.0f, ry, colW - 4.0f, kRowH - 2.0f), Hex(0x1E1434, 0.65f), 4.0f);
        }
        c.Text(row.action, Rect(bodyRect.left + 14.0f, ry, actionW - 18.0f, kRowH - 2.0f), Font::Body, col::Text);

        // Keyboard cell
        const D2D1_RECT_F kbCell = Rect(bodyRect.left + actionW + 6.0f, ry + 3.0f, kbW - 12.0f, kRowH - 8.0f);
        if (row.keyField) {
            const bool capKb = (g.captureKind == CaptureKind::Keyboard && g.captureRow == i);
            const bool hotKb = Hot(kbCell);
            g.hand = g.hand || hotKb;
            c.Fill(kbCell, capKb ? D2D1_COLOR_F{ col::Accent.r, col::Accent.g, col::Accent.b, 0.22f }
                                 : (hotKb ? col::Hover : col::Card), 6.0f);
            c.Stroke(kbCell, capKb ? col::Accent : (hotKb ? col::Cyan : col::Border), 6.0f);
            const std::wstring kbText = capKb ? L"Press any key... (Esc)"
                                              : vc::FriendlyKeyName(g.controls.*(row.keyField));
            c.Text(kbText, kbCell, capKb ? Font::Small : Font::BodySemi, capKb ? col::Accent : col::Text,
                   DWRITE_TEXT_ALIGNMENT_CENTER);
            if (TakeClick(kbCell)) {
                CancelCapture();
                g.captureKind = CaptureKind::Keyboard;
                g.captureRow = i;
            }
        } else {
            c.Text(L"—", kbCell, Font::Small, col::Faint, DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        // Controller cell
        const D2D1_RECT_F padCell = Rect(bodyRect.left + actionW + kbW + 6.0f, ry + 3.0f, padW - 12.0f, kRowH - 8.0f);
        if (row.padField) {
            const bool capPad = (g.captureKind == CaptureKind::Gamepad && g.captureRow == i);
            const bool hotPad = Hot(padCell);
            g.hand = g.hand || hotPad;
            c.Fill(padCell, capPad ? D2D1_COLOR_F{ col::Cyan.r, col::Cyan.g, col::Cyan.b, 0.20f }
                                   : (hotPad ? col::Hover : col::Card), 6.0f);
            c.Stroke(padCell, capPad ? col::Cyan : (hotPad ? col::Cyan : col::Border), 6.0f);
            std::wstring padText;
            if (capPad) {
                padText = L"Press pad btn... (Esc)";
            } else {
                const std::wstring btnName = vc::FriendlyPadName(g.controls.*(row.padField));
                padText = row.isChordPad ? (modPrefix + btnName) : btnName;
            }
            c.Text(padText, padCell, capPad ? Font::Small : Font::BodySemi, capPad ? col::Cyan : col::Text,
                   DWRITE_TEXT_ALIGNMENT_CENTER);
            if (TakeClick(padCell)) {
                CancelCapture();
                g.captureKind = CaptureKind::Gamepad;
                g.captureRow = i;
                g.padCaptureBaseline = SnapshotLauncherPadButtons();
                if (g.hwnd) {
                    SetTimer(g.hwnd, kPadCaptureTimer, 30, nullptr);
                }
            }
        } else {
            c.Text(row.fixedPadLabel ? row.fixedPadLabel : L"—", padCell, Font::Small, col::Muted,
                   DWRITE_TEXT_ALIGNMENT_CENTER);
        }

        ry += kRowH;
    }
    c.PopClip();
    g.hitClip = D2D1::RectF(0.0f, 0.0f, W, H);

    // Bottom action row: Save Controls + Reset Defaults
    const float btnY = tableRect.bottom + 14.0f;
    if (NeonButton(Rect(kPad, btnY, 200.0f, 40.0f), L"SAVE CONTROLS", true)) {
        CancelCapture();
        SaveControlsNow(L"Saved to VImenu.ini");
    }
    if (SecondaryButton(Rect(kPad + 194.0f, btnY, 160.0f, 38.0f), L"Reset Defaults", true)) {
        CancelCapture();
        g.controls = vc::ControlsConfig{};
        SaveControlsNow(L"Defaults saved to VImenu.ini");
    }
}

void PaintHeader(float W) {
    vcl::ui::Canvas& c = g.canvas;
    c.Fill(Rect(1.0f, 1.0f, W - 2.0f, kHeaderH - 1.0f), col::Header);
    c.LineGradientH(1.0f, kHeaderH - 0.5f, W - 1.0f, kHeaderH - 0.5f, col::Cyan, col::Accent, 1.2f);
    DrawLogo(Rect(14.0f, 9.0f, 26.0f, 26.0f), false);
    const std::wstring title = L"VImenu v" VIMENU_VERSION_WSTRING L" // LAUNCHER & INJECTOR";
    c.Text(title, Rect(48.0f, 0.0f, W - 180.0f, kHeaderH), Font::Title, col::Text);

    const D2D1_RECT_F minR = Rect(W - kWinBtnW * 3.0f - 2.0f, 2.0f, kWinBtnW, kHeaderH - 3.0f);
    const D2D1_RECT_F maxR = Rect(W - kWinBtnW * 2.0f - 2.0f, 2.0f, kWinBtnW, kHeaderH - 3.0f);
    const D2D1_RECT_F closeR = Rect(W - kWinBtnW - 2.0f, 2.0f, kWinBtnW, kHeaderH - 3.0f);
    const bool minHot = Hot(minR);
    const bool maxHot = Hot(maxR);
    const bool closeHot = Hot(closeR);
    if (minHot) c.Fill(minR, col::Hover);
    if (maxHot) c.Fill(maxR, col::Hover);
    if (closeHot) c.Fill(closeR, col::Accent);
    const float cy = kHeaderH * 0.5f;
    // Minimize icon
    const float cx = minR.left + kWinBtnW * 0.5f;
    c.Line(cx - 5.5f, cy + 1.0f, cx + 5.5f, cy + 1.0f, minHot ? col::Text : col::Muted, 1.3f);
    // Maximize/restore icon
    const float mx = maxR.left + kWinBtnW * 0.5f;
    c.Stroke(Rect(mx - 5.0f, cy - 5.0f, 10.0f, 10.0f), maxHot ? col::Text : col::Muted, 0.5f, 1.3f);
    // Close icon
    const float xx = closeR.left + kWinBtnW * 0.5f;
    c.Line(xx - 5.0f, cy - 5.0f, xx + 5.0f, cy + 5.0f, closeHot ? col::Text : col::Muted, 1.4f);
    c.Line(xx - 5.0f, cy + 5.0f, xx + 5.0f, cy - 5.0f, closeHot ? col::Text : col::Muted, 1.4f);
    if (TakeClick(minR)) {
        Defer([] { ShowWindow(g.hwnd, SW_MINIMIZE); });
    }
    if (TakeClick(maxR)) {
        Defer([] { ShowWindow(g.hwnd, IsZoomed(g.hwnd) ? SW_RESTORE : SW_MAXIMIZE); });
    }
    if (TakeClick(closeR)) {
        Defer([] { PostMessageW(g.hwnd, WM_CLOSE, 0, 0); });
    }
}

void Paint() {
    if (!g.canvas.Begin()) {
        return;
    }
    const float W = g.canvas.Width();
    const float H = g.canvas.Height();
    g.hitClip = D2D1::RectF(0.0f, 0.0f, W, H);
    g.hand = false;

    vcl::ui::Canvas& c = g.canvas;
    const std::vector<size_t> rows = VisibleRows();
    const vcl::ProcessInfo* selProc = FindSelectedProcess(rows);
    g.selectedPid = selProc ? selProc->pid : 0;
    const bool asiOk = FileExists(g.dllPath);

    PaintHeader(W);
    float y = kHeaderH + kPad;

    if (g.showControls) {
        if (SecondaryButton(Rect(kPad, y, 96.0f, 30.0f), L"< BACK")) {
            CancelCapture();
            g.showControls = false;
        }
        c.Text(L"CONTROLS", Rect(kPad + 110.0f, y, 200.0f, 30.0f), Font::Heading, col::Text);
        PaintControlsTab(y + 44.0f, W, H);
    } else {
        // --- Top Section: 2-Column Grid (Left status card + Right action stack).
        const float colW = (W - kPad * 3.0f) * 0.5f;
        const float topH = 164.0f;
        const D2D1_RECT_F left = Rect(kPad, y, colW, topH);
        const bool leftHot = Hot(left);
        g.hand = g.hand || leftHot;
        c.Fill(left, col::Card, 8.0f);
        c.Stroke(left, leftHot ? col::Cyan : col::Border, 8.0f, 1.3f);
        DrawLogo(Rect(left.left + 20.0f, left.top + 16.0f, 126.0f, topH - 32.0f), true);

        std::wstring target = L"None (click to pick)";
        D2D1_COLOR_F targetCol = col::Faint;
        if (selProc) {
            target = selProc->name;
            targetCol = col::Text;
        } else if (!g.targets.empty()) {
            target = fs::path(g.targets.front().path).filename().wstring();
            targetCol = col::Text;
        }
        std::wstring status = L"WAITING FOR GAME";
        D2D1_COLOR_F statusCol = col::Muted;
        if (!asiOk) {
            status = L"PAYLOAD MISSING";
            statusCol = col::Red;
        } else if (selProc && selProc->vimenu) {
            status = L"INJECTED";
            statusCol = col::Cyan;
        } else if (selProc) {
            status = L"READY TO INJECT";
            statusCol = col::Text;
        }
        const float fx = left.left + 164.0f;
        const float lblW = 94.0f;
        const float vx = fx + lblW;
        const float vw = std::max(60.0f, left.right - vx - 14.0f);
        struct Field { const wchar_t* label; std::wstring value; D2D1_COLOR_F col; };
        const Field fields[] = { { L"TARGET:", target, targetCol }, { L"STATUS:", status, statusCol },
                                 { L"PLATFORM:", L"PC (DX12)", col::Text } };
        const float rowStep = 36.0f;
        const float startY = left.top + (topH - rowStep * 3.0f) * 0.5f;
        for (int i = 0; i < 3; ++i) {
            const float by = startY + rowStep * static_cast<float>(i);
            c.Text(fields[i].label, Rect(fx, by, lblW, rowStep), Font::Value, col::Faint);
            c.Text(fields[i].value, Rect(vx, by, vw, rowStep), Font::Value, fields[i].col);
        }
        if (TakeClick(left) && !selProc) {
            Defer([] { (void)ChooseGame(); });
        }

        // --- Right Stack: Inject, Launch & Inject, Auto-Inject on Startup.
        const float rx = kPad * 2.0f + colW;
        const float btnH = 48.0f;
        const float gap = 10.0f;
        const bool canInject = asiOk && selProc != nullptr && !selProc->vimenu;
        if (NeonButton(Rect(rx, y, colW, btnH), L"[ INJECT VImenu.asi ]", canInject)) {
            const DWORD pid = selProc->pid;
            const std::wstring name = selProc->name;
            Defer([pid, name] { InjectIntoSelected(pid, name); });
        }
        if (GradientButton(Rect(rx, y + btnH + gap, colW, btnH), L"[ LAUNCH GAME & INJECT ]", asiOk)) {
            Defer(LaunchGame);
        }
        const D2D1_RECT_F autoRow = Rect(rx, y + (btnH + gap) * 2.0f, colW, topH - (btnH + gap) * 2.0f);
        c.Fill(autoRow, col::Card, 7.0f);
        c.Stroke(autoRow, col::Border, 7.0f, 1.3f);
        const std::wstring autoPrefix = L"[ AUTO-INJECT ON STARTUP ] ";
        const std::wstring autoState = g.autoAttach ? L"[ON]" : L"[OFF]";
        const float prefW = c.Measure(autoPrefix, Font::Heading);
        const float stW = c.Measure(autoState, Font::Heading);
        const float th = 22.0f;
        const float togW = 44.0f;
        const float autoTextAreaW = colW - togW - 28.0f;
        const float autoTextX = autoRow.left + std::max(14.0f, (autoTextAreaW - (prefW + stW)) * 0.5f);
        const float autoH = autoRow.bottom - autoRow.top;
        c.Text(autoPrefix, Rect(autoTextX, autoRow.top, prefW + 4.0f, autoH), Font::Heading, col::Text);
        c.Text(autoState, Rect(autoTextX + prefW + 2.0f, autoRow.top, stW + 8.0f, autoH), Font::Heading,
               g.autoAttach ? col::Cyan : col::Faint);
        if (ToggleSwitch(Rect(autoRow.right - 14.0f - togW, (autoRow.top + autoRow.bottom - th) * 0.5f, togW, th),
                         g.autoAttach)) {
            g.autoAttach = !g.autoAttach;
            if (g.autoAttach) {
                Log(L"INFO", L"Auto-inject enabled: next DX12 game will load VImenu.asi");
                Defer(RefreshProcesses);
            } else {
                Log(L"INFO", L"Auto-inject disabled");
            }
        }
        y += topH + 14.0f;

        // --- Middle Section: ACTIVE PROCESSES card.
        constexpr float kLogH = 182.0f;
        constexpr float kRowH = 29.0f;
        constexpr float kHdrH = 28.0f;
        const D2D1_RECT_F panel = Rect(kPad, y, W - kPad * 2.0f, std::max(145.0f, H - y - kPad - kLogH - 14.0f));
        c.Fill(panel, col::Card, 8.0f);
        c.Stroke(panel, col::Border, 8.0f, 1.3f);
        c.Text(L"ACTIVE PROCESSES", Rect(panel.left + 16.0f, panel.top + 10.0f, 240.0f, 24.0f), Font::Heading, col::Text);
        const D2D1_RECT_F tog = Rect(panel.right - 16.0f - 42.0f, panel.top + 11.0f, 42.0f, 22.0f);
        const D2D1_RECT_F showLbl = Rect(tog.left - 170.0f, panel.top + 10.0f, 160.0f, 24.0f);
        c.Text(L"SHOW ALL PROCESSES", showLbl, Font::Badge, col::Faint, DWRITE_TEXT_ALIGNMENT_TRAILING);
        if (ToggleSwitch(tog, g.showAll)) {
            g.showAll = !g.showAll;
            g.listScroll = 0.0f;
        }
        if (RefreshButton(Rect(showLbl.left - 14.0f - 78.0f, panel.top + 9.0f, 78.0f, 26.0f), L"REFRESH", !g.procBusy)) {
            Defer(RefreshProcesses);
        }

        const D2D1_RECT_F tbl = D2D1::RectF(panel.left + 14.0f, panel.top + 44.0f, panel.right - 14.0f, panel.bottom - 14.0f);
        c.Fill(tbl, col::Input, 6.0f);
        c.Stroke(tbl, Hex(0x2D3146), 6.0f, 1.0f);

        const D2D1_RECT_F hdr = Rect(tbl.left + 1.0f, tbl.top + 1.0f, tbl.right - tbl.left - 2.0f, kHdrH);
        c.Fill(hdr, col::TableHdr, 5.0f);
        c.Line(hdr.left, hdr.bottom, hdr.right, hdr.bottom, Hex(0x2E3348), 1.0f);
        const D2D1_RECT_F body = D2D1::RectF(tbl.left + 1.0f, hdr.bottom + 1.0f, tbl.right - 1.0f, tbl.bottom - 2.0f);
        const float bodyH = body.bottom - body.top;
        const float contentH = static_cast<float>(rows.size()) * kRowH;
        const float maxScroll = std::max(0.0f, contentH - bodyH);
        if (g.mouse.wheel != 0.0f && Hot(body)) {
            g.listScroll -= g.mouse.wheel;
            g.mouse.wheel = 0.0f;
        }
        g.listScroll = std::clamp(g.listScroll, 0.0f, maxScroll);
        const float rowW = body.right - body.left - (maxScroll > 0.0f ? 12.0f : 0.0f);
        const float nameX = 14.0f;
        const float pidX = rowW * 0.28f;
        const float stateX = rowW * 0.44f;
        const float winX = rowW * 0.66f;
        for (const auto& [label, x] : { std::pair{ L"PROCESS", nameX }, std::pair{ L"PID", pidX },
                                        std::pair{ L"STATE", stateX }, std::pair{ L"WINDOW", winX } }) {
            c.Text(label, Rect(body.left + x, hdr.top, 160.0f, kHdrH), Font::Badge, col::Faint);
        }

        c.PushClip(body);
        g.hitClip = body;
        if (rows.empty()) {
            c.Text(L"No matching processes - waiting for a game to start...",
                   Rect(body.left + 14.0f, body.top + 6.0f, rowW - 20.0f, kRowH), Font::Small, col::Faint);
        }
        for (size_t i = 0; i < rows.size(); ++i) {
            const float ry = body.top + static_cast<float>(i) * kRowH - g.listScroll;
            if (ry + kRowH < body.top || ry > body.bottom) {
                continue;
            }
            const vcl::ProcessInfo& p = g.procs[rows[i]];
            const D2D1_RECT_F rr = Rect(body.left, ry, rowW, kRowH);
            const bool hot = Hot(rr);
            const bool sel = p.pid == g.selectedPid;
            g.hand = g.hand || hot;
            if (sel) {
                c.Fill(rr, Hex(0x32364C), 0.0f);
                c.Fill(Rect(rr.left, rr.top, 3.0f, kRowH), col::Cyan, 0.0f);
            } else if (hot) {
                c.Fill(rr, col::Hover, 0.0f);
            } else if ((i & 1) == 1) {
                c.Fill(rr, Hex(0x1C1F2E), 0.0f);
            } else {
                c.Fill(rr, Hex(0x161826), 0.0f);
            }
            const float x0 = rr.left;
            c.Text(p.name, Rect(x0 + nameX, rr.top, pidX - nameX - 8.0f, kRowH), Font::Body, col::Text);
            c.Text(std::to_wstring(p.pid), Rect(x0 + pidX, rr.top, stateX - pidX - 8.0f, kRowH), Font::Small, col::Muted);
            const D2D1_COLOR_F stateCol = p.vimenu ? col::Cyan : (p.d3d12 ? col::Muted : col::Faint);
            c.Text(vcl::StateLabel(p), Rect(x0 + stateX, rr.top, winX - stateX - 8.0f, kRowH), Font::Badge, stateCol);
            c.Text(p.title, Rect(x0 + winX, rr.top, rowW - winX - 10.0f, kRowH), Font::Small, col::Muted);
            if (hot && g.mouse.dbl && asiOk && !p.vimenu) {
                g.selectedPid = p.pid;
                g.mouse.dbl = false;
                const DWORD pid = p.pid;
                const std::wstring name = p.name;
                Defer([pid, name] { InjectIntoSelected(pid, name); });
            } else if (TakeClick(rr)) {
                g.selectedPid = p.pid;
                InvalidateRect(g.hwnd, nullptr, FALSE);
            }
        }
        c.PopClip();
        g.hitClip = D2D1::RectF(0.0f, 0.0f, W, H);
        if (maxScroll > 0.0f) {
            const float thumbH = std::max(24.0f, bodyH * bodyH / contentH);
            const float thumbY = body.top + (bodyH - thumbH) * (g.listScroll / maxScroll);
            c.Fill(Rect(body.right - 8.0f, body.top, 4.0f, bodyH), col::Card, 2.0f);
            c.Fill(Rect(body.right - 8.0f, thumbY, 4.0f, thumbH), col::Border, 2.0f);
        }
        y += panel.bottom - panel.top + 14.0f;

        // --- Bottom Section: 2-Column Split (LOG OUTPUT + SETTINGS).
        const float logW = (W - kPad * 3.0f) * 0.67f;
        const D2D1_RECT_F logR = Rect(kPad, y, logW, kLogH);
        c.Fill(logR, col::Card, 8.0f);
        c.Stroke(logR, col::Border, 8.0f, 1.3f);
        c.Text(L"LOG OUTPUT", Rect(logR.left + 16.0f, logR.top + 10.0f, 180.0f, 22.0f), Font::Heading, col::Text);
        const D2D1_RECT_F logInner = D2D1::RectF(logR.left + 14.0f, logR.top + 38.0f, logR.right - 14.0f, logR.bottom - 14.0f);
        c.Fill(logInner, col::Input, 6.0f);
        c.Stroke(logInner, Hex(0x2B2E42), 6.0f, 1.0f);
        c.PushClip(logInner);
        constexpr float kLineH = 21.0f;
        const size_t fit = static_cast<size_t>(std::max(1.0f, (logInner.bottom - logInner.top - 12.0f) / kLineH));
        float ly = logInner.top + 8.0f;
        for (size_t i = g.log.size() > fit ? g.log.size() - fit : 0; i < g.log.size(); ++i) {
            const LogLine& l = g.log[i];
            const D2D1_COLOR_F tagCol = l.tag == L"ERR" ? col::Red : l.tag == L"WARN" ? col::Amber
                                        : l.tag == L"OK" ? col::Green : l.tag == L"HOOK" ? col::Hook : col::Cyan;
            c.Text(L"[" + l.time + L"]", Rect(logInner.left + 12.0f, ly, 76.0f, kLineH), Font::Mono, col::Faint);
            c.Text(L"[" + l.tag + L"]", Rect(logInner.left + 92.0f, ly, 56.0f, kLineH), Font::Mono, tagCol);
            c.Text(l.text, Rect(logInner.left + 150.0f, ly, logInner.right - logInner.left - 160.0f, kLineH),
                   Font::Mono, col::Muted);
            ly += kLineH;
        }
        c.PopClip();

        const D2D1_RECT_F setR = Rect(kPad * 2.0f + logW, y, W - kPad * 3.0f - logW, kLogH);
        const bool setHot = Hot(setR);
        g.hand = g.hand || setHot;
        c.Fill(setR, col::Card, 8.0f);
        c.Stroke(setR, setHot ? col::Cyan : col::Border, 8.0f, 1.3f);
        c.Text(L"SETTINGS", Rect(setR.left + 16.0f, setR.top + 10.0f, 140.0f, 22.0f), Font::Heading, col::Text);
        c.Text(L"(synced from VImenu.ini)", Rect(setR.left + 16.0f, setR.top + 30.0f, setR.right - setR.left - 32.0f, 18.0f),
               Font::Small, col::Faint);

        std::wstring hotkeyVal = vc::FriendlyKeyName(g.cfg.controls.keyToggleMenu);
        if (g.cfg.controls.padChordMod != 0 && g.cfg.controls.padToggleMenu != 0) {
            hotkeyVal += L" / " + vc::FriendlyPadName(g.cfg.controls.padChordMod) + L"+" +
                         vc::FriendlyPadName(g.cfg.controls.padToggleMenu);
        }
        const char* presetName = vc::kThemePresets[std::clamp(g.cfg.theme.preset, 0, vc::kThemeCustom)].name;
        const std::wstring themeVal(presetName, presetName + std::strlen(presetName));
        const std::pair<const wchar_t*, std::wstring> settingsRows[] = {
            { L"Hotkey: ", hotkeyVal },
            { L"Noclip: ", vc::FriendlyKeyName(g.cfg.controls.keyNoclip) },
            { L"Config: ", L"VImenu.ini" },
            { L"Theme: ", themeVal },
            { L"Auto-Inject: ", g.autoAttach ? L"Enabled" : L"Disabled" },
        };
        float sy = setR.top + 56.0f;
        for (const auto& [k, v] : settingsRows) {
            c.Text(std::wstring(k) + v, Rect(setR.left + 16.0f, sy, setR.right - setR.left - 32.0f, 22.0f),
                   Font::Body, col::Muted);
            sy += 22.0f;
        }
        if (TakeClick(setR)) {
            g.showControls = true;
        }
    }

    // Outer cyan-to-magenta neon gradient window frame border.
    c.StrokeGradientH(Rect(0.5f, 0.5f, W - 1.0f, H - 1.0f), col::Cyan, col::Accent, 8.0f, 2.0f);

    c.End();
    g.mouse.clicked = false;
    g.mouse.dbl = false;
    g.mouse.wheel = 0.0f;

    if (!g.actions.empty()) {
        PostMessageW(g.hwnd, kMsgActions, 0, 0);
    }
}

void OnCreate(HWND hwnd) {
    g.hwnd = hwnd;
    g.dpi = static_cast<float>(GetDpiForWindow(hwnd));
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    const DWORD corner = 2 /* DWMWCP_ROUND */;
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
    const COLORREF border = RGB(0xE4, 0x22, 0xA0);  // neon magenta fallback border (Windows 11)
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &border, sizeof(border));
    const MARGINS shadow{ 1, 1, 1, 1 };  // keeps the DWM shadow on the captionless window
    DwmExtendFrameIntoClientArea(hwnd, &shadow);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    g.canvas.Init(hwnd);
    g.canvas.SetDpi(g.dpi);
    SetTimer(hwnd, kProcTimer, 2000, nullptr);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
        case WM_CREATE:
            OnCreate(hwnd);
            return 0;
        case WM_PAINT:
            ValidateRect(hwnd, nullptr);
            Paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_NCCALCSIZE:
            if (w) {
                // Client area = whole window: the header bar replaces the system caption.
                if (IsZoomed(hwnd)) {
                    auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(l);
                    const UINT dpi = GetDpiForWindow(hwnd);
                    const int f = GetSystemMetricsForDpi(SM_CXFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                    InflateRect(&p->rgrc[0], -f, -f);
                }
                return 0;
            }
            break;
        case WM_NCHITTEST: {
            POINT pt{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
            ScreenToClient(hwnd, &pt);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const int b = static_cast<int>(6.0f * Scale());
            if (!IsZoomed(hwnd)) {
                const bool L = pt.x < b, R = pt.x >= rc.right - b, T = pt.y < b, B = pt.y >= rc.bottom - b;
                if (T && L) return HTTOPLEFT;
                if (T && R) return HTTOPRIGHT;
                if (B && L) return HTBOTTOMLEFT;
                if (B && R) return HTBOTTOMRIGHT;
                if (L) return HTLEFT;
                if (R) return HTRIGHT;
                if (T) return HTTOP;
                if (B) return HTBOTTOM;
            }
            const float x = static_cast<float>(pt.x) / Scale();
            const float yy = static_cast<float>(pt.y) / Scale();
            if (yy < kHeaderH && x < static_cast<float>(rc.right) / Scale() - kWinBtnW * 3.0f - 2.0f) {
                return HTCAPTION;  // drag the window by its header
            }
            return HTCLIENT;
        }
        case WM_SIZE:
            g.canvas.Resize();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_DPICHANGED: {
            g.dpi = static_cast<float>(HIWORD(w));
            g.canvas.SetDpi(g.dpi);
            const RECT* r = reinterpret_cast<const RECT*>(l);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(l);
            mmi->ptMinTrackSize.x = static_cast<LONG>(860.0f * Scale());
            mmi->ptMinTrackSize.y = static_cast<LONG>(620.0f * Scale());
            return 0;
        }
        case WM_MOUSEMOVE: {
            g.mouse.x = static_cast<float>(GET_X_LPARAM(l)) / Scale();
            g.mouse.y = static_cast<float>(GET_Y_LPARAM(l)) / Scale();
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSELEAVE:
            g.mouse.x = g.mouse.y = -1e6f;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP:
            if (g.mouse.ignoreNextUp) {
                g.mouse.ignoreNextUp = false;
            } else {
                g.mouse.clicked = true;
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDBLCLK:
            g.mouse.dbl = true;
            g.mouse.ignoreNextUp = true;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_MOUSEWHEEL:
            g.mouse.wheel += static_cast<float>(GET_WHEEL_DELTA_WPARAM(w)) / WHEEL_DELTA * 48.0f;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(l) == HTCLIENT && reinterpret_cast<HWND>(w) == hwnd) {
                SetCursor(LoadCursorW(nullptr, g.hand ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (g.captureKind != CaptureKind::None) {
                if (w == VK_ESCAPE) {
                    CancelCapture();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                if (g.captureKind == CaptureKind::Keyboard && g.captureRow >= 0 &&
                    g.captureRow < static_cast<int>(std::size(kControlRows))) {
                    const uint32_t vk = ResolveExtendedVk(w, l);
                    const ControlRow& row = kControlRows[g.captureRow];
                    if (row.keyField && vk != 0) {
                        g.controls.*(row.keyField) = vk;
                        SaveControlsNow();
                    }
                    CancelCapture();
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return 0;
                }
                return 0;
            }
            if (msg == WM_KEYDOWN && g.showControls && w == VK_ESCAPE) {
                g.showControls = false;
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (msg == WM_KEYDOWN && !g.showControls && w == VK_RETURN) {
                const std::vector<size_t> rows = VisibleRows();
                if (const vcl::ProcessInfo* p = FindSelectedProcess(rows)) {
                    if (FileExists(g.dllPath) && !p->vimenu) {
                        InjectIntoSelected(p->pid, p->name);
                    } else if (p->vimenu) {
                        SetStatus(p->name + L": VImenu.asi is already loaded.", Tone::Warn);
                    }
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                return 0;
            } else if (msg == WM_KEYDOWN && w == VK_F5) {
                RefreshProcesses();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            break;
        case WM_TIMER:
            if (w == kProcTimer && !IsIconic(hwnd)) {
                RefreshProcesses();
                // Keep the SETTINGS card in step with VImenu.ini (the in-game menu rewrites it live).
                g.cfg = vc::LoadOrCreateConfig(g.moduleDir);
                if (g.captureKind == CaptureKind::None) {
                    g.controls = g.cfg.controls;
                }
            } else if (w == kPadCaptureTimer) {
                PollPadCapture();
            }
            return 0;
        case kMsgProcs: {
            std::unique_ptr<std::vector<vcl::ProcessInfo>> result(
                reinterpret_cast<std::vector<vcl::ProcessInfo>*>(l));
            g.procs = std::move(*result);
            g.procBusy = false;

            const bool anyDx12 = !vcl::FilterProcesses(g.procs, L"", true).empty();
            if (!anyDx12 && !g.waitLogged) {
                Log(L"INFO", L"Waiting for process startup...");
                g.waitLogged = true;
            } else if (anyDx12 && g.waitLogged) {
                g.waitLogged = false;
            }
            const size_t prefIdx = vcl::FindPreferredTarget(g.procs);
            if (prefIdx != SIZE_MAX) {
                const vcl::ProcessInfo& pref = g.procs[prefIdx];
                if (g.selectedPid == 0) {
                    g.selectedPid = pref.pid;
                    Log(L"HOOK", L"Found " + pref.name + L" (PID: " + std::to_wstring(pref.pid) + L")");
                }
                if (g.autoAttach && !pref.vimenu && FileExists(g.dllPath) &&
                    g.autoAttachedPids.insert(pref.pid).second) {
                    InjectIntoSelected(pref.pid, pref.name);
                }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case kMsgActions: {
            std::vector<std::function<void()>> actions;
            actions.swap(g.actions);
            for (auto& a : actions) {
                a();
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, kProcTimer);
            KillTimer(hwnd, kPadCaptureTimer);
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

int RunGui(HINSTANCE inst, bool previewMode = false) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    g.previewMode = previewMode;
    g.dllPath = vcl::DefaultDllPath();
    g.moduleDir = fs::path(g.dllPath).parent_path();
    g.cfg = vc::LoadOrCreateConfig(g.moduleDir);
    g.controls = g.cfg.controls;
    g.targetsIni = g.moduleDir / L"VImenuLauncher.ini";
    g.targets = vcl::LoadTargets(g.targetsIni);
    Log(L"INFO", L"VImenu Launcher v" VIMENU_VERSION_WSTRING L" initialized");
    Log(L"INFO", L"Reading VImenu.ini configuration");
    Log(L"INFO", L"Searching for active game process...");
    if (previewMode) {
        g.autoAttach = true;
        g.procs = {
            { 12480, L"game.exe", L"Game Window", L"", true, true, true, true, false },
            { 8420,  L"steam.exe", L"Steam", L"", true, true, false, false, false },
            { 9540,  L"discord.exe", L"Discord", L"", true, true, false, false, false },
            { 11044, L"VImenuTestHost.exe", L"DX12 Sandbox Host", L"", true, true, true, true, false },
        };
        g.selectedPid = 12480;
        Log(L"HOOK", L"Found game.exe (PID: 12480)");
        Log(L"OK", L"Ready to inject VImenu.asi into process space");
    } else if (FileExists(g.dllPath)) {
        Log(L"OK", L"Ready to inject VImenu.asi into process space");
    } else {
        SetStatus(L"VImenu.asi missing: place it beside VImenuLauncher.exe", Tone::Error);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    wc.lpszClassName = L"VImenuLauncher";
    RegisterClassExW(&wc);

    // Captionless (WM_NCCALCSIZE), so the window size is the client size.
    const float s = static_cast<float>(GetDpiForSystem()) / 96.0f;
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    const HWND hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"VImenu v" VIMENU_VERSION_WSTRING L" // Launcher & Injector", style, CW_USEDEFAULT,
        CW_USEDEFAULT, static_cast<int>(940.0f * s), static_cast<int>(660.0f * s), nullptr, nullptr, inst, nullptr);
    if (!hwnd) {
        return 1;
    }

    RefreshProcesses();
    ShowWindow(hwnd, SW_SHOW);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    CoUninitialize();
    return static_cast<int>(msg.wParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    int rc = 0;
    if (argv && argc == 2 && std::wcscmp(argv[1], L"--preview") == 0) {
        rc = RunGui(inst, true);
    } else if (argv && argc > 1) {
        rc = RunCli(argc, argv);
    } else {
        rc = RunGui(inst, false);
    }
    LocalFree(argv);
    return rc;
}
