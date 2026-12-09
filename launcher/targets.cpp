#include "targets.h"

#include <Windows.h>

#include <algorithm>
#include <cwchar>
#include <fstream>

namespace vcl {

namespace {

std::wstring ReadRaw(const std::wstring& ini, const wchar_t* section, const wchar_t* key) {
    std::wstring buf(4096, L'\0');
    const DWORD n = GetPrivateProfileStringW(section, key, L"", buf.data(), static_cast<DWORD>(buf.size()), ini.c_str());
    buf.resize(n);
    return buf;
}

// Values are always written quoted: GetPrivateProfileString strips exactly one pair of
// surrounding quotes, so args like "C:\x y" or ones containing ';' round-trip unchanged.
std::wstring Line(const wchar_t* key, const std::wstring& value) {
    std::wstring clean = value;
    std::replace(clean.begin(), clean.end(), L'\r', L' ');
    std::replace(clean.begin(), clean.end(), L'\n', L' ');
    return std::wstring(key) + L"=\"" + clean + L"\"\r\n";
}

bool SameFile(const std::wstring& a, const std::wstring& b) {
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

std::wstring VersionString(const std::vector<BYTE>& data, WORD lang, WORD codepage, const wchar_t* name) {
    wchar_t query[128]{};
    swprintf_s(query, L"\\StringFileInfo\\%04x%04x\\%s", lang, codepage, name);
    wchar_t* value = nullptr;
    UINT len = 0;
    if (VerQueryValueW(data.data(), query, reinterpret_cast<void**>(&value), &len) && value && len > 1) {
        std::wstring s(value);
        while (!s.empty() && iswspace(s.back())) {
            s.pop_back();
        }
        return s;
    }
    return {};
}

} // namespace

std::vector<Target> LoadTargets(const std::filesystem::path& ini) {
    std::vector<Target> out;
    std::error_code ec;
    if (!std::filesystem::exists(ini, ec)) {
        return out;
    }
    const std::wstring file = ini.wstring();
    const int count = static_cast<int>(GetPrivateProfileIntW(L"launcher", L"count", 0, file.c_str()));
    for (int i = 0; i < std::min(count, 500); ++i) {
        const std::wstring section = L"target" + std::to_wstring(i);
        Target t{ ReadRaw(file, section.c_str(), L"name"), ReadRaw(file, section.c_str(), L"path"),
                  ReadRaw(file, section.c_str(), L"args") };
        const bool duplicate = std::any_of(out.begin(), out.end(), [&](const Target& o) { return SameFile(o.path, t.path); });
        if (!t.path.empty() && !duplicate) {
            if (t.name.empty()) {
                t.name = std::filesystem::path(t.path).stem().wstring();
            }
            out.push_back(std::move(t));
        }
    }
    return out;
}

bool SaveTargets(const std::filesystem::path& ini, const std::vector<Target>& targets) {
    std::wstring text = L"; VImenuLauncher saved games (written by the launcher)\r\n[launcher]\r\ncount=" +
                        std::to_wstring(targets.size()) + L"\r\n";
    for (size_t i = 0; i < targets.size(); ++i) {
        text += L"\r\n[target" + std::to_wstring(i) + L"]\r\n";
        text += Line(L"name", targets[i].name);
        text += Line(L"path", targets[i].path);
        text += Line(L"args", targets[i].args);
    }
    // Write a temp file then swap, so a crash never leaves a truncated list.
    const std::filesystem::path tmp = ini.wstring() + L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) {
            return false;
        }
        const wchar_t bom = 0xFEFF;
        f.write(reinterpret_cast<const char*>(&bom), sizeof(bom));
        f.write(reinterpret_cast<const char*>(text.data()), static_cast<std::streamsize>(text.size() * sizeof(wchar_t)));
        if (!f) {
            return false;
        }
    }
    return MoveFileExW(tmp.c_str(), ini.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
}

Target& TouchTarget(std::vector<Target>& targets, const std::wstring& path, const std::wstring* args) {
    auto it = std::find_if(targets.begin(), targets.end(), [&](const Target& t) { return SameFile(t.path, path); });
    if (it == targets.end()) {
        targets.insert(targets.begin(), Target{ DisplayNameFor(path), path, {} });
    } else {
        std::rotate(targets.begin(), it, it + 1);
    }
    if (args) {
        targets.front().args = *args;
    }
    return targets.front();
}

std::wstring DisplayNameFor(const std::wstring& exePath) {
    const std::wstring stem = std::filesystem::path(exePath).stem().wstring();
    DWORD handle = 0;
    const DWORD size = GetFileVersionInfoSizeW(exePath.c_str(), &handle);
    if (size == 0) {
        return stem;
    }
    std::vector<BYTE> data(size);
    if (!GetFileVersionInfoW(exePath.c_str(), 0, size, data.data())) {
        return stem;
    }
    struct LangCp { WORD lang, cp; }* trans = nullptr;
    UINT len = 0;
    if (!VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&trans), &len) ||
        !trans || len < sizeof(LangCp)) {
        return stem;
    }
    for (const wchar_t* field : { L"FileDescription", L"ProductName" }) {
        std::wstring v = VersionString(data, trans->lang, trans->cp, field);
        if (!v.empty()) {
            return v;
        }
    }
    return stem;
}

} // namespace vcl
