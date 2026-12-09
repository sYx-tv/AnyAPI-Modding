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

inline constexpr const char* kVersion = "0.1.10";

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
    double kg = 1;             // APOC_WEIGHT: one unit's mass (a stack of `stack` weighs stack x kg)
    int bulk_w = 1, bulk_h = 1;   // APOC_WEIGHT: the grid cells a stack takes in an inventory (the item's inventory size)
};
// Stacks are small on purpose (Nate: materials are heavy and get hauled): a backpack holds a few stacks, a truck
// holds the haul. tier = the world loot level it drops at (findable in loot too); spawn 0 = never loot.
inline constexpr Material kMaterials[] = {
    {"apoc_log", "Log", "A cut log. Saw it into planks at a Sawmill, or burn it in a Forge or generator.", 10, 0, "construction", 0.15, MatKind::Raw, 8, 3, 1},
    {"apoc_stone", "Stone", "Broken rock. Used for concrete, forges and walls.", 30, 0, "construction", 0.2, MatKind::Raw, 2, 1, 1},
    {"apoc_iron_ore", "Iron Ore", "Smelt it into Steel at a Forge.", 30, 1, "construction", 0.08, MatKind::Raw, 2.5, 1, 1},
    {"apoc_copper_ore", "Copper Ore", "Smelt it into Copper at a Forge.", 30, 1, "construction", 0.06, MatKind::Raw, 2.5, 1, 1},
    {"apoc_coal", "Coal", "Burns hot. Fuel for the Forge and the Coal Generator, and makes gunpowder.", 30, 1, "construction", 0.1, MatKind::Raw, 1.5, 1, 1},
    {"apoc_sand", "Sand", "Melts into Glass at a Forge. Goes into concrete.", 30, 0, "construction", 0.1, MatKind::Raw, 1.5, 1, 1},
    {"apoc_crude_oil", "Crude Oil", "Refine it into Diesel, Lubricant and Plastic at a Refinery.", 20, 1, "mechanical", 0.05, MatKind::Raw, 4, 2, 2},
    {"apoc_scrap_metal", "Scrap Metal", "Salvaged metal. Melt it into Steel, or use it as is for rough builds.", 40, 0, "mechanical", 0.3, MatKind::Raw, 1.5, 2, 1},
    {"apoc_latex", "Latex", "Sap and old rubber. Makes Rubber at a Refinery.", 30, 0, "mechanical", 0.08, MatKind::Raw, 0.5, 1, 1},
    {"apoc_cloth", "Cloth", "Rags and fibre. Bandages, clothing and bedding.", 40, 0, "clothing", 0.25, MatKind::Raw, 0.2, 1, 1},
    {"apoc_planks", "Planks", "Sawn wood. Workbench builds and wooden base pieces.", 40, 0, "construction", 0.15, MatKind::Processed, 2, 3, 1},
    {"apoc_charcoal", "Charcoal", "Clean fuel for the Forge and generators.", 30, 0, "construction", 0.05, MatKind::Processed, 0.5, 1, 1},
    {"apoc_steel", "Steel", "Bars of steel. Frames, engines, tools and guns.", 30, 1, "mechanical", 0.08, MatKind::Processed, 2, 2, 1},
    {"apoc_copper", "Copper", "Copper bar. Wiring, electronics and cartridge brass.", 30, 1, "electronics", 0.06, MatKind::Processed, 1.5, 1, 1},
    {"apoc_aluminium", "Aluminium", "Light metal from salvage. Engines, aircraft and fine parts.", 30, 2, "mechanical", 0.05, MatKind::Processed, 0.8, 2, 1},
    {"apoc_glass", "Glass", "Panes for windows, lights and gauges.", 30, 1, "construction", 0.05, MatKind::Processed, 1, 2, 1},
    {"apoc_rubber", "Rubber", "Tyres, seals, belts and hoses.", 30, 1, "mechanical", 0.06, MatKind::Processed, 0.8, 2, 1},
    {"apoc_plastic", "Plastic", "Panels, casings and seats.", 30, 1, "mechanical", 0.06, MatKind::Processed, 0.6, 2, 1},
    {"apoc_wiring", "Wiring", "Copper wire in a loom. Anything electric.", 30, 1, "electronics", 0.06, MatKind::Processed, 0.3, 1, 1},
    {"apoc_electronics", "Electronics", "Boards and chips. Sensors, radios, controllers.", 20, 2, "electronics", 0.04, MatKind::Processed, 0.3, 1, 1},
    {"apoc_gunpowder", "Gunpowder", "Makes ammunition.", 40, 2, "ammo", 0.04, MatKind::Processed, 0.2, 1, 1},
    {"apoc_lubricant", "Lubricant", "Oil for engines and gearboxes. Repairs need it.", 20, 1, "mechanical", 0.05, MatKind::Processed, 1, 1, 1},
    // No Petrol item (Nate 2026-12-09: petrol is already in the game, in the stock gas cans).
    {"apoc_diesel", "Diesel", "Refined diesel, in a sealed can. Fill a jerry can at the Refinery.", 10, 2, "mechanical", 0.04, MatKind::Processed, 4, 2, 2},
    {"apoc_biofuel", "Biofuel", "Brewed from crops or wood. Burns in the Diesel Generator.", 10, 1, "survival", 0.0, MatKind::Processed, 4, 2, 2},
    {"apoc_concrete", "Concrete", "Mix for the toughest base pieces.", 20, 2, "construction", 0.03, MatKind::Processed, 5, 2, 1},
    {"apoc_military_alloy", "Military Alloy", "Found only in bunkers. Top-tier frames, armour and the Fab Lab.", 10, 3, "weapons", 0.0, MatKind::Bunker, 2, 2, 1},
    {"apoc_circuit_core", "Circuit Core", "Found only in bunkers. Top-tier electronics and the Fab Lab.", 10, 3, "electronics", 0.0, MatKind::Bunker, 0.3, 1, 1},
    {"apoc_power_cell", "Power Cell", "Found only in bunkers. Powers Fab Lab builds and top-tier gear.", 10, 3, "electronics", 0.0, MatKind::Bunker, 1, 1, 1},
    // APOC_VAULT (2026-12-09, Nate: "bunker vaults and bosses and bunker only materials are the ideal"): the four
    // bunker-only materials from the bosses and the vaults (never in world loot; deep bunker rooms now and then).
    {"apoc_mutagen_gland", "Mutagen Gland", "Found only in bunkers (Quarantine Wing). Antiviral Serum at the Refinery.", 5, 4, "medical", 0.0, MatKind::Bunker, 0.3, 1, 1},
    {"apoc_composite_plate", "Composite Plate", "Found only in bunkers (Garrison Armoury). Ballistic vests and the Composite Wall at the Fab Lab.", 5, 4, "weapons", 0.0, MatKind::Bunker, 4, 2, 2},
    {"apoc_servo_actuator", "Servo Actuator", "Found only in bunkers (Reactor Command). The Servo Gate at the Fab Lab.", 5, 4, "mechanical", 0.0, MatKind::Bunker, 1.5, 1, 1},
    {"apoc_reactor_core", "Reactor Core", "Found only in the deepest bunker. The heart of a Compact Reactor (Fab Lab).", 1, 5, "electronics", 0.0, MatKind::Bunker, 12, 2, 2},
    {"apoc_blueprint", "Blueprint", "Study it at any bench to learn a recipe your crew doesn't know yet.", 5, 1, "survival", 0.06, MatKind::Raw, 0.05, 1, 1},
    // Gunsmithing (APOC_GUN): brass and lead for cartridges, and the intermediate gun parts every stock gun is built from.
    {"apoc_brass", "Brass", "Copper and zinc scrap cast into cartridge brass. Cases for every calibre.", 40, 1, "ammo", 0.03, MatKind::Processed, 0.5, 1, 1},
    {"apoc_lead", "Lead", "Soft lead from old wheel weights and batteries. Bullets and shot.", 30, 1, "ammo", 0.03, MatKind::Processed, 1, 1, 1},
    {"apoc_gun_barrel", "Gun Barrel", "A rifled steel barrel blank. Every gun needs one (machine guns two).", 10, 2, "weapons", 0.02, MatKind::Processed, 1.2, 3, 1},
    {"apoc_gun_receiver", "Gun Receiver", "The machined action body a gun is built around.", 10, 2, "weapons", 0.015, MatKind::Processed, 1.5, 2, 1},
    {"apoc_gun_stock", "Gun Stock", "A shoulder stock and grip for long guns.", 10, 1, "weapons", 0.02, MatKind::Processed, 0.8, 3, 1},
    {"apoc_gun_spring", "Gun Springs", "Recoil, hammer and magazine springs. Guns and magazines need them.", 40, 1, "weapons", 0.03, MatKind::Processed, 0.05, 1, 1},
    {"apoc_potato", "Potato", "Eat it raw (a little), cook it, or plant it in a Planter Bed.", 20, 0, "food", 0.15, MatKind::Crop, 0.25, 1, 1},
    {"apoc_corn", "Corn", "Eat it, cook it, plant it, or brew Biofuel.", 20, 0, "food", 0.1, MatKind::Crop, 0.25, 1, 1},
    {"apoc_tomato", "Tomato", "Eat it, cook it or plant it.", 20, 0, "food", 0.1, MatKind::Crop, 0.2, 1, 1},
    {"apoc_wheat", "Wheat", "Bake it into bread, or plant it.", 20, 0, "food", 0.1, MatKind::Crop, 0.2, 1, 1},
    {"apoc_cooked_meat", "Cooked Meat", "Filling. Spoils after a few days unless kept cold.", 10, 0, "food", 0.0, MatKind::Meal, 0.4, 1, 1},
    {"apoc_stew", "Vegetable Stew", "Very filling and warming.", 10, 0, "food", 0.0, MatKind::Meal, 0.6, 1, 1},
    {"apoc_bread", "Bread", "Keeps well. Filling.", 10, 0, "food", 0.0, MatKind::Meal, 0.4, 1, 1},
    {"apoc_clean_water", "Clean Water", "Boiled water. No sickness.", 10, 0, "food", 0.0, MatKind::Meal, 1, 1, 1},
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
// The template class sets the swing's timing, the hand grips (melee_axe: two hands, the right one sliding) and the
// hit sounds. Damage, reach and swing speed are per item (kMelee below), and so are the hold and the swing (kSwings,
// the held poses section), both applied by client hooks in anyapocalypse_mod.cpp.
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
// animation rate (the class's get_speed slot: 1 = stock). `pose` is the template's grip; the swing is kSwings'.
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

// ------------------------------------------------------------------ held poses and swings (client, every PC)
// How the game poses a held melee item (0.1.27 decompile, the 0.2.0 reference's constants; the hooks live in
// anyapocalypse_mod.cpp, namespace pose):
//  * get_item_pose (method slot 56: melee for knife and machete, its own in melee_axe) returns a deferred_transform,
//    a small expression tree (_m_type +0: world, relative_to_bone, ..., model_space 3, slerp 5, multiply 6) that
//    build_model_transform evaluates later as base(node) * node._m_transform (+24, a mat34). A model_space node's
//    result is its _m_transform itself. Proven (static: build_model_transform, model_space, operator_mul).
//  * The stock pose is a model_space node of the character model: the shoulder at (0.18, 1.54, 0.05) turned by the
//    view's twist, the hold offset (0, -0.3, 0.32), rotation_x(0.4), then the definition's handheld mesh_transform
//    (definition +0x200). The axe: chest (0, 1.28, 0), (0, 0.05, 0.4), rotation_z(-0.3), mesh_transform. So the
//    matrix is where the item mesh sits in the character's model space: y up, z the way the arm reaches (forward),
//    x the right-hand shoulder side. Proven (static) for the chain; y up, z forward, x right likely (the numbers).
//  * The swing: m_state (+0x38: idle 0, attack_begin 1, attack 2, attack_backswing 3, attack_end 4) and
//    m_animation_factor (+0x40, 0..1 in each state; tick_active steps it at 16, 8, 8 and 4 per second times the
//    class speed). The stock pose slerps rest -> begin -> attack -> rest by them. Proven (static).
//  * The hands: get_hands_pose (slot 57) places each hand at item_transform * the definition's hand pose
//    (handheld.poses_primary for the right hand, poses_secondary for the left; the axe slides the right hand
//    between its two primary poses), and the hand controller passes it the very node get_item_pose returned. So a
//    changed item pose carries the hands with it. Proven (static: hand_controller, set_hand_r / set_hand_l).
// So a swing here is a whole item pose in model space: the stock rest pose gives the hand's place and the body's
// forward; each key moves the right-hand grip point by an offset (metres: right, up, forward, in the body's
// horizontal frame) and points the item's head absolutely (elevation up from level, azimuth to the right, roll of
// the profile's top about the head). Our meshes are turned by fit_to_stock so the head is mesh -z and the
// profile's top mesh -x (anyapocalypse_item_mesh.h), which is what makes absolute aiming possible.
struct PoseMat { double c[3][3]; double t[3]; };   // the game's mat34: columns v0, v1, v2 (the axes), then t
inline PoseMat pose_identity() { return PoseMat{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {0, 0, 0}}; }
inline void pose_apply(const PoseMat& m, const double p[3], double out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = m.c[0][i] * p[0] + m.c[1][i] * p[1] + m.c[2][i] * p[2] + m.t[i];
}
inline PoseMat pose_mul(const PoseMat& a, const PoseMat& b) {   // a after b: (a * b) p = a (b p)
    PoseMat r{};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) r.c[j][i] = a.c[0][i] * b.c[j][0] + a.c[1][i] * b.c[j][1] + a.c[2][i] * b.c[j][2];
    pose_apply(a, b.t, r.t);
    return r;
}
inline double pose_det(const PoseMat& m) {
    const auto& a = m.c;
    return a[0][0] * (a[1][1] * a[2][2] - a[2][1] * a[1][2]) - a[1][0] * (a[0][1] * a[2][2] - a[2][1] * a[0][2]) + a[2][0] * (a[0][1] * a[1][2] - a[1][1] * a[0][2]);
}
inline bool pose_finite(const PoseMat& m) {
    for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) if (!std::isfinite(m.c[j][i]) || std::fabs(m.c[j][i]) > 1e3) return false;
    for (int i = 0; i < 3; ++i) if (!std::isfinite(m.t[i]) || std::fabs(m.t[i]) > 1e5) return false;
    return true;
}
// A general affine inverse (the mesh_transform may scale). False when singular or not finite.
inline bool pose_inverse(const PoseMat& m, PoseMat& out) {
    if (!pose_finite(m)) return false;
    double d = pose_det(m);
    if (!(std::fabs(d) > 1e-9)) return false;
    const auto& a = m.c;   // a[col][row]
    double inv[3][3];      // inv[row][col] of the 3x3 whose (row r, col c) is a[c][r]
    inv[0][0] = (a[1][1] * a[2][2] - a[2][1] * a[1][2]) / d; inv[0][1] = (a[2][0] * a[1][2] - a[1][0] * a[2][2]) / d; inv[0][2] = (a[1][0] * a[2][1] - a[2][0] * a[1][1]) / d;
    inv[1][0] = (a[2][1] * a[0][2] - a[0][1] * a[2][2]) / d; inv[1][1] = (a[0][0] * a[2][2] - a[2][0] * a[0][2]) / d; inv[1][2] = (a[2][0] * a[0][1] - a[0][0] * a[2][1]) / d;
    inv[2][0] = (a[0][1] * a[1][2] - a[1][1] * a[0][2]) / d; inv[2][1] = (a[1][0] * a[0][2] - a[0][0] * a[1][2]) / d; inv[2][2] = (a[0][0] * a[1][1] - a[1][0] * a[0][1]) / d;
    for (int c = 0; c < 3; ++c) for (int r = 0; r < 3; ++r) out.c[c][r] = inv[r][c];
    for (int r = 0; r < 3; ++r) out.t[r] = -(inv[r][0] * m.t[0] + inv[r][1] * m.t[1] + inv[r][2] * m.t[2]);
    return pose_finite(out);
}
// A rotation and a place: unit, square axes, not mirrored.
inline bool pose_rigid(const PoseMat& m, double tol = 0.03) {
    if (!pose_finite(m)) return false;
    for (int j = 0; j < 3; ++j) {
        double n = std::sqrt(m.c[j][0] * m.c[j][0] + m.c[j][1] * m.c[j][1] + m.c[j][2] * m.c[j][2]);
        if (std::fabs(n - 1) > tol) return false;
        for (int k = j + 1; k < 3; ++k) if (std::fabs(m.c[j][0] * m.c[k][0] + m.c[j][1] * m.c[k][1] + m.c[j][2] * m.c[k][2]) > tol) return false;
    }
    return pose_det(m) > 1 - 3 * tol;
}

