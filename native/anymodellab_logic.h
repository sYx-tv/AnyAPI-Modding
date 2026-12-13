#pragma once
// AnyModelLab pure logic: part ids and names from model file names, and the part definition each converted model
// gets. No game or Windows dependencies (tests/part_model_test.cpp runs it).
#include <cctype>
#include <string>
#include <vector>
#include "part_model.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace anymodellab {

constexpr const char* kIdPrefix = "anymodellab_";
constexpr size_t kMaxModels = 64;
constexpr size_t kMaxFileBytes = 16u << 20;

// "Sample Firebox v2.glb" -> "sample_firebox_v2". Empty when nothing usable is left.
inline std::string stem_id(const std::string& file) {
    std::string stem = file.substr(0, file.find_last_of('.'));
    std::string out;
    for (char c : stem) {
        unsigned char u = (unsigned char)c;
        if (std::isalnum(u)) out += char(std::tolower(u));
        else if (!out.empty() && out.back() != '_') out += '_';
        if (out.size() >= 40) break;
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}
inline std::string part_id(const std::string& file) { std::string s = stem_id(file); return s.empty() ? s : kIdPrefix + s; }

// "sample_firebox" -> "Sample Firebox"
inline std::string display_name(const std::string& stem) {
    std::string out; bool up = true;
    for (char c : stem) {
        if (c == '_') { out += ' '; up = true; continue; }
        out += up ? char(std::toupper((unsigned char)c)) : c;
        up = false;
    }
    return out;
}

inline std::string json_text(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if ((unsigned char)c < 32) out += ' ';
        else out += c;
    }
    return out;
}

// A test part of the stock compass sensor's class (AnyLaser's proven route for a part with its own mesh): it sits on
// the grid, takes paint, and has data-port faces where the model's PORT markers are (or on every side).
inline std::string definition(const std::string& id, const std::string& name, const std::string& file, const partmodel::Model& m, const std::string& mesh_path) {
    std::string text = "Model test part from AnyModelLab: " + file + " (" + std::to_string(m.triangles()) + " triangles).";
    return std::string("    {\n      \"id\": \"") + json_text(id) + "\",\n      \"name\": \"" + json_text(name) +
           "\",\n      \"name_short\": \"" + json_text(name) +   // Anymaker 0.3.1 m_name_short
           "\",\n      \"description\": \"" + json_text(text) + "\",\n" + R"(      "class": "compass_sensor",
      "zones": )" + partmodel::zones_json(m) + R"(,
      "interaction_zones": [],
      "surfaces": )" + partmodel::surfaces_json(m) + R"(,
      "logic_nodes": [],
      "mesh_static": {"mesh_path": ")" + json_text(mesh_path) + R"("},
      "meshes_dynamic": [],
      "category": "miscellaneous",
      "tags_generated": "port,",
      "inspection_geometry": [],
      "mateable_port_types": 2,
      "data_descriptors": [{"type": "type_f64_output", "name": "north_angle"}],
      "tech_tier": 1,
      "spawn_probability": 0.0,
      "loot_group": "none",
      "constraint_orientations": [[1, 0, 0, 0, 1, 0, 0, 0, 1]],
      "force_emitter_element_rotor": {"blades": []},
      "liquid_pump_wattage": 1000.0,
      "liquid_pump_max_output_rps": 50.0,
      "gas_pump_wattage": 1000.0,
      "gas_pump_max_output_rps": 50.0
    })";
}

inline std::string definitions_json(const std::vector<std::string>& entries) {
    std::string out = "{\n  \"definitions\": [\n";
    for (size_t i = 0; i < entries.size(); ++i) out += entries[i] + (i + 1 < entries.size() ? ",\n" : "\n");
    return out + "  ]\n}\n";
}

}  // namespace anymodellab

