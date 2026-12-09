#pragma once
// AnyApocalypse vehicle mining and hauling (Nate 2026-12-09: hand tools AND vehicle drills, outcrops AND quarries;
// materials have weight and bulk, need hauling and dedicated storage). Pure maths and definitions, so the tests run
// it; the game side is anyapocalypse_drill.inc (APOC_DRILL, APOC_WEIGHT in the log).
//
//   Drill Head   class liquid_pump (the Well's route: its torque node is made for the stock torque face, the shaft's
//                speed comes from get_rps, the work goes back with apply_torque). No liquid ports: the stock pump tick
//                moves nothing. While the shaft turns and the bit touches rock (the ground or a rock prop under its
//                tip), it cuts kUnitsPerRev a turn, more in a deposit (logic::deposit_at: outcrops and quarries), and
//                the cut's work brakes the shaft (kJoulesPerUnit a unit), so a weak engine slows: the rate goes with
//                rps x torque, the shaft power. What it cuts goes into a storage part (stock class inventory: Ore Bin,
//                tool boxes, vehicle containers) on the same vehicle, else it drops under the drill. It wears (worn
//                bits cut slower, a dead bit cuts nothing until repaired) and it is loud (zombies come).
//   Ore Bin      class inventory (the stock Tool Box / Vehicle Container route): an 8 x 24 storage grid, the drill's
//                hopper on a vehicle and the stockpile at a base. Its "input" is the drills on its own vehicle (no
//                stock port carries items), so it has no port faces.
//   Weight       the game has no item weight (inventory_definitions has grid sizes only; atlas: "no weight field
//                exists", player walk and run speeds are inline constants). The mod sums what a player carries
//                (materials by their kg, stock items by class) and slows the local player beyond kComfortKg by
//                scaling the movement input handed to the character physics (physics.actor_character.tick's
//                tick_data.m_movement_input), with a HUD line. Vehicle storage is never counted: haul by truck.
#include "anyapocalypse_logic.h"
#include "anyapocalypse_water.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace anyapocalypse::drill {
namespace L = logic;
namespace W = water;

inline double finite_or(double v, double d) { return std::isfinite(v) ? v : d; }

// ------------------------------------------------------------------ cutting
inline constexpr double kMinRps = 1.0;            // slower and the bit only rubs
inline constexpr double kMaxRps = 15.0;           // faster spins no more rock off (the bit skates and heats)
inline constexpr double kUnitsPerRev = 0.012;     // material units a turn on plain rock: ~7 a minute at 10 rev/s
inline constexpr double kJoulesPerUnit = 30000;   // the cut's work: 0.1 unit/s = 3 kW at the shaft
inline constexpr double kIdleJoulesPerRev = 40;   // bearing and gear drag while it spins free
inline constexpr double kContactReach = 0.45;     // metres under the bit's tip that still count as touching
inline constexpr double kWearScale = 2.0;         // wear clock speed while cutting (a Pump's base rate times this)
inline constexpr double kNoiseEvery = 20;         // seconds between noise rolls while cutting
inline constexpr double kNoiseChance = 0.12;      // a walker or two comes now and then

// How much richer than bare rock the spot under the bit cuts: outcrops a bit, quarries (richness 3) nearly double.
inline double richness_factor(const L::Deposit& d) { return d.ore == L::Ore::None ? 0.8 : 1.0 + 0.3 * std::max(0.0, std::min(3.0, d.richness)); }

