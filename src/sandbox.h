#pragma once

// Offline single-player sandbox actions for the five menu tabs. Runs only on the hooked script
// thread (or against a mock host in the unit tests). Super jump, vehicle spawning, weapon
// grants and paint lookup follow letilav0/VISE (plugins/vise-menu, MIT License).

#include "config.h"
#include "rage/game_memory.h"
#include "rage/vise_sdk.h"
#include "sandbox_catalog.h"

#include <cstdint>
#include <string>
#include <vector>

namespace vc {

// Persistent toggles, re-applied every script tick while on.
struct SandboxToggles {
    bool invincible = false;
    bool lockWanted = false;
    bool antiGravity = false;
    bool superJump = false;
    float sprintMult = 1.0f;    // 1 - 4 (the engine caps the scaled speed at 4x)
    bool vehInvincible = false;
    float vehPowerMult = 1.0f;  // 1 - 10
    bool infiniteAmmo = false;
    bool noReload = false;
    bool freezeClock = false;
    bool noRagdoll = false;       // no ragdoll + seatbelt (never flies through the windscreen)
    bool noclip = false;
    bool spawnInside = true;      // seat the player in a vehicle they spawn
    bool despawnPrevious = true;  // delete the previously spawned vehicle first
    bool instantBrake = false;    // holds the driven vehicle at 0 forward speed
    bool explosiveAmmo = false;
    float timeScale = 1.0f;       // kTimeScaleMin - kTimeScaleMax
    float trafficDensity = 1.0f;  // kDensityMin - kDensityMax
    float pedDensity = 1.0f;      // kDensityMin - kDensityMax
    float sprintMax = 4.0f;       // upper bound of sprintMult (kSprintMaxLo - kSprintMaxHi)
    float noclipSpeed = 1.0f;     // free-fly speed multiplier (kNoclipSpeedLo - kNoclipSpeedHi)
    bool carFlight = false;       // vehicle_flight_override: fly the vehicle the player sits in
    int flightPreset = 0;         // index into kFlightPresets
};

inline constexpr float kTimeScaleMin = 0.1f;
inline constexpr float kTimeScaleMax = 1.0f;  // SET_TIME_SCALE is capped at 1x by the engine
inline constexpr float kDensityMin = 0.0f;
inline constexpr float kDensityMax = 2.0f;

// Pulls every ranged value back inside its limits (NaN becomes the default).
void ClampToggles(SandboxToggles& t) noexcept;

// Free-fly input, -1..1 per axis, filled from the keyboard / pad by the render thread.
struct NoclipInput {
    float forward = 0.0f;
    float right = 0.0f;
    float up = 0.0f;
    bool boost = false;
    float pitch = 0.0f;  // vehicle flight only: nose up (+) / down (-)
};

inline constexpr float kNoclipSpeed = 9.0f;        // metres per second
inline constexpr float kNoclipBoostFactor = 4.0f;

// One free-fly step: forward follows the camera direction (pitch included), right stays level,
// up is world Z. The result is always finite.
vise::Vec3 NoclipStep(vise::Vec3 pos, vise::Vec3 camForward, const NoclipInput& in, float dt,
                      float speedMult = 1.0f) noexcept;

struct FlightPreset {
    const char* name;
    float speed;  // metres per second at full thrust
};

inline constexpr FlightPreset kFlightPresets[] = { { "Normal", 30.0f }, { "Fast", 80.0f }, { "Supersonic", 250.0f } };

struct FlightState {
    vise::Vec3 rotRad{};    // x pitch, y roll, z yaw
    vise::Vec3 velocity{};  // world space, metres per second
};

// One vehicle flight step: right yaws, pitch tilts the nose, forward thrusts along the nose, up along the
// roof. Roll levels out and no input means zero velocity (hover). The result is always finite.
FlightState FlightStep(vise::Vec3 rotRad, const NoclipInput& in, float speed, float dt) noexcept;

// currency_stat_presets: the only amounts AddCash accepts.
inline constexpr int64_t kCashPresets[] = { 10'000, 100'000, 1'000'000, 10'000'000 };

enum class SandboxCmd : uint8_t {
    HealArmour,
    ClearWanted,
    SpawnVehicle,
    RepairVehicle,
    WashVehicle,
    PaintVehicle,
    SetWeather,
    SetClock,
    TeleportToMapWaypoint,
    TeleportTo,
    CleanPlayer,       // blood, wetness
    FlipVehicle,
    RemoveAllWeapons,
    SetTargetingMode,  // a: 0..3
    GiveWeapon,        // a: index into kWeaponCatalog
    ClearArea,
    GoLandmark,        // a: index into kLandmarks
    Nudge,             // a: 0 forward, 1 up
    AddCash,           // a: index into kCashPresets
};

inline constexpr const char* kTargetingModes[] = { "Assisted Full", "Assisted Partial", "Free Aim Assisted",
                                                   "Free Aim" };
inline constexpr float kClearAreaRadius = 100.0f;
inline constexpr float kNudgeMeters = 5.0f;

struct SandboxCommand {
    SandboxCmd type = SandboxCmd::HealArmour;
    std::string text;      // SpawnVehicle: model name
    int32_t a = 0;         // PaintVehicle: preset index, SetWeather: weather index, SetClock: hour
    int32_t b = 0;         // SetClock: minute
    float pos[3]{};        // TeleportTo
    float headingDeg = 0.0f;
};

struct SandboxSnapshot {
    bool playerValid = false;
    bool inVehicle = false;
    bool waypointActive = false;
    bool busy = false;  // spawn or teleport still running
    float pos[3]{};
    float headingDeg = 0.0f;
    int32_t clockHour = 12;
    int32_t clockMinute = 0;
    std::string status = "Waiting for the game";
};

struct PaintPreset {
    const char* name;
    uint8_t primary[3];
    uint8_t secondary[3];
};

inline constexpr PaintPreset kPaintPresets[] = {
    { "Sunset Pink", { 255, 62, 142 }, { 255, 158, 44 } },
    { "Midnight Steel", { 26, 34, 51 }, { 200, 214, 232 } },
    { "Matte Black", { 22, 24, 29 }, { 36, 40, 48 } },
    { "Ocean Cyan", { 13, 76, 115 }, { 46, 232, 255 } },
    { "Cobalt Blue", { 10, 102, 255 }, { 0, 229, 255 } },
    { "Racing Red", { 200, 29, 37 }, { 30, 30, 36 } },
    { "Emerald Gold", { 20, 138, 82 }, { 212, 175, 55 } },
    { "Bronze Gold", { 230, 168, 23 }, { 32, 26, 20 } },
};

struct WeatherOption {
    const char* name;
    uint32_t hash;
};

inline constexpr WeatherOption kWeathers[] = {
    { "Sunny", vise::game::World::kWeatherSun },
    { "Rain", vise::game::World::kWeatherRain },
    { "Thunder", vise::game::World::kWeatherThunder },
    { "Fog", vise::game::World::kWeatherFog },
    { "Wind", vise::game::World::kWeatherWind },
    { "Hail", vise::game::World::kWeatherHail },
    { "Snow", vise::game::World::kWeatherSnow },
};

class Sandbox {
public:
    // imageBase: the attached game image (0 disables the engine-memory features).
    void Tick(const vise_host_api_v1* host,
              uintptr_t imageBase,
              const SandboxToggles& toggles,
              const std::vector<SandboxCommand>& cmds,
              float dt) noexcept;

