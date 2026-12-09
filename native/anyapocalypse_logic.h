#pragma once
// AnyApocalypse logic with no game calls: the materials, tools, benches and base pieces it adds, every recipe (its
// own table plus one made for each stock part and item), blueprints and mastery, quality and wear, gathering and
// salvage yields, the ore field, loot weights, farming, cooking and the body profile, and the saved world state.
// Unit-tested by tests/anyapocalypse_logic_test.cpp; tools/anyapocalypse_check.py checks the tables for balance.
//
// Everything here is plain data and maths so the host's server thread, the screen and the tests share one copy.
#include "anyapi_asset_json.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anyapocalypse::logic {

inline constexpr const char* kVersion = "0.1.5";

// ------------------------------------------------------------------ random numbers (deterministic, seeded)
inline uint64_t mix(uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}
inline uint64_t hash_str(const std::string& s, uint64_t h = 1469598103934665603ull) {
    for (unsigned char c : s) h = (h ^ c) * 1099511628211ull;
    return h;
}
inline double unit(uint64_t r) { return double(r >> 11) * (1.0 / 9007199254740992.0); }   // [0, 1)
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t next() { s = mix(s); return s; }
    double real() { return unit(next()); }
    int range(int lo, int hi) { return hi <= lo ? lo : lo + int(next() % uint64_t(hi - lo + 1)); }
};

// ------------------------------------------------------------------ materials
enum class MatKind { Raw, Processed, Bunker, Crop, Meal };
struct Material {
    const char* id; const char* name; const char* text; int stack; int tier; const char* loot_group; double spawn; MatKind kind;
};
// Stacks are small on purpose (Nate: materials are heavy and get hauled): a backpack holds a few stacks, a truck
// holds the haul. tier = the world loot level it drops at (findable in loot too); spawn 0 = never loot.
inline constexpr Material kMaterials[] = {
    {"apoc_log", "Log", "A cut log. Saw it into planks at a Sawmill, or burn it in a Forge or generator.", 10, 0, "construction", 0.15, MatKind::Raw},
    {"apoc_stone", "Stone", "Broken rock. Used for concrete, forges and walls.", 30, 0, "construction", 0.2, MatKind::Raw},
    {"apoc_iron_ore", "Iron Ore", "Smelt it into Steel at a Forge.", 30, 1, "construction", 0.08, MatKind::Raw},
    {"apoc_copper_ore", "Copper Ore", "Smelt it into Copper at a Forge.", 30, 1, "construction", 0.06, MatKind::Raw},
    {"apoc_coal", "Coal", "Burns hot. Fuel for the Forge and the Coal Generator, and makes gunpowder.", 30, 1, "construction", 0.1, MatKind::Raw},
    {"apoc_sand", "Sand", "Melts into Glass at a Forge. Goes into concrete.", 30, 0, "construction", 0.1, MatKind::Raw},
    {"apoc_crude_oil", "Crude Oil", "Refine it into Diesel, Lubricant and Plastic at a Refinery.", 20, 1, "mechanical", 0.05, MatKind::Raw},
    {"apoc_scrap_metal", "Scrap Metal", "Salvaged metal. Melt it into Steel, or use it as is for rough builds.", 40, 0, "mechanical", 0.3, MatKind::Raw},
    {"apoc_latex", "Latex", "Sap and old rubber. Makes Rubber at a Refinery.", 30, 0, "mechanical", 0.08, MatKind::Raw},
    {"apoc_cloth", "Cloth", "Rags and fibre. Bandages, clothing and bedding.", 40, 0, "clothing", 0.25, MatKind::Raw},
    {"apoc_planks", "Planks", "Sawn wood. Workbench builds and wooden base pieces.", 40, 0, "construction", 0.15, MatKind::Processed},
    {"apoc_charcoal", "Charcoal", "Clean fuel for the Forge and generators.", 30, 0, "construction", 0.05, MatKind::Processed},
    {"apoc_steel", "Steel", "Bars of steel. Frames, engines, tools and guns.", 30, 1, "mechanical", 0.08, MatKind::Processed},
    {"apoc_copper", "Copper", "Copper bar. Wiring, electronics and cartridge brass.", 30, 1, "electronics", 0.06, MatKind::Processed},
    {"apoc_aluminium", "Aluminium", "Light metal from salvage. Engines, aircraft and fine parts.", 30, 2, "mechanical", 0.05, MatKind::Processed},
    {"apoc_glass", "Glass", "Panes for windows, lights and gauges.", 30, 1, "construction", 0.05, MatKind::Processed},
    {"apoc_rubber", "Rubber", "Tyres, seals, belts and hoses.", 30, 1, "mechanical", 0.06, MatKind::Processed},
    {"apoc_plastic", "Plastic", "Panels, casings and seats.", 30, 1, "mechanical", 0.06, MatKind::Processed},
    {"apoc_wiring", "Wiring", "Copper wire in a loom. Anything electric.", 30, 1, "electronics", 0.06, MatKind::Processed},
    {"apoc_electronics", "Electronics", "Boards and chips. Sensors, radios, controllers.", 20, 2, "electronics", 0.04, MatKind::Processed},
    {"apoc_gunpowder", "Gunpowder", "Makes ammunition.", 40, 2, "ammo", 0.04, MatKind::Processed},
    {"apoc_lubricant", "Lubricant", "Oil for engines and gearboxes. Repairs need it.", 20, 1, "mechanical", 0.05, MatKind::Processed},
    // No Petrol item (Nate 2026-12-09: petrol is already in the game, in the stock gas cans).
    {"apoc_diesel", "Diesel", "Refined diesel, in a sealed can. Fill a jerry can at the Refinery.", 10, 2, "mechanical", 0.04, MatKind::Processed},
    {"apoc_biofuel", "Biofuel", "Brewed from crops or wood. Burns in the Diesel Generator.", 10, 1, "survival", 0.0, MatKind::Processed},
    {"apoc_concrete", "Concrete", "Mix for the toughest base pieces.", 20, 2, "construction", 0.03, MatKind::Processed},
    {"apoc_military_alloy", "Military Alloy", "Found only in bunkers. Top-tier frames, armour and the Fab Lab.", 10, 3, "weapons", 0.0, MatKind::Bunker},
    {"apoc_circuit_core", "Circuit Core", "Found only in bunkers. Top-tier electronics and the Fab Lab.", 10, 3, "electronics", 0.0, MatKind::Bunker},
    {"apoc_power_cell", "Power Cell", "Found only in bunkers. Powers Fab Lab builds and top-tier gear.", 10, 3, "electronics", 0.0, MatKind::Bunker},
    {"apoc_blueprint", "Blueprint", "Study it at any bench to learn a recipe your crew doesn't know yet.", 5, 1, "survival", 0.06, MatKind::Raw},
    {"apoc_potato", "Potato", "Eat it raw (a little), cook it, or plant it in a Planter Bed.", 20, 0, "food", 0.15, MatKind::Crop},
    {"apoc_corn", "Corn", "Eat it, cook it, plant it, or brew Biofuel.", 20, 0, "food", 0.1, MatKind::Crop},
    {"apoc_tomato", "Tomato", "Eat it, cook it or plant it.", 20, 0, "food", 0.1, MatKind::Crop},
    {"apoc_wheat", "Wheat", "Bake it into bread, or plant it.", 20, 0, "food", 0.1, MatKind::Crop},
    {"apoc_cooked_meat", "Cooked Meat", "Filling. Spoils after a few days unless kept cold.", 10, 0, "food", 0.0, MatKind::Meal},
    {"apoc_stew", "Vegetable Stew", "Very filling and warming.", 10, 0, "food", 0.0, MatKind::Meal},
    {"apoc_bread", "Bread", "Keeps well. Filling.", 10, 0, "food", 0.0, MatKind::Meal},
    {"apoc_clean_water", "Clean Water", "Boiled water. No sickness.", 10, 0, "food", 0.0, MatKind::Meal},
};
inline constexpr int kMaterialCount = int(sizeof(kMaterials) / sizeof(kMaterials[0]));
inline const Material* material(const std::string& id) {
    for (const auto& m : kMaterials) if (id == m.id) return &m;
    return nullptr;
}
// How full a meal makes you (fraction of the hunger bar, for the description and the eat hook).
inline double meal_fill(const std::string& id) {
    if (id == "apoc_stew") return 0.6;
    if (id == "apoc_cooked_meat") return 0.45;
    if (id == "apoc_bread") return 0.35;
    if (id == "apoc_clean_water") return 0.0;
    if (id == "apoc_potato" || id == "apoc_corn" || id == "apoc_tomato") return 0.1;
    return 0;
}

// ------------------------------------------------------------------ tools and weapons (items cloned from a stock class)
enum class Tool { None, Axe, Pickaxe, Sledge, Chainsaw, Wrench, Grinder, Torch, PryBar };
struct ToolDef {
    const char* id; const char* name; const char* text; const char* template_class; Tool tool; int tier; const char* loot_group; double spawn;
};
// The template class sets the look of the swing (melee_axe: the two-handed overhead chop, its own get_item_pose and
// get_hands_pose; melee_knife and melee_machete: the base one-handed melee pose) and the hit sounds. Damage, reach
// and swing speed are per item (kMelee below, applied by the client melee hooks in anyapocalypse_mod.cpp).
inline constexpr ToolDef kTools[] = {
    {"apoc_pickaxe", "Pickaxe", "Mines rock and ore. Hit stone and outcrops.", "melee_axe", Tool::Pickaxe, 1, "construction", 0.05},
    {"apoc_sledgehammer", "Sledgehammer", "Breaks rock fast, gives less ore. Also a brutal weapon.", "melee_axe", Tool::Sledge, 1, "construction", 0.05},
    {"apoc_chainsaw", "Chainsaw", "Fells trees fast. Loud.", "melee_machete", Tool::Chainsaw, 3, "construction", 0.02},
    {"apoc_wrench_set", "Wrench Set", "Salvage: slow and quiet, gets parts back whole (worn).", "melee_knife", Tool::Wrench, 1, "mechanical", 0.06},
    {"apoc_angle_grinder", "Angle Grinder", "Salvage: fast and loud, scrap only.", "melee_machete", Tool::Grinder, 2, "mechanical", 0.04},
    {"apoc_cutting_torch", "Cutting Torch", "Salvage: cuts heavy frames other tools can't. Medium noise.", "melee_knife", Tool::Torch, 3, "mechanical", 0.02},
    {"apoc_pry_bar", "Pry Bar", "Salvage: quick and quiet, wheels, doors, panels and glass.", "melee_machete", Tool::PryBar, 0, "mechanical", 0.08},
    {"apoc_pipe_club", "Pipe Club", "A length of pipe with a heavy end.", "melee_machete", Tool::None, 0, "weapons", 0.06},
    {"apoc_spear", "Spear", "Keeps them at arm's length.", "melee_machete", Tool::None, 0, "weapons", 0.04},
    {"apoc_cleaver", "Scrap Cleaver", "A sharpened slab of scrap.", "melee_machete", Tool::None, 1, "weapons", 0.04},
};
inline constexpr int kToolCount = int(sizeof(kTools) / sizeof(kTools[0]));

// ------------------------------------------------------------------ melee feel (client hooks, every PC)
// Player melee runs on the swinging player's own client: the stab routine casts a ray `reach` metres long (stock
// 1.8 for every class) and reports get_damage() to the host, which applies it unchecked. Stock player damage
// (atlas, 0.2.0 reference): knife 0.35, machete 0.55, axe 0.75. Swing speed is a multiplier on the class's own
// animation rate (the class's get_speed slot: 1 = stock); the swing pose itself comes from the template class.
enum class Pose { OneHanded, TwoHandedChop };      // base melee pose (knife, machete) | melee_axe chop
struct MeleeDef { const char* id; double damage; double reach; double speed; Pose pose; };
inline constexpr double kStockReach = 1.8;
inline constexpr double kMinReach = 1.2, kMaxReach = 3.2, kMinDamage = 0.05, kMaxDamage = 1.5, kMinSpeed = 0.5, kMaxSpeed = 1.6;
inline constexpr MeleeDef kMelee[] = {
    {"apoc_pickaxe",       0.70, 1.9, 0.85, Pose::TwoHandedChop},   // heavy point, a touch slower than an axe
    {"apoc_sledgehammer",  0.95, 2.0, 0.65, Pose::TwoHandedChop},   // hardest hit, slowest swing
    {"apoc_chainsaw",      0.80, 1.7, 1.30, Pose::OneHanded},       // fast, short bar
    {"apoc_wrench_set",    0.30, 1.6, 1.15, Pose::OneHanded},
    {"apoc_angle_grinder", 0.45, 1.5, 1.30, Pose::OneHanded},
    {"apoc_cutting_torch", 0.40, 1.4, 1.00, Pose::OneHanded},       // short flame
    {"apoc_pry_bar",       0.50, 2.0, 1.00, Pose::OneHanded},
    {"apoc_pipe_club",     0.60, 2.0, 0.90, Pose::OneHanded},
    {"apoc_spear",         0.55, 2.8, 0.90, Pose::OneHanded},       // keeps them at arm's length
    {"apoc_cleaver",       0.70, 1.7, 1.15, Pose::OneHanded},
};
inline constexpr int kMeleeCount = int(sizeof(kMelee) / sizeof(kMelee[0]));
inline const MeleeDef* melee_def(std::string_view id) {
    for (const auto& m : kMelee) if (id == m.id) return &m;
    return nullptr;
}
inline int melee_index(std::string_view id) {
    for (int i = 0; i < kMeleeCount; ++i) if (id == kMelee[i].id) return i;
    return -1;
}
// A stock melee class's player damage (its primary swing), 0 when unknown.
inline double stock_melee_damage(std::string_view cls) {
    if (cls == "melee_knife" || cls == "melee") return 0.35;
    if (cls == "melee_machete") return 0.55;
    if (cls == "melee_axe") return 0.75;
    if (cls == "melee_penknife") return 0.15;
    return 0;
}
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
// What our get_damage hook returns, from what the class returned: scaled by item / class stock, so the class's
// secondary swing keeps its own ratio. An unknown class or a nonsense input leaves the game's number alone.
inline double melee_damage(const MeleeDef& m, std::string_view cls, double game_damage) {
    double stock = stock_melee_damage(cls);
    if (!(stock > 0) || !(game_damage > 0) || !(game_damage < 100)) return game_damage;
    return game_damage * clampd(m.damage, kMinDamage, kMaxDamage) / stock;
}
inline double melee_speed(const MeleeDef& m, double game_speed) {
    if (!(game_speed > 0) || !(game_speed < 100)) return game_speed;
    return game_speed * clampd(m.speed, kMinSpeed, kMaxSpeed);
}
inline double melee_reach(const MeleeDef& m) { return clampd(m.reach, kMinReach, kMaxReach); }
// The pose a class gives (what the item will look like when swung).
inline Pose pose_of_class(std::string_view cls) { return cls == "melee_axe" ? Pose::TwoHandedChop : Pose::OneHanded; }

