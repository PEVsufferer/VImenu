// Super jump, vehicle spawn flow, weapon grants and paint presets adapted from letilav0/VISE
// (plugins/vise-menu/src/trainer.cpp). Teleport streaming adapted from CaullenOmdahl/vi-spectator-cam.
// Copyright (c) 2026 letilav0, Copyright (c) 2026 CaullenOmdahl - Licensed under the MIT License.

#include "sandbox.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace vc {

namespace {

namespace N = vise::natives;
using vise::game::Entity;
using vise::game::Player;
using vise::game::Vehicle;
using vise::game::Weapon;
using vise::game::World;

constexpr uint64_t kGetPedMaxArmourBodyPart = N::PED::_GET_PED_MAX_ARMOUR_ON_BODY_PART;  // (Ped, i32 zone) -> f32
constexpr float kSpawnTimeoutSec = 15.0f;
constexpr float kSpawnPollSec = 0.1f;
constexpr float kWaypointFallbackZ = 200.0f;

// Verified upstream as PED::_REMOVE_PED_ALL_WEAPONS (h,b,b->); the vendored catalog lists the
// same hash as PED::_REMOVE_PED_ACTIVE_ITEM.
constexpr uint64_t kRemovePedAllWeapons = 0x85733301156C236FULL;
// MISC::CLEAR_AREA flag mask covering every entity class (see letilav0/VISE, MIT License).
constexpr uint64_t kClearAreaAllFlagsMask = 0x00000007FF7FDD37ULL;
constexpr int32_t kFlagWillFlyThroughWindscreen = 32;
constexpr float kSuperJumpBoostSec = 0.2f;  // how long the upward velocity is held
constexpr float kSuperJumpVelZ = 14.5f;      // m/s
constexpr float kSeatTimeoutSec = 2.0f;      // give up seating the player after this long
constexpr float kSeatRetrySec = 0.25f;
constexpr uint32_t kUnarmedHash = 0xA2719263u;
// Fallback per-weapon removal for anything the bulk removal leaves behind (the SDK has no REMOVE_WEAPON_FROM_PED).
constexpr uint64_t kRemoveWeaponOfType = N::WEAPON::_REMOVE_PED_WEAPONS_OF_TYPE;

// PLAYER::_PLAYER_SET_INFINITE_BREATH (player, bool) and _SET_PLAYER_SPECIAL_ABILITY_METER (player, f32 0..1).
constexpr uint64_t kSetInfiniteBreath = N::PLAYER::_PLAYER_SET_INFINITE_BREATH;
constexpr uint64_t kSetSpecialAbilityMeter = N::PLAYER::_SET_PLAYER_SPECIAL_ABILITY_METER;

bool Same(vise::NativeHandle a, vise::NativeHandle b) noexcept {
    return a.lo == b.lo && a.hi == b.hi;
}

void RefillArmour(const vise_host_api_v1* host, vise::NativeHandle pedHandle) noexcept {
    const vise::game::Ped ped(host, pedHandle);
    for (int32_t zone = 0; zone < vise::game::Ped::kArmourZoneCount; ++zone) {
        const float max = vise::game::NativeInvoker(host).call<float>(kGetPedMaxArmourBodyPart, pedHandle, zone);
        (void)ped.set_armour_zone(zone, (std::isfinite(max) && max > 0.0f) ? max : 100.0f);
    }
}

uint32_t AmmoFor(uint32_t key) noexcept {
    for (const WeaponEntry& w : kWeaponCatalog) {
        if (w.key == key) {
            return w.ammo;
        }
    }
    return 1u;
}

std::string Fmt(const char* fmt, double a, double b = 0.0, double c = 0.0) {
    char buf[128]{};
    std::snprintf(buf, sizeof(buf), fmt, a, b, c);
    return buf;
}

std::string Trim(const std::string& s) {
    const size_t first = s.find_first_not_of(" \t");
    if (first == std::string::npos) {
        return {};
    }
    return s.substr(first, s.find_last_not_of(" \t") - first + 1);
}

float ClampOr(float v, float lo, float hi, float fallback) noexcept {
    return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
}

} // namespace

void ClampToggles(SandboxToggles& t) noexcept {
    t.sprintMax = ClampOr(t.sprintMax, kSprintMaxLo, kSprintMaxHi, kSprintMaxHi);
    t.noclipSpeed = ClampOr(t.noclipSpeed, kNoclipSpeedLo, kNoclipSpeedHi, 1.0f);
    t.sprintMult = ClampOr(t.sprintMult, 1.0f, t.sprintMax, 1.0f);
    t.vehPowerMult = ClampOr(t.vehPowerMult, 1.0f, 10.0f, 1.0f);
    t.timeScale = ClampOr(t.timeScale, kTimeScaleMin, kTimeScaleMax, 1.0f);
    t.trafficDensity = ClampOr(t.trafficDensity, kDensityMin, kDensityMax, 1.0f);
    t.pedDensity = ClampOr(t.pedDensity, kDensityMin, kDensityMax, 1.0f);
}

