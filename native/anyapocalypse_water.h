#pragma once
// AnyApocalypse water (Nate 2026-12-09: "how tf do we get water??"). The steam boiler, planters and the stove need
// water; the stock game only has loot Water Containers and a Liquid Vent under the waterline with a Liquid Pump
// (seawater). Two parts make fresh water on land, each a clone of a stock class whose liquid content the game
// simulates and whose bolted Liquid Ports join that content, so the game's own pipes carry it to tanks and boilers:
//
//   Rain Catcher  class heat_exchanger_gas_liquid (the Boiler's route): its liquid content (inspection layer 1) is
//                 the cistern. While it rains where it stands, the host adds rain into it: rain_factor (the game's
//                 own weather_data.rain_factor at its position, 0..1) times kRainMmPerHour over kCatchM2, per
//                 in-game hour, up to kCatcherCapL. Its gas content (layer 0) is only the air over the water.
//   Well          class liquid_pump (the stock Liquid Pump): a hand pump on a stone well, land only. Its torque face
//                 takes a shaft (steam engine, any stock engine, belt): kLitresPerRev a turn, the lift's work taken
//                 back off the shaft as a braking torque. Look + E: Pump (a few litres a press) or Pump steadily
//                 (slow, while you stay by it). The water goes into its liquid content 0, the content of the first
//                 Liquid Port bolted on; a second port makes it a stock pump stage too (the stock tick moves 0 -> 1).
//   Town water    water_tank_a and watercooler_a (town furniture) are refill points with a finite supply that
//                 refills slowly (the roof tank) or not at all (the cooler bottle).
// Stock Water Containers (and any liquid_container item) and Canteens fill from any of these at the E menu.
// The host runs it (anyapocalypse_water.inc); the maths here is pure so the tests can run it.
#include "anyapocalypse_logic.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace anyapocalypse::water {
namespace L = logic;

inline double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
inline double finite_or(double v, double d) { return std::isfinite(v) ? v : d; }

// ------------------------------------------------------------------ rain
inline constexpr double kRainMmPerHour = 6.0;       // steady rain at the game's full rain factor (1 mm over 1 m2 = 1 L)
inline constexpr double kCatchM2 = 1.0;             // the funnel lid / gutter frame's catch area
inline constexpr double kCatcherCapL = 200.0;       // a 55-gallon drum / small tank
inline constexpr double kRainingAt = 0.05;          // rain factor above which it counts as raining (menus, planters)
inline bool raining(double rain_factor) { return std::isfinite(rain_factor) && rain_factor >= kRainingAt; }
// Litres an in-game hour of rain at this rain factor puts in a catcher.
inline double rain_lph(double rain_factor, double area = kCatchM2) {
    if (!raining(rain_factor)) return 0;
    return clampd(rain_factor, 0, 1) * kRainMmPerHour * std::max(0.0, area);
}
// Litres to add to a catcher holding `level` of `cap` (the content's own capacity, our cap over it) for `hours`.
inline double rain_step(double level, double cap, double rain_factor, double hours) {
    double room = std::min(finite_or(cap, 0), kCatcherCapL) - std::max(0.0, finite_or(level, 0));
    if (!(room > 0) || !(hours > 0)) return 0;
    return std::min(room, rain_lph(rain_factor) * std::min(hours, 2.0));   // a long gap is not a flood
}

// ------------------------------------------------------------------ the well's pump
inline constexpr double kWellCapL = 40.0;           // the water standing in the pump head and riser (its content)
inline constexpr double kPressL = 2.0;              // one press of the handle
inline constexpr double kPressCooldownS = 0.6;      // presses closer than this don't count
inline constexpr double kSteadyLps = 0.12;          // "Pump steadily": about 7 L a minute
inline constexpr double kSteadyRange = 3.0;         // metres: walk further away and steady pumping stops
inline constexpr double kLitresPerRev = 0.25;       // shaft drive: piston displacement a turn
inline constexpr double kMinRps = 0.3;              // slower and the valves leak back: nothing lifts
inline constexpr double kMaxShaftLps = 3.0;         // the pipes and valves pass no more (12 rev/s)
inline constexpr double kLiftM = 8.0, kGravity = 9.81, kPumpEff = 0.5;
inline constexpr double kJoulesPerLitre = kGravity * kLiftM / kPumpEff;   // about 157 J a litre at the shaft
inline double room_in(double level, double cap) { return std::max(0.0, std::min(finite_or(cap, 0), kWellCapL) - std::max(0.0, finite_or(level, 0))); }
inline double press(double level, double cap) { return std::min(kPressL, room_in(level, cap)); }
inline double steady_step(double level, double cap, double dt) { return std::min(kSteadyLps * std::max(0.0, dt), room_in(level, cap)); }
// The shaft drive: litres this tick and the work they take (J), from the shaft speed.
struct ShaftOut { double litres = 0, joules = 0, lps = 0; };
inline ShaftOut shaft_step(double rps, double dt, double level, double cap) {
    ShaftOut o;
    double r = std::fabs(finite_or(rps, 0));
    if (r < kMinRps || !(dt > 0)) return o;
    o.lps = std::min(kMaxShaftLps, (r - kMinRps * 0.5) * kLitresPerRev);
    o.litres = std::min(o.lps * dt, room_in(level, cap));
    o.joules = o.litres * kJoulesPerLitre;
    return o;
}
// The braking torque handed to apply_torque: against the spin, the work times the game's newtons per joule, capped
// so one tick takes off at most 80% of the shaft's speed (it slows a weak drive, never turns it backwards).
inline double brake_torque(double joules, double newtons_per_joule, double mass, double rps) {
    double t = std::max(0.0, finite_or(joules * newtons_per_joule, 0));
    if (mass > 0 && std::isfinite(mass)) t = std::min(t, 0.8 * std::fabs(finite_or(rps, 0)) * mass);
    return rps > 0 ? -t : rps < 0 ? t : 0;
}
// Land only: the tile under it is land (logic::land()) and it stands above the sea.
inline bool well_site_ok(bool on_land, double y) { return on_land && std::isfinite(y) && y > 0.5; }