// Improvised guns: clones of a stock gun class (the class sets the handling), cheaper and rougher.
struct GunDef { const char* id; const char* name; const char* text; const char* template_class; int tier; };
inline constexpr GunDef kGuns[] = {
    {"apoc_pipe_shotgun", "Pipe Shotgun", "One shell, one prayer. Made at the Gunsmith Bench.", "gun_single_shot_shotgun", 1},
    {"apoc_zip_pistol", "Zip Pistol", "A rough semi-automatic pistol from scrap.", "gun_pistol_semi_automatic", 2},
    {"apoc_scrap_rifle", "Scrap Bolt Rifle", "Bolt rifle from pipe and steel.", "gun_bolt_action_rifle", 2},
};
inline constexpr int kGunCount = int(sizeof(kGuns) / sizeof(kGuns[0]));

// Which tool a held item is, by its definition id (ours) or by a stock id that plainly is one.
inline Tool tool_of(const std::string& id) {
    for (const auto& t : kTools) if (id == t.id) return t.tool;
    std::string s = id;
    for (char& c : s) c = char(std::tolower((unsigned char)c));
    if (s.find("chainsaw") != std::string::npos) return Tool::Chainsaw;
    if (s.find("pickaxe") != std::string::npos) return Tool::Pickaxe;
    if (s.find("sledge") != std::string::npos) return Tool::Sledge;
    if (s.find("grinder") != std::string::npos) return Tool::Grinder;
    if (s.find("crowbar") != std::string::npos || s.find("pry") != std::string::npos) return Tool::PryBar;
    if (s.find("wrench") != std::string::npos || s.find("spanner") != std::string::npos) return Tool::Wrench;
    if (s.find("axe") != std::string::npos || s.find("hatchet") != std::string::npos) return Tool::Axe;
    return Tool::None;
}
inline const char* tool_name(Tool t) {
    switch (t) {
        case Tool::Axe: return "axe"; case Tool::Pickaxe: return "pickaxe"; case Tool::Sledge: return "sledge";
        case Tool::Chainsaw: return "chainsaw"; case Tool::Wrench: return "wrench"; case Tool::Grinder: return "grinder";
        case Tool::Torch: return "torch"; case Tool::PryBar: return "prybar"; default: return "none";
    }
}

// ------------------------------------------------------------------ benches and other placed parts
enum class Bench { Hand, Sawmill, Workbench, Forge, MachineShop, Electronics, Refinery, Gunsmith, Stove, FabLab, Count };
inline constexpr int kBenchCount = int(Bench::Count);
inline constexpr const char* kBenchNames[kBenchCount] = {"Hand", "Sawmill", "Workbench", "Forge", "Machine Shop", "Electronics Bench",
                                                          "Refinery", "Gunsmith Bench", "Stove", "Fab Lab"};
// Power: 0 none; Fuel: burns its own fuel (Forge, Stove); Electric: needs a running generator within kPowerRange.
enum class Power { None, Fuel, Electric };
inline constexpr Power kBenchPower[kBenchCount] = {Power::None, Power::None, Power::None, Power::Fuel, Power::Electric, Power::Electric,
                                                   Power::Electric, Power::None, Power::Fuel, Power::Electric};
inline constexpr double kPowerRange = 25.0;   // metres from a running generator (Nate picked tiered fuel + radius)
inline constexpr double kBenchRange = 4.0;    // metres: how close you stand to use a bench