vise::Vec3 NoclipStep(vise::Vec3 pos, vise::Vec3 camForward, const NoclipInput& in, float dt, float speedMult) noexcept {
    if (!vise::game::is_finite(pos)) {
        return pos;
    }
    const float step = kNoclipSpeed * std::clamp(speedMult, kNoclipSpeedLo, kNoclipSpeedHi) * (in.boost ? kNoclipBoostFactor : 1.0f) * std::clamp(dt, 0.0f, 0.1f);
    const float fl = std::sqrt(camForward.x * camForward.x + camForward.y * camForward.y +
                               camForward.z * camForward.z);
    vise::Vec3 f{ 0.0f, 1.0f, 0.0f };
    if (std::isfinite(fl) && fl > 1e-4f) {
        f = { camForward.x / fl, camForward.y / fl, camForward.z / fl };
    }
    const float hl = std::hypot(f.x, f.y);
    const vise::Vec3 r = hl > 1e-4f ? vise::Vec3{ f.y / hl, -f.x / hl, 0.0f } : vise::Vec3{ 1.0f, 0.0f, 0.0f };
    const float fw = std::clamp(in.forward, -1.0f, 1.0f);
    const float rt = std::clamp(in.right, -1.0f, 1.0f);
    const float up = std::clamp(in.up, -1.0f, 1.0f);
    return { pos.x + (f.x * fw + r.x * rt) * step, pos.y + (f.y * fw + r.y * rt) * step,
             pos.z + (f.z * fw + up) * step };
}

void Sandbox::Tick(const vise_host_api_v1* host,
                   uintptr_t imageBase,
                   const SandboxToggles& rawToggles,
                   const std::vector<SandboxCommand>& cmds,
                   float dt) noexcept {
    if (!host) {
        return;
    }
    SandboxToggles toggles = rawToggles;
    ClampToggles(toggles);
    const Player player = Player::local(host);
    const auto ped = player.ped();
    ped_ = ped.valid() ? ped.handle() : vise::NativeHandle{};
    const auto veh = player.current_vehicle(false);
    vehicle_ = (veh.valid() && veh.exists()) ? veh.handle() : vise::NativeHandle{};

    snap_.playerValid = ped_.valid();
    snap_.inVehicle = vehicle_.valid();
    if (snap_.playerValid) {
        const vise::Vec3 p = ped.coords(true);
        if (vise::game::is_finite(p)) {
            snap_.pos[0] = p.x;
            snap_.pos[1] = p.y;
            snap_.pos[2] = p.z;
        }
        snap_.headingDeg = ped.heading_deg();
    }
    const World world(host);
    snap_.waypointActive = world.is_waypoint_active();
    snap_.clockHour = world.clock_hours();
    snap_.clockMinute = world.clock_minutes();

    for (const SandboxCommand& cmd : cmds) {
        Run(host, imageBase, cmd);
    }
    ApplyToggles(host, toggles, dt);
    StepSpawn(host, imageBase, dt);
    StepSeat(host, dt);
    StepTeleport(host, dt);
    snap_.busy = spawn_.phase != PendingSpawn::Phase::None || seat_.active || teleport_.active;
}

SandboxSnapshot Sandbox::Snapshot() const {
    return snap_;
}