// ------------------------------------------------------------------ town water points
struct Supply { double start_l, refill_l_per_day; };
inline Supply town_supply(const std::string& id) {
    if (id == "water_tank_a") return {400, 60};    // a roof tank: big, and the rain tops it up a little a day
    if (id == "watercooler_a") return {19, 0};     // one bottle, never refilled
    return {0, 0};
}
inline double supply_refill(double left, const Supply& s, double days) {
    if (left < 0) left = s.start_l;                // untouched: full
    if (days > 0) left += s.refill_l_per_day * days;
    return clampd(left, 0, s.start_l);
}

// ------------------------------------------------------------------ filling carried things
inline constexpr int kCanteenUses = 3;              // the stock canteen's default uses
inline constexpr double kLitresPerCanteenUse = 0.5;
inline bool is_liquid_container(const std::string& cls) { return cls == "water_container" || cls == "liquid_container"; }
// Litres a fill puts into a liquid container holding `have` of `cap`, from a source with `avail`.
inline double fill_litres(double have, double cap, double avail) {
    double want = finite_or(cap, 0) - std::max(0.0, finite_or(have, 0));
    return std::max(0.0, std::min(want, std::max(0.0, finite_or(avail, 0))));
}
// A canteen with `uses` left: how many uses a fill adds (each takes kLitresPerCanteenUse from the source).
inline int canteen_fill(int uses, double avail) {
    int want = kCanteenUses - std::max(0, uses);
    int can = int(std::floor(std::max(0.0, finite_or(avail, 0)) / kLitresPerCanteenUse + 1e-9));
    return std::max(0, std::min(want, can));
}

// ------------------------------------------------------------------ the menu's buttons (Act::WaterSource, a = what)
enum class Do : int { Press = 1, Steady = 2, Fill = 3 };
inline bool is_water(L::PartKind k) { return k == L::PartKind::RainCatcher || k == L::PartKind::Well; }