struct Cut { double units = 0, joules = 0, ups = 0; };   // this tick's units, the work they take, the rate (units/s)
// One tick: shaft speed, whether the bit touches rock, the spot's richness factor and the bit's power (wear, 0..1).
inline Cut cut_step(double rps, double dt, bool contact, double factor, double power) {
    Cut c;
    double r = std::fabs(finite_or(rps, 0));
    if (!(dt > 0) || dt > 1) return c;
    c.joules = kIdleJoulesPerRev * r * dt;
    if (r < kMinRps || !contact) return c;
    double eff = std::min(r, kMaxRps) - kMinRps * 0.5;
    c.ups = kUnitsPerRev * eff * std::max(0.0, finite_or(factor, 0)) * std::max(0.0, std::min(1.0, finite_or(power, 0)));
    c.units = c.ups * dt;
    c.joules += c.units * kJoulesPerUnit;
    return c;
}
// The load the cut puts on the shaft, 0..1 (wear's load input): the rate over the rate at full speed on a quarry.
inline double cut_load(double ups) { return std::max(0.0, std::min(1.0, ups / (kUnitsPerRev * (kMaxRps - kMinRps * 0.5) * 1.9))); }
// The braking torque for the cut's work (the well's rule: newtons per joule, never more than 80% of the spin a tick).
inline double brake_torque(double joules, double newtons_per_joule, double mass, double rps) { return W::brake_torque(joules, newtons_per_joule, mass, rps); }

// What one cut unit is: in a deposit mostly its ore (oil seeps less), the rest broken stone; bare rock gives stone
// with some sand. `roll` is a fresh random number.
inline std::string pick_yield(const L::Deposit& d, uint64_t roll) {
    double u = L::unit(L::mix(roll ^ 0x0d711ull));
    if (d.ore != L::Ore::None) {
        double ore = std::min(0.9, 0.3 + 0.25 * std::max(0.0, d.richness));
        if (d.ore == L::Ore::Oil) ore *= 0.5;
        if (u < ore) return L::ore_item(d.ore);
        return "apoc_stone";
    }
    return u < 0.15 ? "apoc_sand" : "apoc_stone";
}
// Which rock the bit's ray hit: the ground (terrain) or a prop; characters and vehicles (its own truck) don't count.
inline bool rock_group(uint32_t group, uint32_t terrain_bit, uint32_t prop_bit) { return (group & terrain_bit) || (group & prop_bit); }

// ------------------------------------------------------------------ the parts (cells: x width, y up, z depth)
// Drill Head: the gear head on top (mounted under a frame or a truck bed by its top face), the bit hanging down the
// middle to the tip at the bottom centre. Shaft in on the gear head's right side (the stock torque face), the data
// plate (rps, power) on its left side.
inline constexpr int kDrillCells[3] = {12, 24, 12};
inline constexpr W::Cell kDrillTorque{11, 20, 6, 1}, kDrillData{0, 20, 6, 0};
inline constexpr double kDrillHeadFrom = 16.0 / 24.0;   // the gear head is the top third of the box (the looks)
// The tip in the part's own frame (metres from cell 0's centre, the game's component origin).
inline void drill_tip(double out[3]) {
    const double c = L::cell_metres();
    out[0] = (kDrillCells[0] - 1) * 0.5 * c; out[1] = -0.5 * c; out[2] = (kDrillCells[2] - 1) * 0.5 * c;
}
inline bool is_drill(L::PartKind k) { return k == L::PartKind::Drill; }
inline bool is_bin(L::PartKind k) { return k == L::PartKind::Bin; }
inline bool is_ours(L::PartKind k) { return is_drill(k) || is_bin(k); }
inline std::vector<L::Face> drill_faces(const L::PartDef& p) {
    using L::Port;
    if (!is_drill(p.kind)) return {};
    return {{Port::Torque, "the drive shaft on the right of the gear head (torque in)", kDrillTorque.x, kDrillTorque.y, kDrillTorque.z, kDrillTorque.dir, 1, 1, false, true},
            {Port::Data, "the data plate on the left of the gear head (rps, power)", kDrillData.x, kDrillData.y, kDrillData.z, kDrillData.dir, 1, 1}};
}
inline constexpr int kBinGrid[2] = {8, 24};

