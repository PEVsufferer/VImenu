#pragma once

#include "config.h"

namespace vc::Menu {

// ImGui font atlas setup (render thread, after ImGui::CreateContext) and release.
void LoadFonts();
void ReleaseFonts();

// Five-tab sandbox menu (Player, Vehicle, Weapons, World, Teleport). Polls keyboard and
// XInput once per frame; sets *open = false when closed with B / Backspace / right-click.
void Render(bool* open, const Config& config);

} // namespace vc::Menu