    SandboxSnapshot Snapshot() const;
    void SetNoclipInput(const NoclipInput& in) noexcept { noclipIn_ = in; }
    // Seats the player (driver) in `vehicle`, retrying until the game reports them inside, then deletes
    // `previous` (if valid). Used after a spawn; public so the seating logic can be driven by tests.
    void SeatPlayerIn(const vise_host_api_v1* host, vise::NativeHandle vehicle,
                      vise::NativeHandle previous = {}) noexcept;

private:
    struct PendingSpawn {
        enum class Phase : uint8_t { None, WaitModel, WaitPool } phase = Phase::None;
        std::string name;
        uint64_t model = 0u;
        vise::Vec3 pos{};
        float headingRad = 0.0f;
        float elapsedSec = 0.0f;
        float pollSec = 0.0f;
        rage::mem::VehiclePoolSnapshot before;
    };

    // After a spawn: keeps seating the player until the game reports them in the new vehicle.
    struct PendingSeat {
        bool active = false;
        vise::NativeHandle vehicle{};
        vise::NativeHandle previous{};  // vehicle to delete once the player is safely out of it
        float elapsedSec = 0.0f;
        float retrySec = 0.0f;
    };

    struct PendingTeleport {
        bool active = false;
        bool isVehicle = false;
        bool snapGround = false;
        bool loadScene = false;
        vise::NativeHandle target{};
        vise::Vec3 pos{};
        float headingRad = 0.0f;
        float elapsedSec = 0.0f;
    };