inline std::string drill_entry(const L::PartDef& p, const std::string& mesh) {
    auto faces = drill_faces(p);
    std::vector<std::string> s;
    for (const auto& f : faces) s.push_back(L::face_json(f));
    // Mounted by its top (dir 3) and its back (dir 5) over the gear head, so it bolts under a bed or onto a frame.
    for (int x = 0; x < p.cells[0]; ++x) for (int z = 0; z < p.cells[2]; ++z) s.push_back(W::face(x, p.cells[1] - 1, z, 3, false));
    for (int x = 0; x < p.cells[0]; ++x) for (int y = int(p.cells[1] * kDrillHeadFrom); y < p.cells[1]; ++y) s.push_back(W::face(x, y, p.cells[2] - 1, 5, false));
    return W::head(p, "liquid_pump") +
        "      \"surfaces\": [\n        " + W::join(s) + "\n      ],\n" +
        "      \"logic_nodes\": [],\n      \"tags\": \"torque,port\",\n      \"tags_generated\": \"torque,port,\",\n" +
        "      \"inspection_geometry\": [{\"p0\": [4.0, 17.0, 4.0], \"p1\": [8.0, 22.0, 8.0]}, {\"layer\": 1, \"p0\": [5.0, 18.0, 5.0], \"p1\": [7.0, 20.0, 7.0]}]" +
        W::tail(p, mesh, 1400, L::mate_bits(faces),
                "{\"type\": \"type_bool_output\", \"name\": \"is_reverse\"}, {\"type\": \"type_f64_output\", \"name\": \"pressure\"}, "
                "{\"type\": \"type_f64_output\", \"name\": \"power\"}, {\"type\": \"type_f64_output\", \"name\": \"rps\"}");
}
inline std::string bin_entry(const L::PartDef& p, const std::string& mesh) {
    const double c = L::cell_metres();
    char zone[160];
    std::snprintf(zone, sizeof zone, "{\"bounds_min\": [%.3f, %.3f, %.3f], \"bounds_max\": [%.3f, %.3f, %.3f]}", -0.5 * c, -0.5 * c, -0.5 * c,
                  (p.cells[0] - 0.5) * c, (p.cells[1] - 0.5) * c, (p.cells[2] - 0.5) * c);
    std::vector<std::string> s = W::bottom(p.cells);
    for (int x = 0; x < p.cells[0]; ++x) for (int y = 0; y < p.cells[1]; ++y) s.push_back(W::face(x, y, p.cells[2] - 1, 5, false));   // the back: against a cab or a wall
    return std::string("    {\n      \"id\": ") + L::quoted(p.id) + ",\n      \"name\": " + L::quoted(p.name) + ",\n      \"description\": " + L::quoted(p.text) +
           ",\n      \"class\": \"inventory\",\n      \"zones\": [{\"bounds_min\": [0, 0, 0], \"bounds_max\": " + W::cell3(p.cells[0] - 1, p.cells[1] - 1, p.cells[2] - 1) + "}],\n" +
           "      \"interaction_zones\": [" + zone + "],\n" +
           "      \"surfaces\": [\n        " + W::join(s) + "\n      ],\n" +
           "      \"logic_nodes\": [],\n      \"tags_generated\": \"interactable,\",\n      \"inspection_geometry\": [],\n" +
           "      \"mesh_static\": {\"mesh_path\": " + L::quoted(mesh) + "},\n      \"meshes_dynamic\": [],\n      \"category\": \"storage\",\n" +
           "      \"density\": 500.0,\n      \"mateable_port_types\": 0,\n      \"data_descriptors\": [],\n" +
           "      \"tech_tier\": " + L::tier_text(p.tier, p.spawn) + ",\n      \"spawn_probability\": " + L::spawn_text(p.spawn) + ",\n" +
           "      \"loot_group\": \"mechanical\",\n      \"inventory_loot_mask\": \"industrial\",\n" +
           "      \"constraint_orientations\": [[1, 0, 0, 0, 1, 0, 0, 0, 1]],\n      \"force_emitter_element_rotor\": {\"blades\": []},\n" +
           "      \"inventory_ui_grid_size\": [" + std::to_string(kBinGrid[0]) + ", " + std::to_string(kBinGrid[1]) + "]\n    }";
}
inline std::string part_entry(const L::PartDef& p, const std::string& mesh) {
    if (is_drill(p.kind)) return drill_entry(p, mesh);
    if (is_bin(p.kind)) return bin_entry(p, mesh);
    return {};
}
}  // namespace anyapocalypse::drill