// One key: where the right-hand grip goes from the stock rest grip (metres: right, up, forward) and where the
// item's head points (radians: elevation up from level, past pi/2 it tips back over the head; azimuth to the
// right; roll turns the profile's top from up toward the right).
struct SwingKey { double off[3]; double elev, azim, roll; };
enum class Swing { Thrust, Slam, Chop, Saw, Grind, Torch, Turn, Pry, Club, Hack };
// rest, windup (end of attack_begin), impact (end of attack), recoil (0..1: how far back toward the windup the
// backswing bounces after a hit), shake (metres, idle and swinging; Hz), left-hand spacing along the handle toward
// the head for a two-handed hold on a one-handed template (0: one hand; the axe template has its own left hand).
struct SwingDef {
    const char* id; Swing swing; const char* name;
    SwingKey rest, windup, impact; double recoil;
    double shake_idle, shake_swing, shake_hz; double left_hand;
};
inline constexpr double kPoseMaxOffset = 0.35, kPoseMaxReach = 0.45, kPoseMaxShake = 0.012;
inline constexpr double kPoseMinElev = -1.45, kPoseMaxElev = 2.6, kPoseMaxAzim = 1.2;
inline constexpr SwingDef kSwings[] = {
    // Spear: both hands, level and pointing ahead, drawn back then driven straight forward.
    {"apoc_spear", Swing::Thrust, "thrust",
     {{-0.08, 0.06, -0.04}, 0.10, -0.12, 0}, {{-0.05, 0.07, -0.20}, 0.12, -0.10, 0}, {{-0.10, 0.08, 0.30}, 0.04, -0.14, 0}, 0.30, 0, 0, 0, 0.40},
    // The axe template's rest grip is at the chest already (the knife and machete one at the right hip).
    // Sledgehammer: held up across the body, heaved over the head and brought straight down (slow by its speed).
    {"apoc_sledgehammer", Swing::Slam, "slam",
     {{-0.04, -0.04, 0.00}, 0.60, -0.15, 0}, {{-0.02, 0.32, -0.12}, 2.10, -0.05, 0}, {{-0.02, -0.14, 0.28}, -0.60, -0.05, 0}, 0.12, 0, 0, 0, 0},
    // Pickaxe: like the axe, overhead and down, a shorter lift and the point driven in.
    {"apoc_pickaxe", Swing::Chop, "chop",
     {{-0.03, -0.02, 0.02}, 0.70, -0.15, 0}, {{-0.02, 0.26, -0.08}, 1.85, -0.05, 0}, {{-0.02, -0.08, 0.30}, -0.35, -0.05, 0}, 0.25, 0, 0, 0, 0},
    // Chainsaw: both hands, held out level, pushed into the cut; it buzzes in the hands.
    {"apoc_chainsaw", Swing::Saw, "saw",
     {{-0.12, 0.02, 0.10}, -0.05, -0.08, 0}, {{-0.12, 0.06, 0.02}, 0.08, -0.08, 0}, {{-0.12, -0.02, 0.24}, -0.15, -0.08, 0}, 0.20, 0.0025, 0.006, 38, 0.28},
    // Angle grinder: both hands at the chest, pressed forward, a light buzz while cutting.
    {"apoc_angle_grinder", Swing::Grind, "grind",
     {{-0.14, 0.12, 0.08}, -0.10, -0.10, 0}, {{-0.14, 0.14, 0.00}, -0.05, -0.10, 0}, {{-0.14, 0.10, 0.20}, -0.25, -0.10, 0}, 0.20, 0.001, 0.003, 45, 0.16},
    // Cutting torch: both hands at the chest, the nozzle eased forward onto the work.
    {"apoc_cutting_torch", Swing::Torch, "torch",
     {{-0.12, 0.12, 0.06}, -0.05, -0.10, 0}, {{-0.12, 0.13, 0.00}, 0.00, -0.10, 0}, {{-0.12, 0.10, 0.16}, -0.20, -0.10, 0}, 0.15, 0, 0, 0, 0.22},
    // One hand. Wrench: a short turn of the wrist, head up, rolled through the stroke.
    {"apoc_wrench_set", Swing::Turn, "turn",
     {{0.00, 0.00, 0.00}, 0.50, 0.00, 0}, {{0.04, 0.10, -0.05}, 1.10, 0.05, 0.30}, {{-0.06, -0.04, 0.18}, -0.10, -0.10, -0.20}, 0.30, 0, 0, 0, 0},
    // Pry bar: drawn back and jabbed forward and down, as into a seam.
    {"apoc_pry_bar", Swing::Pry, "pry",
     {{0.00, 0.00, 0.00}, 0.40, 0.00, 0}, {{0.02, 0.08, -0.10}, 0.90, 0.00, 0}, {{-0.04, -0.06, 0.26}, -0.30, -0.05, 0}, 0.35, 0, 0, 0, 0},
    // Pipe club: carried up, cocked back to the right and swept across to the left.
    {"apoc_pipe_club", Swing::Club, "club",
     {{0.02, 0.04, -0.02}, 0.90, 0.10, 0}, {{0.12, 0.14, -0.08}, 1.40, 0.60, 0}, {{-0.18, -0.04, 0.18}, 0.10, -0.60, 0}, 0.20, 0, 0, 0, 0},
    // Cleaver: raised high and hacked down in front.
    {"apoc_cleaver", Swing::Hack, "hack",
     {{0.00, 0.00, 0.00}, 0.45, 0.05, 0}, {{0.03, 0.16, -0.06}, 1.50, 0.10, 0}, {{-0.04, -0.12, 0.20}, -0.40, -0.05, 0}, 0.25, 0, 0, 0, 0},
};
inline constexpr int kSwingCount = int(sizeof(kSwings) / sizeof(kSwings[0]));
inline const SwingDef* swing_def(std::string_view id) {
    for (const auto& s : kSwings) if (id == s.id) return &s;
    return nullptr;
}
inline int swing_index(std::string_view id) {
    for (int i = 0; i < kSwingCount; ++i) if (id == kSwings[i].id) return i;
    return -1;
}
// The swing's progress, 0..4 (rest, windup, impact, backswing done, rest again), from the melee state and its
// factor; -1 for anything else (the caller leaves the stock pose).
inline double swing_phase(int state, double factor) {
    if (state < 0 || state > 4 || !std::isfinite(factor)) return -1;
    if (state == 0) return 0;
    return (state - 1) + clampd(factor, 0, 1);
}
inline SwingKey clamp_key(SwingKey k) {
    double n2 = 0;
    for (double& o : k.off) { o = std::isfinite(o) ? clampd(o, -kPoseMaxOffset, kPoseMaxOffset) : 0; n2 += o * o; }
    if (n2 > kPoseMaxReach * kPoseMaxReach) { double s = kPoseMaxReach / std::sqrt(n2); for (double& o : k.off) o *= s; }
    k.elev = std::isfinite(k.elev) ? clampd(k.elev, kPoseMinElev, kPoseMaxElev) : 0;
    k.azim = std::isfinite(k.azim) ? clampd(k.azim, -kPoseMaxAzim, kPoseMaxAzim) : 0;
    k.roll = std::isfinite(k.roll) ? clampd(k.roll, -3.2, 3.2) : 0;
    return k;
}
inline SwingKey lerp_key(const SwingKey& a, const SwingKey& b, double u) {
    SwingKey k;
    for (int i = 0; i < 3; ++i) k.off[i] = a.off[i] + (b.off[i] - a.off[i]) * u;
    k.elev = a.elev + (b.elev - a.elev) * u; k.azim = a.azim + (b.azim - a.azim) * u; k.roll = a.roll + (b.roll - a.roll) * u;
    return k;
}
inline double ease(double u) { u = clampd(u, 0, 1); return u * u * (3 - 2 * u); }
// The key at a phase (swing_phase), plus the shake at `seconds` (any running clock). Always clamped.
inline SwingKey swing_key(const SwingDef& s, double phase, double seconds = 0) {
    SwingKey k = s.rest;
    if (phase > 0 && phase <= 1) k = lerp_key(s.rest, s.windup, ease(phase));
    else if (phase > 1 && phase <= 2) k = lerp_key(s.windup, s.impact, ease(phase - 1));
    else if (phase > 2 && phase <= 3) k = lerp_key(s.impact, s.windup, clampd(s.recoil, 0, 1) * std::sin(3.14159265358979 * (phase - 2)));
    else if (phase > 3 && phase <= 4) k = lerp_key(s.impact, s.rest, ease(phase - 3));
    double amp = clampd(phase > 0 ? s.shake_swing : s.shake_idle, 0, kPoseMaxShake);
    if (amp > 0 && s.shake_hz > 0 && std::isfinite(seconds)) {
        double w = 2 * 3.14159265358979 * s.shake_hz * std::fmod(seconds, 1000.0);
        k.off[0] += amp * std::sin(w); k.off[1] += amp * std::sin(1.37 * w + 1.1); k.off[2] += amp * std::sin(0.71 * w + 2.3);
    }
    return clamp_key(k);
}
// The body's horizontal frame from the stock grip frame (the item matrix without its mesh_transform): forward is
// the way the grip frame's z reaches, flattened; up is the model's y.
struct PoseFrame { double right[3], up[3], fwd[3]; };
inline PoseFrame body_frame(const PoseMat& grip) {
    PoseFrame f{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    double x = grip.c[2][0], z = grip.c[2][2], n = std::sqrt(x * x + z * z);
    if (!(n > 0.2) || !std::isfinite(n)) return f;   // grip z nearly vertical or junk: the model's own axes
    f.fwd[0] = x / n; f.fwd[1] = 0; f.fwd[2] = z / n;
    f.right[0] = f.fwd[2]; f.right[1] = 0; f.right[2] = -f.fwd[0];   // up x forward
    return f;
}
inline void cross3(const double a[3], const double b[3], double o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0];
}
// The item's matrix for a key: `rest` is the stock rest pose (model space, the mesh's matrix), `mesh` the
// definition's handheld mesh_transform (null when unreadable: the rest pose's own axes are used for the frame),
// `grip` the right hand's place on the mesh (its first hand pose; zero when unknown). The grip point moves by the
// key's offset and the head (mesh -z) and profile top (mesh -x) point where the key says. False (leave the stock
// pose) when the inputs aren't a sane pose. A mesh_transform's scale along the mesh axes is kept.
inline bool held_pose(const PoseMat& rest, const PoseMat* mesh, const double grip_in[3], const SwingKey& key_in, PoseMat& out) {
    if (!pose_finite(rest)) return false;
    // A mesh_transform may scale the mesh along its own axes: keep each axis's length, check the directions.
    double sc[3];
    PoseMat unit = rest;
    for (int j = 0; j < 3; ++j) {
        sc[j] = std::sqrt(rest.c[j][0] * rest.c[j][0] + rest.c[j][1] * rest.c[j][1] + rest.c[j][2] * rest.c[j][2]);
        if (!(sc[j] > 0.2 && sc[j] < 5)) return false;
        for (int i = 0; i < 3; ++i) unit.c[j][i] /= sc[j];
    }
    if (!pose_rigid(unit, 0.05)) return false;
    PoseMat grip_frame = rest, inv;
    if (mesh && pose_inverse(*mesh, inv)) grip_frame = pose_mul(rest, inv);
    if (!pose_finite(grip_frame)) return false;
    PoseFrame f = body_frame(grip_frame);
    SwingKey k = clamp_key(key_in);
    double g[3] = {0, 0, 0};
    if (grip_in) {
        double n = std::sqrt(grip_in[0] * grip_in[0] + grip_in[1] * grip_in[1] + grip_in[2] * grip_in[2]);
        if (std::isfinite(n) && n < 0.8) for (int i = 0; i < 3; ++i) g[i] = grip_in[i];
    }
    double ce = std::cos(k.elev), se = std::sin(k.elev), ca = std::cos(k.azim), sa = std::sin(k.azim);
    double d[3] = {ce * sa, se, ce * ca};          // head, in (right, up, forward)
    double u0[3] = {-se * sa, ce, -se * ca};       // d's derivative in elevation: the profile's top at no roll
    double s[3]; cross3(u0, d, s);                 // to the right of the head
    double cr = std::cos(k.roll), sr = std::sin(k.roll);
    double u[3] = {cr * u0[0] + sr * s[0], cr * u0[1] + sr * s[1], cr * u0[2] + sr * s[2]};
    auto model = [&](const double v[3], double o[3]) { for (int i = 0; i < 3; ++i) o[i] = f.right[i] * v[0] + f.up[i] * v[1] + f.fwd[i] * v[2]; };
    double D[3], U[3], O[3];
    model(d, D); model(u, U); model(k.off, O);
    PoseMat r{};
    for (int i = 0; i < 3; ++i) { r.c[2][i] = -D[i]; r.c[0][i] = -U[i]; }
    cross3(r.c[2], r.c[0], r.c[1]);
    if (!pose_rigid(r, 1e-6)) return false;
    for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) r.c[j][i] *= sc[j];
    double q[3];
    pose_apply(rest, g, q);                        // the stock grip point
    for (int i = 0; i < 3; ++i) r.t[i] = q[i] + O[i] - (r.c[0][i] * g[0] + r.c[1][i] * g[1] + r.c[2][i] * g[2]);
    if (!pose_finite(r)) return false;
    double moved = 0;
    for (int i = 0; i < 3; ++i) moved += (r.t[i] - rest.t[i]) * (r.t[i] - rest.t[i]);
    if (!(std::sqrt(moved) <= kPoseMaxReach + 2 * 0.8 * std::max(sc[0], std::max(sc[1], sc[2])))) return false;   // the item turns about the grip
    out = r;
    return true;
}
// A second (left) hand for a two-handed swing on a one-handed template: the donor's (the stock axe's) left-hand
// pose, its rotation as it is, its place set `spacing` metres from our right hand toward the head (mesh -z) with
// the donor's sideways offset between its hands. The entry unchanged when it already has a left hand; "" when it
// isn't a JSON object or the donor has no left hand.
inline std::string with_second_hand(const std::string& entry, const std::string& donor, double spacing) {
    assetjson::Value v, dv;
    try { v = assetjson::Parser(entry).parse(); dv = assetjson::Parser(donor).parse(); } catch (const std::exception&) { return {}; }
    if (v.kind != 'o' || dv.kind != 'o') return {};
    const assetjson::Value& hh = v.get("handheld");
    const assetjson::Value& dh = dv.get("handheld");
    if (hh.kind != 'o' || dh.kind != 'o') return {};
    const assetjson::Value& sec = hh.get("poses_secondary");
    if (sec.kind == 'a' && !sec.array.empty()) return entry;
    const assetjson::Value& dsec = dh.get("poses_secondary");
    if (dsec.kind != 'a' || dsec.array.empty() || dsec.array[0].kind != 'o') return {};
    auto t_of = [](const assetjson::Value& pose, double t[3]) {
        t[0] = t[1] = t[2] = 0;
        const assetjson::Value& tv = pose.get("transform").get("t");
        if (tv.kind == 'a' && tv.array.size() == 3) for (int i = 0; i < 3; ++i) if (tv.array[i].kind == 'd') t[i] = tv.array[i].number;
    };
    double ours[3], dr[3] = {0, 0, 0}, dl[3];
    const assetjson::Value& prim = hh.get("poses_primary");
    if (prim.kind != 'a' || prim.array.empty() || prim.array[0].kind != 'o') return {};
    t_of(prim.array[0], ours);
    const assetjson::Value& dprim = dh.get("poses_primary");
    if (dprim.kind == 'a' && !dprim.array.empty() && dprim.array[0].kind == 'o') t_of(dprim.array[0], dr);
    const assetjson::Value& left = dsec.array[0];
    t_of(left, dl);
    double t[3] = {ours[0] + clampd(dl[0] - dr[0], -0.08, 0.08), ours[1] + clampd(dl[1] - dr[1], -0.08, 0.08), ours[2] - clampd(spacing, 0, 0.6)};
    auto slice = [&](const assetjson::Value& x) { return donor.substr(x.begin, x.end - x.begin); };
    char tb[96]; std::snprintf(tb, sizeof tb, "[%.4f, %.4f, %.4f]", t[0], t[1], t[2]);
    std::string pose = "{\"id\": \"apoc_left\", \"transform\": {";
    const assetjson::Value& m = left.get("transform").get("m");
    if (m.kind == 'a' && m.array.size() == 9) pose += "\"m\": " + slice(m) + ", ";
    pose += std::string("\"t\": ") + tb + "}";
    const assetjson::Value& p = left.get("pose");
    if (p.kind == 's') pose += ", \"pose\": " + slice(p);
    pose += "}";
    struct Edit { size_t begin, end; std::string text; };
    std::vector<Edit> edits;
    std::string added;
    if (sec.kind != 'n') edits.push_back({sec.begin, sec.end, "[" + pose + "]"}); else added += ", \"poses_secondary\": [" + pose + "]";
    const assetjson::Value& two = hh.get("is_two_handed");
    if (two.kind != 'n') edits.push_back({two.begin, two.end, "true"}); else added += ", \"is_two_handed\": true";
    std::string out = entry;
    if (!added.empty()) edits.push_back({hh.end - 1, hh.end - 1, hh.object.empty() ? added.substr(2) : added});
    std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin > b.begin; });
    for (const auto& e : edits) out.replace(e.begin, e.end - e.begin, e.text);
    try { assetjson::Parser(out).parse(); } catch (const std::exception&) { return {}; }
    return out;
}

