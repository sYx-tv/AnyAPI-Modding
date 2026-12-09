#pragma once
// AnyApocalypse modular steam power (Nate 2026-12-09: "a wood burning box part that we can load wood into and we have
// to supply air and such", the Stormworks-style route next to the prefab generators). Three parts, each a clone of a
// stock component class so the game's own gas, liquid and torque systems carry everything between them:
//
//   Firebox       class gas_pump_centrifugal (the stock Impeller): its two gas contents are the air box (logic node 0,
//                 the ash-pit intake: pipe it from an Air Filter or a Gas Vent) and the flue (node 1, on top: pipe it to
//                 a vent). Fuel goes in through the look + E menu. The fire takes air from the air box and puts exhaust
//                 into the flue, so a starved intake or a blocked flue puts it out. Its heat goes into a Boiler it
//                 touches. The class's torque face is required by the class and does nothing here: it sits
//                 underneath, inside the footprint (Nate 2026-12-09), so nothing can couple to it in normal use.
//   Boiler        class heat_exchanger_gas_liquid: every gas, liquid or data port bolted to it joins its gas content
//                 (the steam space) or its liquid content (the water), whichever the port is. Water comes from a tank
//                 through a Liquid Port and pipe, steam leaves through a Gas Port and pipe.
//   Steam Engine  class gas_pump_centrifugal again: node 0 is the steam chest (steam in), node 1 the exhaust (to a
//                 vent), and its torque node is the crankshaft: the mod applies the engine's torque there each tick,
//                 the way the stock impeller takes its own, so the stock drivetrain (belts, gearboxes, the stock
//                 Alternator, wheels) does the rest.
//
// The host runs this model each server tick on the real contents (anyapocalypse_steam.inc): the steps below are pure
// maths so the tests can run them. Pressures are the game's gas pressure (content volume / capacity, 1 = ambient;
// Turbo's scale, about 9.8 kPa a unit). Gas amounts are game litres at ambient. Stock data channels come for free:
// the engine's pressure / power / rps, the boiler's gas and liquid volumes, capacities and temperatures.
#include "anyapocalypse_logic.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace anyapocalypse::steam {
namespace L = logic;

inline constexpr double kKpaPerUnit = 9.8;     // the game's pressure scale (as Turbo)
inline constexpr double kAmbientC = 20.0;
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
inline double gauge_kpa(double p) { return (p - 1.0) * kKpaPerUnit; }

// ------------------------------------------------------------------ fuel
// Energy per item. A firebox at full fire (kFireboxW) burns a log in 600 s, against the prefab Wood Generator's 480 s,
// and banked down it lasts far longer; coal 1200 s against 900. Modular is the thriftier, fiddlier route.
inline double fuel_mj(const std::string& id) {
    if (id == "apoc_log") return 30;
    if (id == "apoc_planks") return 7.5;
    if (id == "apoc_charcoal") return 40;
    if (id == "apoc_coal") return 60;
    return 0;
}

// ------------------------------------------------------------------ firebox
inline constexpr double kFireboxW = 50000;       // heat at full fire, damper open, good draught
inline constexpr double kAirLitresPerMJ = 20;    // combustion air (the stock engine's ratio, about 18 L per MJ)
inline constexpr double kExhaustPerAir = 1.1;    // flue gas per litre of air
inline constexpr double kFlueC = 260;            // flue gas temperature
inline constexpr double kFireRise = 1.0 / 25;    // fire level per second toward what the air and damper allow
inline constexpr double kFireFall = 1.0 / 12;
inline constexpr double kFireboxNoise = 30;      // metres it is heard (the prefab wood generator: 50)
// The air box's air pressure (air amount / capacity): over 0.75 the fire breathes freely, under 0.25 it goes out.
inline double air_factor(double air_p) { return clampd((air_p - 0.25) / 0.5, 0, 1); }
// The flue's pressure: a flue that can't vent backs up and chokes the fire (out at 2.5, free under 1.3).
inline double draught_factor(double flue_p) { return clampd((2.5 - flue_p) / 1.2, 0, 1); }
struct FireIn { double fuel_mj = 0, damper = 1, fire = 0, air_p = 1, flue_p = 1, dt = 1.0 / 60; };
struct FireOut { double heat_w = 0, fuel_used_mj = 0, air_l = 0, exhaust_l = 0, fire = 0, air = 0, draught = 0; bool lit = false; };
inline FireOut fire_step(const FireIn& in) {
    FireOut o;
    o.air = air_factor(in.air_p);
    o.draught = draught_factor(in.flue_p);
    double target = in.fuel_mj > 0 ? clampd(in.damper, 0, 1) * o.air * o.draught : 0;
    double f = clampd(in.fire, 0, 1), dt = std::max(0.0, in.dt);
    if (target > f) f = std::min(target, f + kFireRise * dt);   // catches slowly
    else f = std::max(target, f - kFireFall * dt);             // dies quicker
    if (in.fuel_mj <= 0) f = 0;
    o.fire = f;
    double mj = kFireboxW * f * dt / 1e6;
    if (mj > in.fuel_mj) { mj = std::max(0.0, in.fuel_mj); }
    o.fuel_used_mj = mj;
    o.heat_w = dt > 0 ? mj * 1e6 / dt : 0;
    o.air_l = mj * kAirLitresPerMJ;
    o.exhaust_l = o.air_l * kExhaustPerAir;
    o.lit = f > 0.02;
    return o;
}