void Sandbox::ApplyToggles(const vise_host_api_v1* host, const SandboxToggles& t, float dt) noexcept {
    const Player player = Player::local(host);
    const Weapon weapons(host);

    if (t.invincible || applied_.invincible) {
        (void)player.set_invincible(t.invincible);
        ApplyGodStats(host, t.invincible);
    }

    if (t.lockWanted) {
        (void)player.set_max_wanted_level(0);
        (void)player.clear_wanted_level();
    } else if (applied_.lockWanted) {
        (void)player.set_max_wanted_level(Player::kMaxWantedLevel);
    }

    // Sprint speed: the SDK has no SET_RUN_SPRINT_MULTIPLIER_FOR_PLAYER, and the engine resets move multipliers
    // between frames, so both the scripted player multiplier and the ped move-rate override (which scales
    // past the usual cap) are re-sent every tick. The override is set back to 1.0 when it stops applying to a ped.
    const vise::game::NativeInvoker inv(host);
    const bool sprinting = t.sprintMult > 1.001f;
    if (movePed_.valid() && (!sprinting || !Same(movePed_, ped_))) {
        if (Entity(host, movePed_).exists()) {
            (void)inv.invoke_void(N::PED::SET_PED_MOVE_RATE_OVERRIDE, movePed_, 1.0f);
        }
        movePed_ = {};
    }
    if (sprinting) {
        const float mult = std::clamp(t.sprintMult, 1.0f, t.sprintMax);
        (void)inv.invoke_void(N::PLAYER::_SET_SCRIPTED_PLAYER_MOVE_SPEED_MULTIPLIER, mult, true);
        if (ped_.valid()) {
            (void)inv.invoke_void(N::PED::SET_PED_MOVE_RATE_OVERRIDE, ped_, mult);
            movePed_ = ped_;
        }
    } else if (applied_.sprintMult > 1.001f) {
        (void)inv.invoke_void(N::PLAYER::_RESET_SCRIPTED_PLAYER_MOVE_SPEED_MULTIPLIER);
    }

    if (ped_.valid() && (t.infiniteAmmo || applied_.infiniteAmmo)) {
        (void)weapons.set_infinite_ammo_all(ped_, t.infiniteAmmo);
    }
    if (ped_.valid() && (t.noReload || applied_.noReload)) {
        (void)weapons.set_infinite_ammo_clip(ped_, t.noReload);
    }

    if (t.freezeClock != applied_.freezeClock) {
        (void)World(host).pause_clock(t.freezeClock);
    }

    // Vehicle invincibility follows the player into whichever vehicle they drive.
    if (shieldedVehicle_.valid() && (!t.vehInvincible || !Same(shieldedVehicle_, vehicle_))) {
        const Entity old(host, shieldedVehicle_);
        if (old.exists()) {
            (void)old.set_invincible(false);
        }
        shieldedVehicle_ = {};
    }
    if (t.vehInvincible && vehicle_.valid()) {
        (void)Entity(host, vehicle_).set_invincible(true);
        shieldedVehicle_ = vehicle_;
    }

    // Anti-gravity: disables gravity on the player ped and current vehicle, restoring it cleanly when turned off.
    if (antiGravPed_.valid() && (!t.antiGravity || !Same(antiGravPed_, ped_))) {
        const Entity oldPed(host, antiGravPed_);
        if (oldPed.exists()) {
            (void)oldPed.set_has_gravity(true);
        }
        antiGravPed_ = {};
    }
    if (antiGravVeh_.valid() && (!t.antiGravity || !Same(antiGravVeh_, vehicle_))) {
        const Entity oldVeh(host, antiGravVeh_);
        if (oldVeh.exists()) {
            (void)oldVeh.set_has_gravity(true);
            (void)Vehicle(host, antiGravVeh_).set_gravity(true);
        }
        antiGravVeh_ = {};
    }
    if (t.antiGravity) {
        if (ped_.valid()) {
            (void)Entity(host, ped_).set_has_gravity(false);
            antiGravPed_ = ped_;
        }
        if (vehicle_.valid()) {
            (void)Entity(host, vehicle_).set_has_gravity(false);
            (void)Vehicle(host, vehicle_).set_gravity(false);
            antiGravVeh_ = vehicle_;
        }
    }

    const float power = std::clamp(t.vehPowerMult, 1.0f, 10.0f);
    if (vehicle_.valid() && (power > 1.001f || Same(poweredVehicle_, vehicle_))) {
        const Vehicle v(host, vehicle_);
        (void)vise::game::NativeInvoker(host).invoke_void(N::VEHICLE::SET_VEHICLE_CHEAT_POWER_INCREASE, vehicle_, power);
        if (!Same(poweredVehicle_, vehicle_) || std::fabs(power - poweredMult_) > 0.001f) {
            (void)v.modify_top_speed(std::min((power - 1.0f) * 100.0f, 100.0f));
        }
        poweredVehicle_ = power > 1.001f ? vehicle_ : vise::NativeHandle{};
        poweredMult_ = power;
    }

    // Super jump: the SDK has no SET_SUPER_JUMP_THIS_FRAME, so a jump (IS_PED_JUMPING rising edge, or a
    // vertical-velocity rising edge as a fallback) starts a short window in which upward velocity is
    // re-applied every tick; one set would be overwritten by the jump animation on the next frame.
    jumpCooldownSec_ = std::max(0.0f, jumpCooldownSec_ - dt);
    jumpBoostSec_ = std::max(0.0f, jumpBoostSec_ - dt);
    if (t.superJump && ped_.valid() && !vehicle_.valid()) {
        const Entity pedEnt(host, ped_);
        const vise::Vec3 vel = pedEnt.get_velocity();
        const bool jumping = inv.call<bool>(N::PED::IS_PED_JUMPING, ped_);
        const bool velEdge = vise::game::is_finite(vel) && prevVelZ_ < 1.2f && vel.z >= 1.8f;
        float horiz = 1.0f;
        if (jumpCooldownSec_ <= 0.0f && ((jumping && !prevJumping_) || velEdge)) {
            jumpBoostSec_ = kSuperJumpBoostSec;
            jumpCooldownSec_ = 0.65f;
            horiz = 1.35f;
        }
        if (jumpBoostSec_ > 0.0f && vise::game::is_finite(vel)) {
            (void)pedEnt.set_velocity({ std::clamp(vel.x * horiz, -22.0f, 22.0f),
                                        std::clamp(vel.y * horiz, -22.0f, 22.0f), std::max(vel.z, kSuperJumpVelZ) });
        }
        prevJumping_ = jumping;
        prevVelZ_ = vise::game::is_finite(vel) ? vel.z : 0.0f;
    } else {
        prevVelZ_ = 0.0f;
        prevJumping_ = false;
        jumpBoostSec_ = 0.0f;
    }

    if (t.instantBrake && vehicle_.valid()) {
        (void)Vehicle(host, vehicle_).set_forward_speed(0.0f);
    }

    ApplyWorldAndCombat(host, t, dt);
    StepNoclip(host, t, dt);
    applied_ = t;
}

