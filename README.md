# VImenu — Single-Player Mod Menu & Sandbox Trainer

**VImenu** is a single-player mod menu and trainer for DirectX 12: God Mode, super jump, anti-gravity vehicles, instant braking, weapon loadouts, weather and time control, and teleportation. It is one file, `VImenu.asi`, loaded by a standard ASI loader or by VISE.

![VImenu In-Game Overlay](docs/images/overlay.png)

**Single-player, offline only.** There is no networking code and no multiplayer hook. Do not use VImenu online or alongside anti-cheat software: its input hooks and engine calls can be detected and may get your account banned. Use it at your own risk. VImenu is not affiliated with or endorsed by any game publisher.

## Features

| Category | What it does |
|---|---|
| **Player Options** | God mode, clear / lock wanted level, anti-gravity, super jump, sprint speed (1×–4×), no ragdoll / seatbelt, noclip / free-fly, clean player, heal + refill armour |
| **Vehicle Spawner** | Spawn by model name or from a browser (Super, Sports, Muscle, Bikes, Helicopters, Boats), spawn-inside and despawn-previous, repair, wash, flip upright, instant brake, vehicle god mode, engine power (1×–10×), eight colour presets |
| **Weapon Loadout** | Remove all weapons, give any of 88 weapons, targeting mode, infinite ammo, no reload, explosive ammo |
| **World & Time** | Weather, time of day, freeze clock, slow motion (0.1×–1.0×), traffic and pedestrian density (0×–2×), clear area (100 m) |
| **Teleport Manager** | Map waypoint or 13 built-in landmarks (ground-snapped), nudge forward / up 5 m, saved and named locations (`VImenuWaypoints.ini`) |
| **Settings & Bindings** | Live key rebinding, controller combo, theme presets and RGB accents, overlay scale / opacity / rows / position, startup defaults, noclip speed and sprint cap, active runtime. Stored in `VImenu.ini` |

Mouse, keyboard and XInput controllers are all supported.

## Runtime compatibility

VImenu picks its runtime at startup. **Settings & Bindings** shows which one is active at the bottom of the page.

| Runtime | When | How game actions run |
|---|---|---|
| `VISE` | VISE loads `VImenu.asi` and calls its `vise_plugin_init` export | Script ticks and natives come from the VISE host |
| `Standalone ASI` | Any other loader, or a VISE host without natives / ticks | VImenu scans for natives and installs its own script-thread hook, chained so it coexists with VISE and `ViceCam.asi` |

VImenu never checks executable names or window titles.

The gameplay features need the one supported game build, identified by its PE header. On other builds the overlay still opens and the status line reports that the native bridge is not attached. Under VISE, vehicle spawning, weapon grants and paint presets also need that build, because VISE does not expose those engine routines.

## Installation

Download `VImenu-v<version>-win64.zip` from [Releases](https://github.com/PEVsufferer/VImenu/releases).

### Standard ASI setup

1. Put [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) (x64) in the game's root folder, named `dinput8.dll`, `winmm.dll` or `version.dll`.
2. Put `VImenu.asi` in the root folder, `plugins/` or `scripts/`.
3. Start the game and press `F8`.

### VISE setup

1. Install VISE.
2. Put `VImenu.asi` in `plugins/`, or install it with your mod manager.
3. Start the game and press `F8`.

`VImenu.ini` and `VImenuWaypoints.ini` are created beside `VImenu.asi`. `VImenu.ini` is hot-reloaded.

## Controls

| Action | Keyboard / mouse | Controller |
|---|---|---|
| Open / close the menu | `F8` (ignored while `Alt` is held) | `RB + X` (`R1 + Square`) |
| Toggle noclip (menu closed) | `F6` | n/a |
| Fly while in noclip | `WASD`, `Space` up, `Shift` down, `Ctrl` boost | Left stick, `RT` up, `LT` down, `L3` boost |
| Move selection | `Up` / `Down`, mouse hover | D-Pad Up / Down |
| Open a category / run / toggle | `Enter`, left click | `A` |
| Adjust value | `Left` / `Right`, mouse wheel | D-Pad Left / Right |
| Next / previous category | `E` / `Q`, or `Left` / `Right` / `Numpad 4` / `Numpad 6` on a toggle or action row | `RB` / `LB` |
| Reset value / delete location | `Delete` | `X` |
| Back, then close | `Backspace`, `Numpad 0`, right click | `B` |

`Esc` always goes to the game. The menu key, noclip key and controller combo can be changed in **Settings & Bindings**.

## Troubleshooting

- **No menu:** check that your loader actually loads `VImenu.asi` (it writes `VImenu.ini` beside itself once the game window is up).
- **`0x887A0005` (`DXGI_ERROR_DEVICE_REMOVED`):** the overlay releases its D3D12 resources and re-initializes when the game recreates its swap chain.

## Building from source

Requires Windows, Visual Studio 2022 or newer with the C++ workload, and CMake 3.20+. Only `Release | x64` is supported; it builds with `/W4` and warnings as errors.

```powershell
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\package_release.ps1
```

The plugin is `build/Release/VImenu.asi`; the release zip lands in `dist/`. Design notes are in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## More DirectX 12 & .asi Tools by PEVsufferer

| Tool | What it does |
| --- | --- |
| [ViceASI](https://github.com/PEVsufferer/ViceASI) | Small, auditable x64 `.asi` loader with a Setup & Plugin Manager. |
| [ViceCam](https://github.com/PEVsufferer/ViceCam) | DirectX 12 freecam, teleport and benchmark-tour overlay for controller and keyboard/mouse. |
| [ViceCrash](https://github.com/PEVsufferer/ViceCrash) | Crash catcher, D3D12 DRED GPU-fault analyzer and diagnostic viewer. |
| [ViceMon](https://github.com/PEVsufferer/ViceMon) | In-process DirectX 12 performance overlay and FrameView-compatible CSV benchmarker. |
| **[VImenu](https://github.com/PEVsufferer/VImenu)** (this repo) | Single-player, offline mod menu and trainer overlay for DirectX 12. |

## Credits & licenses

- Native bridge (native discovery, invoker, fault guard, script-thread hook, SDK headers), plus the super-jump, vehicle-spawn, weapon-grant and paint-preset routines: derived from **[letilav0/VISE](https://github.com/letilav0/VISE)** (MIT).
- Teleport streaming and ground-snap design: derived from **[CaullenOmdahl/vi-spectator-cam](https://github.com/CaullenOmdahl/vi-spectator-cam)** (MIT).
- Full MIT texts: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