// ------------------------------------------------------------------ boiler
inline constexpr double kTransfer = 0.85;           // share of a firebox's heat that reaches the boiler it touches
inline constexpr double kLatentJPerKg = 2.26e6, kWaterJPerKgK = 4184, kSteamLitresPerKg = 1700;
inline constexpr double kWorkingWaterL = 25;        // the water round the firebox that has to come to the boil first
inline constexpr double kLossWPerK = 12;            // the shell's heat loss
inline constexpr double kDesignP = 11;              // working pressure (about 98 kPa)
inline constexpr double kSafetyP = 16;              // the safety valve lifts (about 147 kPa)
inline constexpr double kDryLevel = 0.08;           // water fraction under which the crown sheet is uncovered
inline constexpr double kMetalJPerK = 25e3;         // the crown sheet's heat capacity when dry
inline constexpr double kGlowC = 350, kBurntC = 520;
inline constexpr double kRepairSteel = 4;           // steel to re-plate a burnt boiler (the menu's Repair)
inline double boiling_c(double p) { return 100 + 2.5 * std::max(0.0, p - 1); }   // 125 C at working pressure
struct BoilerIn { double heat_w = 0, water_l = 0, water_cap_l = 0, water_c = kAmbientC, metal_c = kAmbientC, steam_p = 1, steam_cap_l = 0, dt = 1.0 / 60; bool burnt = false; };
struct BoilerOut { double water_c = kAmbientC, metal_c = kAmbientC, water_used_l = 0, steam_l = 0, steam_c = 100, vent_l = 0, level = 0; bool dry = false, glowing = false, burnt = false, venting = false; };
inline BoilerOut boiler_step(const BoilerIn& in) {
    BoilerOut o;
    double dt = std::max(0.0, in.dt);
    o.level = in.water_cap_l > 0 ? clampd(in.water_l / in.water_cap_l, 0, 1) : 0;
    o.burnt = in.burnt;
    double tb = boiling_c(in.steam_p);
    o.steam_c = tb;
    double q = in.heat_w * dt;
    double m = std::max(0.5, std::min(in.water_l, kWorkingWaterL));
    o.dry = o.level < kDryLevel;
    double metal = in.metal_c;
    if (in.burnt) q *= 0.1;                                           // a burnt boiler leaks: next to no steam
    if (o.dry) {                                                      // the uncovered plate takes what the water can't
        double share = clampd(1.5 * (1 - o.level / kDryLevel), 0, 1);
        metal += in.heat_w * share * dt / kMetalJPerK;
        q *= 1 - share;
    } else {
        metal += (in.water_c - metal) * std::min(1.0, dt / 4.0);    // water over the plate cools it
    }
    o.metal_c = metal;
    o.glowing = metal > kGlowC;
    if (metal > kBurntC) o.burnt = true;
    q -= kLossWPerK * std::max(0.0, in.water_c - kAmbientC) * dt;
    double wc = in.water_c, kg = 0;
    if (q > 0) {
        double need = std::max(0.0, (tb - wc) * m * kWaterJPerKgK);
        if (q <= need) wc += q / (m * kWaterJPerKgK);
        else { wc = std::max(wc, tb); kg = (q - need) / kLatentJPerKg; }
    } else {
        wc = std::max(kAmbientC, wc + q / (m * kWaterJPerKgK));
    }
    if (wc > tb) {                                                    // pressure fell: the hot water flashes
        kg += (wc - tb) * m * kWaterJPerKgK / kLatentJPerKg;
        wc = tb;
    }
    kg = std::min(kg, std::max(0.0, in.water_l) * 0.98);
    o.water_c = wc;
    o.water_used_l = kg;
    o.steam_l = kg * kSteamLitresPerKg;
    if (in.steam_cap_l > 0) {
        double p = in.steam_p + o.steam_l / in.steam_cap_l;
        if (p > kSafetyP) { o.vent_l = (p - (kSafetyP - 0.3)) * in.steam_cap_l; o.venting = true; }
    }
    return o;
}

