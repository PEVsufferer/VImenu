#pragma once

#include <Windows.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace vc {

struct ControlsConfig {
    uint32_t keyToggleMenu = VK_F4;   // keyboard toggle (VK_*)
    uint32_t padChordMod = 0x0200;    // XINPUT_GAMEPAD_RIGHT_SHOULDER (RB / R1)
    uint32_t padToggleMenu = 0x4000;  // XINPUT_GAMEPAD_X (X / Square), pressed while holding padChordMod
};

struct Config {
    float menuScale = 1.20f;  // 0.75 - 1.75
    ControlsConfig controls{};
};

std::filesystem::path GetModuleDirectory(HMODULE hModule);
std::filesystem::path GetIniPath(const std::filesystem::path& moduleDir);
// Writes a commented default VImenu.ini when none exists, then loads it. Missing or
// invalid keys keep their defaults; numbers are clamped to sane ranges.
Config LoadOrCreateConfig(const std::filesystem::path& moduleDir);
bool SaveControls(const std::filesystem::path& moduleDir, const ControlsConfig& controls);

// "W", "f4", "Space", "Insert", "Plus", "0x41" ... -> virtual-key code; 0 when unknown.
uint32_t ParseKey(std::wstring_view name);
// Inverse of ParseKey: the INI name for a virtual-key code ("F4", "Insert", "0x6A").
std::wstring KeyName(uint32_t vk);
// Friendly human-readable display names for UI badges/legends.
std::wstring FriendlyKeyName(uint32_t vk);
std::wstring FriendlyPadName(uint32_t code);

// Reads one key from an INI file, with a trailing "; comment" and whitespace stripped.
std::wstring ReadIniString(const std::wstring& iniPath, const wchar_t* section, const wchar_t* key);

} // namespace vc