// ------------------------------------------------------------------ part definitions (stock classes, our geometry)
// Cells: x along the width, y up, z the depth, as the looks (anyapocalypse_water_mesh.h). The fronts face -z.
inline std::string cell3(int x, int y, int z) { return "[" + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(z) + "]"; }
inline std::string face(int x, int y, int z, int dir, bool port) {
    return "{\"pos\": " + cell3(x, y, z) + ", \"dir\": " + std::to_string(dir) + (port ? ", \"gender\": 2, \"type\": \"port\"}" : "}");
}
struct Cell { int x, y, z, dir; };
// The catcher's tap (front, low) and the well's spout and torque face, where the looks put them.
inline constexpr Cell kCatcherTap{4, 2, 0, 4};
inline constexpr Cell kWellSpout{6, 9, 0, 4}, kWellTorque{11, 3, 6, 1};
inline std::string join(const std::vector<std::string>& v) { std::string s; for (const auto& x : v) s += (s.empty() ? "" : ",\n        ") + x; return s; }
inline std::string tail(const L::PartDef& p, const std::string& mesh, double density, int mate, const std::string& data) {
    return std::string(",\n") +
        "      \"mesh_static\": {\"mesh_path\": " + L::quoted(mesh) + "},\n" +
        "      \"meshes_dynamic\": [],\n" +
        "      \"category\": \"liquid\",\n" +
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
inline std::vector<std::string> bottom(const int c[3]) {
    std::vector<std::string> v;
    for (int x = 0; x < c[0]; ++x) for (int z = 0; z < c[2]; ++z) v.push_back(face(x, 0, z, 2, false));
    return v;
}
// Every input and output of a water part (logic.h APOC_PORTS). Rain Catcher: water out at the brass tap low on the
// front (one Liquid Port, exactly on the tap), a level sender on the right of the tank (data). Well: water out at
// the spout (the first Liquid Port: the pump's content), the delivery branch low on the back (a second Liquid
// Port makes it a stock pump stage), the drive shaft on the gear case (torque in) and its data plate above it.
inline std::vector<L::Face> water_faces(const L::PartDef& p) {
    using L::Port;
    if (p.kind == L::PartKind::RainCatcher)
        return {{Port::Liquid, "water out: the brass tap low on the front", kCatcherTap.x, kCatcherTap.y, kCatcherTap.z, kCatcherTap.dir, 1, 1, false, true},
                {Port::Data, "the level sender on the right of the tank (volumes, temperatures)", p.cells[0] - 1, 3, 4, 1, 1, 1}};
    if (p.kind == L::PartKind::Well)
        return {{Port::Liquid, "water out: the pump spout", kWellSpout.x, kWellSpout.y, kWellSpout.z, kWellSpout.dir, 1, 1, false, true},
                {Port::Liquid, "the delivery branch low on the back (a second pipe: the stock pump stage)", 5, 1, p.cells[2] - 1, 5, 2, 2},
                {Port::Torque, "the drive shaft on the gear case (torque in)", kWellTorque.x, kWellTorque.y, kWellTorque.z, kWellTorque.dir, 1, 1, false, true},
                {Port::Data, "the data plate on the gear case (pressure, power, rps)", p.cells[0] - 1, 4, 7, 1, 1, 1}};
    return {};
}
inline void add_faces(std::vector<std::string>& v, const std::vector<L::Face>& faces) { for (const auto& f : faces) if (!f.node) v.push_back(L::face_json(f)); }
inline std::string catcher_entry(const L::PartDef& p, const std::string& mesh) {
    auto faces = water_faces(p);
    std::vector<std::string> s;
    add_faces(s, faces);
    for (const auto& b : bottom(p.cells)) s.push_back(b);
    // Layer 0: the air under the lid; layer 1: the water (about 200 L of cells, the host caps it at kCatcherCapL).
    return head(p, "heat_exchanger_gas_liquid") +
        "      \"surfaces\": [\n        " + join(s) + "\n      ],\n" +
        "      \"logic_nodes\": [],\n      \"tags_generated\": \"port,\",\n" +
        "      \"inspection_geometry\": [{\"p0\": [3.0, 10.0, 3.0], \"p1\": [5.0, 11.0, 5.0]}, {\"layer\": 1, \"p0\": [1.0, 1.0, 1.0], \"p1\": [6.0, 9.0, 6.0]}]" +
        tail(p, mesh, 300, L::mate_bits(faces),
             "{\"type\": \"type_f64_output\", \"name\": \"gas_capacity\"}, {\"type\": \"type_f64_output\", \"name\": \"liquid_capacity\"}, "
             "{\"type\": \"type_f64_output\", \"name\": \"total_gas_volume\"}, {\"type\": \"type_f64_output\", \"name\": \"total_liquid_volume\"}, "
             "{\"type\": \"type_f64_output\", \"name\": \"gas_temperature\"}, {\"type\": \"type_f64_output\", \"name\": \"liquid_temperature\"}");
}
inline std::string well_entry(const L::PartDef& p, const std::string& mesh) {
    auto faces = water_faces(p);
    std::vector<std::string> s;
    add_faces(s, faces);
    for (const auto& b : bottom(p.cells)) s.push_back(b);
    // Content 0 (layer 0) is the pump head and riser the hand and the shaft fill; content 1 (layer 1) the second
    // stage the stock pump tick fills from it when two ports are fitted.
    return head(p, "liquid_pump") +
        "      \"surfaces\": [\n        " + join(s) + "\n      ],\n" +
        "      \"logic_nodes\": [],\n      \"tags\": \"torque,port\",\n      \"tags_generated\": \"torque,port,\",\n" +
        "      \"inspection_geometry\": [{\"p0\": [4.0, 2.0, 4.0], \"p1\": [7.0, 6.0, 7.0]}, {\"layer\": 1, \"p0\": [5.0, 8.0, 1.0], \"p1\": [6.0, 10.0, 2.0]}]" +
        tail(p, mesh, 900, L::mate_bits(faces),
             "{\"type\": \"type_bool_output\", \"name\": \"is_reverse\"}, {\"type\": \"type_f64_output\", \"name\": \"pressure\"}, "
             "{\"type\": \"type_f64_output\", \"name\": \"power\"}, {\"type\": \"type_f64_output\", \"name\": \"rps\"}");
}
inline std::string water_entry(const L::PartDef& p, const std::string& mesh) {
    if (p.kind == L::PartKind::RainCatcher) return catcher_entry(p, mesh);
    if (p.kind == L::PartKind::Well) return well_entry(p, mesh);
    return {};
}
}  // namespace anyapocalypse::water
