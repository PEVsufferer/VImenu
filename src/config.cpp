#include "config.h"

#include <algorithm>
#include <cwchar>
#include <cwctype>
#include <fstream>
#include <string>

namespace vc {

namespace {

constexpr char kDefaultIni[] =
    "; VImenu configuration. Edits are hot-reloaded while the game runs.\n"
    "; Key names: A-Z, 0-9, F1-F24, Space, Shift, Ctrl, Alt, Tab, Insert, Plus, Minus,\n"
    ";            LBracket, RBracket, Up, Down, Left, Right, or hex (0x41).\n"
    "\n"
    "[hud]\n"
    "menu_scale=1.20     ; 0.75 - 1.75\n"
    "\n"
    "[controls]\n"
    "key_toggle_menu=F4\n"
    "pad_chord_mod=0x0200   ; held button (RB / R1)\n"
    "pad_toggle_menu=0x4000 ; pressed with it (X / Square)\n";

void ReadFloat(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, float& out, float lo, float hi) {
    const std::wstring s = ReadIniString(ini, sec, key);
    wchar_t* end = nullptr;
    const float v = std::wcstof(s.c_str(), &end);
    if (!s.empty() && end != s.c_str()) {
        out = std::clamp(v, lo, hi);
    }
}

void ReadHexOrKey(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, uint32_t& out) {
    const std::wstring s = ReadIniString(ini, sec, key);
    if (s.empty()) {
        return;
    }
    if (const uint32_t vk = ParseKey(s); vk != 0) {
        out = vk;
        return;
    }
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(s.c_str(), &end, 0);
    if (end != s.c_str() && v > 0 && v <= 0xFFFFu) {
        out = static_cast<uint32_t>(v);
    }
}

void ReadPadCode(const std::wstring& ini, const wchar_t* sec, const wchar_t* key, uint32_t& out) {
    const std::wstring s = ReadIniString(ini, sec, key);
    if (s.empty()) {
        return;
    }
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(s.c_str(), &end, 0);
    if (end != s.c_str() && v > 0 && v <= 0xFFFFu) {
        out = static_cast<uint32_t>(v);
    }
}

struct NamedKey {
    const wchar_t* name;
    uint32_t vk;
};
constexpr NamedKey kNamedKeys[] = {
    { L"Space", VK_SPACE }, { L"Shift", VK_SHIFT }, { L"Ctrl", VK_CONTROL }, { L"Control", VK_CONTROL },
    { L"Alt", VK_MENU }, { L"Tab", VK_TAB }, { L"Insert", VK_INSERT }, { L"Ins", VK_INSERT },
    { L"Plus", VK_OEM_PLUS }, { L"Minus", VK_OEM_MINUS }, { L"LBracket", VK_OEM_4 }, { L"RBracket", VK_OEM_6 },
    { L"Up", VK_UP }, { L"Down", VK_DOWN }, { L"Left", VK_LEFT }, { L"Right", VK_RIGHT },
};

} // namespace

std::wstring ReadIniString(const std::wstring& iniPath, const wchar_t* section, const wchar_t* key) {
    wchar_t buf[1024]{};
    GetPrivateProfileStringW(section, key, L"", buf, static_cast<DWORD>(std::size(buf)), iniPath.c_str());
    std::wstring s(buf);
    // GetPrivateProfileString keeps trailing "; comment" text: strip it and whitespace.
    if (const size_t semi = s.find(L';'); semi != std::wstring::npos) {
        s.resize(semi);
    }
    while (!s.empty() && std::iswspace(s.back())) {
        s.pop_back();
    }
    return s;
}

std::filesystem::path GetModuleDirectory(HMODULE hModule) {
    wchar_t path[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(hModule, path, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return std::filesystem::current_path();
    }
    return std::filesystem::path(path).parent_path();
}

std::filesystem::path GetIniPath(const std::filesystem::path& moduleDir) {
    return moduleDir / L"VImenu.ini";
}

uint32_t ParseKey(std::wstring_view name) {
    if (name.empty()) {
        return 0;
    }
    if (name.size() == 1) {
        const wchar_t c = static_cast<wchar_t>(std::towupper(name[0]));
        if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) {
            return c;
        }
        switch (c) {
            case L'+': return VK_OEM_PLUS;
            case L'-': return VK_OEM_MINUS;
            case L'[': return VK_OEM_4;
            case L']': return VK_OEM_6;
            default: return 0;
        }
    }
    const std::wstring s(name);
    if ((s[0] == L'F' || s[0] == L'f') && std::iswdigit(s[1])) {
        const int n = _wtoi(s.c_str() + 1);
        return (n >= 1 && n <= 24) ? static_cast<uint32_t>(VK_F1 + n - 1) : 0;
    }
    if (s.size() > 2 && s[0] == L'0' && (s[1] == L'x' || s[1] == L'X')) {
        const unsigned long v = std::wcstoul(s.c_str() + 2, nullptr, 16);
        return (v > 0 && v < 0xFF) ? static_cast<uint32_t>(v) : 0;
    }
    for (const NamedKey& n : kNamedKeys) {
        if (_wcsicmp(s.c_str(), n.name) == 0) {
            return n.vk;
        }
    }
    return 0;
}

std::wstring KeyName(uint32_t vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    for (const NamedKey& n : kNamedKeys) {  // first entry per code is the canonical name
        if (n.vk == vk) {
            return n.name;
        }
    }
    wchar_t hex[8]{};
    swprintf_s(hex, L"0x%02X", vk & 0xFF);
    return hex;
}

std::wstring FriendlyKeyName(uint32_t vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24) {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
        return L"Num " + std::to_wstring(vk - VK_NUMPAD0);
    }
    switch (vk) {
        case VK_SPACE: return L"Space";
        case VK_LSHIFT: return L"LShift";
        case VK_RSHIFT: return L"RShift";
        case VK_SHIFT: return L"Shift";
        case VK_LCONTROL: return L"Left Ctrl";
        case VK_RCONTROL: return L"Right Ctrl";
        case VK_CONTROL: return L"Ctrl";
        case VK_LMENU: return L"LAlt";
        case VK_RMENU: return L"RAlt";
        case VK_MENU: return L"Alt";
        case VK_TAB: return L"Tab";
        case VK_RETURN: return L"Enter";
        case VK_BACK: return L"Backspace";
        case VK_DELETE: return L"Delete";
        case VK_INSERT: return L"Insert";
        case VK_ESCAPE: return L"Esc";
        case VK_CAPITAL: return L"Caps Lock";
        case VK_UP: return L"Up";
        case VK_DOWN: return L"Down";
        case VK_LEFT: return L"Left";
        case VK_RIGHT: return L"Right";
        case VK_HOME: return L"Home";
        case VK_END: return L"End";
        case VK_PRIOR: return L"Page Up";
        case VK_NEXT: return L"Page Down";
        case VK_OEM_PLUS: return L"+";
        case VK_OEM_MINUS: return L"-";
        case VK_OEM_4: return L"[";
        case VK_OEM_6: return L"]";
        case VK_OEM_3: return L"~";
        case 0: return L"Unbound";
        default: break;
    }
    wchar_t hex[8]{};
    swprintf_s(hex, L"0x%02X", vk & 0xFFu);
    return hex;
}