// God Mode also locks every player meter the SDK exposes at max, each tick: health, armour, stamina,
// breath and the special ability bar. The SDK has no hunger/thirst/fatigue natives, so none are touched.
// Per-ped flags follow the player across character switches (new ped gets them, the old one is restored).
void Sandbox::ApplyGodStats(const vise_host_api_v1* host, bool on) noexcept {
    const vise::game::NativeInvoker inv(host);
    if (godPed_.valid() && (!on || !Same(godPed_, ped_))) {
        const vise::game::Ped old(host, godPed_);
        if (old.exists()) {
            (void)old.set_infinite_stamina(false);
        }
        godPed_ = {};
    }
    if (!on) {
        (void)inv.invoke_void(kSetInfiniteBreath, 0, false);
        return;
    }
    if (!ped_.valid()) {
        return;
    }
    const vise::game::Ped ped(host, ped_);
    (void)Player::local(host).heal();
    RefillArmour(host, ped_);
    (void)ped.set_infinite_stamina(true);
    (void)Player::local(host).restore_stamina(1.0f);
    (void)inv.invoke_void(kSetInfiniteBreath, 0, true);
    (void)inv.invoke_void(kSetSpecialAbilityMeter, 0, 1.0f);
    godPed_ = ped_;
}

void Sandbox::ApplyWorldAndCombat(const vise_host_api_v1* host, const SandboxToggles& t, float /*dt*/) noexcept {
    const vise::game::NativeInvoker inv(host);
    const World world(host);
    auto changed = [](float a, float b) { return std::fabs(a - b) > 0.01f; };

    // No ragdoll follows the player across character switches; the ped left behind is restored.
    if (ragdollPed_.valid() && (!t.noRagdoll || !Same(ragdollPed_, ped_))) {
        const vise::game::Ped old(host, ragdollPed_);
        if (old.exists()) {
            (void)old.set_can_ragdoll(true);
            (void)old.set_config_flag(kFlagWillFlyThroughWindscreen, true);
        }
        ragdollPed_ = {};
    }
    if (t.noRagdoll && ped_.valid()) {
        const vise::game::Ped ped(host, ped_);
        (void)ped.set_can_ragdoll(false);
        (void)ped.set_config_flag(kFlagWillFlyThroughWindscreen, false);
        ragdollPed_ = ped_;
    }

    if (t.explosiveAmmo != applied_.explosiveAmmo) {
        (void)Player::local(host).set_explosive_ammo_cheat(t.explosiveAmmo);
    }

    // Time scale: slow motion only (0.1x - 1x); 1x is sent once when it is switched back off.
    if (changed(t.timeScale, 1.0f)) {
        (void)world.set_time_scale(t.timeScale);
        appliedTimeScale_ = t.timeScale;
    } else if (changed(appliedTimeScale_, 1.0f)) {
        (void)world.set_time_scale(1.0f);
        appliedTimeScale_ = 1.0f;
    }

    // Density multipliers only last one frame, so they are re-sent while off-default. Vehicle
    // density above 1x also needs the persistent cap raised; it is put back once back at 1x.
    const bool traffic = changed(t.trafficDensity, 1.0f);
    if (traffic) {
        (void)inv.invoke_void(N::VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP, std::max(1.0f, t.trafficDensity));
        (void)inv.invoke_void(N::VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME, t.trafficDensity);
        (void)inv.invoke_void(N::VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME, t.trafficDensity);
    } else if (changed(applied_.trafficDensity, 1.0f)) {
        (void)inv.invoke_void(N::VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP, 1.0f);
    }
    if (changed(t.pedDensity, 1.0f)) {
        (void)inv.invoke_void(N::PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME, t.pedDensity);
        // The scenario multiplier can only thin crowds, so it is capped at 1.
        (void)inv.invoke_void(N::PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME, std::min(t.pedDensity, 1.0f));
    }
}