// ------------------------------------------------------------------ steam engine
inline constexpr double kEngineW = 8000;            // at working pressure, rated speed, regulator open
inline constexpr double kRatedRps = 20, kMaxRps = 36;   // power falls to nothing at kMaxRps (no runaway)
inline constexpr double kStallShare = 0.4;          // share of rated power at standstill: it starts by itself
inline constexpr double kEngineEff = 0.2;           // of the steam's heat, at working pressure
inline constexpr double kSteamJPerLitre = (kLatentJPerKg + kWaterJPerKgK * 80) / kSteamLitresPerKg;
inline constexpr double kMaxSpinUp = 2.0;           // rev/s the torque may add to the shaft in one tick (safety net)
inline double speed_factor(double rps) {
    double r = std::fabs(rps);
    if (r <= kRatedRps) return kStallShare + (1 - kStallShare) * r / kRatedRps;
    return std::max(0.0, 1 - (r - kRatedRps) / (kMaxRps - kRatedRps));
}
// Governor: shuts the steam off between 0.9 and 1.1 times the set speed (0 = no governor).
inline double governor_cut(double rps, double governor) {
    if (!(governor > 0)) return 1;
    return clampd((1.1 * governor - std::fabs(rps)) / (0.2 * governor), 0, 1);
}
inline double pressure_factor(double p_in, double p_out) {
    double out = std::max(1.0, p_out);
    if (!(p_in > out * 1.05)) return 0;
    return clampd(std::log(p_in / out) / std::log(kDesignP), 0, 1.25);
}
struct EngineIn { double p_in = 1, p_out = 1, rps = 0, throttle = 0.5, governor = 0, steam_avail_l = 1e9, dt = 1.0 / 60; };
struct EngineOut { double power_w = 0, steam_l = 0, joules = 0, speed = 0, pressure = 0, cut = 1; };
inline EngineOut engine_step(const EngineIn& in) {
    EngineOut o;
    double dt = std::max(0.0, in.dt);
    o.speed = speed_factor(in.rps);
    o.pressure = pressure_factor(in.p_in, in.p_out);
    o.cut = governor_cut(in.rps, in.governor);
    double p = kEngineW * clampd(in.throttle, 0, 1) * o.cut * o.pressure * o.speed;
    double eff = kEngineEff * (0.5 + 0.5 * std::min(o.pressure, 1.2));
    double steam = eff > 0 ? p * dt / (kSteamJPerLitre * eff) : 0;
    double avail = std::max(0.0, in.steam_avail_l);
    if (steam > avail) { p *= steam > 0 ? avail / steam : 0; steam = avail; }
    o.power_w = p;
    o.steam_l = steam;
    o.joules = p * dt;
    return o;
}
// The torque the mod hands apply_torque: the engine's joules times the game's newtons per joule (as the stock engine
// and impeller do), capped so one tick adds at most kMaxSpinUp rev/s to a shaft of rotational mass `mass`.
inline double shaft_torque(double joules, double newtons_per_joule, double mass) {
    double t = joules * newtons_per_joule;
    if (mass > 0 && std::isfinite(mass)) t = std::min(t, kMaxSpinUp * mass);
    return std::isfinite(t) ? std::max(0.0, t) : 0;
}

