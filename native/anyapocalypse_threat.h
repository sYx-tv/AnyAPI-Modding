#pragma once
// AnyApocalypse threats with no game calls: noise -> base heat -> zombie events, and hostile raiders.
// Unit-tested by tests/anyapocalypse_threat_test.cpp; the game side is anyapocalypse_threat.inc (host only).
//
// Owner design (Nate): zombies come to bases because of noise and events, never on a timer and never scaled by the
// day count; survivors are friendly traders (AnyCareer) and hostile raiders; PvE only.
//
// Noise: every noisy thing reports how far it is heard (metres) at a position. Noise within kBaseRadius of a Base
// Beacon heats that base; heat decays (half-life kHalfLife) and crossing thresholds fires events, each with its own
// cooldown: a few wanderers drawn in (kWanderHeat), then a horde converging on the base from out of sight
// (kHordeHeat). A horde uses heat up, so the next one needs fresh noise. Noise away from every beacon is "wild": a
// small chance of one or two walkers investigating it, as before (0.1.x).
// Raiders: rare roaming groups of 2-4 armed humans where the crew is out in town, and occasional raids on bases
// that hold a lot (benches and machines), each announced first. Their outfits stay civilian (no military tiers).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace anyapocalypse::threat {

// ------------------------------------------------------------------ noise
enum class Source { Generator, Firebox, SteamEngine, VehicleEngine, MachineBench, FuelBench, Chainsaw, Grinder, Sledge, Torch, Gunshot, Tool, Count };
inline constexpr const char* kSourceNames[int(Source::Count)] = {"generator", "firebox", "steam_engine", "vehicle_engine", "machine_bench", "fuel_bench", "chainsaw",
                                                                 "grinder", "sledge", "torch", "gunshot", "tool"};
inline const char* source_name(Source s) { return int(s) >= 0 && s < Source::Count ? kSourceNames[int(s)] : "?"; }
// How far each kind is heard, in metres (generators pass their own: wood 50, coal 40, diesel 25; a lit Firebox
// passes steam::kFireboxNoise).
inline constexpr double kSteamEngineNoise = 45, kMachineBenchNoise = 30, kFuelBenchNoise = 15;
inline constexpr double kChainsawNoise = 45, kGrinderNoise = 45, kSledgeNoise = 30, kTorchNoise = 20, kGunshotNoise = 110;
// A vehicle engine by how hard it turns (0..1 of its full rev/s): 20 m idling, 80 m flat out.
inline double engine_noise(double load) { load = std::max(0.0, std::min(1.0, load)); return 20 + 60 * load; }
inline bool continuous(Source s) { return s == Source::Generator || s == Source::Firebox || s == Source::SteamEngine || s == Source::VehicleEngine || s == Source::MachineBench || s == Source::FuelBench; }

// ------------------------------------------------------------------ base heat
inline constexpr double kBaseRadius = 120;        // noise this close to a beacon heats that base
inline constexpr double kHalfLife = 480;          // seconds for heat to halve with no new noise
inline constexpr double kHeatMax = 1500;
inline constexpr double kWanderHeat = 150, kHordeHeat = 400;
inline constexpr double kWanderCooldown = 240, kHordeCooldown = 1200;   // per base, seconds
inline constexpr double kWanderSpend = 25, kHordeSpend = 300;           // heat an event uses up
inline constexpr double kQuietAfterLoad = 180;    // no events in the first minutes of a session
inline constexpr double kSpawnMin = 80, kSpawnMax = 150;   // hordes and raiders appear this far from the base
inline constexpr double kWanderMin = 50, kWanderMax = 80;  // wanderers, a little closer
inline constexpr double kOutOfSight = 70;         // and at least this far from every player
inline constexpr double kHomeRange = 250;         // events only fire while a player is this close to the base