void Sandbox::StepNoclip(const vise_host_api_v1* host, const SandboxToggles& t, float dt) noexcept {
    const vise::NativeHandle want =
        t.noclip ? (vehicle_.valid() ? vehicle_ : ped_) : vise::NativeHandle{};
    if (noclipTarget_.valid() && !Same(noclipTarget_, want)) {
        const Entity old(host, noclipTarget_);
        if (old.exists()) {
            (void)old.set_entity_collision(true);
            (void)old.freeze_entity_position(false);
        }
        noclipTarget_ = {};
    }
    if (!want.valid()) {
        return;
    }
    const Entity ent(host, want);
    if (!Same(noclipTarget_, want)) {
        (void)ent.set_entity_collision(false, false);
        (void)ent.freeze_entity_position(true);
        noclipTarget_ = want;
    }
    const vise::Vec3 pos = ent.coords(true);
    const vise::Vec3 fwd = vise::game::Camera(host).cam_forward();
    if (vise::game::is_finite(pos) && vise::game::is_finite(fwd)) {
        (void)ent.set_coords(NoclipStep(pos, fwd, noclipIn_, dt, t.noclipSpeed));
    }
}

void Sandbox::Run(const vise_host_api_v1* host, uintptr_t imageBase, const SandboxCommand& cmd) noexcept {
    const Player player = Player::local(host);
    const bool needsVehicle = cmd.type == SandboxCmd::RepairVehicle || cmd.type == SandboxCmd::WashVehicle ||
                              cmd.type == SandboxCmd::PaintVehicle || cmd.type == SandboxCmd::FlipVehicle;
    if (!ped_.valid() && cmd.type != SandboxCmd::SetWeather && cmd.type != SandboxCmd::SetClock) {
        snap_.status = "Player not available yet";
        return;
    }
    if (needsVehicle && !vehicle_.valid()) {
        snap_.status = "Get in a vehicle first";
        return;
    }

    switch (cmd.type) {
        case SandboxCmd::HealArmour: {
            (void)player.heal();
            RefillArmour(host, ped_);
            snap_.status = "Health and armour refilled";
            break;
        }
        case SandboxCmd::ClearWanted:
            (void)player.clear_wanted_level();
            snap_.status = "Wanted level cleared";
            break;
        case SandboxCmd::SpawnVehicle:
            StartSpawn(host, cmd.text);
            break;
        case SandboxCmd::RepairVehicle:
            (void)Vehicle(host, vehicle_).repair();
            snap_.status = "Vehicle repaired";
            break;
        case SandboxCmd::WashVehicle:
            (void)Vehicle(host, vehicle_).wash();
            snap_.status = "Vehicle washed";
            break;
        case SandboxCmd::PaintVehicle:
            Paint(host, imageBase, cmd.a);
            break;
        case SandboxCmd::SetWeather:
            if (cmd.a >= 0 && cmd.a < static_cast<int32_t>(std::size(kWeathers))) {
                (void)World(host).set_weather_type(kWeathers[cmd.a].hash);
                snap_.status = std::string("Weather: ") + kWeathers[cmd.a].name;
            }
            break;
        case SandboxCmd::SetClock: {
            const int32_t h = std::clamp(cmd.a, 0, 23);
            const int32_t m = std::clamp(cmd.b, 0, 59);
            (void)World(host).set_clock_time(h, m, 0);
            snap_.clockHour = h;
            snap_.clockMinute = m;
            snap_.status = Fmt("Time set to %02.0f:%02.0f", h, m);
            break;
        }
        case SandboxCmd::TeleportToMapWaypoint: {
            const auto wp = World(host).waypoint_coords();
            if (!wp.has_value() || !vise::game::is_finite(*wp)) {
                snap_.status = "No waypoint set on the map";
                break;
            }
            const float z = (std::fabs(wp->z) > 1.0f) ? wp->z : kWaypointFallbackZ;
            BeginTeleport(host, { wp->x, wp->y, z }, Entity(host, ped_).heading_rad(), true);
            break;
        }
        case SandboxCmd::TeleportTo:
            BeginTeleport(host, { cmd.pos[0], cmd.pos[1], cmd.pos[2] },
                          vise::game::deg_to_rad(cmd.headingDeg), false);
            break;
        case SandboxCmd::CleanPlayer: {
            const vise::game::NativeInvoker inv(host);
            (void)inv.invoke_void(N::PED::CLEAR_PED_BLOOD_DAMAGE, ped_);
            (void)inv.invoke_void(N::PED::CLEAR_PED_WETNESS, ped_);
            snap_.status = "Player cleaned";
            break;
        }
        case SandboxCmd::FlipVehicle:
            (void)Vehicle(host, vehicle_).set_on_ground_properly();
            snap_.status = "Vehicle flipped upright";
            break;
        case SandboxCmd::RemoveAllWeapons:
            RemoveAllWeapons(host);
            snap_.status = "All weapons removed";
            break;
        case SandboxCmd::SetTargetingMode: {
            const int32_t mode = std::clamp(cmd.a, 0, static_cast<int32_t>(std::size(kTargetingModes)) - 1);
            (void)vise::game::NativeInvoker(host).invoke_void(N::PLAYER::SET_PLAYER_TARGETING_MODE, mode);
            snap_.status = std::string("Targeting: ") + kTargetingModes[mode];
            break;
        }
        case SandboxCmd::GiveWeapon: {
            if (cmd.a < 0 || cmd.a >= static_cast<int32_t>(std::size(kWeaponCatalog))) {
                break;
            }
            const WeaponEntry& w = kWeaponCatalog[cmd.a];
            if (Weapon(host).ped_has(ped_, w.key)) {
                snap_.status = std::string("Already carrying ") + w.name;
            } else if (rage::mem::SubmitWeaponAcquire(imageBase, ped_, w.key, w.ammo)) {
                snap_.status = std::string("Gave ") + w.name;
            } else {
                snap_.status = std::string("Could not give ") + w.name;
            }
            break;
        }
        case SandboxCmd::ClearArea:
            ClearArea(host);
            break;
        case SandboxCmd::GoLandmark: {
            if (cmd.a < 0 || cmd.a >= static_cast<int32_t>(std::size(kLandmarks))) {
                break;
            }
            const Landmark& l = kLandmarks[cmd.a];
            BeginTeleport(host, { l.x, l.y, l.z }, vise::game::deg_to_rad(l.headingDeg), l.snapGround);
            break;
        }
        case SandboxCmd::Nudge:
            Nudge(host, cmd.a);
            break;
    }
}