// ------------------------------------------------------------------ heat links
// A firebox heats a boiler on the same vehicle when the two boxes touch or nearly so (centres closer than the sum of
// their half sizes along the line between them, plus a few centimetres).
inline bool touching(const double a[3], const int ac[3], const double b[3], const int bc[3], double cell = L::cell_metres()) {
    double ha = 0.5 * std::max(ac[0], std::max(ac[1], ac[2])) * cell, hb = 0.5 * std::max(bc[0], std::max(bc[1], bc[2])) * cell;
    double dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz) <= ha + hb + 0.1;
}

// ------------------------------------------------------------------ the menu's settings (Act::Steam, a = setting)
enum class Setting : int { Damper = 1, Throttle = 2, Governor = 3, Repair = 4 };
// Applies a setting to the part's state. Returns false for a setting that part doesn't have, or a bad value.
inline bool apply_setting(L::SteamState& s, L::PartKind kind, int setting, int value) {
    switch (Setting(setting)) {
        case Setting::Damper: if (kind != L::PartKind::Firebox || value < 0 || value > 100) return false; s.damper = value / 100.0; return true;
        case Setting::Throttle: if (kind != L::PartKind::SteamEngine || value < 0 || value > 100) return false; s.throttle = value / 100.0; return true;
        case Setting::Governor: if (kind != L::PartKind::SteamEngine || value < 0 || value > int(kMaxRps)) return false; s.governor = value; return true;
        case Setting::Repair: if (kind != L::PartKind::Boiler || !s.burnt) return false; s.burnt = 0; s.metal_c = s.water_c; return true;
    }
    return false;
}
inline bool is_steam(L::PartKind k) { return k == L::PartKind::Firebox || k == L::PartKind::Boiler || k == L::PartKind::SteamEngine; }

// ------------------------------------------------------------------ part definitions (stock classes, our geometry)
// Cells: x along the width, y up, z the depth, as the part's look (anyapocalypse_steam_mesh.h). The fronts face -z.
inline std::string cell3(int x, int y, int z) { return "[" + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(z) + "]"; }
inline std::string face(int x, int y, int z, int dir, bool port) {
    return ",\n        {\"pos\": " + cell3(x, y, z) + ", \"dir\": " + std::to_string(dir) + (port ? ", \"gender\": 2, \"type\": \"port\"}" : "}");
}
inline std::string common_tail(const L::PartDef& p, const std::string& mesh, const char* category, double density, int mate, const std::string& data) {
    return std::string(",\n") +
        "      \"mesh_static\": {\"mesh_path\": " + L::quoted(mesh) + "},\n" +
        "      \"meshes_dynamic\": [],\n" +
        "      \"category\": \"" + category + "\",\n" +
        "      \"density\": " + std::to_string(int(density)) + ".0,\n" +
        "      \"mateable_port_types\": " + std::to_string(mate) + ",\n" +
        "      \"data_descriptors\": [" + data + "],\n" +
        "      \"tech_tier\": " + L::tier_text(p.tier, p.spawn) + ",\n" +
        "      \"spawn_probability\": " + L::spawn_text(p.spawn) + ",\n" +
        "      \"loot_group\": \"mechanical\",\n" +
        "      \"constraint_orientations\": [[1, 0, 0, 0, 1, 0, 0, 0, 1]],\n" +
        "      \"force_emitter_element_rotor\": {\"blades\": []}\n" +
        "    }";
}
inline std::string head(const L::PartDef& p, const char* cls) {
    return std::string("    {\n      \"id\": ") + L::quoted(p.id) + ",\n      \"name\": " + L::quoted(p.name) + ",\n      \"description\": " + L::quoted(p.text) +
           ",\n      \"class\": \"" + cls + "\",\n      \"zones\": [{\"bounds_min\": [0, 0, 0], \"bounds_max\": " + cell3(p.cells[0] - 1, p.cells[1] - 1, p.cells[2] - 1) + "}],\n" +
           "      \"interaction_zones\": [],\n";
}
inline const char* kImpellerData = "{\"type\": \"type_f64_output\", \"name\": \"pressure\"}, {\"type\": \"type_f64_output\", \"name\": \"power\"}, {\"type\": \"type_f64_output\", \"name\": \"rps\"}";
// The Steam Engine also takes two inputs on its data plate (stock type_f64_input, as the electric motor's target_rps):
// a microcontroller writes "throttle" (the regulator, 0..1) and "governor" (governed speed in rev/s, 0 = off). Until
// one writes a value (or after it writes a negative one, or the menu is used) the menu's setting runs the engine.
inline constexpr const char* kEngineInThrottle = "throttle";
inline constexpr const char* kEngineInGovernor = "governor";
inline const std::string kEngineData = std::string(kImpellerData) + ", {\"type\": \"type_f64_input\", \"name\": \"" + kEngineInThrottle +
                                       "\"}, {\"type\": \"type_f64_input\", \"name\": \"" + kEngineInGovernor + "\"}";