enum class PartKind { Bench, Generator, Planter, Fridge, Base, Beacon, Rack, Firebox, Boiler, SteamEngine, RainCatcher, Well };   // Firebox..SteamEngine: steam (anyapocalypse_steam.h); RainCatcher, Well: water (anyapocalypse_water.h)
enum class Fuel { None, Wood, Coal, Diesel };
struct PartDef {
    const char* id; const char* name; const char* text; PartKind kind; Bench bench; Fuel fuel;
    int cells[3];          // size in cells (1/12 m), x y z
    uint8_t colour[3];     // placeholder look (real looks come in phase 2, three options each)
    int tier; double spawn; int hp_tier;   // hp_tier: base piece armour tier 0 wood .. 3 concrete
};
inline constexpr PartDef kParts[] = {
    {"apoc_bench_sawmill", "Sawmill", "Saws logs into planks and firewood. Look at it and press E.", PartKind::Bench, Bench::Sawmill, Fuel::None, {18, 10, 9}, {150, 110, 70}, 0, 0.03, 0},
    {"apoc_bench_workbench", "Workbench", "Blocks, seats, frames, base pieces, tools and melee weapons. Look at it and press E.", PartKind::Bench, Bench::Workbench, Fuel::None, {18, 11, 9}, {120, 90, 60}, 0, 0.04, 0},
    {"apoc_bench_forge", "Forge", "Smelts ore, scrap and sand. Burns wood, charcoal or coal you put in.", PartKind::Bench, Bench::Forge, Fuel::None, {12, 12, 12}, {90, 50, 40}, 1, 0.02, 0},
    {"apoc_bench_machine_shop", "Machine Shop", "Engines, gearboxes, turbos and wheels. Needs power: bolt on an electric port, cable it to a generator.", PartKind::Bench, Bench::MachineShop, Fuel::None, {20, 12, 10}, {70, 90, 110}, 2, 0.015, 0},
    {"apoc_bench_electronics", "Electronics Bench", "Wiring, electronics, sensors and controllers. Needs power: bolt on an electric port, cable it to a generator.", PartKind::Bench, Bench::Electronics, Fuel::None, {14, 10, 8}, {50, 120, 90}, 2, 0.015, 0},
    {"apoc_bench_refinery", "Refinery", "Diesel, lubricant, plastic, rubber and gunpowder. Needs power: bolt on an electric port, cable it to a generator.", PartKind::Bench, Bench::Refinery, Fuel::None, {14, 20, 14}, {170, 140, 40}, 2, 0.01, 0},
    {"apoc_bench_gunsmith", "Gunsmith Bench", "Guns, ammunition and attachments.", PartKind::Bench, Bench::Gunsmith, Fuel::None, {16, 10, 8}, {60, 60, 66}, 2, 0.01, 0},
    {"apoc_bench_stove", "Camp Stove", "Cooks meals and boils water. Burns wood or charcoal.", PartKind::Bench, Bench::Stove, Fuel::None, {8, 8, 8}, {80, 80, 80}, 0, 0.04, 0},
    {"apoc_bench_fab_lab", "Fab Lab", "Top-tier and military gear. Needs bunker materials and a strong generator on its cable.", PartKind::Bench, Bench::FabLab, Fuel::None, {20, 14, 12}, {200, 200, 210}, 4, 0.0, 0},
    {"apoc_gen_wood", "Wood Generator", "Burns logs, planks or charcoal for power. Smoky and loud.", PartKind::Generator, Bench::Hand, Fuel::Wood, {12, 12, 10}, {110, 70, 50}, 1, 0.02, 0},
    {"apoc_gen_coal", "Coal Generator", "Burns coal or charcoal. Steady power.", PartKind::Generator, Bench::Hand, Fuel::Coal, {14, 12, 12}, {40, 40, 44}, 2, 0.01, 0},
    {"apoc_gen_diesel", "Diesel Generator", "Burns diesel or biofuel. Strongest, quietest.", PartKind::Generator, Bench::Hand, Fuel::Diesel, {14, 10, 10}, {180, 40, 30}, 3, 0.008, 0},
    {"apoc_planter", "Planter Bed", "Plant a crop (look at it and press E), water it, harvest it days later.", PartKind::Planter, Bench::Hand, Fuel::None, {24, 4, 12}, {90, 60, 30}, 0, 0.03, 0},
    {"apoc_fridge", "Powered Fridge", "Keeps food cold while a generator on its cable runs.", PartKind::Fridge, Bench::Hand, Fuel::None, {10, 20, 10}, {225, 225, 225}, 2, 0.02, 0},
    {"apoc_material_rack", "Material Rack", "A marker for your stockpile; materials count from crates within 4 m when crafting.", PartKind::Rack, Bench::Hand, Fuel::None, {18, 20, 6}, {100, 100, 90}, 0, 0.02, 0},
    {"apoc_base_beacon", "Base Beacon", "Claims a base: crew respawn point, map pin, and the zone zombies hunt when you make noise.", PartKind::Beacon, Bench::Hand, Fuel::None, {6, 18, 6}, {240, 160, 30}, 1, 0.0, 0},
    {"apoc_wall_wood", "Wooden Wall", "2 m base wall. Weakest tier.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 2}, {130, 95, 60}, 0, 0.0, 0},
    {"apoc_wall_scrap", "Scrap Wall", "2 m base wall of welded scrap.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 2}, {120, 110, 100}, 1, 0.0, 1},
    {"apoc_wall_steel", "Steel Wall", "2 m base wall of plate steel.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 2}, {150, 155, 160}, 2, 0.0, 2},
    {"apoc_wall_concrete", "Concrete Wall", "2 m base wall. Toughest tier.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 3}, {170, 170, 165}, 3, 0.0, 3},
    {"apoc_gate_wood", "Wooden Gate", "2 m gate panel. Hinge it to a wall.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 2}, {150, 110, 70}, 0, 0.0, 0},
    {"apoc_gate_steel", "Steel Gate", "2 m gate panel of steel.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 2}, {110, 115, 120}, 2, 0.0, 2},
    {"apoc_floor_wood", "Wooden Floor", "2 m floor or roof panel.", PartKind::Base, Bench::Hand, Fuel::None, {24, 2, 24}, {140, 100, 65}, 0, 0.0, 0},
    {"apoc_floor_concrete", "Concrete Floor", "2 m floor or roof slab.", PartKind::Base, Bench::Hand, Fuel::None, {24, 3, 24}, {165, 165, 160}, 3, 0.0, 3},
    {"apoc_spikes", "Spike Barricade", "Slows and hurts what runs into it.", PartKind::Base, Bench::Hand, Fuel::None, {24, 12, 8}, {90, 70, 50}, 0, 0.0, 0},
    // Modular steam power (anyapocalypse_steam.h): stock-class parts the game's gas, liquid and torque systems run.
    {"apoc_steam_firebox", "Firebox", "Burns wood, charcoal or coal you load (look at it and press E). Pipe air into its intake and lead its flue to a vent. Heats a boiler it touches.", PartKind::Firebox, Bench::Hand, Fuel::None, {9, 10, 9}, {60, 58, 56}, 1, 0.006, 0},
    {"apoc_steam_boiler", "Boiler", "Turns water piped in through a liquid port into steam, with heat from a firebox it touches. Steam leaves by a gas port. Keep it fed: a dry boiler burns out.", PartKind::Boiler, Bench::Hand, Fuel::None, {24, 14, 12}, {90, 96, 100}, 2, 0.004, 0},
    {"apoc_steam_engine", "Steam Engine", "Steam in on top of the steam chest, exhaust out of the side to a vent; drives its crankshaft torque face (belt it to an alternator, gearbox or wheels).", PartKind::SteamEngine, Bench::Hand, Fuel::None, {24, 12, 12}, {50, 70, 60}, 2, 0.004, 0},
    // Water (anyapocalypse_water.h): stock-class parts whose liquid content the game's pipes carry.
    {"apoc_rain_catcher", "Rain Catcher", "A 200 L rain barrel with a funnel lid: fills while it rains where it stands. Bolt a Liquid Port on low down and pipe it to a tank or a boiler, or fill a Water Container at it (look at it and press E).", PartKind::RainCatcher, Bench::Hand, Fuel::None, {9, 13, 9}, {40, 90, 170}, 0, 0.01, 0},
    {"apoc_well", "Well", "A stone well with a hand pump. Land only. Look at it and press E to pump, or drive its shaft (torque face on the side) from an engine or belt for steady water. Bolt a Liquid Port on the spout and pipe it away.", PartKind::Well, Bench::Hand, Fuel::None, {12, 16, 12}, {120, 116, 108}, 0, 0.0, 0},
};
inline constexpr int kPartCount = int(sizeof(kParts) / sizeof(kParts[0]));
inline const PartDef* part_def(const std::string& id) {
    for (const auto& p : kParts) if (id == p.id) return &p;
    return nullptr;
}
inline bool is_bench(const PartDef* p) { return p && p->kind == PartKind::Bench; }
inline double cell_metres() { return 1.0 / 12.0; }

// ------------------------------------------------------------------ APOC_POWER: cable networks
// Nate: "they should need an electric port from the generator and the workbench connected w a electric cable".
// Stock electric parts (batteries, lights, alternators) carry no electric node of their own: they take a stock
// electric port (electric_port_straight / _angle) bolted onto one of their "port" faces, and the electric cable
// tool links ports. Which port a face takes is the definition's mateable_port_types bit set (stock: electric_port 1,
// data_port 2, battery and lights 3). Our powered parts get bit 1 too; the mod reads, once a second, which game
// island each port's mated part sits on (the game floods islands itself) and does the sums below per island.
inline constexpr int kPortElectric = 1, kPortData = 2;
inline bool takes_power_cable(const PartDef& p) {
    return p.kind == PartKind::Generator || p.kind == PartKind::Fridge || (p.kind == PartKind::Bench && kBenchPower[int(p.bench)] == Power::Electric);
}
inline int port_types(const PartDef& p) { return kPortData | (takes_power_cable(p) ? kPortElectric : 0); }
// Watts: a bench draws while a job runs at it and needs that much spare to be called powered; a fridge always draws.
inline constexpr double kBenchWatts[kBenchCount] = {0, 0, 0, 0, 2000, 600, 1500, 0, 0, 4000};
inline constexpr double kFridgeWatts = 150;
inline double generator_watts(Fuel f) { return f == Fuel::Wood ? 2500 : f == Fuel::Coal ? 4000 : f == Fuel::Diesel ? 6000 : 0; }
inline double part_watts(const PartDef& p) { return p.kind == PartKind::Fridge ? kFridgeWatts : p.kind == PartKind::Bench ? kBenchWatts[int(p.bench)] : 0; }
inline constexpr double kChargeEfficiency = 0.9;   // a surplus charges the batteries on the network at 90%
inline constexpr double kBatteryCoverSeconds = 60; // a battery short of a minute's draw counts as flat
inline constexpr double kPlugRange = 2.0;          // metres: town furniture counts a powered electric port this close as its plug

// One electric island as the mod sums it: running generators feed it, consumers draw from it, stock batteries on
// it buffer (their charge is the game's own vehicle_electric_content, which stock lights and motors also use).
struct Network {
    double supply = 0, demand = 0;     // W
    double stored = 0, capacity = 0;   // J in the batteries on it
    int generators = 0, running = 0, consumers = 0;
};
struct NetTick { double battery_delta = 0; bool brownout = false; };
// `dt` seconds of a network: a surplus charges the batteries, a shortfall comes out of them; when they run dry the
// network browns out (no consumer on it runs that second).
inline NetTick tick_network(const Network& n, double dt) {
    NetTick t;
    if (dt <= 0) return t;
    double net = n.supply - n.demand;
    if (net >= 0) t.battery_delta = std::min(net * dt * kChargeEfficiency, std::max(0.0, n.capacity - n.stored));
    else if (n.stored >= -net * dt) t.battery_delta = net * dt;
    else { t.battery_delta = -std::max(0.0, n.stored); t.brownout = true; }
    return t;
}
enum class PowerState { NoCable, NoGenerator, Short, Connected };
// Whether a consumer of `watts` runs on network `n`; `drawing`: its watts are already counted in n.demand.
inline PowerState power_state(bool cabled, const Network& n, double watts, bool drawing) {
    if (!cabled) return PowerState::NoCable;
    if (n.running == 0 && n.stored <= 0) return PowerState::NoGenerator;
    double spare = n.supply - (drawing ? n.demand - watts : n.demand);
    if (spare >= watts || n.stored >= (watts - std::max(0.0, spare)) * kBatteryCoverSeconds) return PowerState::Connected;
    return n.running == 0 ? PowerState::NoGenerator : PowerState::Short;
}
inline std::string watts_text(double w) {
    char b[32];
    if (w >= 1000) std::snprintf(b, sizeof b, "%.1f kW", w / 1000); else std::snprintf(b, sizeof b, "%.0f W", w);
    return b;
}
inline std::string network_text(const Network& n) {
    std::string net = "Network: " + watts_text(n.supply) + " from " + std::to_string(n.running) + " running generator" + (n.running == 1 ? "" : "s") +
                      ", " + watts_text(n.demand) + " in use";
    if (n.capacity > 0) { char b[64]; std::snprintf(b, sizeof b, ", batteries %.2f of %.2f kWh", n.stored / 3.6e6, n.capacity / 3.6e6); net += b; }
    return net + ".";
}
// The bench menu's power row: "Power: connected / no cable / no generator running / not enough", and the watts.
inline std::pair<std::string, std::string> power_text(PowerState s, const Network& n, double watts, bool plug) {
    std::string need = "Draws " + watts_text(watts) + " while it works. ";
    std::string net = network_text(n);
    switch (s) {
        case PowerState::NoCable:
            return {"Power: no cable", need + (plug ? "Put a stock electric port within 2 m of it and cable that port to a generator's port."
                                                    : "Bolt a stock electric port on it and run the electric cable to a port on a generator.")};
        case PowerState::NoGenerator:
            return {"Power: no generator running", need + (n.generators ? "The generator on its cable has no fuel. " : "Nothing on its cable makes power. ") + net};
        case PowerState::Short: return {"Power: not enough", need + net};
        default: return {"Power: connected", need + net};
    }
}

// ------------------------------------------------------------------ APOC_FURN: the towns' own machines as benches
// Building furniture (class "furniture", is_building_furniture) does nothing in the stock game. These ids work as
// one of our parts wherever they stand (in a town building or placed in a base): look + E for its menu, or the
// Workshop (K) within 4 m. `power` replaces the part's own need: machines need a cable from a generator (through an
// electric port within kPlugRange, as stock furniture takes no port), hand tools and town cookers need nothing.
// `use_key` false: an inventory-class piece (cookers, fridges) keeps E for its own storage and works from the Workshop.
// Town water (anyapocalypse_water.h town_supply): a water tank and a cooler work as refill points (as a Rain Catcher).
struct FurnitureDef { const char* id; const char* as_part; Power power; bool use_key; double radius; };
inline constexpr FurnitureDef kFurniture[] = {
    {"metal_lathe_a", "apoc_bench_machine_shop", Power::Electric, true, 1.2},
    {"metal_milling_machine_a", "apoc_bench_machine_shop", Power::Electric, true, 1.2},
    {"metal_bandsaw_a", "apoc_bench_machine_shop", Power::Electric, true, 1.0},
    {"workshop_desk_a", "apoc_bench_workbench", Power::None, true, 1.3},
    {"workshop_desk_b", "apoc_bench_workbench", Power::None, true, 1.3},
    {"saw_setup_a", "apoc_bench_sawmill", Power::None, true, 1.3},
    {"saw_a", "apoc_bench_sawmill", Power::None, true, 1.0},
    {"chainsaw_jig", "apoc_bench_sawmill", Power::None, true, 1.2},
    {"log_deck_a", "apoc_bench_sawmill", Power::None, true, 1.5},
    {"log_conveyor_a", "apoc_bench_sawmill", Power::None, true, 1.5},
    {"lab_table_a", "apoc_bench_electronics", Power::Electric, true, 1.2},
    {"lab_table_c", "apoc_bench_electronics", Power::Electric, true, 1.2},
    {"science_lab_table_a", "apoc_bench_electronics", Power::Electric, true, 1.2},
    {"lab_chemistry_diagnostics_machine_a", "apoc_bench_electronics", Power::Electric, true, 1.0},
    {"lab_automated_analyser_a", "apoc_bench_electronics", Power::Electric, true, 1.0},
    {"lab_centrifuge_a", "apoc_bench_electronics", Power::Electric, true, 0.9},
    {"lab_standing_autoclave_a", "apoc_bench_refinery", Power::Electric, true, 1.0},
    {"restaurant_range_b", "apoc_bench_stove", Power::None, true, 1.0},
    {"fryer_a", "apoc_bench_stove", Power::None, true, 0.9},
    {"cooker_a", "apoc_bench_stove", Power::None, false, 1.0},
    {"restaurant_range_a", "apoc_bench_stove", Power::None, false, 1.0},
    {"restaurant_grill_a", "apoc_bench_stove", Power::None, false, 1.0},
    {"restaurant_oven_a", "apoc_bench_stove", Power::None, false, 1.0},
    {"fridge_a", "apoc_fridge", Power::Electric, false, 1.0},
    {"restaurant_fridge_a", "apoc_fridge", Power::Electric, false, 1.0},
    {"minifridge_a", "apoc_fridge", Power::Electric, false, 0.8},
    {"store_freezer_a", "apoc_fridge", Power::Electric, false, 1.2},
    {"lab_fridge_a", "apoc_fridge", Power::Electric, false, 1.0},
    {"lab_fridge_b", "apoc_fridge", Power::Electric, false, 1.0},
    {"lumber_shelving_a", "apoc_material_rack", Power::None, true, 1.3},
    {"lumber_shelving_b", "apoc_material_rack", Power::None, true, 1.3},
    {"shelving_a", "apoc_material_rack", Power::None, true, 1.2},
    {"shelving_b", "apoc_material_rack", Power::None, true, 1.2},
    {"shelving_c", "apoc_material_rack", Power::None, true, 1.2},
    {"shelving_d", "apoc_material_rack", Power::None, true, 1.2},
    {"water_tank_a", "apoc_rain_catcher", Power::None, true, 1.5},
    {"watercooler_a", "apoc_rain_catcher", Power::None, true, 0.8},
};
inline constexpr int kFurnitureCount = int(sizeof(kFurniture) / sizeof(kFurniture[0]));
inline const FurnitureDef* furniture(const std::string& id) {
    for (const auto& f : kFurniture) if (id == f.id) return &f;
    return nullptr;
}
// What a placed thing needs: furniture its own row's power, our parts their bench's (fridges: electric).
inline Power power_need(const PartDef& p, const FurnitureDef* f) {
    if (f) return f->power;
    if (p.kind == PartKind::Fridge) return Power::Electric;
    return p.kind == PartKind::Bench ? kBenchPower[int(p.bench)] : Power::None;
}

// ------------------------------------------------------------------ recipes
struct Stack { std::string id; int count = 0; };
enum class OutKind { Item, Part, Fill };   // Fill: a stock item filled with something (jerry can of petrol)
struct Recipe {
    std::string id;           // unique; the output id unless several recipes make the same thing
    OutKind kind = OutKind::Item;
    std::string output;       // item or part definition id
    int count = 1;
    std::vector<Stack> inputs;
    Bench bench = Bench::Hand;
    double seconds = 0;       // 0 = instant
    bool blueprint = false;   // needs a blueprint before the crew can make it
    int tier = 0;
    bool quality = false;     // mechanical: the result rolls a quality grade
    bool stock = false;       // made from a stock definition (auto recipe)
    std::string name;         // display name (filled at runtime for stock outputs)
};

inline std::vector<Stack> parse_stacks(const std::string& s) {
    std::vector<Stack> out;
    std::stringstream in(s);
    std::string part;
    while (std::getline(in, part, ',')) {
        auto colon = part.find(':');
        Stack st;
        st.id = part.substr(0, colon);
        while (!st.id.empty() && st.id.front() == ' ') st.id.erase(st.id.begin());
        st.count = colon == std::string::npos ? 1 : std::atoi(part.c_str() + colon + 1);
        if (!st.id.empty() && st.count > 0) out.push_back(st);
    }
    return out;
}
inline std::string stacks_text(const std::vector<Stack>& v) {
    std::string s;
    for (const auto& st : v) s += (s.empty() ? "" : ",") + st.id + ":" + std::to_string(st.count);
    return s;
}

// Our own recipes: processing chains, tools, weapons, benches, base pieces, food.
// Columns: output, count, bench, seconds, blueprint, tier, inputs.
struct RecipeRow { const char* out; int count; Bench bench; double seconds; bool blueprint; int tier; const char* inputs; };
inline constexpr RecipeRow kRecipes[] = {
    // hand
    {"apoc_cloth", 2, Bench::Hand, 0, false, 0, "apoc_latex:1"},
    {"apoc_planks", 1, Bench::Hand, 3, false, 0, "apoc_log:1"},
    {"apoc_pry_bar", 1, Bench::Hand, 0, false, 0, "apoc_scrap_metal:3"},
    {"apoc_pipe_club", 1, Bench::Hand, 0, false, 0, "apoc_scrap_metal:2,apoc_cloth:1"},
    {"apoc_spear", 1, Bench::Hand, 0, false, 0, "apoc_planks:1,apoc_scrap_metal:1,apoc_cloth:1"},
    {"apoc_bench_workbench", 1, Bench::Hand, 10, false, 0, "apoc_planks:8,apoc_scrap_metal:4"},
    {"apoc_bench_stove", 1, Bench::Hand, 5, false, 0, "apoc_stone:6,apoc_scrap_metal:2"},
    {"apoc_planter", 1, Bench::Hand, 5, false, 0, "apoc_planks:4,apoc_stone:4"},
    {"apoc_base_beacon", 1, Bench::Hand, 10, false, 0, "apoc_scrap_metal:6,apoc_wiring:2,apoc_cloth:2"},
    // sawmill
    {"apoc_planks", 4, Bench::Sawmill, 6, false, 0, "apoc_log:1"},
    {"apoc_wall_wood", 1, Bench::Sawmill, 8, false, 0, "apoc_planks:8"},
    {"apoc_gate_wood", 1, Bench::Sawmill, 8, false, 0, "apoc_planks:8,apoc_scrap_metal:2"},
    {"apoc_floor_wood", 1, Bench::Sawmill, 8, false, 0, "apoc_planks:8"},
    {"apoc_spikes", 1, Bench::Sawmill, 6, false, 0, "apoc_log:2,apoc_scrap_metal:2"},
    // workbench
    {"apoc_bench_sawmill", 1, Bench::Workbench, 20, false, 0, "apoc_planks:6,apoc_steel:4,apoc_scrap_metal:6"},
    {"apoc_bench_forge", 1, Bench::Workbench, 20, false, 0, "apoc_stone:20,apoc_scrap_metal:6"},
    {"apoc_bench_gunsmith", 1, Bench::Workbench, 30, true, 2, "apoc_planks:6,apoc_steel:8"},
    {"apoc_bench_machine_shop", 1, Bench::Workbench, 45, true, 2, "apoc_steel:20,apoc_wiring:6,apoc_lubricant:4"},
    {"apoc_bench_electronics", 1, Bench::Workbench, 40, true, 2, "apoc_steel:6,apoc_copper:6,apoc_glass:2,apoc_wiring:4"},
    {"apoc_bench_refinery", 1, Bench::Workbench, 60, true, 2, "apoc_steel:24,apoc_copper:8,apoc_glass:4"},
    {"apoc_material_rack", 1, Bench::Workbench, 8, false, 0, "apoc_planks:6,apoc_scrap_metal:4"},
    {"apoc_gen_wood", 1, Bench::Workbench, 30, false, 1, "apoc_steel:10,apoc_copper:6,apoc_wiring:4"},
    {"apoc_wall_scrap", 1, Bench::Workbench, 10, false, 1, "apoc_scrap_metal:10"},
    {"apoc_pickaxe", 1, Bench::Workbench, 6, false, 0, "apoc_planks:2,apoc_steel:2"},
    {"apoc_sledgehammer", 1, Bench::Workbench, 6, false, 0, "apoc_planks:2,apoc_steel:4"},
    {"apoc_wrench_set", 1, Bench::Workbench, 8, false, 1, "apoc_steel:4"},
    {"apoc_cleaver", 1, Bench::Workbench, 5, false, 0, "apoc_scrap_metal:4,apoc_cloth:1"},
    {"apoc_concrete", 2, Bench::Workbench, 4, false, 1, "apoc_stone:3,apoc_sand:2"},
    {"apoc_wall_concrete", 1, Bench::Workbench, 20, true, 3, "apoc_concrete:10,apoc_steel:2"},
    {"apoc_floor_concrete", 1, Bench::Workbench, 20, true, 3, "apoc_concrete:10,apoc_steel:2"},
    // forge
    {"apoc_steel", 1, Bench::Forge, 8, false, 0, "apoc_iron_ore:2,apoc_coal:1"},
    {"apoc_steel", 1, Bench::Forge, 8, false, 0, "apoc_scrap_metal:3,apoc_charcoal:1"},
    {"apoc_copper", 1, Bench::Forge, 8, false, 0, "apoc_copper_ore:2,apoc_coal:1"},
    {"apoc_glass", 1, Bench::Forge, 6, false, 0, "apoc_sand:2,apoc_charcoal:1"},
    {"apoc_charcoal", 2, Bench::Forge, 10, false, 0, "apoc_log:1"},
    {"apoc_wall_steel", 1, Bench::Forge, 20, false, 2, "apoc_steel:8"},
    {"apoc_gate_steel", 1, Bench::Forge, 20, false, 2, "apoc_steel:8,apoc_lubricant:1"},
    // machine shop
    {"apoc_gen_coal", 1, Bench::MachineShop, 60, true, 2, "apoc_steel:16,apoc_copper:10,apoc_wiring:6"},
    {"apoc_gen_diesel", 1, Bench::MachineShop, 90, true, 3, "apoc_steel:14,apoc_aluminium:6,apoc_copper:10,apoc_wiring:8,apoc_rubber:4"},
    {"apoc_chainsaw", 1, Bench::MachineShop, 30, true, 2, "apoc_steel:4,apoc_aluminium:2,apoc_rubber:1,apoc_lubricant:1"},
    {"apoc_angle_grinder", 1, Bench::MachineShop, 25, true, 2, "apoc_steel:3,apoc_wiring:2,apoc_copper:2"},
    {"apoc_cutting_torch", 1, Bench::MachineShop, 25, true, 3, "apoc_steel:4,apoc_copper:2,apoc_rubber:2"},
    {"apoc_fridge", 1, Bench::MachineShop, 40, true, 2, "apoc_steel:8,apoc_copper:4,apoc_wiring:4,apoc_plastic:4"},
    // electronics
    {"apoc_wiring", 2, Bench::Electronics, 6, false, 1, "apoc_copper:1,apoc_rubber:1"},
    {"apoc_electronics", 1, Bench::Electronics, 12, false, 2, "apoc_copper:1,apoc_plastic:1,apoc_wiring:1"},
    {"apoc_wiring", 1, Bench::Hand, 4, false, 0, "apoc_copper:1"},
    // refinery
    {"apoc_diesel", 1, Bench::Refinery, 20, false, 2, "apoc_crude_oil:2"},
    {"apoc_lubricant", 2, Bench::Refinery, 15, false, 1, "apoc_crude_oil:1"},
    {"apoc_plastic", 2, Bench::Refinery, 15, false, 1, "apoc_crude_oil:1"},
    {"apoc_rubber", 2, Bench::Refinery, 12, false, 1, "apoc_latex:2"},
    {"apoc_gunpowder", 4, Bench::Refinery, 15, true, 2, "apoc_coal:2,apoc_sand:1"},
    {"apoc_biofuel", 1, Bench::Refinery, 25, false, 1, "apoc_corn:4"},
    {"apoc_biofuel", 1, Bench::Refinery, 30, false, 1, "apoc_log:3"},
    // gunsmith
    {"apoc_pipe_shotgun", 1, Bench::Gunsmith, 30, false, 1, "apoc_steel:4,apoc_planks:2"},
    {"apoc_zip_pistol", 1, Bench::Gunsmith, 40, true, 2, "apoc_steel:5,apoc_plastic:2"},
    {"apoc_scrap_rifle", 1, Bench::Gunsmith, 50, true, 2, "apoc_steel:8,apoc_planks:3"},
    // stove
    {"apoc_cooked_meat", 1, Bench::Stove, 15, false, 0, "meat:1"},
    {"apoc_stew", 1, Bench::Stove, 20, false, 0, "apoc_potato:2,apoc_tomato:1,apoc_clean_water:1"},
    {"apoc_bread", 2, Bench::Stove, 25, false, 0, "apoc_wheat:3,apoc_clean_water:1"},
    {"apoc_clean_water", 2, Bench::Stove, 10, false, 0, "water:1"},
    // fab lab
    {"apoc_bench_fab_lab", 1, Bench::MachineShop, 120, true, 4, "apoc_military_alloy:6,apoc_circuit_core:4,apoc_power_cell:2,apoc_steel:20"},
    // steam (anyapocalypse_steam.h): cast at the Forge, the engine machined; steel stands in for rivets and stays
    {"apoc_steam_firebox", 1, Bench::Forge, 40, false, 1, "apoc_steel:8,apoc_scrap_metal:8,apoc_stone:6"},
    {"apoc_steam_boiler", 1, Bench::Forge, 60, false, 2, "apoc_steel:22,apoc_copper:6,apoc_glass:1"},
    {"apoc_steam_engine", 1, Bench::MachineShop, 90, false, 2, "apoc_steel:18,apoc_copper:6,apoc_lubricant:2,apoc_rubber:2"},
    // water (anyapocalypse_water.h): a plastic barrel at the Workbench or a galvanised one at the Forge; the well's pump is cast
    {"apoc_rain_catcher", 1, Bench::Workbench, 20, false, 0, "apoc_plastic:6,apoc_scrap_metal:2"},
    {"apoc_rain_catcher", 1, Bench::Forge, 25, false, 0, "apoc_steel:5,apoc_scrap_metal:4"},
    {"apoc_well", 1, Bench::Forge, 45, false, 0, "apoc_stone:24,apoc_steel:4,apoc_scrap_metal:4,apoc_planks:2"},
};
inline constexpr int kRecipeRowCount = int(sizeof(kRecipes) / sizeof(kRecipes[0]));

inline bool mechanical_output(const std::string& id) {
    return id == "apoc_chainsaw" || id == "apoc_angle_grinder" || id == "apoc_cutting_torch" || id.rfind("apoc_gen_", 0) == 0 ||
           id == "apoc_pipe_shotgun" || id == "apoc_zip_pistol" || id == "apoc_scrap_rifle";
}

inline std::vector<Recipe> own_recipes() {
    std::vector<Recipe> out;
    std::map<std::string, int> seen;
    for (const auto& r : kRecipes) {
        Recipe x;
        x.output = r.out;
        int n = seen[x.output]++;
        x.id = n ? x.output + "#" + std::to_string(n + 1) : x.output;
        x.kind = part_def(x.output) ? OutKind::Part : OutKind::Item;
        x.count = r.count; x.bench = r.bench; x.seconds = r.seconds; x.blueprint = r.blueprint; x.tier = r.tier;
        x.inputs = parse_stacks(r.inputs);
        x.quality = mechanical_output(x.output);
        out.push_back(std::move(x));
    }
    return out;
}

// One stock definition, as the recipe maker and the loot weights see it.
struct Entry {
    bool part = false;
    std::string id, name, cls, category;
    int32_t tech_tier = 1;
    double spawn_probability = 0;
    std::string loot_group;
    bool building = false;
    int cells = 1;   // parts: cell count (bigger parts cost more), 1 when unknown
};

inline bool contains(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

// Is this stock part mechanical (it wears, rolls quality, can fail)?
inline bool wears(const Entry& e) {
    if (!e.part) return contains(e.cls, "gun_") && !contains(e.cls, "magazine") && !contains(e.cls, "sight");
    return e.category == "engine" || e.category == "torque" || e.category == "wheel" || e.category == "mechanical" ||
           e.category == "hydraulic" || e.category == "gas" || e.category == "liquid" || e.category == "aircraft" ||
           contains(e.cls, "engine") || contains(e.cls, "gearbox") || contains(e.cls, "alternator") || contains(e.cls, "turbo") ||
           contains(e.cls, "pump") || contains(e.cls, "wheel") || contains(e.cls, "motor");
}

// A recipe for one stock part or item (Nate: everything findable, most things craftable too). Bench and cost come
// from its category and class, the amount from its loot tier and size. Returns false for things that stay
// loot-only: clothing, keys, journals, maps, the vehicle editor's own tools, mod-test items and furniture.
inline bool auto_recipe(const Entry& e, Recipe& r) {
    r = Recipe{};
    r.output = e.id; r.id = e.id; r.stock = true; r.name = e.name;
    r.kind = e.part ? OutKind::Part : OutKind::Item;
    int t = std::max(0, std::min(5, int(e.tech_tier)));
    if (e.tech_tier < 0) return false;
    r.tier = t;
    r.blueprint = t >= 2;
    double scale = 1.0 + 0.5 * t;   // later tiers cost more
    auto add = [&](const char* id, double base) {
        int n = std::max(1, int(std::lround(base * scale)));
        r.inputs.push_back({id, n});
    };
    if (e.part) {
        if (e.category == "furniture" || e.category == "miscellaneous") return false;
        double size = std::min(4.0, std::max(1.0, std::cbrt(double(std::max(1, e.cells))) / 2.0));
        scale *= size;
        const std::string& c = e.category;
        if (c == "engine") { r.bench = Bench::MachineShop; add("apoc_steel", 8); add("apoc_aluminium", 2); add("apoc_lubricant", 1); add("apoc_rubber", 1); r.seconds = 60; }
        else if (c == "torque" || c == "mechanical") { r.bench = Bench::MachineShop; add("apoc_steel", 4); add("apoc_lubricant", 1); r.seconds = 30; }
        else if (c == "wheel") { r.bench = Bench::MachineShop; add("apoc_steel", 2); add("apoc_rubber", 3); r.seconds = 25; }
        else if (c == "gas" || c == "liquid" || c == "hydraulic") { r.bench = Bench::MachineShop; add("apoc_steel", 3); add("apoc_rubber", 1); r.seconds = 20; }
        else if (c == "aircraft") { r.bench = Bench::MachineShop; add("apoc_aluminium", 6); add("apoc_steel", 2); add("apoc_wiring", 1); r.seconds = 60; }
        else if (c == "electric" || c == "light") { r.bench = Bench::Electronics; add("apoc_copper", 2); add("apoc_wiring", 2); add("apoc_plastic", 1); if (c == "light") add("apoc_glass", 1); r.seconds = 20; }
        else if (c == "sensor" || c == "data" || c == "radio" || c == "sound" || c == "interface") { r.bench = Bench::Electronics; add("apoc_electronics", 1); add("apoc_wiring", 1); add("apoc_plastic", 1); r.seconds = 20; }
        else if (c == "control" || c == "connector") { r.bench = Bench::Workbench; add("apoc_steel", 1); add("apoc_scrap_metal", 2); r.seconds = 8; }
        else if (c == "building" || c == "storage") { r.bench = Bench::Workbench; add("apoc_scrap_metal", 3); add("apoc_planks", 2); r.seconds = 10; r.blueprint = t >= 3; }
        else if (c == "weapon") { r.bench = Bench::Gunsmith; add("apoc_steel", 6); add("apoc_gunpowder", 2); r.seconds = 60; r.blueprint = true; }
        else { r.bench = Bench::Workbench; add("apoc_scrap_metal", 3); r.seconds = 10; }
        if (t >= 5) { add("apoc_military_alloy", 1); r.bench = r.bench == Bench::Electronics ? Bench::FabLab : r.bench; }
        r.quality = wears(e);
        return true;
    }
    const std::string& k = e.cls;
    if (k == "ammo_box") { r.bench = Bench::Gunsmith; r.count = 1; add("apoc_gunpowder", 1); add("apoc_copper", 1); add("apoc_scrap_metal", 1); r.seconds = 8; r.blueprint = t >= 3; return true; }
    if (k.rfind("gun_magazine", 0) == 0) { r.bench = Bench::Gunsmith; add("apoc_steel", 1); r.seconds = 10; return true; }
    if (k.rfind("gun_sight", 0) == 0 || k == "laser_sight" || k == "component_accessory") { r.bench = Bench::Gunsmith; add("apoc_glass", 1); add("apoc_steel", 1); if (t >= 3) add("apoc_electronics", 1); r.seconds = 20; r.blueprint = true; return true; }
    if (k.rfind("gun_", 0) == 0) { r.bench = Bench::Gunsmith; add("apoc_steel", 5); add("apoc_planks", 1); r.seconds = 60; r.quality = true; r.blueprint = true; return true; }
    if (k.rfind("melee", 0) == 0) { r.bench = Bench::Workbench; add("apoc_steel", 2); add("apoc_planks", 1); r.seconds = 10; r.blueprint = t >= 3; return true; }
    if (k == "bandage") { r.bench = Bench::Hand; r.inputs = {{"apoc_cloth", 2}}; r.blueprint = false; return true; }
    if (k == "splint") { r.bench = Bench::Hand; r.inputs = {{"apoc_planks", 1}, {"apoc_cloth", 2}}; r.blueprint = false; return true; }
    if (k == "suture_kit" || k == "first_aid_kit" || k == "pills" || k == "blood_bag" || k == "adrenaline_autoinjector") { r.bench = Bench::Refinery; add("apoc_cloth", 1); add("apoc_plastic", 1); r.seconds = 20; return true; }
    if (k == "torch" || k == "headlamp" || k == "tactical_torch" || k == "angle_flashlight" || k == "chemlight" || k == "flare") { r.bench = Bench::Electronics; add("apoc_plastic", 1); add("apoc_wiring", 1); r.seconds = 10; return true; }
    if (k == "battery" || k == "battery_cell") { r.bench = Bench::Electronics; add("apoc_copper", 2); add("apoc_plastic", 1); r.seconds = 20; return true; }
    if (k == "radio" || k == "radio_large" || k == "radio_ptt" || k == "headset" || k == "headset_ptt" || k == "microphone_ptt" || k == "binoculars" || k == "night_vision_goggles" || k == "direction_finder") { r.bench = Bench::Electronics; add("apoc_electronics", 2); add("apoc_plastic", 1); r.seconds = 30; r.blueprint = true; return true; }
    if (k == "jerry_can" || k == "water_container" || k == "oil_container" || k == "canteen" || k == "liquid_container") { r.bench = Bench::Workbench; add(k == "canteen" ? "apoc_plastic" : "apoc_steel", 2); r.seconds = 10; r.blueprint = false; return true; }
    if (k == "backpack" || k == "container") { r.bench = Bench::Workbench; add("apoc_cloth", 4); r.seconds = 15; r.blueprint = t >= 3; return true; }
    if (k == "rope") { r.bench = Bench::Hand; r.inputs = {{"apoc_cloth", 3}}; r.blueprint = false; return true; }
    if (k == "grenade_frag" || k == "grenade_smoke" || k == "grenade_flash") { r.bench = Bench::Gunsmith; add("apoc_gunpowder", 2); add("apoc_steel", 1); r.seconds = 20; r.blueprint = true; return true; }
    if (k == "air_filter" || k == "oil_filter" || k == "fuse") { r.bench = Bench::Workbench; add("apoc_cloth", 1); add("apoc_steel", 1); r.seconds = 8; return true; }
    if (k == "wheel") { r.bench = Bench::MachineShop; add("apoc_rubber", 3); add("apoc_steel", 2); r.seconds = 25; r.quality = true; return true; }
    if (k.rfind("vehicle_editor_add_plate", 0) == 0 || k.rfind("vehicle_editor_add_edge", 0) == 0) { r.bench = Bench::Workbench; r.count = 10; r.inputs = {{"apoc_scrap_metal", 2}}; r.seconds = 4; r.blueprint = false; return true; }
    if (k == "vehicle_editor_add_window") { r.bench = Bench::Workbench; r.count = 5; r.inputs = {{"apoc_glass", 1}}; r.seconds = 4; r.blueprint = false; return true; }
    if (k == "vehicle_editor_add_hatch" || k == "vehicle_editor_add_opening") { r.bench = Bench::Workbench; r.count = 2; r.inputs = {{"apoc_steel", 1}}; r.seconds = 4; r.blueprint = false; return true; }
    return false;   // clothing, food, drink, keys, journals, maps, vehicle editor tools and the rest stay loot-only for now
}

// Every recipe: ours first, then one per stock definition that has one. Stock ids that clash with ours are skipped.
inline std::vector<Recipe> all_recipes(const std::vector<Entry>& stock) {
    std::vector<Recipe> out = own_recipes();
    std::set<std::string> ours;
    for (const auto& r : out) ours.insert(r.output);
    for (const auto& e : stock) {
        if (e.id.rfind("apoc_", 0) == 0 || ours.count(e.id)) continue;
        Recipe r;
        if (auto_recipe(e, r)) out.push_back(std::move(r));
    }
    return out;
}

// Stove and recipe inputs may name a stock family instead of one id: "meat" = any item whose id contains meat,
// "water" = any drink or water item. Everything else is an exact id.
inline bool input_matches(const std::string& want, const std::string& have_id, const std::string& have_class) {
    if (want == have_id) return true;
    if (want == "meat") return contains(have_id, "meat") && !contains(have_id, "cooked");
    if (want == "water") return have_id.rfind("apoc_", 0) != 0 && (contains(have_id, "water") || have_class.rfind("drink", 0) == 0);
    return false;
}

// ------------------------------------------------------------------ crafting against what a player carries
struct Have { std::string id, cls; int count; int32_t item_id; };
struct Take { int32_t item_id; int count; };
// Plans which carried stacks a craft takes from (smallest stacks first so piles get tidied). Empty `missing` = OK.
inline bool plan_craft(const Recipe& r, const std::vector<Have>& have, std::vector<Take>& take, std::vector<Stack>& missing, int times = 1) {
    take.clear(); missing.clear();
    std::vector<int> left(have.size());
    for (size_t i = 0; i < have.size(); ++i) left[i] = have[i].count;
    for (const auto& in : r.inputs) {
        int need = in.count * times;
        std::vector<size_t> order;
        for (size_t i = 0; i < have.size(); ++i) if (left[i] > 0 && input_matches(in.id, have[i].id, have[i].cls)) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return left[a] < left[b]; });
        for (size_t i : order) {
            if (need <= 0) break;
            int n = std::min(need, left[i]);
            left[i] -= n; need -= n;
            take.push_back({have[i].item_id, n});
        }
        if (need > 0) missing.push_back({in.id, need});
    }
    return missing.empty();
}
inline int count_of(const std::vector<Have>& have, const std::string& id) {
    int n = 0;
    for (const auto& h : have) if (input_matches(id, h.id, h.cls)) n += h.count;
    return n;
}

// Scrapping a carried thing at a bench: about half of its recipe back, and a chance to learn it.
inline std::vector<Stack> scrap_yield(const Recipe& r, uint64_t roll) {
    std::vector<Stack> out;
    Rng g(roll);
    for (const auto& in : r.inputs) {
        if (in.id == "meat" || in.id == "water") continue;
        int n = int(std::floor(in.count * (0.35 + 0.3 * g.real())));
        if (n > 0) out.push_back({in.id, n});
    }
    if (out.empty()) out.push_back({"apoc_scrap_metal", 1});
    return out;
}
inline constexpr double kScrapLearnChance = 0.2;

// ------------------------------------------------------------------ blueprints and mastery (shared by the crew)
struct Knowledge {
    std::set<std::string> known;          // recipe ids learned
    std::map<std::string, int> crafted;   // recipe id -> times crafted (blueprint mastery)
    bool knows(const Recipe& r) const { return !r.blueprint || known.count(r.id) > 0; }
};
// Studying a Blueprint teaches one recipe the crew doesn't know yet, picked at random from tiers up to the world's
// loot level + 1 (so bunkers push what you can learn). Returns the recipe index, or -1 when nothing is left.
inline int study_pick(const std::vector<Recipe>& all, const Knowledge& k, int loot_level, uint64_t roll) {
    std::vector<int> pool;
    for (int i = 0; i < int(all.size()); ++i)
        if (all[i].blueprint && !k.known.count(all[i].id) && all[i].tier <= loot_level + 1) pool.push_back(i);
    if (pool.empty())
        for (int i = 0; i < int(all.size()); ++i) if (all[i].blueprint && !k.known.count(all[i].id)) pool.push_back(i);
    if (pool.empty()) return -1;
    return pool[mix(roll) % pool.size()];
}

// ------------------------------------------------------------------ quality and wear
enum class Quality { Junk, Worn, Standard, Fine, Military, Count };
inline constexpr const char* kQualityNames[] = {"Junk", "Worn", "Standard", "Fine", "Military"};
inline const char* quality_name(Quality q) { int i = int(q); return i >= 0 && i < 5 ? kQualityNames[i] : "?"; }
// Power where it applies (engines, motors, turbos), the condition a part can be repaired back to, and how likely
// it is to fail per hour of hard use at 50% condition.
struct QualityStats { double power, top_condition, failure_per_hour; };
inline QualityStats quality_stats(Quality q) {
    switch (q) {
        case Quality::Junk: return {0.88, 60, 0.30};
        case Quality::Worn: return {0.94, 80, 0.15};
        case Quality::Standard: return {1.00, 100, 0.06};
        case Quality::Fine: return {1.03, 100, 0.03};
        case Quality::Military: return {1.06, 100, 0.01};
        default: return {1, 100, 0.06};
    }
}
// A crafted roll: bench tier and the crew's mastery of the recipe push it up (mastery caps at 25 crafts).
inline Quality roll_crafted(uint64_t roll, Bench bench, int mastery) {
    double m = std::min(25, std::max(0, mastery)) / 25.0;
    double u = unit(mix(roll));
    double fine = 0.12 + 0.28 * m, mil = (bench == Bench::FabLab ? 0.25 : 0.0) + 0.04 * m, worn = 0.25 * (1 - m);
    if (u < mil) return Quality::Military;
    if (u < mil + fine) return Quality::Fine;
    if (u > 1 - worn) return Quality::Worn;
    return Quality::Standard;
}
// Found loot rolls mostly Junk or Worn (Nate), bunker loot better.
inline Quality roll_found(uint64_t roll, bool bunker) {
    double u = unit(mix(roll ^ 0x51u));
    if (bunker) return u < 0.15 ? Quality::Worn : u < 0.7 ? Quality::Standard : u < 0.93 ? Quality::Fine : Quality::Military;
    return u < 0.4 ? Quality::Junk : u < 0.85 ? Quality::Worn : u < 0.98 ? Quality::Standard : Quality::Fine;
}
inline double start_condition(Quality q, uint64_t roll, bool found) {
    double top = quality_stats(q).top_condition;
    if (!found) return top;
    return std::max(10.0, top * (0.45 + 0.45 * unit(mix(roll ^ 0x77u))));
}

struct Wear { Quality quality = Quality::Standard; double condition = 100; double top = 100; int repairs = 0; double hours = 0; };
// Use per second: load 0..1 (rev fraction for engines, speed fraction for wheels), heat 0..1 (over-temperature).
// About 60 hours of hard driving takes a Standard engine from 100 to 0; easy use lasts several times longer.
inline void wear_tick(Wear& w, double dt, double load, double heat) {
    load = std::max(0.0, std::min(1.0, load)); heat = std::max(0.0, std::min(1.0, heat));
    double rate = (0.15 + 0.85 * load * load + 2.0 * heat) / 3600.0 * (100.0 / 60.0);
    double q = w.quality == Quality::Military ? 0.6 : w.quality == Quality::Fine ? 0.8 : w.quality == Quality::Junk ? 1.5 : w.quality == Quality::Worn ? 1.2 : 1.0;
    w.condition = std::max(0.0, w.condition - rate * q * dt);
    w.hours += dt / 3600.0;
}
// Chance this second that the part fails (misfire, slipping, blown, flat, jam). 0 above 70% condition.
inline double failure_chance(const Wear& w, double dt, double load) {
    if (w.condition >= 70) return 0;
    double base = quality_stats(w.quality).failure_per_hour;
    double c = (70 - w.condition) / 70.0;   // 0 at 70%, 1 at 0%
    return std::min(1.0, base * (0.2 + 2.5 * c * c) * (0.3 + load) * dt / 3600.0 * 4);
}
// What wear does to output: power falls off below 50% condition, down to 70% at 0.
inline double wear_power(const Wear& w) {
    double p = quality_stats(w.quality).power;
    if (w.condition < 50) p *= 0.7 + 0.3 * (w.condition / 50.0);
    return p;
}
// A bench repair: back to the top, and the top drops 5 points each time (parts eventually need replacing).
inline std::vector<Stack> repair_cost(const Wear& w, bool engine_like) {
    int missing = int(std::ceil((w.top - w.condition) / 10.0));
    if (missing <= 0) return {};
    std::vector<Stack> c = {{"apoc_steel", std::max(1, missing / 2)}};
    if (engine_like) c.push_back({"apoc_lubricant", std::max(1, missing / 3)});
    else c.push_back({"apoc_scrap_metal", missing});
    return c;
}
inline void repair(Wear& w) {
    w.condition = w.top;
    w.top = std::max(20.0, w.top - 5);
    ++w.repairs;
}

// ------------------------------------------------------------------ gathering
// The ore field: random per world (Nate: random spots are key for exploration). The map is cut into 96 m cells;
// about one in seven holds a small outcrop deposit of one kind, richest at its centre. Quarries are separate and
// rare (Nate 2026-12-09: they were only near the start): one chance per 2 km square over the whole map, placed on
// land, three times as rich and guarded (the mod spawns a pack of zombies there the first time someone digs).
enum class Ore { None, Iron, Copper, Coal, Sand, Oil };
inline constexpr const char* kOreNames[] = {"none", "iron", "copper", "coal", "sand", "oil"};
struct Deposit { Ore ore = Ore::None; double richness = 0; bool quarry = false; double cx = 0, cz = 0; int64_t cell_x = 0, cell_z = 0; };
inline constexpr double kOreCell = 96.0, kQuarryCell = 2000.0, kQuarryRadius = 40.0, kQuarryChance = 0.5;

// Which world tiles are land (the stock map: rom/data/tiles/0/tile_<x>_<z>_<t>.json, a grid of triangles; a tile
// with no file is ocean, see docs map-format). Filled once from the tile files; until then everything counts as land.
struct LandMap {
    static constexpr int kW = 160, kH = 150;
    std::vector<uint8_t> bits = std::vector<uint8_t>(size_t(kW) * kH * 2, 0);
    bool loaded = false;
    int land_tiles = 0;
    static bool tile_of(double x, double z, int& tx, int& tz, int& t) {
        const double b = z / (256.0 * std::sqrt(3.0)), a = (x - 256.0 * b) / 512.0;
        tx = int(std::floor(a)); tz = int(std::floor(b));
        t = (a - tx) + (b - tz) > 1.0 ? 1 : 0;
        return tx >= 0 && tz >= 0 && tx < kW && tz < kH;
    }
    void set(int tx, int tz, int t) { if (tx >= 0 && tz >= 0 && tx < kW && tz < kH && (t == 0 || t == 1)) { bits[(size_t(tz) * kW + tx) * 2 + t] = 1; ++land_tiles; } }
    bool is_land(double x, double z) const {
        if (!loaded) return true;
        int tx, tz, t;
        return tile_of(x, z, tx, tz, t) && bits[(size_t(tz) * kW + tx) * 2 + t];
    }
    // The map's extent in metres (x, z), for listing every quarry.
    static double max_x() { return 512.0 * kW + 256.0 * kH; }
    static double max_z() { return 256.0 * std::sqrt(3.0) * kH; }
};
inline LandMap& land() { static LandMap m; return m; }

// The quarry of one 2 km square, if it has one: a few tries at a spot on land, at least 300 m inside the square.
inline Deposit quarry_in(int32_t seed, int64_t qx, int64_t qz) {
    Deposit d;
    uint64_t h = mix(uint64_t(uint32_t(seed)) * 0x9e3779b97f4a7c15ull ^ mix(uint64_t(qx) * 83492791ull ^ uint64_t(qz) * 2654435761ull ^ 0x51ull));
    if (unit(h) >= kQuarryChance) return d;
    for (int tryn = 0; tryn < 8; ++tryn) {
        uint64_t k = mix(h ^ uint64_t(tryn + 1) * 0x2545f4914f6cdd1dull);
        double x = (double(qx) + 0.15 + 0.7 * unit(mix(k ^ 1))) * kQuarryCell, z = (double(qz) + 0.15 + 0.7 * unit(mix(k ^ 2))) * kQuarryCell;
        if (!land().is_land(x, z)) continue;
        static const Ore kinds[] = {Ore::Iron, Ore::Iron, Ore::Copper, Ore::Coal, Ore::Coal, Ore::Sand, Ore::Oil};
        d.ore = kinds[mix(k ^ 3) % 7];
        d.quarry = true; d.cx = x; d.cz = z; d.cell_x = qx; d.cell_z = qz;
        return d;
    }
    return d;
}
inline Deposit deposit_at(int32_t seed, double x, double z) {
    {   // a quarry here?
        int64_t qx = int64_t(std::floor(x / kQuarryCell)), qz = int64_t(std::floor(z / kQuarryCell));
        Deposit q = quarry_in(seed, qx, qz);
        double dist = q.ore == Ore::None ? 1e18 : std::hypot(x - q.cx, z - q.cz);
        if (dist < kQuarryRadius) { q.richness = std::max(0.0, 1.0 - dist / kQuarryRadius) * 3.0; if (q.richness <= 0) q.ore = Ore::None; return q; }
    }
    Deposit d;
    d.cell_x = int64_t(std::floor(x / kOreCell)); d.cell_z = int64_t(std::floor(z / kOreCell));
    uint64_t h = mix(uint64_t(uint32_t(seed)) * 0x100000001b3ull ^ mix(uint64_t(d.cell_x) * 73856093ull ^ uint64_t(d.cell_z) * 19349663ull));
    if (h % 7 != 0) return d;
    uint64_t k = mix(h);
    static const Ore kinds[] = {Ore::Iron, Ore::Iron, Ore::Copper, Ore::Coal, Ore::Coal, Ore::Sand, Ore::Oil};
    d.ore = kinds[k % 7];
    d.cx = (double(d.cell_x) + 0.25 + 0.5 * unit(mix(k ^ 1))) * kOreCell;
    d.cz = (double(d.cell_z) + 0.25 + 0.5 * unit(mix(k ^ 2))) * kOreCell;
    double dist = std::hypot(x - d.cx, z - d.cz);
    d.richness = std::max(0.0, 1.0 - dist / 24.0);
    if (d.richness <= 0) d.ore = Ore::None;
    return d;
}
// Every quarry whose centre lies within `radius` metres of (x, z), at full richness.
inline std::vector<Deposit> quarries_near(int32_t seed, double x, double z, double radius) {
    std::vector<Deposit> out;
    int64_t x0 = int64_t(std::floor((x - radius) / kQuarryCell)), x1 = int64_t(std::floor((x + radius) / kQuarryCell));
    int64_t z0 = int64_t(std::floor((z - radius) / kQuarryCell)), z1 = int64_t(std::floor((z + radius) / kQuarryCell));
    for (int64_t cx = x0; cx <= x1; ++cx)
        for (int64_t cz = z0; cz <= z1; ++cz) {
            Deposit d = quarry_in(seed, cx, cz);
            if (d.ore == Ore::None || std::hypot(d.cx - x, d.cz - z) > radius) continue;
            d.richness = 3.0;
            out.push_back(d);
        }
    return out;
}
// Every quarry on the map: the AnyMap pins (Nate 2026-12-09: show the quarries on the map, all of them).
inline std::vector<Deposit> all_quarries(int32_t seed) {
    std::vector<Deposit> out;
    for (int64_t cx = 0; cx * kQuarryCell < LandMap::max_x(); ++cx)
        for (int64_t cz = 0; cz * kQuarryCell < LandMap::max_z(); ++cz) {
            Deposit d = quarry_in(seed, cx, cz);
            if (d.ore != Ore::None) { d.richness = 3.0; out.push_back(d); }
        }
    return out;
}
inline const char* ore_item(Ore o) {
    switch (o) {
        case Ore::Iron: return "apoc_iron_ore"; case Ore::Copper: return "apoc_copper_ore"; case Ore::Coal: return "apoc_coal";
        case Ore::Sand: return "apoc_sand"; case Ore::Oil: return "apoc_crude_oil"; default: return "";
    }
}

// One swing at rock or ground. Every rock swing gives a little stone; a swing inside a deposit gives its ore.
inline std::vector<Stack> mine_swing(Tool tool, const Deposit& d, uint64_t roll) {
    std::vector<Stack> out;
    if (tool != Tool::Pickaxe && tool != Tool::Sledge) return out;
    Rng g(roll);
    double stone_chance = tool == Tool::Sledge ? 0.8 : 0.5;
    if (g.real() < stone_chance) out.push_back({"apoc_stone", tool == Tool::Sledge ? 2 : 1});
    if (d.ore != Ore::None) {
        double ore_chance = std::min(0.95, 0.35 * d.richness * (tool == Tool::Pickaxe ? 1.4 : 0.6));
        if (d.ore == Ore::Oil) ore_chance *= 0.5;   // oil seeps: dig to find a pocket
        if (g.real() < ore_chance) out.push_back({ore_item(d.ore), 1 + (d.richness > 1.5 && g.real() < 0.5 ? 1 : 0)});
    }
    return out;
}

// Trees: chops to fell depend on its size (read from where it was hit), axes chop 1, chainsaws 3. A felled tree
// gives logs (big trees) or straight planks (small ones), plus latex now and then, and grows back after
// kTreeRegrowDays in-game days. The tree stays standing until its tile loads again: then every PC drops felled
// trees out of the tile's vegetation list (felled_hits below; the game builds trees from that list, unproven).
inline constexpr int64_t kTreeRegrowDays = 3;
struct TreeYield { int chops = 0; std::vector<Stack> felled; };
inline TreeYield tree_size(uint64_t tree_key) {
    TreeYield t;
    int size = int(mix(tree_key) % 3);   // 0 small, 1 medium, 2 big
    t.chops = 4 + size * 4;
    if (size == 0) t.felled = {{"apoc_planks", 3}};
    else if (size == 1) t.felled = {{"apoc_log", 2}};
    else t.felled = {{"apoc_log", 4}};
    if ((mix(tree_key ^ 9) % 4) == 0) t.felled.push_back({"apoc_latex", 2});
    return t;
}
inline int chop_power(Tool t) { return t == Tool::Chainsaw ? 3 : t == Tool::Axe ? 1 : 0; }
// The tree a hit belongs to: hits within about 1.5 m (on the ground plane) are the same trunk.
inline uint64_t tree_key(int32_t seed, double x, double z) {
    int64_t gx = int64_t(std::floor(x / 1.5)), gz = int64_t(std::floor(z / 1.5));
    return mix(uint64_t(uint32_t(seed)) ^ mix(uint64_t(gx) * 0x9e3779b1ull ^ uint64_t(gz) * 0x85ebca6bull));
}

// Salvage: one swing at a vehicle (a wreck, an abandoned building, your own car if you insist). Each vehicle has a
// salvage budget by its size; when it runs out the wreck is stripped. Noise in metres pulls zombies in.
struct SalvageHit { std::vector<Stack> got; double noise = 0; int cost = 1; bool part_back = false; };
inline SalvageHit salvage_swing(Tool tool, uint64_t roll, int budget_left) {
    SalvageHit s;
    if (budget_left <= 0) return s;
    Rng g(roll);
    switch (tool) {
        case Tool::Wrench:   // slow, quiet, every 6th hit pulls a part loose (worn)
            s.noise = 8; s.cost = 1;
            if (g.real() < 0.35) s.got.push_back({"apoc_scrap_metal", 1});
            if (g.real() < 0.17) s.part_back = true;
            if (g.real() < 0.12) s.got.push_back({"apoc_wiring", 1});
            break;
        case Tool::Grinder:
            s.noise = 45; s.cost = 2;
            s.got.push_back({"apoc_scrap_metal", 2});
            if (g.real() < 0.3) s.got.push_back({"apoc_steel", 1});
            if (g.real() < 0.2) s.got.push_back({"apoc_copper", 1});
            if (g.real() < 0.08) s.got.push_back({"apoc_aluminium", 1});
            break;
        case Tool::Torch:
            s.noise = 20; s.cost = 3;
            s.got.push_back({"apoc_steel", 1});
            s.got.push_back({"apoc_scrap_metal", 2});
            if (g.real() < 0.15) s.got.push_back({"apoc_aluminium", 1});
            break;
        case Tool::PryBar:
            s.noise = 12; s.cost = 1;
            if (g.real() < 0.5) s.got.push_back({"apoc_scrap_metal", 1});
            if (g.real() < 0.15) s.got.push_back({"apoc_glass", 1});
            if (g.real() < 0.15) s.got.push_back({"apoc_rubber", 1});
            if (g.real() < 0.10) s.got.push_back({"apoc_plastic", 1});
            if (g.real() < 0.10) s.got.push_back({"apoc_crude_oil", 1});   // siphoned from a tank
            break;
        default: break;
    }
    return s;
}
inline int salvage_budget(int component_count) { return std::max(8, std::min(400, component_count * 2)); }

// ------------------------------------------------------------------ loot weights
// Overhaul mode (the default): finished mechanical parts and guns are rarer (you craft or repair them), materials
// and blueprints show up, building blocks and food stay as they are. Vanilla mode leaves every weight alone.
inline double loot_factor(const Entry& e, bool overhaul) {
    if (!overhaul) return 1.0;
    if (e.id.rfind("apoc_", 0) == 0) return 1.0;
    if (e.part) {
        if (e.category == "engine" || e.category == "aircraft" || e.category == "weapon") return 0.35;
        if (wears(e)) return 0.5;
        if (e.category == "sensor" || e.category == "data" || e.category == "radio") return 0.6;
        return 1.0;
    }
    if (e.cls.rfind("gun_", 0) == 0 && !contains(e.cls, "magazine")) return 0.5;
    if (e.cls == "ammo_box") return 0.6;
    return 1.0;
}

// ------------------------------------------------------------------ bunkers
// Bunker loot (dungeon tiles) gets the bunker-only materials and blueprints added, more the deeper the room.
inline std::vector<Stack> bunker_bonus(uint64_t roll, int depth, bool vault) {
    std::vector<Stack> out;
    Rng g(roll);
    if (vault) {
        out.push_back({"apoc_blueprint", 2 + g.range(0, 1)});
        out.push_back({"apoc_military_alloy", 2 + g.range(0, 2)});
        out.push_back({"apoc_circuit_core", 1 + g.range(0, 2)});
        out.push_back({"apoc_power_cell", 1 + g.range(0, 1)});
        return out;
    }
    double c = 0.08 + 0.04 * std::min(depth, 6);
    if (g.real() < c) out.push_back({"apoc_blueprint", 1});
    if (g.real() < c * 0.8) out.push_back({"apoc_military_alloy", 1});
    if (g.real() < c * 0.6) out.push_back({"apoc_circuit_core", 1});
    if (g.real() < c * 0.4) out.push_back({"apoc_power_cell", 1});
    if (g.real() < 0.3) out.push_back({"apoc_gunpowder", g.range(2, 6)});
    return out;
}

// ------------------------------------------------------------------ zombies
// New kinds are copies of stock kinds with new stats (Nate: new types and tougher versions; no scaling by days).
struct ZombieVariant { const char* id; const char* name; const char* base; double health, speed, damage, spawn; };
inline constexpr ZombieVariant kZombies[] = {
    {"apoc_armoured", "Armoured", "basic", 2.6, 0.85, 1.3, 0.25},
    {"apoc_screamer", "Screamer", "fast", 0.7, 1.2, 0.6, 0.15},
    {"apoc_crawler", "Crawler", "basic", 0.8, 0.6, 1.2, 0.3},
    {"apoc_bloater", "Bloater", "acid", 1.6, 0.7, 1.5, 0.15},
    {"apoc_brute", "Brute", "basic", 1.8, 1.0, 1.6, 0.2},
};
inline constexpr int kZombieCount = int(sizeof(kZombies) / sizeof(kZombies[0]));
inline constexpr double kBossHealth = 6.0;   // the bunker command centre's guardian (a scaled Armoured)

// ------------------------------------------------------------------ farming
struct Crop { const char* id; double days; int yield; double water_per_day; };
inline constexpr Crop kCrops[] = {
    {"apoc_potato", 3.0, 6, 1}, {"apoc_corn", 4.0, 5, 1.5}, {"apoc_tomato", 2.5, 5, 1.5}, {"apoc_wheat", 3.5, 8, 1},
};
inline const Crop* crop(const std::string& id) { for (const auto& c : kCrops) if (id == c.id) return &c; return nullptr; }
struct Plot { std::string crop; double planted_day = -1; double water = 0; double grown = 0; bool dead = false; };
// Growth per in-game day: full speed while watered, half when dry; dry for two days kills it.
inline void plot_tick(Plot& p, double days, bool raining) {
    const Crop* c = crop(p.crop);
    if (!c || p.dead || p.grown >= 1) return;
    if (raining) p.water = std::min(3.0, p.water + days * 4);
    p.water -= c->water_per_day * days;
    if (p.water < -2.0 * c->water_per_day) { p.dead = true; return; }
    double speed = p.water > 0 ? 1.0 : 0.5;
    p.grown = std::min(1.0, p.grown + speed * days / c->days);
}
inline int harvest(const Plot& p) { const Crop* c = crop(p.crop); return c && !p.dead && p.grown >= 1 ? c->yield : 0; }

// ------------------------------------------------------------------ the body (cold, sickness, food)
// The game's own survival rates scaled (Nate: farming, cooking, cold and sickness in the first build, made more
// dramatic). Lower seconds = the bar fills faster.
struct BodyProfile { double hunger, thirst, infection, cold, hot, blood; };
inline BodyProfile body_profile(bool overhaul) {
    if (!overhaul) return {1, 1, 1, 1, 1, 1};
    return {0.75, 0.7, 0.8, 0.6, 0.8, 1.0};
}
// Raw food and unboiled water can make you sick (adds infection); cooked meals and boiled water never do.
inline double sickness_chance(const std::string& id, const std::string& cls) {
    if (id.rfind("apoc_", 0) == 0) return id == "apoc_potato" || id == "apoc_corn" ? 0.05 : 0.0;
    if (contains(id, "meat") && !contains(id, "cooked")) return 0.35;
    if (cls == "drink" && contains(id, "water")) return 0.1;
    return 0;
}

// ------------------------------------------------------------------ JSON entries
// Rewrites one stock entry (its JSON text, every field kept) with new fields: replaced where they exist, added
// where they don't. Values are raw JSON. Returns "" when the text isn't one JSON object.
inline std::string clone_entry(const std::string& entry, const std::vector<std::pair<std::string, std::string>>& fields) {
    assetjson::Value v;
    try { v = assetjson::Parser(entry).parse(); } catch (const std::exception&) { return {}; }
    if (v.kind != 'o' || entry.empty() || entry.back() != '}') return {};
    struct Edit { size_t begin, end; std::string text; };
    std::vector<Edit> edits;
    std::string added;
    for (const auto& [key, value] : fields) {
        auto it = v.object.find(key);
        if (it != v.object.end()) edits.push_back({it->second.begin, it->second.end, value});
        else added += ", \"" + key + "\": " + value;
    }
    std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin > b.begin; });
    std::string out = entry;
    for (const auto& e : edits) out.replace(e.begin, e.end - e.begin, e.text);
    out.insert(out.size() - 1, added);
    try { assetjson::Parser(out).parse(); } catch (const std::exception&) { return {}; }
    return out;
}
// Gives an item entry its own look: mesh_file, every dynamic mesh pointed at `hidden` (kept, so code that looks a
// dynamic mesh up by id still finds it, but the template's moving parts don't show) and the floor physics box set
// to the model's bounds. Returns "" when the text isn't one JSON object.
inline std::string with_look(const std::string& entry, const std::string& mesh, const std::string& hidden, const double lo[3], const double hi[3]) {
    assetjson::Value v;
    try { v = assetjson::Parser(entry).parse(); } catch (const std::exception&) { return {}; }
    if (v.kind != 'o' || entry.empty() || entry.back() != '}') return {};
    struct Edit { size_t begin, end; std::string text; };
    std::vector<Edit> edits;
    std::string added;
    auto q = [](const std::string& s) { std::string o = "\""; for (char c : s) o += c == '\\' ? '/' : c; return o + "\""; };
    auto mf = v.object.find("mesh_file");
    if (mf != v.object.end()) edits.push_back({mf->second.begin, mf->second.end, q(mesh)}); else added += ", \"mesh_file\": " + q(mesh);
    for (const auto& d : v.get("meshes_dynamic").array) {
        auto it = d.object.find("mesh_file");
        if (d.kind == 'o' && it != d.object.end()) edits.push_back({it->second.begin, it->second.end, q(hidden)});
    }
    auto vec = [](const double* p) { char b[96]; std::snprintf(b, sizeof b, "[%.4f, %.4f, %.4f]", p[0], p[1], p[2]); return std::string(b); };
    const assetjson::Value& floor = v.get("floor");
    if (floor.kind == 'o')
        for (const auto& [key, p] : {std::pair<const char*, const double*>{"physics_min", lo}, {"physics_max", hi}}) {
            auto it = floor.object.find(key);
            if (it != floor.object.end()) edits.push_back({it->second.begin, it->second.end, vec(p)});
        }
    std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin > b.begin; });
    std::string out = entry;
    for (const auto& e : edits) out.replace(e.begin, e.end - e.begin, e.text);
    out.insert(out.size() - 1, added);
    try { assetjson::Parser(out).parse(); } catch (const std::exception&) { return {}; }
    return out;
}
inline std::string quoted(const std::string& s) {
    std::string q = "\"";
    for (char c : s) { if (c == '"' || c == '\\') q += '\\'; q += c; }
    return q + "\"";
}
inline std::string tier_text(int tier, double spawn) { return std::to_string(spawn > 0 ? tier : 99); }
inline std::string spawn_text(double spawn) { char b[32]; std::snprintf(b, sizeof b, "%.4f", spawn); return b; }

inline std::string material_entry(const std::string& ammo_template, const Material& m) {
    return clone_entry(ammo_template, {
        {"id", quoted(m.id)}, {"name", quoted(m.name)}, {"description", quoted(m.text)},
        {"category", m.kind == MatKind::Crop || m.kind == MatKind::Meal ? "\"food\"" : "\"miscellaneous\""},
        {"gun_magazine_capacity", std::to_string(m.stack)},
        {"tech_tier", tier_text(m.tier, m.spawn)}, {"spawn_probability", spawn_text(m.spawn)}, {"loot_group", quoted(m.loot_group)},
    });
}
inline std::string tool_entry(const std::string& tmpl, const ToolDef& t) {
    return clone_entry(tmpl, {
        {"id", quoted(t.id)}, {"name", quoted(t.name)}, {"description", quoted(t.text)},
        {"tech_tier", tier_text(t.tier, t.spawn)}, {"spawn_probability", spawn_text(t.spawn)}, {"loot_group", quoted(t.loot_group)},
    });
}
inline std::string gun_entry(const std::string& tmpl, const GunDef& g) {
    return clone_entry(tmpl, {
        {"id", quoted(g.id)}, {"name", quoted(g.name)}, {"description", quoted(g.text)},
        {"tech_tier", "99"}, {"spawn_probability", "0.0"},
    });
}

// A placed part: a compass_sensor clone (the AnyLaser / GpsPart route) of the given size, no data channels but
// the class's own. Benches carry the "port" surfaces so they can be bolted to a truck (mobile workshop).
inline std::string part_entry(const PartDef& p, const std::string& mesh_path) {
    char zone[96];
    std::snprintf(zone, sizeof zone, "[%d, %d, %d]", std::max(0, p.cells[0] - 1), std::max(0, p.cells[1] - 1), std::max(0, p.cells[2] - 1));
    const char* category = p.kind == PartKind::Base ? "building" : p.kind == PartKind::Bench ? "storage" : "electric";
    return std::string("    {\n      \"id\": ") + quoted(p.id) + ",\n      \"name\": " + quoted(p.name) +
           ",\n      \"description\": " + quoted(p.text) + R"(,
      "class": "compass_sensor",
      "zones": [{"bounds_max": )" + zone + R"(}],
      "interaction_zones": [],
      "surfaces": [
        {"dir": 0, "gender": 2, "type": "port"},
        {"dir": 1, "gender": 2, "type": "port"},
        {"dir": 2, "gender": 2, "type": "port"},
        {"dir": 3, "gender": 2, "type": "port"},
        {"dir": 4, "gender": 2, "type": "port"},
        {"dir": 5, "gender": 2, "type": "port"}
      ],
      "logic_nodes": [],
      "mesh_static": {"mesh_path": )" + quoted(mesh_path) + R"(},
      "meshes_dynamic": [],
      "category": ")" + category + R"(",
      "tags_generated": "port,",
      "inspection_geometry": [],
      "mateable_port_types": )" + std::to_string(port_types(p)) + R"(,
      "data_descriptors": [{"type": "type_f64_output", "name": "north_angle"}],
      "tech_tier": )" + tier_text(p.tier, p.spawn) + R"(,
      "spawn_probability": )" + spawn_text(p.spawn) + R"(,
      "loot_group": ")" + (p.kind == PartKind::Base ? "construction" : "mechanical") + R"(",
      "constraint_orientations": [[1, 0, 0, 0, 1, 0, 0, 0, 1]],
      "force_emitter_element_rotor": {"blades": []},
      "liquid_pump_wattage": 1000.0,
      "liquid_pump_max_output_rps": 50.0,
      "gas_pump_wattage": 1000.0,
      "gas_pump_max_output_rps": 50.0
    })";
}

