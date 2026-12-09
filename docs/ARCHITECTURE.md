# VImenu: Architecture

## 1. Components

| File | Role |
|---|---|
| `dllmain.cpp` | Pins the module and starts the init thread |
| `dxgi_hook.cpp` | DXGI/D3D12 hooks, the ImGui frame, the `F4` / pad-chord toggle, and `ResetForDeviceLost` |
| `input.cpp` | Blocks game input while the menu is open; menu navigation (`MenuNavTracker`) |
| `menu.cpp` | The ImGui vertical trainer menu (render thread): drawn banner, main page with five categories plus quick toggles, drill-down pages |
| `menu_bridge.cpp` | Mailbox between the render thread and the script thread; saved locations |
| `sandbox.cpp` | All game-side logic, run on the script thread through VISE natives |
| `rage/rage_runtime.cpp`, `rage/inline_hook.cpp` | Chain-safe `scrThread_interp` hook and native invoker |
| `rage/game_memory.cpp` | Engine routines with no native: vehicle create, weapon acquire, paint catalog |
| `config.cpp`, `waypoints.cpp` | `VImenu.ini` and `VImenuWaypoints.ini` |
| `launcher/` | `VImenuLauncher.exe`: captionless Direct2D window with target card, inject / launch buttons, auto-inject, log and settings (controls editor behind it) |

## 2. Hooks

| Purpose | Hook |
|---|---|
| Frame tick, overlay | `IDXGISwapChain::Present` / `Present1` |
| Resize | `ResizeBuffers` / `ResizeBuffers1` |
| Queue capture | `ID3D12CommandQueue::ExecuteCommandLists` (first DIRECT queue) |
| Script thread | Inline hook on `scrThread_interp`, chained so external VISE and `ViceCam.asi` keep working regardless of load order |
| Input blocking | `GetAsyncKeyState`, `GetKeyState`, `GetKeyboardState`, raw input, `SetCursorPos`, `ClipCursor`, `XInputGetState*`, and a WndProc subclass |

`vtable_check.c` statically asserts each vtable slot against the SDK headers.

## 3. Threads

- **Render thread (`Present`):** INI hot reload, then the menu toggle, then `Menu::Render`. The menu reads a `SandboxSnapshot` and writes `SandboxToggles` plus queued `SandboxCommand`s, all under one mutex (`menu_bridge.cpp`).
- **Script thread (`scrThread_interp`):** each tick, `OnScriptTick` swaps out the queued commands and calls `Sandbox::Tick`, which:
  1. refreshes the snapshot,
  2. runs the commands,
  3. re-applies the toggles,
  4. advances the multi-tick jobs (vehicle spawn, weapon grants, teleport streaming).
- **Device lost:** when Present or ResizeBuffers returns `DXGI_ERROR_DEVICE_REMOVED`, `ResetForDeviceLost` releases every D3D12/DXGI object and lets the next swap chain re-initialize.
- **Exit:** under the loader lock, VImenu only disables its hooks. It never waits on threads or fences.

## 4. Sandbox details

- **Toggles** are applied every tick while on, and reverted once when switched off. Examples: the wanted cap goes back to its default, and the sprint multiplier is reset.
- **Super jump:** on the rising edge of a real on-foot jump, the velocity is replaced with a strong upward one, with a 0.65 s cooldown.
- **Vehicle spawn:**
  1. Request the model, then poll it every 0.1 s, giving up after 15 s.
  2. Snapshot the vehicle pool and submit the engine's create request.
  3. Diff the pool to find the new vehicle.
  4. Mark it as a mission entity and seat the player.
- **Grant all weapons:** raise the long-gun carry limit, then submit one acquire transaction per tick for each weapon the player doesn't already own.
- **Paint presets:** the purchasable paint catalog is read once, and the closest RGB entry per paint slot is installed as a mod item.
- **Teleport:** a far or waypoint teleport freezes the target and streams a load-scene sphere. It finishes when the scene has loaded (or after 3 s); for waypoints it then probes the ground height.

## 5. Input

- While the menu is open, the game sees no keyboard or mouse movement and a connected-but-idle controller. Key and button *releases* always get through, so nothing sticks.
- The menu toggle key is swallowed. On a controller, only the press that toggles the menu (X rising while RB is held) is hidden from the game, until X is released (`PadChordLatch`). Holding RB alone, or pressing X before RB, passes through.
- Inside a category, a bumper switches to the next or previous category on release, unless a face button was pressed while it was held, so `RB + X` never also switches category.

## 6. Build and tests

- C++20, static CRT, `/W4 /WX /permissive- /utf-8`. Dependencies: MinHook 1.3.4 and Dear ImGui 1.93.1, via `FetchContent`.
- `vimenu_tests` covers:
  - the PE and pdata parsers, the scheduler, the fault guard and inline-hook chaining;
  - the sandbox against a mock native host (wanted lock, super-jump impulse and cooldown, spawn validation, timeout and soft failure, teleport, paint matching);
  - menu navigation and tabs, config and waypoint round trips, and the launcher helpers.
- `name_scan` greps the sources and both shipped binaries for forbidden names and personal paths.
- CI builds and tests every push, and publishes the release zip on `v*` tags.

## 7. Known limits

- The engine offsets in `game_memory.cpp` are valid for one game build; other builds fail softly.
- Input coming through DirectInput, Windows.Gaming.Input, GameInput or Steam Input is not blocked.
- Single-player only: the input hooks and the engine calls would trip anti-cheat systems.