// Improvised guns: clones of a stock gun class (the class sets the handling), cheaper and rougher.
struct GunDef { const char* id; const char* name; const char* text; const char* template_class; int tier; };
inline constexpr GunDef kGuns[] = {
    {"apoc_pipe_shotgun", "Pipe Shotgun", "One shell, one prayer. Made at the Gunsmith Bench.", "gun_single_shot_shotgun", 1},
    {"apoc_zip_pistol", "Zip Pistol", "A rough semi-automatic pistol from scrap.", "gun_pistol_semi_automatic", 2},
    {"apoc_scrap_rifle", "Scrap Bolt Rifle", "Bolt rifle from pipe and steel.", "gun_bolt_action_rifle", 2},
};
inline constexpr int kGunCount = int(sizeof(kGuns) / sizeof(kGuns[0]));

// APOC_VAULT: other items cloned from a stock class. The serum is a pills clone (the stock Antibiotics class clears
// infection: its effect is the class's code, the definition has no effect fields, so likely the clone does the same).
// The vault keys are keycard clones (they keep the stock keycard look); the strongboxes are one-count ammo_box clones
// (a sealed case you carry out and open with its key). look: has its own design in anyapocalypse_item_mesh.h.
struct ExtraItem { const char* id; const char* name; const char* text; const char* template_class; int stack; bool look; };
inline constexpr ExtraItem kExtraItems[] = {
    {"apoc_antiviral_serum", "Antiviral Serum", "Brewed from a bunker Mutagen Gland. Clears infection and restores some blood, like antibiotics. Self only.", "pills", 1, true},
    {"apoc_vault_key_0", "Quarantine Wing Vault Key", "Taken from the Quarantine Wing's guardian. Opens that bunker's vault strongbox: carry both, Workshop > Vault.", "keycard", 1, false},
    {"apoc_vault_key_1", "Garrison Armoury Vault Key", "Taken from the Garrison Armoury's guardian. Opens that bunker's vault strongbox: carry both, Workshop > Vault.", "keycard", 1, false},
    {"apoc_vault_key_2", "Reactor Command Vault Key", "Taken from Reactor Command's guardian. Opens that bunker's vault strongbox: carry both, Workshop > Vault.", "keycard", 1, false},
    {"apoc_vault_case_0", "Quarantine Wing Strongbox", "A sealed bunker vault strongbox. Needs the Quarantine Wing Vault Key: carry both, Workshop > Vault.", "ammo_box", 1, true},
    {"apoc_vault_case_1", "Garrison Armoury Strongbox", "A sealed bunker vault strongbox. Needs the Garrison Armoury Vault Key: carry both, Workshop > Vault.", "ammo_box", 1, true},
    {"apoc_vault_case_2", "Reactor Command Strongbox", "A sealed bunker vault strongbox. Needs the Reactor Command Vault Key: carry both, Workshop > Vault.", "ammo_box", 1, true},
};
inline constexpr int kExtraItemCount = int(sizeof(kExtraItems) / sizeof(kExtraItems[0]));
inline const ExtraItem* extra_item(const std::string& id) { for (const auto& e : kExtraItems) if (id == e.id) return &e; return nullptr; }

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