// ================================================================== zombie looks (zombie_model.h)
namespace anymodellab {

// The stock look a zombie model was made from, by its file name: zombie_a..zombie_x (the 24 stock looks) or
// venom_zombie, then anything ("zombie_c_helmet.glb"). Empty when the name starts with neither.
inline std::string zombie_base(const std::string& stem) {
    if (stem.rfind("venom_zombie", 0) == 0) return "venom_zombie";
    if (stem.size() >= 8 && stem.rfind("zombie_", 0) == 0 && stem[7] >= 'a' && stem[7] <= 'x' && (stem.size() == 8 || stem[8] == '_')) return stem.substr(0, 8);
    return {};
}
inline std::string zombie_stock_path(const std::string& base) {   // under rom/
    return base == "venom_zombie" ? "animations/venom_zombie/venom_zombie/venom_zombie.anim" : "animations/zombie/zombie/" + base + ".anim";
}

// A zombie's settings file (<name>.txt beside the model), plain "key = value" lines:
//   kind = basic | fast | tank | acid | ambush     (which stock zombie it behaves like; default basic, acid for venom)
//   health = 6        walk = 0.8      run = 1.8      damage = 0.1      spawn = 0.5
// Missing keys keep the kind's own values; spawn is the weight next to the basic zombie's 1.0.
struct ZombieSettings { std::string kind; std::map<std::string, double> numbers; };
inline ZombieSettings parse_settings(const std::string& text) {
    ZombieSettings s;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at); if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at); at = end + 1;
        if (auto hash = line.find('#'); hash != std::string::npos) line.resize(hash);
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto trim = [](std::string v) { while (!v.empty() && std::isspace((unsigned char)v.back())) v.pop_back(); size_t i = 0; while (i < v.size() && std::isspace((unsigned char)v[i])) ++i; return partmodel::lower(v.substr(i)); };
        std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (key == "kind") { s.kind = value; continue; }
        char* stop = nullptr;
        double d = std::strtod(value.c_str(), &stop);
        if (stop != value.c_str() && std::isfinite(d)) s.numbers[key] = d;
    }
    return s;
}
inline const char* kDefaultSettings =
    "# AnyModelLab zombie settings. Lines are \"key = value\"; delete a line to keep the stock value.\r\n"
    "kind = basic      # behaves like: basic, fast, tank, acid or ambush\r\n"
    "health = 6        # stock basic 6, fast 4, tank 18\r\n"
    "walk = 0.8        # walking speed, m/s\r\n"
    "run = 1.8         # running speed, m/s (fast zombie 4.0)\r\n"
    "damage = 0.1      # per hit\r\n"
    "spawn = 0.5       # how often it spawns next to the basic zombie's 1.0 (0 = never)\r\n";

// The zombie definition: the stock entry of the chosen kind with our id, name, look and settings. `stock` is the
// game's zombie_definitions.json text (read from the player's install, never shipped).
inline std::string zombie_entry(const std::string& stock, const std::string& id, const std::string& name, const std::string& anim_path,
                                const ZombieSettings& s, const std::string& default_kind, std::string& error) {
    assetjson::Value root;
    try { root = assetjson::Parser(stock).parse(); } catch (...) { error = "the game's zombie_definitions.json could not be read"; return {}; }
    std::string kind = s.kind.empty() ? default_kind : s.kind;
    static const char* kinds[] = {"basic", "fast", "tank", "acid", "ambush"};
    if (std::find(std::begin(kinds), std::end(kinds), kind) == std::end(kinds)) { error = "unknown kind \"" + kind + "\" (use basic, fast, tank, acid or ambush)"; return {}; }
    const assetjson::Value* base = nullptr;
    for (const auto& d : root.get("definitions").array) if (d.get("id").text == "zombie_" + kind) base = &d;
    if (!base) { error = "the game has no zombie_" + kind; return {}; }
    const std::map<std::string, std::string> keys = {{"health", "maximum_blood"}, {"walk", "move_speed_walk"}, {"run", "move_speed_run"}, {"damage", "attack_damage"}, {"spawn", "spawn_probability"}};
    std::map<std::string, std::string> over = {{"id", "\"" + json_text(id) + "\""}, {"name", "\"" + json_text(name) + "\""}, {"anim", "[\"" + json_text(anim_path) + "\"]"}, {"spawn_probability", "0.5"}};
    for (const auto& [k, v] : s.numbers) {
        auto it = keys.find(k);
        if (it == keys.end()) continue;
        char b[32]; std::snprintf(b, sizeof b, "%.4f", std::max(0.0, v)); over[it->second] = b;
    }
    if (over["spawn_probability"] != "0.0000" && base->get("spawn_group_size").kind == 'd' && base->get("spawn_group_size").number <= 0) over["spawn_group_size"] = "1";
    std::string out = "    {";
    bool first = true;
    for (const auto& [k, v] : base->object) {
        out += first ? "\n      " : ",\n      "; first = false;
        auto it = over.find(k);
        out += "\"" + json_text(k) + "\": " + (it != over.end() ? it->second : stock.substr(v.begin, v.end - v.begin));
        if (it != over.end()) over.erase(it);
    }
    for (const auto& [k, v] : over) out += ",\n      \"" + json_text(k) + "\": " + v;
    return out + "\n    }";
}

}  // namespace anymodellab