// Heat one noise adds: a continuous source adds metres per minute it runs (dt seconds), an impulse (a hit, a shot)
// 0.25 x its metres once (about 15 gunshots bring a horde, 10 draw wanderers). A wood generator alone (50 m)
// settles near 577 heat: wanderers after ~3.5 minutes, a horde after ~18 (the test prints it). A diesel one (25 m)
// settles near 290: wanderers now and then, never a horde on its own.
inline double heat_of(double metres, bool steady, double dt) { return metres <= 0 ? 0 : steady ? metres * std::max(0.0, dt) / 60.0 : 0.25 * metres; }

struct Base {
    double x = 0, y = 0, z = 0;                       // the beacon
    double heat = 0;
    double last_wander = -1e9, last_horde = -1e9, last_raid = -1e9;
    double loud_x = 0, loud_y = 0, loud_z = 0, loud_m = 0;   // where the loudest recent noise came from (zombies go there)
    double seen = 0;                                  // last time the scan saw its beacon
    int value = 0;                                    // what it holds (raids, base_value)
    double by_source[int(Source::Count)] = {};        // heat added per source since the last log line
};
inline void decay(Base& b, double dt) {
    if (dt <= 0) return;
    double f = std::exp2(-dt / kHalfLife);
    b.heat *= f;
    b.loud_m *= f;
}
inline void add(Base& b, Source s, double heat, double x, double y, double z, double metres) {
    if (heat <= 0) return;
    b.heat = std::min(kHeatMax, b.heat + heat);
    if (int(s) >= 0 && s < Source::Count) b.by_source[int(s)] += heat;
    if (metres >= b.loud_m) { b.loud_m = metres; b.loud_x = x; b.loud_y = y; b.loud_z = z; }
}
inline bool in_zone(const Base& b, double x, double z) { double dx = x - b.x, dz = z - b.z; return dx * dx + dz * dz <= kBaseRadius * kBaseRadius; }

enum class Event { None, Wanderers, Horde };
struct Decision { Event event = Event::None; int count = 0; };
// Horde size by heat alone (6 at the threshold, 14 at most): no day scaling.
inline int horde_size(double heat) { return std::max(6, std::min(14, 6 + int((heat - kHordeHeat) / 80))); }
inline int wander_size(double heat, uint64_t roll) { return 2 + int(roll % 2) + (heat >= 300 ? 1 : 0); }
// Called once a second per base while someone is home. Fires at most one event and starts its cooldown.
inline Decision decide(Base& b, double now, double session_age, uint64_t roll) {
    Decision d;
    if (session_age < kQuietAfterLoad) return d;
    if (b.heat >= kHordeHeat && now - b.last_horde >= kHordeCooldown) {
        d = {Event::Horde, horde_size(b.heat)};
        b.last_horde = b.last_wander = now;
        b.heat = std::max(0.0, b.heat - kHordeSpend);
        return d;
    }
    if (b.heat >= kWanderHeat && now - b.last_wander >= kWanderCooldown) {
        d = {Event::Wanderers, wander_size(b.heat, roll)};
        b.last_wander = now;
        b.heat = std::max(0.0, b.heat - kWanderSpend);
    }
    return d;
}
// What the beacon's menu says about it.
inline const char* heat_label(double heat) {
    return heat < 40 ? "Quiet" : heat < kWanderHeat ? "Heard nearby" : heat < kHordeHeat ? "Drawing them in" : "Loud: a horde is gathering";
}

// Noise away from every beacon: a small chance of walkers investigating it (impulses), or of one walker every
// 20 s for a running generator (the 0.1.x rules). `count` is how many.
inline double wild_chance(double metres, bool steady) { return steady ? metres / 400.0 : metres / 300.0; }
inline int wild_count(double metres) { return metres > 30 ? 2 : 1; }