    void ApplyToggles(const vise_host_api_v1* host, const SandboxToggles& t, float dt) noexcept;
    void Run(const vise_host_api_v1* host, uintptr_t imageBase, const SandboxCommand& cmd) noexcept;
    void StartSpawn(const vise_host_api_v1* host, const std::string& name) noexcept;
    void StepSpawn(const vise_host_api_v1* host, uintptr_t imageBase, float dt) noexcept;
    void StepSeat(const vise_host_api_v1* host, float dt) noexcept;
    bool AimSpawn(const vise_host_api_v1* host) noexcept;
    void EndSeat(const vise_host_api_v1* host) noexcept;
    void DeleteVehicle(const vise_host_api_v1* host, vise::NativeHandle veh) noexcept;
    void RemoveAllWeapons(const vise_host_api_v1* host) noexcept;
    void Paint(const vise_host_api_v1* host, uintptr_t imageBase, vise::NativeHandle veh, int32_t preset) noexcept;
    void AddCash(const vise_host_api_v1* host, uintptr_t imageBase, int32_t preset) noexcept;
    void BeginTeleport(const vise_host_api_v1* host, vise::Vec3 pos, float headingRad, bool snapGround) noexcept;
    void StepTeleport(const vise_host_api_v1* host, float dt) noexcept;
    void FinishTeleport(const vise_host_api_v1* host, float z, bool onWater, bool grounded) noexcept;
    void ApplyGodStats(const vise_host_api_v1* host, bool on) noexcept;
    void ApplyWorldAndCombat(const vise_host_api_v1* host, const SandboxToggles& t, float dt) noexcept;
    void StepNoclip(const vise_host_api_v1* host, const SandboxToggles& t, float dt) noexcept;
    void StepFlight(const vise_host_api_v1* host, const SandboxToggles& t, float dt) noexcept;
    void ClearArea(const vise_host_api_v1* host) noexcept;
    void Nudge(const vise_host_api_v1* host, int32_t axis) noexcept;

    SandboxToggles applied_{};
    vise::NativeHandle ped_{};
    vise::NativeHandle vehicle_{};
    vise::NativeHandle poweredVehicle_{};
    float poweredMult_ = 1.0f;
    vise::NativeHandle shieldedVehicle_{};
    vise::NativeHandle godPed_{};      // ped currently holding God Mode's invincibility and infinite stamina
    vise::NativeHandle ragdollPed_{};  // ped currently holding no-ragdoll / seatbelt
    vise::NativeHandle antiGravPed_{};
    vise::NativeHandle antiGravVeh_{};
    vise::NativeHandle ammoPed_{};     // ped currently holding infinite ammo / no reload
    vise::NativeHandle flightVeh_{};   // vehicle currently flown, its gravity is off
    bool gravityReset_ = false;        // the first-tick gravity reset has run
    NoclipInput noclipIn_{};
    vise::NativeHandle noclipTarget_{};
    vise::NativeHandle lastSpawned_{};
    float appliedTimeScale_ = 1.0f;
    float prevVelZ_ = 0.0f;
    float jumpCooldownSec_ = 0.0f;
    float jumpBoostSec_ = 0.0f;
    bool prevJumping_ = false;
    vise::NativeHandle movePed_{};     // ped currently holding the move-rate override

    PendingSpawn spawn_{};
    PendingTeleport teleport_{};
    PendingSeat seat_{};
    std::vector<rage::mem::PaintItem> paintCache_;

    SandboxSnapshot snap_{};
};

} // namespace vc
