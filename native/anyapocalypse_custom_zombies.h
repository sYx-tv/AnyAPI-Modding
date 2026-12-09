#pragma once
// AnyApocalypse custom zombies (APOC_CUSTOM_ZOMBIE): a player's own zombie models from Blender (the AnyModelLab
// workflow: export a stock look, edit it, save as .glb) become zombie kinds of AnyApocalypse at start-up.
//
//   <game>/AnyAPI and Modding/AnyApocalypse/zombies/<look>_<name>.glb   (+ optional <look>_<name>.txt settings)
//
// <look> is the stock look the model was made from (zombie_a .. zombie_x, or venom_zombie), so its file name says
// whose bones it borrows: every vertex takes the bone weights and UV of the nearest vertex of the player's own stock
// <look>.anim (zombiemodel::skin_like), and the stock skeleton and poses are copied unchanged. The result is written
// to rom/animations/apoc/apoc_custom_<name>.anim (+ _lod.anim, the same mesh) and the kind's definition (a clone of
// the stock definition of its "kind", with the .txt stats) goes into apoc_zombies.json beside our other kinds, so
// there is one zombie-definition hook. A <name>.report.txt beside the model says OK / FAILED and the triangle count.
//
// Pure logic, no game or Windows dependencies (tests/anyapocalypse_customz_test.cpp and the offline preview tool
// tools/anyapocalypse_custom_zombie_preview.cpp use it as the mod does). The helpers mirror AnyModelLab's
// (anymodellab_logic.h zombie_base / stem_id / parse_settings / zombie_entry) under our own namespace.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include "anyapocalypse_logic.h"
#include "zombie_model.h"