// ------------------------------------------------------------------ saved world state
// One text file per world seed (AnyAPI and Modding/mods/AnyApocalypse/worlds/<seed>.txt), line based so it can be
// read and fixed by hand: "key value..." lines; unknown lines are kept out (forward compatible).
struct TreeState { uint64_t key; int chops; int64_t felled_day; double x = 0, z = 0; bool spot = false; };   // spot: x, z is where it fell
// The input and output slots of one bench (the mod's own slots, backed by the world file, not game items).
inline constexpr int kBenchSlots = 4;
struct BenchStore { std::vector<Stack> in, out; };
// One steam part's own state (anyapocalypse_steam.h): what the game's contents don't hold.
struct SteamState {
    double fuel_mj = 0;        // firebox: fuel loaded, in MJ
    double damper = 1;         // firebox: air damper 0..1
    double fire = 0;           // firebox: how well the fire is going 0..1
    double throttle = 0.5;     // engine: regulator 0..1
    double governor = 0;       // engine: governed speed in rev/s, 0 = off
    double water_c = 20;       // boiler: water temperature
    double metal_c = 20;       // boiler: crown sheet temperature (dry firing)
    int burnt = 0;             // boiler: burnt out by dry firing, needs a repair
};
// One water part's own state (anyapocalypse_water.h): the water itself is the game's content.
struct WaterState {
    int steady = 0;            // well: "Pump steadily" on
    double supply = -1;        // town water point: litres left (-1 = untouched, full)
};
struct WorldState {
    int version = 1;
    bool overhaul = true;            // false = vanilla loot (Nate: a toggle so servers can pick)
    Knowledge knowledge;
    std::map<uint64_t, TreeState> trees;
    std::map<std::string, int> salvage_used;    // vehicle key -> budget spent
    std::map<std::string, Wear> wear;           // part key -> wear
    std::map<std::string, Plot> plots;          // planter key -> plot
    std::map<std::string, double> fuel;         // generator/forge/stove key -> seconds of fuel left
    std::set<std::string> quarries_guarded;     // quarry cells already spawned
    std::map<std::string, BenchStore> stores;   // bench key -> its slots
    std::map<std::string, SteamState> steam;    // steam part key -> its state
    std::map<std::string, WaterState> water;    // water part / town water point key -> its state
    int64_t day = 0;
};