// ------------------------------------------------------------------ where things come from
struct Point { double x = 0, z = 0; };
// A spot on the ring around (cx, cz), from two random draws in [0, 1).
inline Point ring_point(double cx, double cz, double min_r, double max_r, double u_angle, double u_dist) {
    double a = u_angle * 6.283185307179586, d = min_r + (max_r - min_r) * u_dist;
    return {cx + d * std::sin(a), cz + d * std::cos(a)};
}
inline bool out_of_sight(double x, double z, const std::vector<Point>& players, double range = kOutOfSight) {
    for (const auto& p : players) { double dx = x - p.x, dz = z - p.z; if (dx * dx + dz * dz < range * range) return false; }
    return true;
}
// The compass word for a direction (world +z is north and +x east on AnyMap).
inline const char* compass(double dx, double dz) {
    static const char* names[8] = {"north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west"};
    double a = std::atan2(dx, dz);   // 0 north, pi/2 east
    int i = int(std::floor(a / (3.141592653589793 / 4) + 0.5));
    return names[((i % 8) + 8) % 8];
}

// ------------------------------------------------------------------ raiders
// Raiders are the game's hostile survivors (actor_character with AI, team 2), outfitted by the game's own
// e_outfitting tiers: 0..3 civilian, 4..5 military (never used here).
inline constexpr bool kRaidersEnabled = true;                 // off: no raiders (zombie events stay)
inline constexpr int kHostileTeam = 2;
inline constexpr int kOutfitMax = 3;
inline constexpr double kRaidCheck = 300, kRoamCheck = 120;      // seconds between rolls
inline constexpr double kRaidCooldown = 5400, kRaidGlobalCooldown = 1800, kRoamCooldown = 1200;
inline constexpr double kRaidWarning = 25;                       // seconds from the warning to them arriving
inline constexpr int kRaidMinValue = 12;
inline constexpr double kRoamTownRange = 150;                    // a town: stock furniture this close to the player
inline constexpr double kRoamBaseClear = 200;                    // no roaming groups this close to a beacon
inline constexpr int kMaxRaiders = 8;                            // alive at once, all groups together

// What a base holds, as raiders see it: benches count 3, generators and steam parts 2, anything else ours 1.
inline int base_value(int benches, int machines, int other) { return 3 * std::max(0, benches) + 2 * std::max(0, machines) + std::max(0, other); }
// Chance per kRaidCheck that a base gets raided: none below kRaidMinValue, 2% there, up to 10%.
inline double raid_chance(int value) { return value < kRaidMinValue ? 0.0 : std::min(0.10, 0.02 + 0.004 * (value - kRaidMinValue)); }
inline int raid_size(int value, uint64_t roll) { return std::min(4, 2 + (value >= 24 ? 1 : 0) + (value >= 40 && (roll >> 7) % 2 ? 1 : 0)); }
// Chance per kRoamCheck of a roaming group near a player out of base: higher in town.
inline double roam_chance(bool in_town) { return in_town ? 0.03 : 0.008; }
inline int roam_size(uint64_t roll) { return (roll % 10) == 0 ? 4 : 2 + int((roll >> 3) % 2); }
// The outfit tier one raider gets (r in [0, 1)): roaming groups mostly tier 0-1, raids 1-2, rich bases a rare 3.
inline int outfit_for(bool raid, int value, double r) {
    int o = !raid ? (r < 0.7 ? 0 : 1) : value < 24 ? (r < 0.6 ? 1 : 0) : (r < 0.6 ? 1 : 2);
    if (raid && value >= 40 && r >= 0.9) o = 3;
    return std::max(0, std::min(kOutfitMax, o));
}
struct RaidRoll { bool go = false; int count = 0; };
// One raid roll for a base (once per kRaidCheck while someone is home): cooldowns, the base's value, the dice.
inline RaidRoll raid_roll(Base& b, double now, double session_age, double last_any_raid, int alive, double r, uint64_t roll) {
    RaidRoll out;
    if (session_age < kQuietAfterLoad * 2 || now - b.last_raid < kRaidCooldown || now - last_any_raid < kRaidGlobalCooldown) return out;
    if (alive >= kMaxRaiders || r >= raid_chance(b.value)) return out;
    b.last_raid = now;
    out.go = true; out.count = std::min(raid_size(b.value, roll), kMaxRaiders - alive);
    return out;
}

}  // namespace anyapocalypse::threat