namespace anyapocalypse::customz {

constexpr const char* kIdPrefix = "apoc_custom_";
constexpr size_t kMaxModels = 32;
constexpr size_t kMaxFileBytes = 64u << 20;

// TEST MULTIPLIER (Nate, 2026-12-09: "spawning often enough to see it in game"). A model's "spawn" setting is its
// weight next to the basic zombie's 1.0; while custom zombies are being tried out every custom kind's weight is
// multiplied by this, so "spawn = 1.0" spawns about 3x as often as a basic zombie. Set back to 1.0 for release.
constexpr double kCustomZombieSpawnBoost = 3.0;
constexpr double kDefaultSpawn = 0.5;   // a model without a spawn line (AnyModelLab's default)

// "Zombie_X Barnacle-Bob.glb" -> "zombie_x_barnacle_bob". Empty when nothing usable is left.
inline std::string stem_id(const std::string& file) {
    std::string stem = file.substr(0, file.find_last_of('.'));
    std::string out;
    for (char c : stem) {
        unsigned char u = (unsigned char)c;
        if (std::isalnum(u)) out += char(std::tolower(u));
        else if (!out.empty() && out.back() != '_') out += '_';
        if (out.size() >= 48) break;
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}
// The stock look a model was made from, by its stem: zombie_a .. zombie_x or venom_zombie. Empty for anything else.
inline std::string look_of(const std::string& stem) {
    if (stem.rfind("venom_zombie", 0) == 0 && (stem.size() == 12 || stem[12] == '_')) return "venom_zombie";
    if (stem.size() >= 8 && stem.rfind("zombie_", 0) == 0 && stem[7] >= 'a' && stem[7] <= 'x' && (stem.size() == 8 || stem[8] == '_')) return stem.substr(0, 8);
    return {};
}
// The model's own name: the stem after "<look>_" ("zombie_x_barnaclebob" -> "barnaclebob"). Empty when none.
inline std::string name_of(const std::string& stem, const std::string& look) {
    return look.empty() || stem.size() <= look.size() + 1 ? std::string() : stem.substr(look.size() + 1);
}
// "barnacle_bob" -> "Barnacle Bob"
inline std::string display_name(const std::string& name) {
    std::string out; bool up = true;
    for (char c : name) {
        if (c == '_') { out += ' '; up = true; continue; }
        out += up ? char(std::toupper((unsigned char)c)) : c;
        up = false;
    }
    return out;
}
// The player's stock look, under rom/.
inline std::string stock_anim_path(const std::string& look) {
    return look == "venom_zombie" ? "animations/venom_zombie/venom_zombie/venom_zombie.anim" : "animations/zombie/zombie/" + look + ".anim";
}

// The settings file, plain "key = value" lines (# starts a comment), the same file AnyModelLab writes:
//   kind = basic | fast | tank | acid | ambush     (which stock zombie it behaves like; default basic, acid for venom)
//   health, walk, run, damage, spawn               (missing keys keep the kind's stock values; spawn: kDefaultSpawn)
struct Settings { std::string kind; std::map<std::string, double> numbers; };
inline Settings parse_settings(const std::string& text) {
    Settings s;
    size_t at = 0;
    auto trim = [](std::string v) {
        while (!v.empty() && std::isspace((unsigned char)v.back())) v.pop_back();
        size_t i = 0; while (i < v.size() && std::isspace((unsigned char)v[i])) ++i;
        v = v.substr(i);
        for (char& c : v) c = char(std::tolower((unsigned char)c));
        return v;
    };
    while (at < text.size()) {
        size_t end = text.find('\n', at); if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at); at = end + 1;
        if (auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (key == "kind") { s.kind = value; continue; }
        char* stop = nullptr;
        double d = std::strtod(value.c_str(), &stop);
        if (stop != value.c_str() && std::isfinite(d)) s.numbers[key] = d;
    }
    return s;
}

// The definition's spawn_probability (the field our kZombies kinds set, zombie_definition.m_spawn_probability: the
// natural spawn pool's weight): the setting times the stock basic zombie's weight (1.0) times the test boost.
inline double spawn_weight(const Settings& s, double basic_spawn) {
    auto it = s.numbers.find("spawn");
    double v = it == s.numbers.end() ? kDefaultSpawn : it->second;
    return std::max(0.0, v) * basic_spawn * kCustomZombieSpawnBoost;
}

// The kind's definition: the stock definition of zombie_<kind> (from the player's own zombie_definitions.json, never
// shipped) with our id, name, look and the settings' stats. "" with `error` set when it can't be made.
inline std::string definition_entry(const std::string& stock_text, const assetjson::Value& stock_root, const std::string& id, const std::string& name,
                                    const std::string& anim_path, const Settings& s, const std::string& default_kind, double& spawn, std::string& error) {
    std::string kind = s.kind.empty() ? default_kind : s.kind;
    static const char* kinds[] = {"basic", "fast", "tank", "acid", "ambush"};
    if (std::find_if(std::begin(kinds), std::end(kinds), [&](const char* k) { return kind == k; }) == std::end(kinds)) {
        error = "unknown kind \"" + kind + "\" (use basic, fast, tank, acid or ambush)"; return {};
    }
    const assetjson::Value *base = nullptr, *basic = nullptr;
    for (const auto& d : stock_root.get("definitions").array) {
        if (d.kind != 'o') continue;
        if (d.get("id").text == "zombie_" + kind) base = &d;
        if (d.get("id").text == "zombie_basic") basic = &d;
    }
    if (!base) { error = "the game has no zombie_" + kind; return {}; }
    double basic_spawn = 1.0;
    if (basic && basic->get("spawn_probability").kind == 'd') basic_spawn = basic->get("spawn_probability").number;
    spawn = spawn_weight(s, basic_spawn);
    auto num = [](double v) { char b[32]; std::snprintf(b, sizeof b, "%.4f", std::max(0.0, v)); return std::string(b); };
    std::vector<std::pair<std::string, std::string>> fields = {
        {"id", logic::quoted(id)}, {"name", logic::quoted(name)}, {"anim", "[" + logic::quoted(anim_path) + "]"}, {"spawn_probability", num(spawn)}};
    static const std::pair<const char*, const char*> keys[] = {{"health", "maximum_blood"}, {"walk", "move_speed_walk"}, {"run", "move_speed_run"}, {"damage", "attack_damage"}};
    for (const auto& [k, field] : keys)
        if (auto it = s.numbers.find(k); it != s.numbers.end()) fields.push_back({field, num(it->second)});
    if (spawn > 0 && base->get("spawn_group_size").kind == 'd' && base->get("spawn_group_size").number <= 0) fields.push_back({"spawn_group_size", "1"});
    std::string entry = logic::clone_entry(stock_text.substr(base->begin, base->end - base->begin), fields);
    if (entry.empty()) error = "the stock zombie_" + kind + " definition could not be copied";
    return entry;
}

// One model through the pipeline (everything but the files): the skinned .anim bytes and the report.
struct Built {
    std::string id, name, look, kind;
    std::vector<uint8_t> anim, lod;
    size_t triangles = 0, far_vertices = 0;
    std::vector<std::string> warnings;
    std::string error;
    bool ok() const { return error.empty(); }
};
// `file` is the model's file name; `stock_anim` the player's stock <look>.anim; `glb` the model.
inline Built build(const std::string& file, std::string_view stock_anim, std::string_view glb) {
    Built b;
    std::string stem = stem_id(file);
    b.look = look_of(stem);
    std::string name = name_of(stem, b.look);
    if (b.look.empty()) { b.error = "the file name must start with the stock look it was made from, e.g. zombie_x_barnaclebob.glb or venom_zombie_big.glb"; return b; }
    if (name.empty()) { b.error = "add a name after the look (e.g. " + b.look + "_bob.glb): a model named like a stock look would be the same zombie"; return b; }
    b.id = kIdPrefix + name;
    b.name = display_name(name);
    b.kind = b.look == "venom_zombie" ? "acid" : "basic";
    auto src = zombiemodel::parse_anim(stock_anim);
    if (stock_anim.empty()) { b.error = "the game's stock " + b.look + ".anim was not found"; return b; }
    if (!src.ok()) { b.error = "stock look " + b.look + " could not be read: " + src.error; return b; }
    auto model = partmodel::from_glb(glb);
    if (!model.ok()) { b.error = model.error.empty() ? "the model has no triangles" : model.error; return b; }
    auto skinned = zombiemodel::skin_like(src, model);
    if (!skinned.error.empty()) { b.error = skinned.error; return b; }
    b.triangles = skinned.indices.size() / 3;
    b.far_vertices = skinned.far_vertices;
    b.warnings = skinned.warnings;
    b.anim = zombiemodel::write_anim(b.id, skinned.vertices, skinned.indices, src.skeleton);
    b.lod = zombiemodel::write_anim(b.id + "_lod", skinned.vertices, skinned.indices, src.skeleton);
    return b;
}

inline std::string report(const std::string& file, const Built& b, double spawn) {
    std::string r = file + "\n";
    if (!b.ok()) return r + "FAILED: " + b.error + "\n";
    char line[320];
    std::snprintf(line, sizeof line, "OK: zombie kind %s (\"%s\") from %s, %zu triangles, spawn weight %.2f (basic zombie 1.00; test boost x%.1f)\n",
                  b.id.c_str(), b.name.c_str(), b.look.c_str(), b.triangles, spawn, kCustomZombieSpawnBoost);
    r += line;
    for (const auto& w : b.warnings) r += "warning: " + w + "\n";
    return r;
}

}  // namespace anyapocalypse::customz