// A data input's value, or the menu's when nothing has written one (inputs start at -1).
inline double data_or(double data, double menu, double lo, double hi) { return std::isfinite(data) && data >= 0 ? clampd(data, lo, hi) : menu; }
// Where each part's pipes join (cells), for the definitions and the looks.
struct Node { int x, y, z, dir; };
inline constexpr Node kFireboxAir{4, 1, 0, 4}, kFireboxFlue{4, 9, 4, 3}, kFireboxTorque{4, 0, 4, 2};   // the dead shaft: underneath, mid-footprint
// Every cell of the bottom face as a mounting face, but the one a downward torque face takes (`skip`, if any).
inline std::string bottom_mounts(const int c[3], const Node* skip = nullptr) {
    std::string s;
    for (int x = 0; x < c[0]; ++x)
        for (int z = 0; z < c[2]; ++z)
            if (!skip || skip->dir != 2 || skip->y != 0 || skip->x != x || skip->z != z) s += face(x, 0, z, 2, false);
    return s;
}
inline constexpr Node kEngineSteam{5, 11, 6, 3}, kEngineExhaust{5, 5, 0, 4}, kEngineShaft{19, 6, 11, 5};

// Every input and output of a steam part (logic.h APOC_PORTS): the gas nodes the pipes join, the port faces, the
// shaft. Firebox: air in low on the front (the ash-door damper), flue out of the collar on top, a data plate on the
// back (fire %, heat), and the class's shaft stub underneath, in the middle of the base (gas_pump_centrifugal needs
// its "torque" face; the impeller tick is skipped, so nothing drives it, and under the base nothing reaches it).
// Boiler: steam out of the dome flange on top, feed water in at
// the check valve low on the far end or the blow-down end, the gauge plate high on the far end (data). Engine:
// steam in on top of the steam chest, exhaust out of the near side, the crankshaft coupling on the back, a data
// plate on the cylinder's back cover.
inline std::vector<L::Face> steam_faces(const L::PartDef& p) {
    using L::Port;
    auto node = [](Node n, const char* what) { return L::Face{Port::Gas, what, n.x, n.y, n.z, n.dir, 1, 1, true, true}; };
    if (p.kind == L::PartKind::Firebox)
        return {node(kFireboxAir, "air in: the intake under the ash-door damper"), node(kFireboxFlue, "flue gas out: the collar on top"),
                {Port::Torque, "the class's shaft stub under the base (not driven; nothing reaches it there)", kFireboxTorque.x, kFireboxTorque.y, kFireboxTorque.z, kFireboxTorque.dir, 1, 1, false, true},
                {Port::Data, "the data plate on the back (pressure = fire %, power = heat)", 3, 4, p.cells[2] - 1, 5, 2, 2}};
    if (p.kind == L::PartKind::Boiler)
        return {{Port::Gas, "steam out: the outlet flange on the dome", 11, p.cells[1] - 1, 5, 3, 2, 2, false, true},
                {Port::Liquid, "feed water in: the check valve low on the far end", p.cells[0] - 1, 4, 5, 1, 2, 2, false, true},
                {Port::Liquid, "feed water in: the blow-down branch low on the gauge end", 0, 4, 5, 0, 2, 2, false, true},
                {Port::Data, "the gauge branch high on the far end (capacities, volumes, temperatures)", p.cells[0] - 1, 8, 5, 1, 2, 2, false, true}};
    if (p.kind == L::PartKind::SteamEngine)
        return {node(kEngineSteam, "steam in: the flange on top of the steam chest"), node(kEngineExhaust, "exhaust out: the flange on the near side"),
                {Port::Torque, "the crankshaft coupling on the back (power out)", kEngineShaft.x, kEngineShaft.y, kEngineShaft.z, kEngineShaft.dir, 1, 1, false, true},
                {Port::Data, "the data plate on the cylinder's back cover (out: pressure, power, rps; in: throttle, governor)", 0, 6, 5, 0, 2, 2}};
    return {};
}
inline std::string faces_json(const std::vector<L::Face>& faces, bool nodes) {
    std::string s;
    for (const auto& f : faces) if (f.node == nodes) s += (s.empty() ? "" : ",\n        ") + L::face_json(f);
    return s;
}
inline std::string firebox_entry(const L::PartDef& p, const std::string& mesh) {
    auto faces = steam_faces(p);
    std::string s = faces_json(faces, false) + bottom_mounts(p.cells, &kFireboxTorque);
    return head(p, "gas_pump_centrifugal") +
        "      \"surfaces\": [\n        " + s + "\n      ],\n" +
        "      \"logic_nodes\": [\n        " + faces_json(faces, true) + "\n      ],\n" +
        "      \"tags\": \"torque\",\n      \"tags_generated\": \"torque,port,\",\n" +
        "      \"inspection_geometry\": [{\"p0\": [2.0, 2.0, 2.0], \"p1\": [6.0, 7.0, 6.0]}]" +
        common_tail(p, mesh, "engine", 600, L::mate_bits(faces), kImpellerData);
}
inline std::string boiler_entry(const L::PartDef& p, const std::string& mesh) {
    auto faces = steam_faces(p);
    std::string s = faces_json(faces, false) + bottom_mounts(p.cells);
    // Layer 0: the steam space under the top of the drum; layer 1: the water.
    return head(p, "heat_exchanger_gas_liquid") +
        "      \"surfaces\": [\n        " + s + "\n      ],\n" +
        "      \"logic_nodes\": [],\n      \"tags_generated\": \"port,\",\n" +
        "      \"inspection_geometry\": [{\"p0\": [4.0, 10.0, 4.0], \"p1\": [19.0, 11.0, 7.0]}, {\"layer\": 1, \"p0\": [5.0, 4.0, 4.0], \"p1\": [18.0, 7.0, 7.0]}]" +
        common_tail(p, mesh, "engine", 350, L::mate_bits(faces),
                    "{\"type\": \"type_f64_output\", \"name\": \"gas_capacity\"}, {\"type\": \"type_f64_output\", \"name\": \"liquid_capacity\"}, "
                    "{\"type\": \"type_f64_output\", \"name\": \"total_gas_volume\"}, {\"type\": \"type_f64_output\", \"name\": \"total_liquid_volume\"}, "
                    "{\"type\": \"type_f64_output\", \"name\": \"gas_temperature\"}, {\"type\": \"type_f64_output\", \"name\": \"liquid_temperature\"}");
}
inline std::string engine_entry(const L::PartDef& p, const std::string& mesh) {
    auto faces = steam_faces(p);
    std::string s = faces_json(faces, false) + bottom_mounts(p.cells);
    return head(p, "gas_pump_centrifugal") +
        "      \"surfaces\": [\n        " + s + "\n      ],\n" +
        "      \"logic_nodes\": [\n        " + faces_json(faces, true) + "\n      ],\n" +
        "      \"tags\": \"torque\",\n      \"tags_generated\": \"torque,port,\",\n" +
        "      \"inspection_geometry\": [{\"p0\": [2.0, 6.0, 4.0], \"p1\": [8.0, 9.0, 7.0]}]" +
        common_tail(p, mesh, "engine", 400, L::mate_bits(faces), kEngineData);
}
inline std::string steam_entry(const L::PartDef& p, const std::string& mesh) {
    if (p.kind == L::PartKind::Firebox) return firebox_entry(p, mesh);
    if (p.kind == L::PartKind::Boiler) return boiler_entry(p, mesh);
    if (p.kind == L::PartKind::SteamEngine) return engine_entry(p, mesh);
    return {};
}
}  // namespace anyapocalypse::steam
