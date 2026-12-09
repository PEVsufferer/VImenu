# VImenu

An offline, single-player DirectX 12 sandbox and debug overlay, loaded as an `.asi` (or injected with the bundled launcher). It is a retro-synthwave vertical trainer menu: five categories you drill into, with quick God Mode / Never Wanted / Super Jump toggles on the main page. Mouse, keyboard and XInput controllers all work.

## Features

| Category | What it does |
|---|---|
| **Player Options** | God mode, clear / lock wanted level, super jump, sprint speed (1×–4×), no ragdoll / seatbelt, noclip / free-fly (`F6` with the menu closed: WASD or left stick, `Space` / `RT` up, `Shift` / `LT` down, `Ctrl` / `L3` boost), clean player (blood and wetness), heal + refill armour |
| **Vehicle Spawner** | Spawn by model name or from a curated browser (Super, Sports, Muscle, Bikes, Helicopters, Boats), spawn-inside and despawn-previous toggles, repair, wash, flip upright, instant brake, vehicle god mode, horn boost, engine power (1×–10×), eight colour presets |
| **Weapon Loadout** | Grant all weapons, remove all weapons, give a single weapon from the 88-weapon list, targeting mode (Assisted Full / Partial, Free Aim Assisted, Free Aim), infinite ammo, no reload, explosive ammo |
| **World & Time** | Weather, time of day, freeze clock, time scale / slow motion (0.1×–1.0×), traffic and pedestrian density (0×–2×), clear area (100 m) |
| **Teleport Manager** | Teleport to the map waypoint or one of 13 built-in landmarks (ground-snapped), nudge forward / up 5 m, save, name, delete and teleport to locations stored in `VImenuWaypoints.ini` |

Long pages scroll with the selection. The menu is mouse, keyboard and controller driven.

All features are local. There is no networking code and no multiplayer hook.

## Disclaimer: single-player, offline only

VImenu is for offline, single-player use only. It has no networking or multiplayer features. Do not use it in online modes or alongside anti-cheat software, because its input hooks and engine calls can be detected and may get your account banned. You use it at your own risk. VImenu is not affiliated with or endorsed by any game publisher.

## Controls

| Action | Keyboard / mouse | Controller |
|---|---|---|
| Open / close the menu | `F4` | `RB + X` (`R1 + Square`) |
| Toggle noclip (menu closed) | `F6` | n/a |
| Move selection | `Up` / `Down`, mouse hover | D-Pad Up / Down |
| Open a category / run / toggle | `Enter`, left click | `A` |
| Adjust value | `Left` / `Right`, mouse wheel | D-Pad Left / Right |
| Next / previous category (inside one) | `E` / `Q` | `RB` / `LB` |
| Reset value / delete location | `Delete` | `X` |
| Back to the main menu, then close | `Backspace`, right click | `B` |

The menu toggle key and the pad chord can be rebound in the launcher (click the **SETTINGS** card) or in `VImenu.ini`.

## Install

1. Put `VImenu.asi` next to `VImenuLauncher.exe`.
2. Run `VImenuLauncher.exe`. With the game running, click **[ INJECT VImenu.asi ]** (click the TARGET card to switch between several DX12 games). Or click **[ LAUNCH GAME & INJECT ]** to pick the game exe once, then start it with VImenu loaded. **AUTO-INJECT ON STARTUP** injects into the next DX12 game that starts. Alternatively, load `VImenu.asi` with an ASI loader.
3. Press `F4` in game.

`VImenu.ini` (menu scale and controls; hot-reloaded) and `VImenuWaypoints.ini` (saved locations) are created beside `VImenu.asi`.

## Compatibility

- **External VISE / ViceCam.asi:** VImenu chains its script-thread hook with theirs regardless of load order, so they can run together.
- **Time scale** is slow motion only (0.1×–1.0×): the engine caps game speed at 1× on the supported build.
- **Vehicle spawning, weapon grants and paint presets** call engine routines at offsets verified for one game build. On any other build they fail softly with a status message, and the rest of the menu keeps working.
- **`0x887A0005` (`DXGI_ERROR_DEVICE_REMOVED`):** the overlay releases its D3D12 resources and re-initializes when the host recreates its swap chain.

## Security

`VImenuLauncher.exe` loads `VImenu.asi` with standard Windows APIs (`OpenProcess`, `VirtualAllocEx`, `WriteProcessMemory`, `CreateRemoteThread` + `LoadLibraryW`). Unsigned injectors can trigger antivirus heuristics. Each release ships `SHA256SUMS.txt`, or you can build from source.

VImenu is user-mode only. It opens no sockets and sends no telemetry, and the only files it writes are its two INI files.

## Build

```powershell
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\package_release.ps1
```

`ctest` runs the unit tests and `name_scan`. `name_scan` fails if a proprietary name or a personal path appears in the sources or the built binaries.

## Credits & Licenses

- Native bridge (native discovery, invoker, fault guard, script-thread hook, SDK headers), plus the super-jump, vehicle-spawn, weapon-grant and paint-preset routines: derived from **[letilav0/VISE](https://github.com/letilav0/VISE)** (MIT).
- Teleport streaming and ground-snap design: derived from **[CaullenOmdahl/vi-spectator-cam](https://github.com/CaullenOmdahl/vi-spectator-cam)** (MIT).
- Full MIT texts: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
