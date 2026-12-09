#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace vcl {

// A saved game in VImenuLauncher.ini.
struct Target {
    std::wstring name;
    std::wstring path;
    std::wstring args;
};

// VImenuLauncher.ini, UTF-16 (so non-ASCII paths survive). Missing file = empty list.
std::vector<Target> LoadTargets(const std::filesystem::path& ini);
bool SaveTargets(const std::filesystem::path& ini, const std::vector<Target>& targets);

// Adds `path` (or finds it, case-insensitively), moves it to the front (most recent first)
// and, when given, updates its args. Returns the target (now at index 0).
Target& TouchTarget(std::vector<Target>& targets, const std::wstring& path, const std::wstring* args = nullptr);

// FileDescription / ProductName from the exe's version resource, else the file stem.
std::wstring DisplayNameFor(const std::wstring& exePath);

} // namespace vcl