enum class PartKind { Bench, Generator, Planter, Fridge, Base, Beacon, Rack, Firebox, Boiler, SteamEngine, RainCatcher, Well, Drill, Bin };   // Firebox..SteamEngine: steam (anyapocalypse_steam.h); RainCatcher, Well: water (anyapocalypse_water.h)
enum class Fuel { None, Wood, Coal, Diesel, Core };   // Core: the Compact Reactor, never fuelled (APOC_VAULT)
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
    {"apoc_gen_reactor", "Compact Reactor", "A bunker Reactor Core in a shielded cask. Needs no fuel: 15 kW on its electric cable, day and night, almost silent.", PartKind::Generator, Bench::Hand, Fuel::Core, {12, 14, 12}, {60, 200, 230}, 5, 0.0, 0},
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
    {"apoc_gate_servo", "Servo Gate", "2 m armoured gate panel with a servo hinge housing. Hinge it with a stock Hinge Pin and drive it from an Actuator Stepper Motor for a powered gate.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 3}, {80, 110, 140}, 4, 0.0, 3},
    {"apoc_wall_composite", "Composite Wall", "2 m base wall faced with bunker composite plate. Tougher than concrete.", PartKind::Base, Bench::Hand, Fuel::None, {24, 24, 3}, {96, 104, 80}, 4, 0.0, 3},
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
    // Vehicle mining and hauling (anyapocalypse_drills.h): a shaft-driven drill head and the storage bin it fills.
    {"apoc_drill_head", "Drill Head", "A shaft-driven rock drill for a vehicle. Bolt it on so its bit reaches the ground, drive its shaft (torque face on the gear head) from an engine or gearbox. It cuts rock and ore where it touches (rich at outcrops and quarries) into a storage part on the same vehicle. Loud. Look at it and press E.", PartKind::Drill, Bench::Hand, Fuel::None, {12, 24, 12}, {150, 120, 40}, 2, 0.004, 0},
    {"apoc_ore_bin", "Ore Bin", "Heavy storage for materials: a big grid (8 by 24). On a vehicle the drills fill it; at a base it is your stockpile. Open it like any storage.", PartKind::Bin, Bench::Hand, Fuel::None, {12, 12, 12}, {110, 100, 80}, 0, 0.01, 0},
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
inline constexpr int kPortElectric = 1, kPortData = 2, kPortLiquid = 4, kPortGas = 8;
inline bool takes_power_cable(const PartDef& p) {
    return p.kind == PartKind::Generator || p.kind == PartKind::Fridge || (p.kind == PartKind::Bench && kBenchPower[int(p.bench)] == Power::Electric);
}
inline int port_types(const PartDef& p);   // the bits its port faces take (APOC_PORTS, below)
// Watts: a bench draws while a job runs at it and needs that much spare to be called powered; a fridge always draws.
inline constexpr double kBenchWatts[kBenchCount] = {0, 0, 0, 0, 2000, 600, 1500, 0, 0, 4000};
inline constexpr double kFridgeWatts = 150;
inline double generator_watts(Fuel f) { return f == Fuel::Wood ? 2500 : f == Fuel::Coal ? 4000 : f == Fuel::Diesel ? 6000 : f == Fuel::Core ? 15000 : 0; }
// A generator that runs without fuel (the Compact Reactor): always on while it stands.
inline bool needs_no_fuel(Fuel f) { return f == Fuel::Core; }
inline double part_watts(const PartDef& p) { return p.kind == PartKind::Fridge ? kFridgeWatts : p.kind == PartKind::Bench ? kBenchWatts[int(p.bench)] : 0; }
inline constexpr double kChargeEfficiency = 0.9;   // a surplus charges the batteries on the network at 90%
inline constexpr double kBatteryCoverSeconds = 60; // a battery short of a minute's draw counts as flat
inline constexpr double kPlugRange = 2.0;          // metres: the fallback only (APOC_PORTS failed): a powered electric port this close is a town machine's plug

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
// `where`: the part's electric port face (electric_face_where); `plug`: the 2 m fallback for town furniture is on
// (its stock definition could not be given a port face, APOC_PORTS).
inline std::pair<std::string, std::string> power_text(PowerState s, const Network& n, double watts, bool plug, const std::string& where = "") {
    std::string need = "Draws " + watts_text(watts) + " while it works. ";
    std::string net = network_text(n);
    switch (s) {
        case PowerState::NoCable:
            return {"Power: no cable", need + (plug ? "Put a stock electric port within 2 m of it and cable that port to a generator's port."
                                                    : "Bolt a stock electric port on " + (where.empty() ? std::string("its electric port face") : where) +
                                                          " and run the electric cable to the port on a generator's output.")};
        case PowerState::NoGenerator:
            return {"Power: no generator running", need + (n.generators ? "The generator on its cable has no fuel. " : "Nothing on its cable makes power. ") + net};
        case PowerState::Short: return {"Power: not enough", need + net};
        default: return {"Power: connected", need + net};
    }
}

// ------------------------------------------------------------------ APOC_FURN: the towns' own machines as benches
// Building furniture (class "furniture", is_building_furniture) does nothing in the stock game. These ids work as
// one of our parts wherever they stand (in a town building or placed in a base): look + E for its menu, or the
// Workshop (K) within 4 m. `power` replaces the part's own need: machines need a cable from a generator, through a
// stock electric port bolted on the port face the mod gives their stock definition (kFurniturePorts, APOC_PORTS);
// hand tools and town cookers need nothing.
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

// ------------------------------------------------------------------ APOC_PORTS: where each input and output joins
// Nate 2026-12-09: "make sure all the models we use have the connection spots needed for all inputs and outputs".
// A stock part takes another (a port, a pipe, a shaft) on a definition "surface": "pos" its first cell (1/12 m
// cells of the part's grid), "dir" the side of that cell it faces (0 -x, 1 +x, 2 -y, 3 +y, 4 -z, 5 +z), "size" how
// many cells it spans, in the stock order (dir 0/1 [z, y], dir 2/3 [x, z], dir 4/5 [x, y]: alternator_motor,
// radiator). A stock port (electric_port, liquid_port, gas_port, data_port: one male 1-cell face) bolts on any
// female "port" surface that encompasses it, when both definitions' mateable_port_types share a bit
// (vehicle_component_util.is_surface_type_gender_compatible / test_surfaces_matable, 0.1.27 decompile): 1 electric,
// 2 data, 4 liquid, 8 gas. The bits are the definition's, not the face's: any port the part takes fits any of its
// port faces, so each part gets port faces only where a real one has the joint. Torque faces ("type": "torque",
// "id": "torque") take shafts and belts; a gas logic node (steam firebox and engine) is where a pipe joins the
// part itself. Every face sits on the part's boundary, on the spot of its look that has the fitting.
enum class Port : uint8_t { Electric, Data, Liquid, Gas, Torque };
inline constexpr const char* kPortNames[] = {"electric", "data", "liquid", "gas", "torque"};
struct Face {
    Port port;
    const char* what;          // what joins there, for menus and the check sheet
    int x, y, z, dir;          // first cell and side
    int a = 1, b = 1;          // size in the stock order (above)
    bool node = false;         // a gas logic node (the pipe joins the part itself), not a surface
    bool fitted = false;       // the look already has its flange, tap or shaft there (no port fitting added)
};
inline int port_bit(Port p) { return p == Port::Electric ? kPortElectric : p == Port::Data ? kPortData : p == Port::Liquid ? kPortLiquid : p == Port::Gas ? kPortGas : 0; }
// The cells a face covers (lo..hi inclusive).
inline void face_cells(const Face& f, int lo[3], int hi[3]) {
    lo[0] = hi[0] = f.x; lo[1] = hi[1] = f.y; lo[2] = hi[2] = f.z;
    if (f.dir <= 1) { hi[2] += f.a - 1; hi[1] += f.b - 1; }
    else if (f.dir <= 3) { hi[0] += f.a - 1; hi[2] += f.b - 1; }
    else { hi[0] += f.a - 1; hi[1] += f.b - 1; }
}
// Whether the face lies on the side `dir` of the box lo..hi (cells, inclusive) and inside it.
inline bool face_on_box(const Face& f, const int blo[3], const int bhi[3]) {
    int lo[3], hi[3];
    face_cells(f, lo, hi);
    for (int i = 0; i < 3; ++i) if (lo[i] < blo[i] || hi[i] > bhi[i]) return false;
    if (f.a < 1 || f.b < 1 || f.dir < 0 || f.dir > 5) return false;
    int axis = f.dir / 2;
    return f.dir % 2 ? lo[axis] == bhi[axis] : lo[axis] == blo[axis];
}
inline bool face_on_part(const Face& f, const int cells[3]) {
    int lo[3] = {0, 0, 0}, hi[3] = {cells[0] - 1, cells[1] - 1, cells[2] - 1};
    return face_on_box(f, lo, hi);
}
inline int mate_bits(const std::vector<Face>& faces) {
    int m = 0;
    for (const auto& f : faces) if (!f.node) m |= port_bit(f.port);
    return m;
}
inline std::string cells_text(int x, int y, int z) { return "[" + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(z) + "]"; }
// The face as a definition surface (a torque face as the stock alternator's), or a gas node as a logic node.
inline std::string face_json(const Face& f) {
    std::string pos = cells_text(f.x, f.y, f.z);
    if (f.node) return "{\"pos\": " + pos + ", \"direction\": " + std::to_string(f.dir) + ", \"type\": \"gas\"}";
    if (f.port == Port::Torque) return "{\"id\": \"torque\", \"pos\": " + pos + ", \"dir\": " + std::to_string(f.dir) + ", \"type\": \"torque\"}";
    return "{\"pos\": " + pos + ", \"size\": [" + std::to_string(f.a) + ", " + std::to_string(f.b) + "], \"dir\": " + std::to_string(f.dir) +
           ", \"gender\": 2, \"type\": \"port\"}";
}

// Our placed parts on the compass_sensor class (benches, generators, utility, base pieces): an electric face where
// the part takes or gives power, nothing else (the class's north_angle readout means nothing on a bench, so no data
// faces). Placed on the shipped looks (anyapocalypse_bench_mesh.h picked_bench), which draw a port fitting there.
struct PartFace { const char* id; Face face; };
inline constexpr PartFace kCompassFaces[] = {
    {"apoc_bench_machine_shop", {Port::Electric, "the supply box on the back of the headstock cabinet", 2, 2, 9, 5, 2, 2}},
    {"apoc_bench_electronics", {Port::Electric, "the supply box on the back of the drawer unit", 2, 2, 7, 5, 2, 2}},
    {"apoc_bench_refinery", {Port::Electric, "the supply box low on the back of the brick firebox (pump and heater)", 3, 1, 13, 5, 2, 2}},
    {"apoc_bench_fab_lab", {Port::Electric, "the control box on the back of the parts table", 15, 2, 11, 5, 2, 2}},
    {"apoc_gen_wood", {Port::Electric, "the terminal box on the dynamo's back end (power out)", 9, 1, 9, 5, 2, 2}},
    {"apoc_gen_coal", {Port::Electric, "the terminal box on the right of the alternator housing (power out)", 13, 3, 5, 1, 2, 2}},
    {"apoc_gen_diesel", {Port::Electric, "the output socket on the right side of the sound box (power out)", 13, 2, 4, 1, 2, 2}},
    {"apoc_gen_reactor", {Port::Electric, "the terminal box low on the right of the cask's skid (power out)", 11, 2, 5, 1, 2, 2}},
    {"apoc_fridge", {Port::Electric, "the plug socket low on the back", 6, 1, 9, 5, 2, 2}},
};
inline std::vector<Face> compass_faces(const PartDef& p) {
    std::vector<Face> v;
    for (const auto& f : kCompassFaces) if (std::string(p.id) == f.id) v.push_back(f.face);
    return v;
}
inline int port_types(const PartDef& p) { return mate_bits(compass_faces(p)); }

// Town furniture that needs power (kFurniture Power::Electric): the port face the mod adds to its stock definition
// when the game loads vehicle_component_definitions.json (APOC_PORTS, anyapocalypse_mod.cpp hk_part_add). `zone` is
// the stock zone the face sits on (the furniture fronts face +z: their backs, uprights and tall units sit at the
// zone's low z, a cell off the wall); the patch skips an entry whose stock zones no longer hold the face.
struct FurniturePort { const char* id; int zone_lo[3], zone_hi[3]; Face face; };
inline constexpr FurniturePort kFurniturePorts[] = {
    {"metal_lathe_a", {2, 0, 1}, {23, 14, 11}, {Port::Electric, "the motor's supply box low on the back, under the headstock", 19, 3, 1, 4, 2, 2}},
    {"metal_milling_machine_a", {5, 2, 2}, {10, 9, 14}, {Port::Electric, "the switch box on the right of the column", 10, 4, 6, 1, 2, 2}},
    {"metal_bandsaw_a", {1, 0, 1}, {14, 6, 7}, {Port::Electric, "the motor box on the right end of the stand", 14, 2, 3, 1, 2, 2}},
    {"lab_table_a", {1, 20, 1}, {14, 21, 1}, {Port::Electric, "the power strip along the top of the shelf back", 7, 20, 1, 4, 2, 2}},
    {"lab_table_c", {1, 20, 12}, {14, 21, 12}, {Port::Electric, "the power strip along the top of the middle shelf", 7, 20, 12, 4, 2, 2}},
    {"science_lab_table_a", {12, 0, 1}, {19, 6, 14}, {Port::Electric, "the socket low on the back of the middle cabinet", 15, 2, 1, 4, 2, 2}},
    {"lab_chemistry_diagnostics_machine_a", {0, 0, 1}, {34, 12, 14}, {Port::Electric, "the supply socket low on the back", 30, 2, 1, 4, 2, 2}},
    {"lab_automated_analyser_a", {0, 0, 1}, {23, 11, 14}, {Port::Electric, "the supply socket low on the back", 20, 2, 1, 4, 2, 2}},
    {"lab_centrifuge_a", {0, 0, 1}, {7, 11, 10}, {Port::Electric, "the supply socket low on the back", 3, 2, 1, 4, 2, 2}},
    {"lab_standing_autoclave_a", {0, 0, 1}, {7, 12, 10}, {Port::Electric, "the supply socket low on the back", 3, 2, 1, 4, 2, 2}},
    {"fridge_a", {0, 0, 1}, {7, 20, 7}, {Port::Electric, "the plug socket low on the back", 5, 1, 1, 4, 2, 2}},
    {"restaurant_fridge_a", {0, 0, 1}, {15, 25, 7}, {Port::Electric, "the plug socket low on the back", 13, 1, 1, 4, 2, 2}},
    {"minifridge_a", {1, 0, 1}, {6, 7, 6}, {Port::Electric, "the plug socket low on the back", 4, 1, 1, 4, 2, 2}},
    {"store_freezer_a", {0, 0, 0}, {23, 10, 13}, {Port::Electric, "the plug socket low on the right end", 23, 1, 6, 1, 2, 2}},
    {"lab_fridge_a", {1, 0, 1}, {14, 23, 14}, {Port::Electric, "the plug socket low on the back", 11, 1, 1, 4, 2, 2}},
    {"lab_fridge_b", {1, 0, 1}, {6, 19, 7}, {Port::Electric, "the plug socket low on the back", 4, 1, 1, 4, 2, 2}},
};
inline constexpr int kFurniturePortCount = int(sizeof(kFurniturePorts) / sizeof(kFurniturePorts[0]));
inline const FurniturePort* furniture_port(const std::string& id) {
    for (const auto& f : kFurniturePorts) if (id == f.id) return &f;
    return nullptr;
}
// The stock definitions file (rom/data/vehicle_component_definitions.json, read from the player's own game at load)
// with each kFurniturePorts entry given its port face: the face appended to "surfaces", mateable_port_types gaining
// the face's bit, "port," in tags_generated. Every other byte is the stock text. An entry is skipped (left stock)
// when its zones don't hold the face. Returns "" when the text isn't the definitions file or nothing was patched.
inline std::string patch_stock_ports(const std::string& text, std::vector<std::string>& patched, std::vector<std::string>& skipped) {
    assetjson::Value root;
    try { root = assetjson::Parser(text).parse(); } catch (const std::exception&) { return {}; }
    const auto& defs = root.get("definitions");
    if (root.kind != 'o' || defs.kind != 'a') return {};
    struct Edit { size_t begin, end; std::string text; };
    std::vector<Edit> edits;
    auto ints = [](const assetjson::Value& v, int out[3]) {
        out[0] = out[1] = out[2] = 0;
        if (v.kind != 'a') return;
        for (size_t i = 0; i < 3 && i < v.array.size(); ++i) out[i] = int(v.array[i].number);
    };
    std::set<std::string> done;
    for (const auto& d : defs.array) {
        if (d.kind != 'o') continue;
        const std::string& id = d.get("id").text;
        const FurniturePort* fp = furniture_port(id);
        if (!fp || done.count(id)) continue;
        done.insert(id);
        bool held = false;
        for (const auto& z : d.get("zones").array) {
            int lo[3], hi[3];
            ints(z.get("bounds_min"), lo); ints(z.get("bounds_max"), hi);
            if (face_on_box(fp->face, lo, hi)) held = true;
        }
        const auto& surf = d.get("surfaces");
        const auto& mate = d.get("mateable_port_types");
        bool closes = d.end >= 1 && text[d.end - 1] == '}';
        if (!held || surf.kind != 'a' || surf.end <= surf.begin + 1 || text[surf.end - 1] != ']' || (mate.kind != 'd' && !closes)) { skipped.push_back(id); continue; }
        std::string face = face_json(fp->face);
        edits.push_back({surf.end - 1, surf.end - 1, std::string(surf.array.empty() ? "" : ", ") + face});
        int bit = port_bit(fp->face.port);
        if (mate.kind == 'd') edits.push_back({mate.begin, mate.end, std::to_string(int(mate.number) | bit)});
        else edits.push_back({d.end - 1, d.end - 1, ", \"mateable_port_types\": " + std::to_string(bit)});
        const auto& tags = d.get("tags_generated");
        if (tags.kind == 's' && tags.text.find("port,") == std::string::npos && tags.text.find_first_of("\"\\") == std::string::npos)
            edits.push_back({tags.begin, tags.end, "\"" + tags.text + "port,\""});
        patched.push_back(id);
    }
    if (patched.empty()) return {};
    std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin > b.begin; });
    std::string out = text;
    for (const auto& e : edits) out.replace(e.begin, e.end - e.begin, e.text);
    try { assetjson::Parser(out).parse(); } catch (const std::exception&) { patched.clear(); return {}; }
    return out;
}
// Where a thing's electric port goes, for the menu's "no cable" row: ours or a town machine's.
inline std::string electric_face_where(const std::string& id) {
    if (const FurniturePort* f = furniture_port(id)) return f->face.what;
    for (const auto& f : kCompassFaces) if (id == f.id && f.face.port == Port::Electric) return f.face.what;
    return {};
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
    {"apoc_zip_pistol", 1, Bench::Gunsmith, 40, true, 2, "apoc_steel:3,apoc_gun_spring:1,apoc_plastic:2"},
    {"apoc_scrap_rifle", 1, Bench::Gunsmith, 50, true, 2, "apoc_gun_barrel:1,apoc_steel:4,apoc_planks:3,apoc_gun_spring:1"},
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
    // APOC_VAULT: what the bunker-only materials unlock (no blueprint: the material is the key).
    {"apoc_antiviral_serum", 2, Bench::Refinery, 30, false, 4, "apoc_mutagen_gland:1,apoc_plastic:1,apoc_clean_water:1"},
    {"military_plate_vest", 1, Bench::FabLab, 90, false, 4, "apoc_composite_plate:2,apoc_cloth:6,apoc_military_alloy:1"},
    {"apoc_wall_composite", 1, Bench::FabLab, 40, false, 4, "apoc_composite_plate:1,apoc_concrete:6,apoc_steel:4"},
    {"apoc_gate_servo", 1, Bench::FabLab, 60, false, 4, "apoc_servo_actuator:1,apoc_steel:10,apoc_wiring:4,apoc_lubricant:1"},
    {"apoc_gen_reactor", 1, Bench::FabLab, 150, false, 5, "apoc_reactor_core:1,apoc_military_alloy:4,apoc_circuit_core:2,apoc_steel:16,apoc_copper:10"},
    // gunsmithing (APOC_GUN): cartridge metals at the Forge; gun parts at the Machine Shop (powered, faster) or the
    // Gunsmith Bench (no power, slower). Every stock gun is then built from parts (auto_recipe), every calibre loaded
    // from gunpowder, brass and lead.
    {"apoc_brass", 2, Bench::Forge, 10, false, 1, "apoc_copper:2,apoc_scrap_metal:1"},
    {"apoc_lead", 2, Bench::Forge, 10, false, 1, "apoc_scrap_metal:3,apoc_charcoal:1"},
    {"apoc_gun_barrel", 1, Bench::MachineShop, 25, false, 2, "apoc_steel:2,apoc_lubricant:1"},
    {"apoc_gun_barrel", 1, Bench::Gunsmith, 45, false, 2, "apoc_steel:3"},
    {"apoc_gun_receiver", 1, Bench::MachineShop, 35, false, 2, "apoc_steel:3,apoc_lubricant:1"},
    {"apoc_gun_receiver", 2, Bench::Gunsmith, 60, true, 3, "apoc_military_alloy:1,apoc_steel:2"},
    {"apoc_gun_stock", 1, Bench::Workbench, 10, false, 1, "apoc_planks:2,apoc_scrap_metal:1"},
    {"apoc_gun_stock", 1, Bench::Gunsmith, 15, false, 1, "apoc_plastic:2,apoc_steel:1"},
    {"apoc_gun_spring", 3, Bench::MachineShop, 10, false, 1, "apoc_steel:1"},
    {"apoc_gun_spring", 2, Bench::Gunsmith, 15, false, 1, "apoc_steel:1"},
    // vehicle mining (anyapocalypse_drills.h): the drill head is machined, the bin welded or nailed up
    {"apoc_drill_head", 1, Bench::MachineShop, 90, true, 2, "apoc_steel:16,apoc_lubricant:2,apoc_rubber:1,apoc_scrap_metal:6"},
    {"apoc_ore_bin", 1, Bench::Forge, 25, false, 0, "apoc_steel:4,apoc_scrap_metal:8"},
    {"apoc_ore_bin", 1, Bench::Workbench, 20, false, 0, "apoc_planks:10,apoc_scrap_metal:4"},
};
// Stock definitions our own recipes make (not otherwise craftable: clothing is loot-only in auto_recipe). The stock
// Ballistic Vest is the game's own plate carrier: bullets and melee hits on its plates do no damage.
inline constexpr const char* kStockOutputs[] = {"military_plate_vest"};
inline bool stock_output(const std::string& id) { for (const char* s : kStockOutputs) if (id == s) return true; return false; }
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