namespace anyapocalypse::haul {
namespace L = logic;
// ------------------------------------------------------------------ APOC_WEIGHT: what a player carries
inline constexpr double kComfortKg = 30;   // Nate: 30 kg is fine
inline constexpr double kMaxKg = 60;       // 60 kg is the most you carry at a plod
inline constexpr double kAtMax = 0.55;     // speed at kMaxKg
inline constexpr double kFloor = 0.3;      // speed when badly overloaded (kMaxKg + 30 and more)
// Movement speed factor for a carried mass.
inline double speed_factor(double kg) {
    if (!std::isfinite(kg) || kg <= kComfortKg) return 1;
    if (kg <= kMaxKg) return 1 - (1 - kAtMax) * (kg - kComfortKg) / (kMaxKg - kComfortKg);
    return std::max(kFloor, kAtMax - (kAtMax - kFloor) * (kg - kMaxKg) / 30.0);
}
inline bool contains(const std::string& s, const char* w) { return s.find(w) != std::string::npos; }
// Mass of one carried stack: ours from the materials table, stock items by class (estimates; the game has none).
// `count` is the stack count (rounds for ammo boxes), `litres` the water in a liquid container (or -1).
inline double item_kg(const std::string& id, const std::string& cls, int count, bool part, double litres = -1) {
    int n = std::max(1, count);
    if (const L::Material* m = L::material(id)) return m->kg * n;
    if (part) return 4.0 * n;                                 // a vehicle part carried as an item
    for (const auto& t : L::kTools) if (id == t.id) return t.tool == L::Tool::Chainsaw ? 6 : t.tool == L::Tool::Sledge ? 5 : t.tool == L::Tool::Pickaxe ? 3 : 1.5;
    for (const auto& g : L::kGuns) if (id == g.id) return 3;
    double wet = litres > 0 && std::isfinite(litres) ? litres : 0;
    if (cls == "ammo_box") return 0.012 * n;
    if (cls.rfind("gun_magazine", 0) == 0) return 0.3;
    if (cls.rfind("gun_sight", 0) == 0 || cls == "laser_sight" || cls == "tactical_torch" || cls == "machine_pistol_torch") return 0.4;
    if (cls.rfind("gun_", 0) == 0) {
        switch (L::gun_family(cls)) {
            case L::GunFamily::Pistol: return 1.0;
            case L::GunFamily::Smg: return 3.0;
            case L::GunFamily::Shotgun: return 3.5;
            case L::GunFamily::Rifle: return 4.0;
            case L::GunFamily::Sniper: return 6.5;
            case L::GunFamily::MachineGun: return 11.0;
        }
    }
    if (contains(cls, "melee_axe")) return 1.8;
    if (cls.rfind("melee", 0) == 0) return contains(cls, "knife") ? 0.3 : 0.8;
    if (cls == "jerry_can") return 1.5 + wet;
    if (cls == "water_container" || cls == "liquid_container" || cls == "oil_container") return 0.4 + wet;
    if (cls == "canteen") return 0.9;
    if (cls == "backpack") return 1.2;
    if (cls == "clothing") return 0.6;
    if (cls.rfind("food", 0) == 0 || cls.rfind("drink", 0) == 0) return 0.5;
    if (cls == "radio_large" || cls.rfind("missile", 0) == 0) return 8;
    if (cls == "rotor_blade" || cls == "wheel") return 12;
    if (cls.rfind("grenade", 0) == 0) return 0.5;
    if (cls.rfind("vehicle_editor", 0) == 0) return 0.1 * n;
    return 0.3;
}
// The HUD line, or "" while it doesn't matter (under 2/3 of the comfortable load).
inline std::string hud_text(double kg) {
    if (!std::isfinite(kg) || kg < kComfortKg * 2 / 3) return {};
    char b[160];
    double f = speed_factor(kg);
    if (f >= 0.999) std::snprintf(b, sizeof b, "Load %.0f kg (fine up to %.0f kg)", kg, kComfortKg);
    else std::snprintf(b, sizeof b, "Load %.0f kg: slowed %.0f%%%s", kg, (1 - f) * 100, kg > kMaxKg ? " - overloaded, haul it by vehicle" : "");
    return b;
}
}  // namespace anyapocalypse::haul
