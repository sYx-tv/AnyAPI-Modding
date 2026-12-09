#pragma once
// AnyModelLab pure logic: part ids and names from model file names, and the part definition each converted model
// gets. No game or Windows dependencies (tests/part_model_test.cpp runs it).
#include <cctype>
#include <string>
#include <vector>
#include "part_model.h"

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
