# Changelog

## Unreleased

### Added
- **Car Flight** on the Vehicle page with Normal, Fast and Supersonic speeds: W / S or left stick thrust, A / D turn, Num 8 / Num 5 or right stick pitch, Space / RT up, Shift / LT down.
- **Currency / ATM** page with four fixed amounts. The balance before and after is shown and logged.

### Fixed
- Vehicles spawn ahead of where the player is when the model has loaded, not where they were when it was requested, and snap to the ground.
- Spawn Inside seats the player directly and no longer mistakes walking up to the vehicle for sitting in it. The replaced vehicle is removed even when seating fails.
- Teleports land on the highest ground or the water surface, and wait for terrain to stream in instead of dropping the player into it.
- Paint presets replace the paint already on the vehicle, no longer overwrite the primary colour with the secondary one, and work on the last spawned vehicle when on foot.
- Engine power, God Mode and ammo effects no longer stay on a vehicle or character you have left, and a second teleport releases the entity the first one froze.
- Losing the graphics device or swap chain with the menu open no longer leaves game input blocked.
- The "Disabled" controller combo now survives a reload, and `nan` in `VImenu.ini` is ignored.

## v1.1.0

### Changed
- VImenu now loads as a standard ASI plugin (Ultimate ASI Loader or similar) or as a VISE plugin. Releases ship `VImenu-v<version>-win64.zip` with `VImenu.asi` and the license files.
- `InitializeASI` export; hooks are installed only once Direct3D 12 and a game window are up.
- Under VISE, script ticks and natives go through the VISE host. **Settings & Bindings** shows the active runtime.
- "Start Menu Open on Inject" and "Default God Mode on Inject" are now "... on Load" (same INI keys).

### Removed
- `VImenuLauncher.exe` and process injection.

## v1.0.2

### Added
- **Anti-Gravity quick toggle** on the main overlay and Player Options page (`SET_ENTITY_HAS_GRAVITY` / `SET_VEHICLE_GRAVITY`), restoring gravity cleanly on both the player ped and current vehicle when disabled.
- **`README.md` visual showcase** with sanitized `docs/images/overlay.png` and `docs/images/launcher.png` screenshots and an opening overview.

### Changed
- **In-Game Overlay UI overhaul:** Refined the retro-synthwave sunset & palm-tree cityscape banner with rounded top corners and cyan-glowing `VImenu` cursive logo, updated the `[1/11]` index bar, `#C8209A` magenta highlight bar, `SETTINGS & BINDINGS` category, glowing green `ENABLED` / dark bordered `DISABLED` status pills, and dynamic footer key-hint bar.
- **Launcher UI overhaul (`VImenuLauncher.exe`):** Switched to the `#12131E` dark navy/charcoal palette with a cyan-to-magenta neon gradient outer border, 3-button custom title bar, synthwave `V` palm-tree emblem, bright magenta/cyan action buttons, glowing cyan pill switches, `ACTIVE PROCESSES` table with magenta-outlined `REFRESH`, `LOG OUTPUT`, and `SETTINGS` card.

## v1.0.1

### Added
- **Settings tab** (sixth category): live "Press a key..." rebinding for the menu and noclip keys, controller combo
  (`RB + X`, `LB + DPAD DOWN`, `RB + DPAD RIGHT`, disabled), theme presets (Synthwave Neon, Vice Sunset, Midnight Cyan,
  Monochrome Carbon, Custom) with RGB accent steppers, overlay scale, background opacity, visible rows, position and
  X/Y offsets, header banner and footer hint toggles, startup defaults (menu open, God Mode, spawn inside, despawn
  previous), noclip base speed and sprint cap. Save / reload / reset actions; everything persists to `VImenu.ini`.
- **God Mode** now also locks armour, stamina, breath and the special ability bar at maximum every tick, and re-applies
  them when switching characters.
- **Launcher:** Active Processes list with `PROCESS` / `PID` / `STATE` / `WINDOW` columns, striping, selection and hover
  states, a scrollbar, a Refresh button and a SHOW ALL PROCESSES toggle (double-click a row to inject). Larger activity
  log with timestamps and `[INFO]` / `[HOOK]` / `[OK]` / `[WARN]` / `[ERR]` tags. The SETTINGS card reads
  `VImenu.ini` live (toggle key, noclip key, controller combo, theme, auto-inject).
- Left / Right (and `Numpad 4` / `Numpad 6`) switch category on toggle and action rows; `Numpad 0` is a Back key.

### Changed
- Default menu key is now **`F8`** (was `F4`). It is ignored while `Alt` is held, so `Alt+F4` always reaches Windows.
  Existing `VImenu.ini` files keep their current key.
- **`Esc` belongs to the game again**: it is no longer a menu Back key and is no longer swallowed, so the pause menu
  works normally. Back is `Backspace`, `Numpad 0` or controller `B`.
- **Instant Brake** is a toggle: while on and driving, forward speed is held at 0 every tick.
- **Remove All Weapons** strips everything (with a per-weapon fallback) and switches to unarmed.

### Fixed
- **Sprint Speed** is re-sent every tick together with the ped move-rate override, and reset cleanly when disabled.
- **Super Jump** holds its upward velocity for a short window after each jump instead of a single, easily overwritten,
  velocity set.
- **Weather** (and Paint Preset) rows now cycle with Left / Right instead of switching category.
- **Spawn Inside** keeps seating the player until the game reports them in the new vehicle (with a direct-seat
  fallback and a timeout); the previous vehicle is only deleted once the player is out of it.

### Removed
- **Horn Boost** and **Add All Weapons**.

## v1.0.0
- Initial release: retro-synthwave single-player sandbox overlay and launcher.