std::wstring FriendlyPadName(uint32_t code) {
    switch (code) {
        case 0x0001u: return L"D-Up";
        case 0x0002u: return L"D-Down";
        case 0x0004u: return L"D-Left";
        case 0x0008u: return L"D-Right";
        case 0x0010u: return L"Start";
        case 0x0020u: return L"Back";
        case 0x0040u: return L"LS";
        case 0x0080u: return L"RS";
        case 0x0100u: return L"LB";
        case 0x0200u: return L"RB";
        case 0x1000u: return L"A";
        case 0x2000u: return L"B";
        case 0x4000u: return L"X";
        case 0x8000u: return L"Y";
        case 0: return L"Unbound";
        default: break;
    }
    wchar_t hex[10]{};
    swprintf_s(hex, L"0x%04X", code & 0xFFFFu);
    return hex;
}

Config LoadOrCreateConfig(const std::filesystem::path& moduleDir) {
    const std::filesystem::path iniPath = GetIniPath(moduleDir);
    std::error_code ec;
    if (!std::filesystem::exists(iniPath, ec)) {
        std::ofstream(iniPath, std::ios::binary) << kDefaultIni;
    }

    Config c{};
    const std::wstring ini = iniPath.wstring();
    ReadFloat(ini, L"hud", L"menu_scale", c.menuScale, 0.75f, 1.75f);
    ReadHexOrKey(ini, L"controls", L"key_toggle_menu", c.controls.keyToggleMenu);
    ReadPadCode(ini, L"controls", L"pad_chord_mod", c.controls.padChordMod);
    ReadPadCode(ini, L"controls", L"pad_toggle_menu", c.controls.padToggleMenu);
    return c;
}

bool SaveControls(const std::filesystem::path& moduleDir, const ControlsConfig& ctrl) {
    const std::filesystem::path iniPath = GetIniPath(moduleDir);
    std::error_code ec;
    if (!std::filesystem::exists(iniPath, ec)) {
        std::ofstream(iniPath, std::ios::binary) << kDefaultIni;
    }
    const std::wstring ini = iniPath.wstring();
    auto writeHex = [&](const wchar_t* key, uint32_t val, bool wide4) -> bool {
        wchar_t buf[12]{};
        swprintf_s(buf, wide4 ? L"0x%04X" : L"0x%02X", val);
        return WritePrivateProfileStringW(L"controls", key, buf, ini.c_str()) != FALSE;
    };
    bool ok = writeHex(L"key_toggle_menu", ctrl.keyToggleMenu, false);
    ok = writeHex(L"pad_chord_mod", ctrl.padChordMod, true) && ok;
    ok = writeHex(L"pad_toggle_menu", ctrl.padToggleMenu, true) && ok;
    return ok;
}

} // namespace vc