inline std::string save_text(const WorldState& w) {
    std::ostringstream o;
    o << "anyapocalypse " << w.version << "\n";
    o << "overhaul " << (w.overhaul ? 1 : 0) << "\n";
    o << "day " << w.day << "\n";
    for (const auto& k : w.knowledge.known) o << "known " << k << "\n";
    for (const auto& [k, n] : w.knowledge.crafted) o << "crafted " << k << " " << n << "\n";
    for (const auto& [k, t] : w.trees) {
        o << "tree " << k << " " << t.chops << " " << t.felled_day;
        if (t.spot) { char b[64]; std::snprintf(b, sizeof b, " %.2f %.2f", t.x, t.z); o << b; }
        o << "\n";
    }
    for (const auto& [k, n] : w.salvage_used) o << "salvage " << k << " " << n << "\n";
    for (const auto& [k, x] : w.wear) {
        char b[160];
        std::snprintf(b, sizeof b, " %d %.3f %.3f %d %.4f", int(x.quality), x.condition, x.top, x.repairs, x.hours);
        o << "wear " << k << b << "\n";
    }
    for (const auto& [k, p] : w.plots) {
        char b[160];
        std::snprintf(b, sizeof b, " %.4f %.4f %.4f %d", p.planted_day, p.water, p.grown, p.dead ? 1 : 0);
        o << "plot " << k << " " << (p.crop.empty() ? "-" : p.crop) << b << "\n";
    }
    for (const auto& [k, s] : w.fuel) { char b[64]; std::snprintf(b, sizeof b, " %.2f", s); o << "fuel " << k << b << "\n"; }
    for (const auto& q : w.quarries_guarded) o << "quarry " << q << "\n";
    for (const auto& [k, x] : w.steam) {
        char b[200];
        std::snprintf(b, sizeof b, " %.3f %.3f %.3f %.3f %.2f %.2f %.2f %d", x.fuel_mj, x.damper, x.fire, x.throttle, x.governor, x.water_c, x.metal_c, x.burnt);
        o << "steam " << k << b << "\n";
    }
    for (const auto& [k, x] : w.water) {
        char b[96];
        std::snprintf(b, sizeof b, " %d %.3f", x.steady, x.supply);
        o << "water " << k << b << "\n";
    }
    for (const auto& [k, st] : w.stores) {
        if (st.in.empty() && st.out.empty()) continue;
        o << "store " << k << " " << (st.in.empty() ? "-" : stacks_text(st.in)) << " " << (st.out.empty() ? "-" : stacks_text(st.out)) << "\n";
    }
    return o.str();
}
inline WorldState load_text(const std::string& text) {
    WorldState w;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream l(line);
        std::string key;
        l >> key;
        if (key == "overhaul") { int v = 1; l >> v; w.overhaul = v != 0; }
        else if (key == "day") l >> w.day;
        else if (key == "known") { std::string k; l >> k; if (!k.empty()) w.knowledge.known.insert(k); }
        else if (key == "crafted") { std::string k; int n = 0; l >> k >> n; if (!k.empty()) w.knowledge.crafted[k] = n; }
        else if (key == "tree") {
            TreeState t{}; l >> t.key >> t.chops >> t.felled_day;
            if (!l) continue;
            double x = 0, z = 0;
            if (l >> x >> z) { t.x = x; t.z = z; t.spot = true; }
            w.trees[t.key] = t;
        }
        else if (key == "salvage") { std::string k; int n = 0; l >> k >> n; if (!k.empty()) w.salvage_used[k] = n; }
        else if (key == "wear") { std::string k; Wear x; int q = 2; l >> k >> q >> x.condition >> x.top >> x.repairs >> x.hours; x.quality = Quality(std::max(0, std::min(4, q))); if (l) w.wear[k] = x; }
        else if (key == "plot") { std::string k, c; Plot p; int dead = 0; l >> k >> c >> p.planted_day >> p.water >> p.grown >> dead; p.crop = c == "-" ? "" : c; p.dead = dead != 0; if (l) w.plots[k] = p; }
        else if (key == "fuel") { std::string k; double s = 0; l >> k >> s; if (!k.empty()) w.fuel[k] = s; }
        else if (key == "steam") {
            std::string k; SteamState x; l >> k >> x.fuel_mj >> x.damper >> x.fire >> x.throttle >> x.governor >> x.water_c >> x.metal_c >> x.burnt;
            if (!k.empty() && l) w.steam[k] = x;
        }
        else if (key == "water") {
            std::string k; WaterState x; l >> k >> x.steady >> x.supply;
            if (!k.empty() && l) w.water[k] = x;
        }
        else if (key == "quarry") { std::string q; l >> q; if (!q.empty()) w.quarries_guarded.insert(q); }
        else if (key == "store") {
            std::string k, in, out; l >> k >> in >> out;
            if (k.empty() || in.empty() || out.empty()) continue;
            BenchStore& st = w.stores[k];
            if (in != "-") st.in = parse_stacks(in);
            if (out != "-") st.out = parse_stacks(out);
            if (st.in.size() > size_t(kBenchSlots)) st.in.resize(size_t(kBenchSlots));
            if (st.out.size() > size_t(kBenchSlots)) st.out.resize(size_t(kBenchSlots));
        }
    }
    return w;
}