void Sandbox::ClearArea(const vise_host_api_v1* host) noexcept {
    const vise::Vec3 at = Entity(host, ped_).coords(true);
    if (!vise::game::is_finite(at)) {
        snap_.status = "Player position unavailable";
        return;
    }
    // Claim the player's vehicle as a mission entity first so the sweep leaves it alone. The last
    // argument is false so a vehicle another script (a story mission) already owns is not taken.
    if (vehicle_.valid()) {
        (void)vise::game::NativeInvoker(host).invoke_void(N::ENTITY::SET_ENTITY_AS_MISSION_ENTITY, vehicle_, true,
                                                          false);
    }
    // The mask is 64-bit (bits 32-34 included): World::clear_area would truncate it to 32.
    (void)vise::game::Population(host).clear_area(at, kClearAreaRadius, kClearAreaAllFlagsMask);
    (void)vise::game::NativeInvoker(host).invoke_void(N::MISC::CLEAR_AREA_OF_PEDS, at, kClearAreaRadius, true, false,
                                                      static_cast<int32_t>(0));
    snap_.status = Fmt("Cleared everything within %.0f m", kClearAreaRadius);
}

void Sandbox::Nudge(const vise_host_api_v1* host, int32_t axis) noexcept {
    const Entity ent(host, vehicle_.valid() ? vehicle_ : ped_);
    const vise::Vec3 at = ent.coords(true);
    vise::Vec3 dir = axis == 0 ? ent.forward() : vise::Vec3{ 0.0f, 0.0f, 1.0f };
    if (!vise::game::is_finite(at) || !vise::game::is_finite(dir)) {
        snap_.status = "Player position unavailable";
        return;
    }
    (void)ent.set_coords({ at.x + dir.x * kNudgeMeters, at.y + dir.y * kNudgeMeters, at.z + dir.z * kNudgeMeters });
    snap_.status = axis == 0 ? "Nudged forward" : "Nudged up";
}

void Sandbox::StartSpawn(const vise_host_api_v1* host, const std::string& rawName) noexcept {
    const std::string name = Trim(rawName);
    if (spawn_.phase != PendingSpawn::Phase::None) {
        snap_.status = "A vehicle is already spawning";
        return;
    }
    if (name.empty()) {
        snap_.status = "Type a vehicle model name first";
        return;
    }
    const World world(host);
    const uint64_t model = vise::game::model_hash64(name);
    if (!world.is_model_valid(model) || !world.is_model_vehicle(model)) {
        snap_.status = "Unknown vehicle model: " + name;
        return;
    }
    const Entity ped(host, ped_);
    const vise::Vec3 at = ped.coords(true);
    const vise::Vec3 fwd = ped.forward();
    if (!vise::game::is_finite(at) || !vise::game::is_finite(fwd)) {
        snap_.status = "Player position unavailable";
        return;
    }
    (void)world.request_model(model);
    spawn_ = {};
    spawn_.phase = PendingSpawn::Phase::WaitModel;
    spawn_.name = name;
    spawn_.model = model;
    spawn_.pos = { at.x + fwd.x * 5.0f, at.y + fwd.y * 5.0f, at.z + 0.5f };
    spawn_.headingRad = ped.heading_rad();
    snap_.status = "Loading " + name + "...";
}

