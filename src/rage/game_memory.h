#pragma once

// Engine-internal entry points of the one supported build (the PE fingerprint rage_runtime
// verifies before attaching): vehicle creation queue, weapon inventory transactions, the player's
// wallet and the vehicle paint catalog. Adapted from letilav0/VISE (plugins/vise-menu/src/scarlett_runtime.cpp)
// Copyright (c) 2026 letilav0 - Licensed under the MIT License.

#include "vise_sdk.h"

#include <cstdint>
#include <vector>

namespace vc::rage::mem {

struct VehiclePoolSnapshot {
    uintptr_t storage = 0u;
    uintptr_t slots = 0u;
    uint32_t stride = 0u;
    uint32_t capacity = 0u;
    uint32_t mask = 0u;
    std::vector<uint32_t> states;
};

struct PaintItem {
    uint32_t modHash = 0u;
    uint32_t slotHash = 0u;
    uint8_t r = 0u;
    uint8_t g = 0u;
    uint8_t b = 0u;
};

inline constexpr uint32_t kSlotPaint1 = 0xFDB508CBu;  // primary paint slot
inline constexpr uint32_t kSlotPaint2 = 0x96853611u;  // secondary paint slot

// Status values of SubmitVehicleCreate.
inline constexpr int kVehicleCreateAccepted = 5;
inline constexpr int kVehicleCreateBusy = 1;

// imageBase must be the attached, fingerprint-verified game image (rage::GetStatus()).
bool SnapshotVehiclePool(uintptr_t imageBase, VehiclePoolSnapshot& out) noexcept;
// Queues an engine vehicle creation request; returns the engine status (5 = accepted,
// 1 = queue busy, retry later, anything else = rejected).
int SubmitVehicleCreate(uintptr_t imageBase, uint64_t model64, vise::Vec3 pos, float headingRad) noexcept;
// Looks for a vehicle of model64 near pos that appeared in the pool since `before`.
// -1 pool changed/unreadable, 0 not yet, 1 found (out set), 2 ambiguous (out = last match).
int FindSpawnedVehicle(const vise_host_api_v1* host,
                       uintptr_t imageBase,
                       const VehiclePoolSnapshot& before,
                       uint64_t model64,
                       vise::Vec3 pos,
                       vise::NativeHandle& out) noexcept;

// Grants one weapon through the ped inventory transaction queue. False if refused.
bool SubmitWeaponAcquire(uintptr_t imageBase, vise::NativeHandle ped, uint32_t weaponKey, uint32_t ammo) noexcept;

inline constexpr int64_t kMaxCash = 999'999'999;  // highest balance a preset can reach

// balance + delta, stopped at kMaxCash. A balance already above the cap, or a delta <= 0, is left alone. Pure.
int64_t AddCashClamped(int64_t balance, int64_t delta) noexcept;
// Adds to the active character's wallet. False when the wallet cannot be read or written;
// before / after hold the balance read back around the write.
bool AddWalletCash(uintptr_t imageBase, int64_t delta, int64_t& before, int64_t& after) noexcept;

// Every purchasable paint mod item with its RGB and slot (empty when the catalog is unreadable).
std::vector<PaintItem> EnumeratePaints(const vise_host_api_v1* host, uintptr_t imageBase);
// Closest paint to (r, g, b), preferring `slotHash`; 0 when `items` is empty. Pure.
uint32_t ClosestPaint(const std::vector<PaintItem>& items, uint8_t r, uint8_t g, uint8_t b, uint32_t slotHash) noexcept;

} // namespace vc::rage::mem