// Recipes the crew knows from the start: every recipe that needs no blueprint.
// Fuel a bench or generator burns, in seconds per item.
inline double fuel_seconds(const std::string& id, Fuel f) {
    if (f == Fuel::Diesel) return id == "apoc_diesel" ? 1800 : id == "apoc_biofuel" ? 1200 : 0;
    if (id == "apoc_coal") return f == Fuel::Wood ? 0 : 900;
    if (id == "apoc_charcoal") return 600;
    if (f == Fuel::Coal) return 0;
    if (id == "apoc_log") return 480;
    if (id == "apoc_planks") return 120;
    return 0;
}
// The Forge and Stove burn wood, charcoal or coal (Nate picked tiered fuel).
inline double bench_fuel_seconds(const std::string& id) {
    if (id == "apoc_coal") return 900;
    if (id == "apoc_charcoal") return 600;
    if (id == "apoc_log") return 480;
    if (id == "apoc_planks") return 120;
    return 0;
}
// Generator noise in metres (pulls zombies to your base).
inline double generator_noise(Fuel f) { return f == Fuel::Wood ? 50 : f == Fuel::Coal ? 40 : 25; }

// ------------------------------------------------------------------ bench menus: slots, what a player looks at
// Puts up to `count` of `id` into the slots (fills a stack of the same thing first, then an empty slot). The slots
// are counts the host keeps, so a slot holds any amount (`stack_max`). Returns how many went in.
inline int slots_add(std::vector<Stack>& slots, const std::string& id, int count, int max_slots = kBenchSlots, int stack_max = 999) {
    if (id.empty() || count <= 0) return 0;
    int added = 0;
    for (auto& st : slots) {
        if (st.id != id || st.count >= stack_max) continue;
        int n = std::min(count - added, stack_max - st.count);
        st.count += n; added += n;
        if (added >= count) return added;
    }
    while (added < count && int(slots.size()) < max_slots) {
        int n = std::min(count - added, stack_max);
        slots.push_back({id, n});
        added += n;
    }
    return added;
}
// Takes up to `count` out of slot `index` (the slot goes when it empties). Returns how many came out.
inline int slots_take(std::vector<Stack>& slots, int index, int count) {
    if (index < 0 || index >= int(slots.size()) || count <= 0) return 0;
    int n = std::min(count, slots[size_t(index)].count);
    slots[size_t(index)].count -= n;
    if (slots[size_t(index)].count <= 0) slots.erase(slots.begin() + index);
    return n;
}
// Slot `i` as a crafting "have": its item id is -(1 + i), so a plan can tell slot takes from inventory takes.
inline int32_t slot_item_id(int i) { return -1 - i; }
inline int slot_of_item_id(int32_t item_id) { return item_id < 0 ? int(-1 - item_id) : -1; }
inline std::vector<Have> slot_haves(const std::vector<Stack>& slots) {
    std::vector<Have> h;
    for (int i = 0; i < int(slots.size()); ++i) h.push_back({slots[size_t(i)].id, "", slots[size_t(i)].count, slot_item_id(i)});
    return h;
}
// Does a bench take this thing into its input slots: an input of one of its known recipes (fuel goes in the fuel slot).
template <class Knows> inline bool bench_accepts(const std::vector<Recipe>& recipes, Bench b, const std::string& id, Knows&& knows) {
    for (const auto& r : recipes) {
        if (r.bench != b || !knows(r)) continue;
        for (const auto& in : r.inputs) if (input_matches(in.id, id, "")) return true;
    }
    return false;
}