void Sandbox::StepSpawn(const vise_host_api_v1* host, uintptr_t imageBase, float dt) noexcept {
    if (spawn_.phase == PendingSpawn::Phase::None) {
        return;
    }
    const World world(host);
    auto finish = [&](std::string status) {
        (void)world.release_model(spawn_.model);
        snap_.status = std::move(status);
        spawn_ = {};
    };
    spawn_.elapsedSec += dt;
    spawn_.pollSec += dt;
    if (spawn_.elapsedSec > kSpawnTimeoutSec) {
        finish("Vehicle spawn timed out: " + spawn_.name);
        return;
    }
    if (spawn_.pollSec < kSpawnPollSec) {
        return;
    }
    spawn_.pollSec = 0.0f;

    if (spawn_.phase == PendingSpawn::Phase::WaitModel) {
        if (!world.has_model_loaded(spawn_.model)) {
            return;
        }
        if (!rage::mem::SnapshotVehiclePool(imageBase, spawn_.before)) {
            finish("Vehicle spawner unavailable in this game build");
            return;
        }
        const int status = rage::mem::SubmitVehicleCreate(imageBase, spawn_.model, spawn_.pos, spawn_.headingRad);
        if (status == rage::mem::kVehicleCreateBusy) {
            return;  // engine queue busy: retry next poll
        }
        if (status != rage::mem::kVehicleCreateAccepted) {
            finish("Vehicle spawn rejected (status " + std::to_string(status) + ")");
            return;
        }
        spawn_.phase = PendingSpawn::Phase::WaitPool;
        snap_.status = "Spawning " + spawn_.name + "...";
        return;
    }

    vise::NativeHandle found{};
    const int match = rage::mem::FindSpawnedVehicle(host, imageBase, spawn_.before, spawn_.model, spawn_.pos, found);
    if (match < 0) {
        finish("Vehicle pool changed during spawn");
        return;
    }
    if (match == 0) {
        return;
    }
    const vise::game::NativeInvoker inv(host);
    (void)inv.invoke_void(N::ENTITY::SET_ENTITY_AS_MISSION_ENTITY, found, true, true);
    const vise::NativeHandle previous = (applied_.despawnPrevious && lastSpawned_.valid() && !Same(lastSpawned_, found))
                                            ? lastSpawned_
                                            : vise::NativeHandle{};
    if (ped_.valid() && applied_.spawnInside && Entity(host, found).exists()) {
        SeatPlayerIn(host, found, previous);
    } else {
        DeleteVehicle(host, previous);
    }
    lastSpawned_ = found;
    finish("Spawned " + spawn_.name);
}

void Sandbox::RemoveAllWeapons(const vise_host_api_v1* host) noexcept {
    const vise::game::NativeInvoker inv(host);
    const Weapon weapons(host);
    (void)inv.invoke_void(kRemovePedAllWeapons, ped_, true, false);
    for (const WeaponEntry& w : kWeaponCatalog) {
        if (weapons.ped_has(ped_, w.key)) {
            (void)inv.invoke_void(kRemoveWeaponOfType, ped_, w.key, true);
        }
    }
    (void)weapons.equip(ped_, kUnarmedHash, true);
}

void Sandbox::SeatPlayerIn(const vise_host_api_v1* host, vise::NativeHandle vehicle,
                           vise::NativeHandle previous) noexcept {
    if (!ped_.valid() || !Entity(host, vehicle).exists()) {
        return;
    }
    // The new vehicle is not always ready the first frame: StepSeat keeps trying until the game agrees.
    seat_ = { true, vehicle, previous, 0.0f, 0.0f };
    (void)Vehicle(host, vehicle).warp_ped_into(ped_, -1);
}

void Sandbox::DeleteVehicle(const vise_host_api_v1* host, vise::NativeHandle veh) noexcept {
    if (!veh.valid()) {
        return;
    }
    Entity old(host, veh);
    if (old.exists()) {
        (void)old.delete_entity_safe(true);
    }
}

void Sandbox::StepSeat(const vise_host_api_v1* host, float dt) noexcept {
    if (!seat_.active) {
        return;
    }
    seat_.elapsedSec += dt;
    seat_.retrySec += dt;
    if (!Entity(host, seat_.vehicle).exists()) {
        seat_ = {};
        return;
    }
    if (ped_.valid() && Same(vehicle_, seat_.vehicle)) {
        DeleteVehicle(host, seat_.previous);  // seated: the old vehicle can go without dropping the player
        seat_ = {};
        return;
    }
    if (seat_.elapsedSec > kSeatTimeoutSec || !ped_.valid()) {
        snap_.status = "Spawned, but could not seat the player";
        seat_ = {};
        return;
    }
    if (seat_.retrySec >= kSeatRetrySec) {
        seat_.retrySec = 0.0f;
        // Direct seating when the warp task was not picked up.
        (void)vise::game::NativeInvoker(host).invoke_void(N::PED::SET_PED_INTO_VEHICLE, ped_, seat_.vehicle, -1);
    }
}