// APOC_GUN: the stock gun families by class, for what a gun is built from.
enum class GunFamily { Pistol, Smg, Shotgun, Rifle, Sniper, MachineGun };
inline GunFamily gun_family(const std::string& cls) {
    if (contains(cls, "shotgun")) return GunFamily::Shotgun;
    if (contains(cls, "machine_gun") || contains(cls, "mg3") || contains(cls, "squad_automatic")) return GunFamily::MachineGun;
    if (contains(cls, "sniper")) return GunFamily::Sniper;
    if (contains(cls, "submachine")) return GunFamily::Smg;
    if (contains(cls, "pistol") || contains(cls, "revolver")) return GunFamily::Pistol;
    return GunFamily::Rifle;
}
// A stock gun from parts: barrel, receiver and springs, a stock for long guns; lubricant from tier 3, military alloy
// in the top tiers. Quality rolls; needs a blueprint.
inline void gun_recipe(const Entry& e, Recipe& r) {
    int t = std::max(0, std::min(5, int(e.tech_tier)));
    GunFamily f = gun_family(e.cls);
    int barrels = f == GunFamily::MachineGun ? 2 : 1;
    int springs = f == GunFamily::Pistol || f == GunFamily::Shotgun ? 1 : f == GunFamily::MachineGun ? 3 : 2;
    bool stock = f != GunFamily::Pistol;
    r.bench = Bench::Gunsmith;
    r.inputs = {{"apoc_gun_barrel", barrels}, {"apoc_gun_receiver", 1}, {"apoc_gun_spring", springs}};
    if (stock) r.inputs.push_back({"apoc_gun_stock", 1});
    if (f == GunFamily::Pistol) r.inputs.push_back({"apoc_plastic", 1});   // the grip
    if (t >= 3) r.inputs.push_back({"apoc_lubricant", 1});
    if (t >= 4) r.inputs.push_back({"apoc_military_alloy", t >= 5 ? 2 : 1});
    r.seconds = 40 + 15 * t; r.quality = true; r.blueprint = true;
}
// The stock calibres (ammo box id -> rounds a box holds, what one box takes). Unknown boxes: a pistol-ish default.
struct Calibre { const char* key; int rounds; int powder, brass, lead, steel, plastic; int tier; };
inline constexpr Calibre kCalibres[] = {
    {"9mm", 30, 1, 1, 1, 0, 0, 1},
    {"357", 30, 2, 1, 1, 0, 0, 1},
    {"45_", 30, 2, 1, 2, 0, 0, 2},
    {"556", 20, 2, 2, 1, 1, 0, 3},
    {"762", 20, 3, 2, 1, 1, 0, 3},
    {"308", 20, 3, 2, 2, 0, 0, 2},
    {"12_gauge", 12, 2, 1, 3, 0, 1, 1},   // shells: a plastic hull, a brass head, lead shot
};
inline const Calibre* calibre_of(const std::string& id) {
    for (const auto& c : kCalibres) if (id.rfind(c.key, 0) == 0 || contains(id, c.key)) return &c;
    return nullptr;
}
inline void ammo_recipe(const Entry& e, Recipe& r) {
    static constexpr Calibre fallback{"", 20, 2, 1, 1, 0, 0, 2};
    const Calibre* c = calibre_of(e.id);
    if (!c) c = &fallback;
    r.bench = Bench::Gunsmith; r.count = c->rounds; r.seconds = 12;
    r.inputs = {{"apoc_gunpowder", c->powder}, {"apoc_brass", c->brass}, {"apoc_lead", c->lead}};
    if (c->steel) r.inputs.push_back({"apoc_steel", c->steel});      // steel cores (rifle)
    if (c->plastic) r.inputs.push_back({"apoc_plastic", c->plastic});
    r.tier = std::max(r.tier, c->tier);
    r.blueprint = c->tier >= 3;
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
    // APOC_GUN: every stock calibre is loaded at the Gunsmith Bench from gunpowder, brass and lead (ammo_recipe below);
    // the recipe's count is rounds, one box of the stock size. Shells for the vehicle cannons too.
    if (k == "ammo_box") { ammo_recipe(e, r); return true; }
    if (contains(e.id, "shell") && k == "component_accessory") {
        r.bench = Bench::Gunsmith; r.inputs = {{"apoc_gunpowder", 6}, {"apoc_brass", 4}, {"apoc_steel", 3}}; r.seconds = 40; r.blueprint = true; return true;
    }
    // Attachments: silencers (no class in the stock file) from a barrel's steel and springs; magazines need springs.
    if (contains(e.id, "silencer")) {
        r.bench = Bench::Gunsmith; r.inputs = {{"apoc_steel", t >= 5 ? 3 : 2}, {"apoc_gun_spring", 1}, {"apoc_rubber", 1}}; r.seconds = 30; r.blueprint = true; return true;
    }
    if (k.rfind("gun_magazine", 0) == 0) { r.bench = Bench::Gunsmith; r.inputs = {{"apoc_steel", t >= 4 ? 2 : 1}, {"apoc_gun_spring", 1}}; r.seconds = 10; return true; }
    if (k.rfind("gun_sight", 0) == 0 || k == "laser_sight" || k == "component_accessory") { r.bench = Bench::Gunsmith; add("apoc_glass", 1); add("apoc_steel", 1); if (t >= 3) add("apoc_electronics", 1); r.seconds = 20; r.blueprint = true; return true; }
    if (k.rfind("gun_", 0) == 0) { gun_recipe(e, r); return true; }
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
// What wear does to output (APOC_WEAR, see wear_fx below): the grade's power times the wear curve, 60% at 0.
inline double wear_power(const Wear& w);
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

// ------------------------------------------------------------------ APOC_WEAR: real wear on stock mechanical parts
// Nate's design: found gear is worn or broken, every mechanical vehicle part wears with use, and the grade (crafted
// roll or found roll) sets reliability and power. The host keeps a Wear record per placed stock part ("v<vehicle>/
// c<component>", saved like fuel and plots) and scales the game's own per-tick outputs with wear_fx:
//   engine      power (the torque it hands the drivetrain), misfires, and now and then a stall when badly worn
//   gearbox     slip: the torque node's clutch factor, so a worn box loses some drive
//   battery     capacity: charge above the worn capacity is lost
//   alternator  output: the energy it makes per tick (it still takes the same torque: it runs hotter, less useful)
//   wheel, differential, pump, turbo, motor: wear and show their condition; no safe output to scale yet (tyre grip
//               has no field on the part; pumps and turbos move gas inside the stock tick)
// Moderate by design (Nate: fun, not punishing): a fully worn engine still makes 60% and misfires about 5% of the time.
enum class WearKind : int { None, Engine, Gearbox, Differential, Wheel, Alternator, Motor, Pump, Turbo, Battery, Count };
inline constexpr const char* kWearKindNames[] = {"Part", "Engine", "Gearbox", "Differential", "Wheel and tyre", "Alternator", "Electric motor", "Pump", "Turbo", "Battery"};
inline const char* wear_kind_name(WearKind k) { int i = int(k); return i >= 0 && i < int(WearKind::Count) ? kWearKindNames[i] : "Part"; }
// The stock class of a part, as its definition names it, to what wears on it.
inline WearKind wear_kind(const std::string& cls) {
    if (cls == "engine" || cls == "jet_engine_combustion") return WearKind::Engine;
    if (cls == "gearbox" || cls == "gearbox_b" || cls == "gearbox_c" || cls == "gearbox_fixed_ratio" || cls == "pivot_gearbox" || cls == "pivot_gearbox_b" ||
        cls == "jet_engine_gearbox" || cls == "jet_engine_gearbox_nose" || cls == "clutch")
        return WearKind::Gearbox;
    if (cls == "differential_gearbox") return WearKind::Differential;
    if (cls == "wheel" || cls == "wheel_hydraulic" || cls.rfind("roller_wheel_", 0) == 0) return WearKind::Wheel;
    if (cls == "alternator") return WearKind::Alternator;
    if (cls == "motor") return WearKind::Motor;
    if (cls == "gas_pump" || cls == "liquid_pump") return WearKind::Pump;
    if (cls == "gas_pump_centrifugal") return WearKind::Turbo;
    if (cls == "battery") return WearKind::Battery;
    return WearKind::None;
}
// How fast each kind wears against an engine at the same load (gearboxes and bearings outlast the engine).
inline double wear_rate(WearKind k) {
    switch (k) {
        case WearKind::Engine: return 1.0;
        case WearKind::Turbo: return 0.9;
        case WearKind::Wheel: return 0.8;
        case WearKind::Gearbox: case WearKind::Pump: return 0.6;
        case WearKind::Differential: case WearKind::Alternator: case WearKind::Motor: return 0.5;
        default: return 0.5;
    }
}
// The grade's reliability: how much more (or less) often a worn part of this grade misbehaves (Standard 1).
inline double reliability(Quality q) {
    switch (q) {
        case Quality::Junk: return 1.5;
        case Quality::Worn: return 1.2;
        case Quality::Fine: return 0.8;
        case Quality::Military: return 0.6;
        default: return 1.0;
    }
}
inline double wear_fraction(const Wear& w) { return std::max(0.0, std::min(1.0, 1.0 - w.condition / 100.0)); }
inline constexpr double kMisfireSeconds = 0.25;    // one misfire: no drive for this long
inline constexpr double kStallSeconds = 2.0;       // a stall: no fuel long enough that an idling engine dies (stock: under 6 rps)
struct WearFx {
    double power = 1;          // engines, alternators: output multiplier (grade x wear)
    double misfire_rate = 0;   // engines: misfires per second
    double stall_rate = 0;     // engines: stalls per second
    double slip = 0;           // gearboxes: share of the clutch factor lost
    double capacity = 1;       // batteries: usable share of the capacity
};
// The effects of a part's wear and grade. Wear under 30% does nothing but the grade's few percent; past that it
// ramps in: at 100% wear an engine makes 60% (times the grade), misfires about 5% of the time (x reliability) and
// stalls about once every 8 minutes of running; a gearbox slips 25%; a battery holds 60%.
inline WearFx wear_fx(const Wear& w, WearKind k) {
    WearFx fx;
    double x = wear_fraction(w), rel = reliability(w.quality);
    double ramp = std::max(0.0, (x - 0.3) / 0.7);              // 0 up to 30% wear, 1 at 100%
    double grade = quality_stats(w.quality).power;
    double curve = 1.0 - 0.4 * std::pow(x, 1.5);               // 100% at new, 86% at half, 60% at 100% wear
    if (k == WearKind::Engine || k == WearKind::Alternator || k == WearKind::Motor || k == WearKind::Turbo || k == WearKind::Pump) fx.power = grade * curve;
    if (k == WearKind::Engine) {
        double share = std::min(0.08, 0.05 * ramp * ramp * rel);   // share of the time misfiring
        fx.misfire_rate = share / kMisfireSeconds;
        fx.stall_rate = x > 0.85 ? 0.002 * (x - 0.85) / 0.15 * rel : 0;
    }
    if (k == WearKind::Gearbox) fx.slip = std::min(0.35, 0.25 * ramp * ramp * rel);
    if (k == WearKind::Battery) fx.capacity = std::max(0.5, std::min(1.0, curve * std::min(1.0, grade)));
    return fx;
}
inline double wear_power(const Wear& w) { return wear_fx(w, WearKind::Engine).power; }
// The engine's work this tick after wear: what the tick added to a value (a torque node's pending rev/s, the engine's
// own speed) scaled by power, nothing while misfiring. `spin` is the shaft's speed before the tick: only a push the
// way it already turns (or any push from standstill) is drive; drag the other way passes untouched (a worn engine is
// weaker, not a brake).
inline double scale_gain(double before, double after, double spin, double power, bool misfiring) {
    if (!std::isfinite(before) || !std::isfinite(after) || !std::isfinite(spin)) return after;
    double gain = after - before;
    double dir = std::fabs(spin) > 1e-6 ? (spin > 0 ? 1.0 : -1.0) : (gain >= 0 ? 1.0 : -1.0);
    if (gain * dir <= 0) return after;
    return before + gain * (misfiring ? 0.0 : std::max(0.0, std::min(1.2, power)));
}
// The clutch factor a worn gearbox's torque node gets after the stock tick set it.
inline double slipped_clutch(double clutch, double slip) { return std::isfinite(clutch) ? clutch * (1.0 - std::max(0.0, std::min(0.9, slip))) : clutch; }
// A battery: the charge it can hold after wear.
inline double battery_cap(double energy, double capacity, double share) {
    if (!std::isfinite(energy) || !std::isfinite(capacity) || capacity <= 0) return energy;
    return std::min(energy, capacity * std::max(0.0, std::min(1.0, share)));
}
// Battery wear from use: about 500 full charge cycles from new to worn out (load is |energy moved| / capacity).
inline void battery_wear(Wear& w, double moved_share, double dt) {
    double cycles = std::max(0.0, std::min(2.0, moved_share)) / 2.0;   // a charge and a discharge = one cycle
    double q = w.quality == Quality::Military ? 0.6 : w.quality == Quality::Fine ? 0.8 : w.quality == Quality::Junk ? 1.5 : w.quality == Quality::Worn ? 1.2 : 1.0;
    w.condition = std::max(0.0, w.condition - cycles * 100.0 / 500.0 * q);
    w.hours += std::max(0.0, dt) / 3600.0;
}
// Found parts come pre-worn (Nate), better the deeper the tier they turn up at: tier 0-1 town junk 35-80% of the
// grade's top condition, tier 4-5 (bunker and military gear) 55-95%.
inline double found_condition(Quality q, uint64_t roll, int tier) {
    double top = quality_stats(q).top_condition;
    double t = std::max(0, std::min(5, tier)) / 5.0;
    double lo = 0.35 + 0.2 * t, hi = 0.8 + 0.15 * t;
    return std::max(10.0, top * (lo + (hi - lo) * unit(mix(roll ^ 0x77u))));
}
// What a repair takes for each kind: steel and lubricant for the moving metal, rubber for tyres, copper and wiring
// for the electric parts, all scaled to the wear (one lot per 10 points missing).
inline std::vector<Stack> repair_cost_for(const Wear& w, WearKind k) {
    int missing = int(std::ceil((w.top - w.condition) / 10.0));
    if (missing <= 0) return {};
    switch (k) {
        case WearKind::Wheel: return {{"apoc_rubber", std::max(1, (missing + 1) / 2)}, {"apoc_scrap_metal", std::max(1, missing / 3)}};
        case WearKind::Battery: return {{"apoc_copper", std::max(1, missing / 3)}, {"apoc_plastic", std::max(1, missing / 4)}};
        case WearKind::Alternator: case WearKind::Motor: return {{"apoc_copper", std::max(1, missing / 3)}, {"apoc_wiring", std::max(1, missing / 3)}, {"apoc_lubricant", 1}};
        case WearKind::Engine: case WearKind::Gearbox: case WearKind::Differential: case WearKind::Pump: case WearKind::Turbo: return repair_cost(w, true);
        default: return repair_cost(w, false);
    }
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
// kTreeRegrowDays in-game days. A felled tree goes at once (APOC_TREE instant removal, anyapocalypse_mod.cpp): the
// host takes its physics object out of the server scene, and every PC (host included) takes it out of its own
// client scene and sinks its render element underground (spots_in_box and felled_hits below pick which). Tiles
// loaded later leave it out of their vegetation list (felled_hits; the game builds trees from that list).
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
// `cache`: a rare richer loot spot (about 1 in 15 rooms). The real vaults are below (APOC_VAULT). From loot level 2
// deep rooms now and then hold one of the boss materials too (never the Reactor Core: boss and vault only).
inline std::vector<Stack> bunker_bonus(uint64_t roll, int depth, bool cache) {
    std::vector<Stack> out;
    Rng g(roll);
    if (cache) {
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
    if (depth >= 2) {
        static const char* const rare[] = {"apoc_mutagen_gland", "apoc_composite_plate", "apoc_servo_actuator"};
        if (g.real() < c * 0.12) out.push_back({rare[g.next() % 3], 1});
    }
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

// ------------------------------------------------------------------ bunker bosses
// Nate (2026-12-09): three bosses per bunker, each harder than the last, the hardest in the final room (the one
// with the self-destruct button), two smaller ones on other random floors or rooms. He approves the looks first, so
// nothing here spawns or registers while kBossesEnabled is false: no boss zombie definitions are written and the
// bunker populate hook is not installed. Research notes (proven / likely / unproven) are in the comments below.
//
// The game has three bunkers, all built by the same generator (server_scene.dungeon_manager.create makes three
// dungeon_location at fixed transforms; generate builds layer 0, mid layers and an end layer with the command
// centre). There are no bunker types or tech tiers in the data: they differ by place, seed and keycard, and each
// completed bunker raises dungeon_manager.m_completed_count (the loot tier). So the boss sets go by bunker id
// (dungeon_location.m_unique_id, 0..2) with their themes, and every boss gets kBossProgressScale more health and
// damage per bunker already completed, whatever order the bunkers are done in.
inline constexpr bool kBossesEnabled = true;    // Nate picked the looks (2026-12-09; anyapocalypse_boss_mesh.h picked_boss)
inline constexpr double kBossProgressScale = 0.2;
enum class BossRole { MiniA, MiniB, Final };
// Abilities, each built from what the game has (see boss_ability_route for how sure each one is).
enum BossAbility : uint32_t {
    AbPlating = 1,    // armour pool: gun hits mostly soak into it until it breaks (zombie damage hook)
    AbSummon = 2,     // calls a pack once when its health first drops under summon_at (create_zombie_attack)
    AbEnrage = 4,     // faster and harder hitting under enrage_at (swaps to its _enraged twin definition)
    AbCharge = 8,     // lunging hit with a big knock-down (attack_jump_force and attack_knockback)
    AbAcidSpit = 16,  // the stock acid class's ranged acid attack and back-off (class "acid")
    AbScream = 32,    // when it first sees you, calls nearby zombies to its position (create_zombie_investigate)
    AbRegen = 64,     // heals back when it has not been hit for a while
    AbInfect = 128,   // its hits add infection on top of the damage
};
struct BossDrop { const char* id; int min, max; };
struct BossDef {
    const char* id; const char* name; int bunker; BossRole role;
    const char* base;     // stock zombie kind it is cloned from (zombie_<base>, keeps its class, anims and sounds)
    double health;        // maximum_blood (stock zombie_basic 6, zombie_tank 18)
    double walk, run;     // move_speed_walk / move_speed_run in m/s (basic 0.8 / 1.8, fast 0.8 / 4.0, tank 0.5 / 1.2)
    double damage;        // attack_damage per hit (basic 0.1)
    double knockback;     // attack_knockback (basic 200, tank 400)
    double jump_force;    // attack_jump_force (default 200)
    double scale;         // body size: baked into the boss's own .anim (anyapocalypse_boss_looks.h) and the capsule
    uint8_t eye[3]; double eye_scale;   // eye_shine_color / eye_shine_scale (stock 0: no glow)
    uint32_t abilities;
    double plating;       // AbPlating pool in blood units (0 = none)
    double summon_at; int summon_count; const char* summon_kind;
    double enrage_at;
    BossDrop drops[4];
};
inline constexpr BossDef kBosses[] = {
    // Bunker 1 (id 0): Quarantine Wing. Bio-hazard: chargers, acid and a hive that breeds.
    {"apoc_boss_orderly", "The Orderly", 0, BossRole::MiniA, "fast", 30, 0.9, 4.2, 0.15, 300, 350, 1.08, {170, 230, 150}, 0.6,
     AbCharge | AbEnrage, 0, 0, 0, nullptr, 0.3, {{"apoc_mutagen_gland", 1, 1}, {"apoc_circuit_core", 1, 2}}},
    {"apoc_boss_incubator", "The Incubator", 0, BossRole::MiniB, "acid", 48, 0.7, 2.6, 0.18, 250, 200, 1.18, {200, 230, 40}, 0.8,
     AbAcidSpit | AbSummon, 0, 0.5, 4, "apoc_crawler", 0, {{"apoc_mutagen_gland", 1, 2}, {"apoc_power_cell", 1, 1}}},
    {"apoc_boss_mother", "Mother Culture", 0, BossRole::Final, "tank", 120, 0.5, 1.5, 0.28, 600, 300, 1.35, {120, 255, 60}, 1.1,
     AbRegen | AbSummon | AbInfect, 0, 0.5, 6, "apoc_bloater", 0,
     {{"apoc_mutagen_gland", 3, 4}, {"apoc_circuit_core", 2, 2}, {"apoc_blueprint", 2, 2}}},
    // Bunker 2 (id 1): Garrison Armoury. Dead soldiers in their kit: plates that shrug off small arms.
    {"apoc_boss_sergeant", "Sergeant Rot", 1, BossRole::MiniA, "basic", 42, 0.8, 2.2, 0.2, 300, 200, 1.1, {255, 170, 40}, 0.6,
     AbPlating | AbScream, 18, 0, 3, "apoc_armoured", 0, {{"apoc_composite_plate", 1, 1}, {"apoc_military_alloy", 2, 2}}},
    {"apoc_boss_breacher", "The Breacher", 1, BossRole::MiniB, "tank", 72, 0.6, 2.0, 0.3, 700, 500, 1.25, {255, 120, 30}, 0.8,
     AbCharge | AbPlating, 30, 0, 0, nullptr, 0, {{"apoc_composite_plate", 1, 2}, {"apoc_military_alloy", 2, 3}}},
    {"apoc_boss_colonel", "The Colonel", 1, BossRole::Final, "tank", 160, 0.6, 1.7, 0.35, 800, 300, 1.4, {255, 60, 30}, 1.1,
     AbPlating | AbScream | AbEnrage, 60, 0, 6, "apoc_armoured", 0.3,
     {{"apoc_composite_plate", 2, 3}, {"apoc_military_alloy", 3, 4}, {"apoc_blueprint", 2, 2}}},
    // Bunker 3 (id 2): Reactor Command. The turbine and power crews: fast, burning, and the core's guardian.
    {"apoc_boss_lineman", "The Lineman", 2, BossRole::MiniA, "fast", 54, 0.9, 4.6, 0.22, 350, 400, 1.12, {80, 180, 255}, 0.7,
     AbCharge | AbEnrage, 0, 0, 0, nullptr, 0.4, {{"apoc_servo_actuator", 1, 1}, {"apoc_power_cell", 2, 2}}},
    {"apoc_boss_stoker", "The Stoker", 2, BossRole::MiniB, "acid", 90, 0.7, 2.8, 0.3, 400, 250, 1.25, {255, 130, 20}, 0.9,
     AbAcidSpit | AbPlating, 25, 0, 0, nullptr, 0, {{"apoc_servo_actuator", 1, 2}, {"apoc_power_cell", 2, 2}}},
    {"apoc_boss_warden", "The Core Warden", 2, BossRole::Final, "tank", 220, 0.6, 1.9, 0.42, 900, 400, 1.5, {120, 240, 255}, 1.3,
     AbPlating | AbSummon | AbEnrage, 80, 0.5, 6, "apoc_brute", 0.25,
     {{"apoc_reactor_core", 1, 1}, {"apoc_power_cell", 3, 3}, {"apoc_circuit_core", 2, 2}, {"apoc_blueprint", 3, 3}}},
};
inline constexpr int kBossCount = int(sizeof(kBosses) / sizeof(kBosses[0]));
inline constexpr int kBunkerCount = 3;
inline constexpr const char* kBunkerThemes[kBunkerCount] = {"Quarantine Wing", "Garrison Armoury", "Reactor Command"};
inline const BossDef* boss(const std::string& id) { for (const auto& b : kBosses) if (id == b.id) return &b; return nullptr; }
inline const BossDef* bunker_boss(int bunker, BossRole role) {
    for (const auto& b : kBosses) if (b.bunker == ((bunker % kBunkerCount) + kBunkerCount) % kBunkerCount && b.role == role) return &b;
    return nullptr;
}
inline int ability_count(uint32_t a) { int n = 0; for (; a; a &= a - 1) ++n; return n; }

// Bunker-only boss drops, in kMaterials since APOC_VAULT (looks: design A until Nate picks). With the three bunker
// materials already in (military alloy, circuit core, power cell) that makes seven bunker-only things.
struct BossMaterial { const char* id; const char* name; const char* unlocks; };
inline constexpr BossMaterial kBossMaterials[] = {
    // Acid rounds are left out: the stock guns take ammo by hard-coded stock ammo-box id (proven static, e.g.
    // gun_pump_action_shotgun names 12_gauge_shotgun_cartridges_ammobox), so a new ammo item would load into nothing.
    {"apoc_mutagen_gland", "Mutagen Gland", "Antiviral Serum (clears infection), at the Refinery"},
    {"apoc_composite_plate", "Composite Plate", "The stock Ballistic Vest (plate carrier) and the Composite Wall, at the Fab Lab"},
    {"apoc_servo_actuator", "Servo Actuator", "The Servo Gate (hinge it, drive it from a stepper motor), at the Fab Lab"},
    {"apoc_reactor_core", "Reactor Core", "The Compact Reactor: a no-fuel 15 kW generator for a whole base, at the Fab Lab"},
};
inline bool boss_material(const std::string& id) { for (const auto& m : kBossMaterials) if (id == m.id) return true; return false; }

// How each ability would be built, and how sure we are (static reading of 0.1.27 / the 0.2.0 reference; no game here).
inline const char* boss_ability_route(BossAbility a) {
    switch (a) {
        case AbPlating: return "likely: hook server_scene.actor_zombie.damage (AnyCareer hooks it), scale gun hits by plating_absorb";
        case AbSummon: return "likely: create_zombie_attack / create_zombie_investigate around it (bound; noise spawns use it)";
        case AbEnrage: return "unproven: swap actor_zombie.m_definition (+536) and m_definition_id to the _enraged twin";
        case AbCharge: return "likely: attack_jump_force and attack_knockback are read into the hit (proven fields)";
        case AbAcidSpit: return "likely: the stock acid class has its own acid attack and 6 m flee (class acid)";
        case AbScream: return "likely: create_zombie_investigate toward it when its AI first targets a player";
        case AbRegen: return "unproven: write the actor's blood back up on the host tick after 8 s unhit";
        case AbInfect: return "unproven: add infection on the hit player (needs a character damage hook)";
    }
    return "";
}

// Stats with progress: each bunker already completed adds kBossProgressScale to health and damage.
inline double boss_progress(int completed) { return 1.0 + kBossProgressScale * std::clamp(completed, 0, kBunkerCount); }
// A rough "how long it lives and how hard it hits" score, for ordering tests: effective health x damage x pace.
inline double boss_threat(const BossDef& b) {
    double eff = b.health + b.plating * 4.0;   // plating soaks ~80% of gun damage: worth about 4x its pool
    return eff * b.damage * (0.5 + b.run / 4.0) * (1.0 + 0.15 * ability_count(b.abilities));
}

// Armour plating: gun hits pass 20% through while the pool lasts (the pool takes the rest), melee breaks it faster
// (50% through, the pool loses 1.5x), explosions ignore it and wreck it (2x). Damage types are e_actor_damage_type
// (0.2.0 reference): weapon_melee 0, weapon_gun 1, impact 2, weapon_grenade 3, environment_explosion 4, injury 5, acid 6.
inline double plating_absorb(double& pool, double dmg, int type) {
    if (pool <= 0 || dmg <= 0) return dmg;
    double through = 1.0, wear = 0.0;
    if (type == 1) { through = 0.2; wear = 0.8; }
    else if (type == 0) { through = 0.5; wear = 1.5; }
    else if (type == 3 || type == 4) { through = 1.0; wear = 2.0; }
    else return dmg;
    double cost = dmg * wear;
    if (cost <= pool) { pool -= cost; return dmg * through; }
    double covered = pool / wear;   // the part of the hit the last of the plating still caught
    pool = 0;
    return covered * through + (dmg - covered);
}
// One-shot triggers as health falls from `before` to `after` (fractions of maximum).
struct BossTriggers { bool summon = false, enrage = false; };
inline BossTriggers boss_triggers(const BossDef& b, double before, double after) {
    BossTriggers t;
    if ((b.abilities & AbSummon) && b.summon_at > 0 && before > b.summon_at && after <= b.summon_at) t.summon = true;
    if ((b.abilities & AbEnrage) && b.enrage_at > 0 && before > b.enrage_at && after <= b.enrage_at) t.enrage = true;
    return t;
}
inline int boss_drop_count(const BossDrop& d, uint64_t roll) { return d.max <= d.min ? d.min : d.min + int(roll % uint64_t(d.max - d.min + 1)); }

// Where they go. Bunker layers stream in one at a time (server_scene.dungeon.populate(dungeon, scene, dungeon_id,
// layer_index), once per layer). The final room is the tile whose definition has the button_destruct entity (one stock
// definition has it, in the end layer's command centre). Mini A and B take two different random non-final layers;
// with only one non-final layer they share it (different rooms); with none they go in other rooms of the end layer.
struct BossPlan { int mini_a_layer = 0, mini_b_layer = 0, final_layer = 0; };
inline BossPlan boss_plan(uint64_t seed, int layers) {
    BossPlan p;
    layers = std::max(1, layers);
    p.final_layer = layers - 1;
    int open = layers - 1;   // non-final layers
    if (open <= 0) { p.mini_a_layer = p.mini_b_layer = p.final_layer; return p; }
    Rng g(seed ^ 0xB055B055ull);
    p.mini_a_layer = g.range(0, open - 1);
    if (open == 1) { p.mini_b_layer = p.mini_a_layer; return p; }
    int b = g.range(0, open - 2);
    p.mini_b_layer = b >= p.mini_a_layer ? b + 1 : b;
    // Mini B is the harder one: keep it the deeper of the two (further from the entrance).
    if (p.mini_b_layer < p.mini_a_layer) std::swap(p.mini_a_layer, p.mini_b_layer);
    return p;
}
// Picks a room (tile index) among `candidates` rooms of a layer that have creature spawn spots, never `avoid`
// (the button room, or the other mini's room). Returns -1 when there is none.
inline int boss_pick_room(uint64_t seed, int candidates, int avoid = -1, int avoid2 = -1) {
    int ok = 0;
    for (int i = 0; i < candidates; ++i) if (i != avoid && i != avoid2) ++ok;
    if (ok == 0) return -1;
    int k = int(mix(seed ^ 0x5EEDull) % uint64_t(ok));
    for (int i = 0; i < candidates; ++i) if (i != avoid && i != avoid2 && k-- == 0) return i;
    return -1;
}

// ------------------------------------------------------------------ APOC_VAULT: bunker vaults and harder layers
// Each bunker has one vault: a sealed strongbox (kExtraItems apoc_vault_case_<bunker>) the populate hook leaves in a
// room of the end layer the first time that layer streams in, guarded by a Vault Sentry (kVaultGuards, a scaled
// stock tank: no new look). Its key (apoc_vault_key_<bunker>) drops from the bunker's final boss while bosses are on
// (kBossesEnabled), else from the sentry. Carry both and open it from the Workshop (Vault tab): the strongbox and the
// key are used up and the vault loot goes into your inventory. Once per bunker, kept in the world file ("vault"
// lines): placed, key dropped, opened. The stock keycard reader route was read and left: the readers are vehicle
// parts inside dungeon_assets button vehicles that the generator places for its own puzzle (door + key) with the
// key string "S0<id>"; making a new locked door in a bunker would mean new generator entities (unproven).
inline constexpr const char* kVaultKeys[kBunkerCount] = {"apoc_vault_key_0", "apoc_vault_key_1", "apoc_vault_key_2"};
inline constexpr const char* kVaultCases[kBunkerCount] = {"apoc_vault_case_0", "apoc_vault_case_1", "apoc_vault_case_2"};
struct VaultGuard { const char* id; const char* name; const char* base; double health, speed, damage; };
inline constexpr VaultGuard kVaultGuards[kBunkerCount] = {   // x the stock kind's own values (tank: 18 blood)
    {"apoc_vault_guard_0", "Containment Sentry", "tank", 1.6, 1.0, 1.6},
    {"apoc_vault_guard_1", "Armoury Sentry", "tank", 2.0, 1.05, 1.9},
    {"apoc_vault_guard_2", "Core Sentry", "tank", 2.5, 1.1, 2.2},
};
inline int bunker_index(int id) { return ((id % kBunkerCount) + kBunkerCount) % kBunkerCount; }
inline int vault_of_key(const std::string& id) { for (int b = 0; b < kBunkerCount; ++b) if (id == kVaultKeys[b]) return b; return -1; }
inline int vault_of_case(const std::string& id) { for (int b = 0; b < kBunkerCount; ++b) if (id == kVaultCases[b]) return b; return -1; }
inline int vault_of_guard(const std::string& id) { for (int b = 0; b < kBunkerCount; ++b) if (id == kVaultGuards[b].id) return b; return -1; }
// Which zombie carries bunker b's vault key: the final boss while bosses are on, else the sentry.
inline const char* vault_key_carrier(int bunker, bool bosses_on) {
    bunker = bunker_index(bunker);
    if (bosses_on) if (const BossDef* f = bunker_boss(bunker, BossRole::Final)) return f->id;
    return kVaultGuards[bunker].id;
}
// The bunker whose key a dead zombie of this definition drops, or -1.
inline int vault_key_of_death(const std::string& def_id, bool bosses_on) {
    for (int b = 0; b < kBunkerCount; ++b) if (def_id == vault_key_carrier(b, bosses_on)) return b;
    return -1;
}
// 0 not placed yet, 1 the strongbox is in the bunker (or carried), 2 opened. key: the key has dropped once.
struct VaultState { int state = 0; bool key = false; double x = 0, y = 0, z = 0; };
inline constexpr int kVaultNone = 0, kVaultSealed = 1, kVaultOpened = 2;
// The vault's room among a layer's rooms: a seeded room other than the self-destruct room (so you search the end
// layer for it), the button room when it is the only one, -1 with no rooms.
inline int vault_pick_room(uint64_t seed, int rooms, int button) {
    if (rooms <= 0) return -1;
    int r = boss_pick_room(seed ^ 0x7A017ull, rooms, button);
    return r >= 0 ? r : (button >= 0 && button < rooms ? button : 0);
}
// What the vault holds: its bunker's own material in plenty, a little of the other two, the old bunker materials,
// blueprints, and one themed prize (serum, the stock Ballistic Vest, or the Reactor Core and more cells). Each
// bunker already completed adds a little.
inline std::vector<Stack> vault_loot(int bunker, uint64_t roll, int completed) {
    bunker = bunker_index(bunker);
    completed = std::clamp(completed, 0, kBunkerCount);
    Rng g(roll ^ 0x7A017ull);
    static const char* const own[kBunkerCount] = {"apoc_mutagen_gland", "apoc_composite_plate", "apoc_servo_actuator"};
    std::vector<Stack> out;
    out.push_back({own[bunker], 3 + g.range(0, 1) + completed / 2});
    for (int b = 0; b < kBunkerCount; ++b) if (b != bunker) out.push_back({own[b], 1});
    out.push_back({"apoc_military_alloy", 3 + g.range(0, 2) + completed});
    out.push_back({"apoc_circuit_core", 2 + g.range(0, 1)});
    out.push_back({"apoc_power_cell", 2 + g.range(0, 1)});
    out.push_back({"apoc_blueprint", 3 + completed});
    if (bunker == 0) out.push_back({"apoc_antiviral_serum", 3});
    else if (bunker == 1) out.push_back({"military_plate_vest", 1});
    else { out.push_back({"apoc_reactor_core", 1}); out.push_back({"apoc_power_cell", 2}); }
    return out;
}

// Harder layers: each bunker layer, when it first streams in, gets extra zombies from kZombies on top of the
// game's own: 1 near the entrance up to 6 on the end layer, a quarter more per bunker index (the three themes run
// easy to hard) and 15% more per bunker already completed, at most kMaxLayerExtras. Deeper layers draw the tougher
// kinds, and each bunker favours its theme's kinds.
inline constexpr int kMaxLayerExtras = 12;
inline double layer_depth(int layer, int layers) { return layers > 1 ? std::clamp(double(layer) / double(layers - 1), 0.0, 1.0) : 1.0; }
inline int layer_extra_zombies(int layer, int layers, int bunker, int completed) {
    if (layers <= 0 || layer < 0 || layer >= layers) return 0;
    double n = (1.0 + 5.0 * layer_depth(layer, layers)) * (1.0 + 0.25 * bunker_index(bunker) + 0.15 * std::clamp(completed, 0, kBunkerCount));
    return std::clamp(int(std::lround(n)), 0, kMaxLayerExtras);
}
inline double zombie_toughness(const ZombieVariant& z) { return z.health * z.damage; }
inline bool theme_kind(int bunker, const std::string& id) {
    switch (bunker_index(bunker)) {
        case 0: return id == "apoc_bloater" || id == "apoc_crawler";
        case 1: return id == "apoc_armoured" || id == "apoc_brute";
        default: return id == "apoc_screamer" || id == "apoc_brute";
    }
}
// The kZombies index for one extra zombie: near the entrance the weak kinds, at the end the tough ones.
inline int layer_zombie_pick(uint64_t roll, int layer, int layers, int bunker) {
    double lo = 1e9, hi = -1e9;
    for (const auto& z : kZombies) { lo = std::min(lo, zombie_toughness(z)); hi = std::max(hi, zombie_toughness(z)); }
    double d = layer_depth(layer, layers), w[kZombieCount], total = 0;
    for (int i = 0; i < kZombieCount; ++i) {
        double t = hi > lo ? (zombie_toughness(kZombies[i]) - lo) / (hi - lo) : 0.5;   // 0 weakest .. 1 toughest
        w[i] = (1.0 - d) * (1.2 - t) + d * (0.2 + t) * 2.0;
        if (theme_kind(bunker, kZombies[i].id)) w[i] *= 2.0;
        total += w[i];
    }
    double u = unit(mix(roll ^ 0x1A7E5ull)) * total;
    for (int i = 0; i < kZombieCount; ++i) { if (u < w[i]) return i; u -= w[i]; }
    return kZombieCount - 1;
}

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

// APOC_WEIGHT: a bulky material takes more than one cell of a backpack or storage grid (its "inventory" size, as a
// stock gun's 8 x 3); the description carries its weight. kBulkFootprints off: every stack takes one cell, as before.
inline constexpr bool kBulkFootprints = true;
inline std::string kg_text(double kg) { char b[32]; std::snprintf(b, sizeof b, kg < 1 ? "%.2g kg" : kg < 10 ? "%.1f kg" : "%.0f kg", kg); return b; }
inline std::string material_entry(const std::string& ammo_template, const Material& m) {
    std::vector<std::pair<std::string, std::string>> f = {
        {"id", quoted(m.id)}, {"name", quoted(m.name)}, {"description", quoted(std::string(m.text) + " " + kg_text(m.kg) + " each, a stack of " + std::to_string(m.stack) + ".")},
        {"category", m.kind == MatKind::Crop || m.kind == MatKind::Meal ? "\"food\"" : "\"miscellaneous\""},
        {"gun_magazine_capacity", std::to_string(m.stack)},
        {"tech_tier", tier_text(m.tier, m.spawn)}, {"spawn_probability", spawn_text(m.spawn)}, {"loot_group", quoted(m.loot_group)},
    };
    if (kBulkFootprints && (m.bulk_w > 1 || m.bulk_h > 1))
        f.push_back({"inventory", "{\"size\": [" + std::to_string(std::max(1, m.bulk_w)) + ", " + std::to_string(std::max(1, m.bulk_h)) + "], \"types\": [], \"grids\": []}"});
    return clone_entry(ammo_template, f);
}
// APOC_VAULT kExtraItems: never world loot (tier 99, spawn 0); an ammo_box clone holds `stack`.
inline std::string extra_entry(const std::string& tmpl, const ExtraItem& x) {
    std::vector<std::pair<std::string, std::string>> f = {
        {"id", quoted(x.id)}, {"name", quoted(x.name)}, {"description", quoted(x.text)}, {"tech_tier", "99"}, {"spawn_probability", "0.0"},
    };
    if (std::string(x.template_class) == "ammo_box") { f.push_back({"gun_magazine_capacity", std::to_string(std::max(1, x.stack))}); f.push_back({"category", "\"miscellaneous\""}); }
    return clone_entry(tmpl, f);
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
// the class's own. It stands on its whole bottom face (a mount face, as the stock furniture's: on a floor, a block or
// a truck bed) and takes a stock port only on its APOC_PORTS faces (compass_faces: the electric ones).
inline std::string part_entry(const PartDef& p, const std::string& mesh_path) {
    char zone[96];
    std::snprintf(zone, sizeof zone, "[%d, %d, %d]", std::max(0, p.cells[0] - 1), std::max(0, p.cells[1] - 1), std::max(0, p.cells[2] - 1));
    const char* category = p.kind == PartKind::Base ? "building" : p.kind == PartKind::Bench ? "storage" : "electric";
    auto faces = compass_faces(p);
    std::string surfaces = "        {\"pos\": [0, 0, 0], \"size\": [" + std::to_string(std::max(1, p.cells[0])) + ", " + std::to_string(std::max(1, p.cells[2])) + "], \"dir\": 2}";
    for (const auto& f : faces) surfaces += ",\n        " + face_json(f);
    return std::string("    {\n      \"id\": ") + quoted(p.id) + ",\n      \"name\": " + quoted(p.name) +
           ",\n      \"description\": " + quoted(p.text) + R"(,
      "class": "compass_sensor",
      "zones": [{"bounds_max": )" + zone + R"(}],
      "interaction_zones": [],
      "surfaces": [
)" + surfaces + R"(
      ],
      "logic_nodes": [],
      "mesh_static": {"mesh_path": )" + quoted(mesh_path) + R"(},
      "meshes_dynamic": [],
      "category": ")" + category + R"(",
      "tags_generated": ")" + (faces.empty() ? "" : "port,") + R"(",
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
    std::map<int, VaultState> vaults;           // APOC_VAULT: bunker id 0..2 -> its vault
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
    for (const auto& [b, v] : w.vaults) {
        char t[160];
        std::snprintf(t, sizeof t, "vault %d %d %d %.2f %.2f %.2f\n", b, v.state, v.key ? 1 : 0, v.x, v.y, v.z);
        o << t;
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
        else if (key == "vault") {
            int b = -1, st = 0, k = 0; VaultState v; l >> b >> st >> k >> v.x >> v.y >> v.z;
            if (l && b >= 0 && b < kBunkerCount) { v.state = std::clamp(st, kVaultNone, kVaultOpened); v.key = k != 0; w.vaults[b] = v; }
        }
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
    if (f == Fuel::Core || f == Fuel::None) return 0;   // the Compact Reactor takes no fuel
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
inline double generator_noise(Fuel f) { return f == Fuel::Wood ? 50 : f == Fuel::Coal ? 40 : f == Fuel::Core ? 8 : 25; }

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
// Which felled spots (their indices) lie inside an x/z box grown by `margin`: the spots a vegetation layer's
// bounds could hold.
inline std::vector<int> spots_in_box(const std::vector<Spot>& spots, double lo_x, double lo_z, double hi_x, double hi_z, double margin) {
    std::vector<int> out;
    if (!(lo_x <= hi_x && lo_z <= hi_z)) return out;
    for (int i = 0; i < int(spots.size()); ++i) {
        const Spot& s = spots[size_t(i)];
        if (s.x >= lo_x - margin && s.x <= hi_x + margin && s.z >= lo_z - margin && s.z <= hi_z + margin) out.push_back(i);
    }
    return out;
}
// Where a removed tree's render element goes: this far down (absolute, so doing it twice changes nothing), and
// anything below kTreeSunkBelow already went (no real ground is that low).
inline constexpr double kTreeSunkY = -1000, kTreeSunkBelow = -900;
inline bool tree_sunk(double y) { return y < kTreeSunkBelow; }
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
// OpenVault: a = the carried strongbox item id (APOC_VAULT).
enum class Act : int { None = 0, Craft, Study, Scrap, Repair, Plant, Water, Harvest, Fuel, ToggleLoot, Cancel, PutIn, TakeOut, Steam, WaterSource, OpenVault, Last = OpenVault };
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
    double load_kg = -1;       // APOC_WEIGHT: what the player carries (kg), -1 unknown (an older host)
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
    if (s.load_kg >= 0) { char b[48]; std::snprintf(b, sizeof b, "W\t%.2f\n", s.load_kg); o += b; }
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
        else if (f[0] == "W" && f.size() >= 2) { double kg = std::atof(f[1].c_str()); s.load_kg = std::isfinite(kg) && kg >= 0 && kg < 1e5 ? kg : -1; }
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