// What a player looks at: the placed part nearest the view ray (within its radius of the ray, 0.3 to `reach`
// metres ahead). -1 if none. Positions are part origins, so the radius is generous (half the part plus 0.6 m).
struct Target { double x, y, z, radius; };
inline int pick_target(const std::vector<Target>& t, const double eye[3], const double dir[3], double reach = 4.5) {
    double len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(len > 1e-6)) return -1;
    double d[3] = {dir[0] / len, dir[1] / len, dir[2] / len};
    int best = -1; double best_score = 1e18;
    for (int i = 0; i < int(t.size()); ++i) {
        double v[3] = {t[size_t(i)].x - eye[0], t[size_t(i)].y - eye[1], t[size_t(i)].z - eye[2]};
        double along = v[0] * d[0] + v[1] * d[1] + v[2] * d[2];
        if (along < 0.3 || along > reach) continue;
        double p[3] = {v[0] - d[0] * along, v[1] - d[1] * along, v[2] - d[2] * along};
        double perp = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
        double r = std::max(0.4, t[size_t(i)].radius);
        if (perp > r) continue;
        double score = perp / r + along * 0.05;
        if (score < best_score) { best_score = score; best = i; }
    }
    return best;
}
// A part's look radius from its size in cells.
inline double part_radius(const PartDef& p) { return 0.5 * std::max(p.cells[0], std::max(p.cells[1], p.cells[2])) * cell_metres() + 0.6; }