void Sandbox::Paint(const vise_host_api_v1* host, uintptr_t imageBase, int32_t preset) noexcept {
    if (preset < 0 || preset >= static_cast<int32_t>(std::size(kPaintPresets))) {
        return;
    }
    if (paintCache_.empty()) {
        paintCache_ = rage::mem::EnumeratePaints(host, imageBase);
    }
    const PaintPreset& p = kPaintPresets[preset];
    const uint32_t primary =
        rage::mem::ClosestPaint(paintCache_, p.primary[0], p.primary[1], p.primary[2], rage::mem::kSlotPaint1);
    const uint32_t secondary =
        rage::mem::ClosestPaint(paintCache_, p.secondary[0], p.secondary[1], p.secondary[2], rage::mem::kSlotPaint2);
    if (primary == 0u && secondary == 0u) {
        snap_.status = "Paint catalog unavailable in this game build";
        return;
    }
    const Vehicle v(host, vehicle_);
    if (primary != 0u) {
        (void)v.add_mod_item(primary);
    }
    if (secondary != 0u && secondary != primary) {
        (void)v.add_mod_item(secondary);
    }
    snap_.status = std::string("Paint: ") + p.name;
}

void Sandbox::BeginTeleport(const vise_host_api_v1* host, vise::Vec3 pos, float headingRad, bool snapGround) noexcept {
    if (!vise::game::is_finite(pos)) {
        return;
    }
    vise::game::Streaming streaming(host);
    if (streaming.is_player_switch_in_progress()) {
        snap_.status = "Teleport skipped: character switch in progress";
        return;
    }
    if (teleport_.active && teleport_.loadScene) {
        (void)streaming.load_scene_stop();
    }
    const bool useVeh = vehicle_.valid();
    teleport_ = {};
    teleport_.active = true;
    teleport_.isVehicle = useVeh;
    teleport_.snapGround = snapGround;
    teleport_.target = useVeh ? vehicle_ : ped_;
    teleport_.pos = pos;
    teleport_.headingRad = headingRad;

    const Entity target(host, teleport_.target);
    const vise::Vec3 cur = target.coords(true);
    (void)streaming.request_collision_at_coord(pos);
    (void)streaming.set_focus_pos_and_vel(pos, {});
    const float dist = std::hypot(pos.x - cur.x, pos.y - cur.y, pos.z - cur.z);
    if (dist > 80.0f || snapGround) {
        (void)target.freeze_entity_position(true);
        if (streaming.is_load_scene_active()) {
            (void)streaming.load_scene_stop();
        }
        teleport_.loadScene = streaming.load_scene_start_sphere(pos, 60.0f, 0);
        snap_.status = "Loading the destination...";
        if (teleport_.loadScene) {
            return;
        }
    }
    FinishTeleport(host);
}

void Sandbox::StepTeleport(const vise_host_api_v1* host, float dt) noexcept {
    if (!teleport_.active) {
        return;
    }
    teleport_.elapsedSec += dt;
    if (!Entity(host, teleport_.target).exists()) {
        vise::game::Streaming streaming(host);
        if (teleport_.loadScene) {
            (void)streaming.load_scene_stop();
        }
        (void)streaming.clear_focus();
        teleport_ = {};
        snap_.status = "Teleport cancelled";
        return;
    }
    vise::game::Streaming streaming(host);
    (void)streaming.request_collision_at_coord(teleport_.pos);
    const bool loaded = !teleport_.loadScene || streaming.is_load_scene_loaded();
    if ((loaded && teleport_.elapsedSec >= 0.05f) || teleport_.elapsedSec >= 3.0f) {
        FinishTeleport(host);
    }
}

void Sandbox::FinishTeleport(const vise_host_api_v1* host) noexcept {
    float z = teleport_.pos.z;
    bool grounded = !teleport_.snapGround;
    if (teleport_.snapGround) {
        const World world(host);
        for (const float probeZ : { teleport_.pos.z + 2.0f, teleport_.pos.z + 50.0f, 1000.0f, 500.0f }) {
            const auto hit = world.get_ground_z_and_normal({ teleport_.pos.x, teleport_.pos.y, probeZ });
            if (hit.has_value() && std::isfinite(hit->z)) {
                z = hit->z + (teleport_.isVehicle ? 0.5f : 1.0f);
                grounded = true;
                break;
            }
        }
    }
    const Entity target(host, teleport_.target);
    (void)target.set_coords_and_heading({ teleport_.pos.x, teleport_.pos.y, z }, teleport_.headingRad, false, false, 0.0f);
    if (teleport_.isVehicle) {
        (void)Vehicle(host, teleport_.target).set_on_ground_properly();
    }
    if (!Same(teleport_.target, noclipTarget_)) {  // noclip keeps its own entity frozen
        (void)target.freeze_entity_position(false);
    }
    vise::game::Streaming streaming(host);
    if (teleport_.loadScene) {
        (void)streaming.load_scene_stop();
    }
    (void)streaming.clear_focus();
    snap_.status = Fmt(grounded ? "Teleported to (%.1f, %.1f, %.1f)" : "Teleported to (%.1f, %.1f, %.1f), no ground found",
                       teleport_.pos.x, teleport_.pos.y, z);
    snap_.pos[0] = teleport_.pos.x;
    snap_.pos[1] = teleport_.pos.y;
    snap_.pos[2] = z;
    teleport_ = {};
}

} // namespace vc