// ------------------------------------------------------------------ felled trees and the vegetation list
// Felled trees still down (not grown back) that know where they fell.
struct Spot { double x, z; };
inline std::vector<Spot> felled_spots(const WorldState& w, int64_t today) {
    std::vector<Spot> out;
    for (const auto& [k, t] : w.trees)
        if (t.spot && t.felled_day > 0 && today < t.felled_day + kTreeRegrowDays) out.push_back({t.x, t.z});
    return out;
}
// Which vegetation positions (x, z pairs) are felled trees: for each spot, the nearest position within `radius`
// metres on the ground plane (the hit is on the bark, the position is the trunk's foot). Sorted, no repeats.
inline constexpr double kTreeHideRadius = 2.0;
inline std::vector<int> felled_hits(const std::vector<Spot>& positions, const std::vector<Spot>& felled, double radius = kTreeHideRadius) {
    std::vector<int> out;
    for (const auto& f : felled) {
        int best = -1; double bd = radius * radius;
        for (int i = 0; i < int(positions.size()); ++i) {
            double dx = positions[size_t(i)].x - f.x, dz = positions[size_t(i)].z - f.z, d = dx * dx + dz * dz;
            if (d <= bd) { bd = d; best = i; }
        }
        if (best >= 0) out.push_back(best);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}
// The felled spots nearest a point, at most `cap` (what the host sends a joiner).
inline std::vector<Spot> nearest_spots(std::vector<Spot> v, double x, double z, size_t cap) {
    if (v.size() > cap) {
        std::nth_element(v.begin(), v.begin() + ptrdiff_t(cap), v.end(), [&](const Spot& a, const Spot& b) {
            return (a.x - x) * (a.x - x) + (a.z - z) * (a.z - z) < (b.x - x) * (b.x - x) + (b.z - z) * (b.z - z);
        });
        v.resize(cap);
    }
    return v;
}


// ------------------------------------------------------------------ the Workshop screen and its wire format
// The host builds one screen per player (its own, and each joiner's at the joiner's position and inventory) as tabs
// and rows; a joiner gets it over the mod's own message line (steam_messages.h) and sends back which row he
// pressed. One format for both, so the host's screen and a joiner's are the same code.
// PutIn: a = carried item id into the open bench's input slots; TakeOut: a = slot, b = 0 input / 1 output.
// Steam: the open steam part's setting a (anyapocalypse_steam.h Setting) to b (percent, or rev/s for the governor).
// WaterSource: the open water part's button a (anyapocalypse_water.h Do) with b (on/off, or the carried item id to fill).
enum class Act : int { None = 0, Craft, Study, Scrap, Repair, Plant, Water, Harvest, Fuel, ToggleLoot, Cancel, PutIn, TakeOut, Steam, WaterSource, Last = WaterSource };
struct Row { std::string label, detail, button; Act act = Act::None; int a = 0, b = 0; bool enabled = true; std::string id; };
struct Tab { std::string name; std::vector<Row> rows; };
struct Screen {
    std::vector<Tab> tabs;
    std::string title, status, footer;
    bool any = false;          // anything to show here (a bench, generator or planter in range, or the hand tab)
    std::string target;        // the placed part the player looks at (its name), empty if none
    int ta = 0, tb = 0;        // its vehicle and component id
    bool panel = false;        // this screen is one part's own menu (opened with the use key), not the Workshop
    bool has_felled = false;   // `felled` came with this message (joiners: felled trees to hide)
    std::vector<Spot> felled;
};
inline constexpr int32_t kChannel = 0x41504F43;   // "APOC": far from the game's channels and AnyCareer's
inline constexpr size_t kMaxMessage = 60 * 1024;
inline std::string clean(const std::string& s) {
    std::string o;
    for (char c : s) o += (c == '\t' || c == '\n' || c == '\r') ? ' ' : c;
    return o;
}
inline std::string encode_screen(const Screen& s) {
    std::string o = "APOC1 S\n";
    o += "H\t" + clean(s.title) + "\t" + clean(s.status) + "\t" + clean(s.footer) + "\n";
    if (!s.target.empty() || s.panel) o += "L\t" + clean(s.target) + "\t" + std::to_string(s.ta) + "\t" + std::to_string(s.tb) + "\t" + (s.panel ? "1" : "0") + "\n";
    if (s.has_felled) {
        o += "G\n";
        for (const auto& f : s.felled) { if (o.size() > kMaxMessage / 2) break; char b[64]; std::snprintf(b, sizeof b, "F\t%.2f\t%.2f\n", f.x, f.z); o += b; }
    }
    for (const auto& t : s.tabs) {
        o += "T\t" + clean(t.name) + "\n";
        for (const auto& r : t.rows) {
            if (o.size() > kMaxMessage - 512) break;
            o += "R\t" + clean(r.label) + "\t" + clean(r.detail) + "\t" + clean(r.button) + "\t" + std::to_string(int(r.act)) + "\t" +
                 std::to_string(r.a) + "\t" + std::to_string(r.b) + "\t" + (r.enabled ? "1" : "0") + "\t" + clean(r.id) + "\n";
        }
    }
    return o;
}
inline std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> f;
    size_t at = 0;
    while (true) { size_t n = line.find('\t', at); f.push_back(line.substr(at, n == std::string::npos ? std::string::npos : n - at)); if (n == std::string::npos) break; at = n + 1; }
    return f;
}
inline bool decode_screen(const std::string& text, Screen& s) {
    s = Screen{};
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != "APOC1 S") return false;
    while (std::getline(in, line)) {
        auto f = split_tabs(line);
        if (f[0] == "H" && f.size() >= 4) { s.title = f[1]; s.status = f[2]; s.footer = f[3]; }
        else if (f[0] == "L" && f.size() >= 5) { s.target = f[1]; s.ta = std::atoi(f[2].c_str()); s.tb = std::atoi(f[3].c_str()); s.panel = f[4] == "1"; }
        else if (f[0] == "G") s.has_felled = true;
        else if (f[0] == "F" && f.size() >= 3 && s.has_felled) s.felled.push_back({std::atof(f[1].c_str()), std::atof(f[2].c_str())});
        else if (f[0] == "T" && f.size() >= 2) s.tabs.push_back({f[1], {}});
        else if (f[0] == "R" && f.size() >= 9 && !s.tabs.empty()) {
            Row r; r.label = f[1]; r.detail = f[2]; r.button = f[3]; r.act = Act(std::atoi(f[4].c_str())); r.a = std::atoi(f[5].c_str());
            r.b = std::atoi(f[6].c_str()); r.enabled = f[7] == "1"; r.id = f[8];
            s.tabs.back().rows.push_back(std::move(r));
        }
    }
    s.any = !s.tabs.empty();
    return true;
}
// panel, pa, pb: the part menu the player has open (its vehicle and component id), sent with every request.
struct Request { Act act = Act::None; int a = 0, b = 0; bool open = false; float yaw = 0; bool panel = false; int pa = 0, pb = 0; };
inline std::string encode_request(const Request& r) {
    char b[160];
    std::snprintf(b, sizeof b, "APOC1 Q %d %d %d %d %.4f %d %d %d", int(r.act), r.a, r.b, r.open ? 1 : 0, double(r.yaw), r.panel ? 1 : 0, r.pa, r.pb);
    return b;
}
inline bool decode_request(const std::string& t, Request& r) {
    int act = 0, a = 0, b = 0, open = 0, panel = 0, pa = 0, pb = 0; double yaw = 0;
    int n = std::sscanf(t.c_str(), "APOC1 Q %d %d %d %d %lf %d %d %d", &act, &a, &b, &open, &yaw, &panel, &pa, &pb);
    if (n != 5 && n != 8) return false;   // 5: an older joiner (no part menu)
    if (act < 0 || act > int(Act::Last)) return false;
    r.act = Act(act); r.a = a; r.b = b; r.open = open != 0; r.yaw = float(yaw);
    r.panel = n == 8 && panel != 0; r.pa = r.panel ? pa : 0; r.pb = r.panel ? pb : 0;
    return true;
}
// In-game day count from the time of day (0 midnight .. 1): one more day each time it wraps past midnight.
struct DayClock {
    double last = -1; int64_t days = 0;
    void step(double cycle) {
        if (cycle < 0 || cycle >= 1) return;
        if (last >= 0 && cycle + 0.5 < last) ++days;
        last = cycle;
    }
    double now() const { return double(days) + (last < 0 ? 0 : last); }
};

}  // namespace anyapocalypse::logic
