// Writes every AnyApocalypse item design (A and B) to <out>/<id>_<a|b>.mesh for the preview renderer.
// Build: g++ -std=c++20 -I native native/tools/anyapocalypse_item_preview.cpp -o /tmp/apoc_items
#include "anyapocalypse_item_mesh.h"
#include <cstdio>
#include <vector>

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : ".";
    const char* ids[] = {
        "apoc_log", "apoc_stone", "apoc_iron_ore", "apoc_copper_ore", "apoc_coal", "apoc_sand", "apoc_crude_oil", "apoc_scrap_metal",
        "apoc_latex", "apoc_cloth", "apoc_planks", "apoc_charcoal", "apoc_steel", "apoc_copper", "apoc_aluminium", "apoc_glass",
        "apoc_rubber", "apoc_plastic", "apoc_wiring", "apoc_electronics", "apoc_gunpowder", "apoc_lubricant", "apoc_diesel",
        "apoc_biofuel", "apoc_concrete", "apoc_military_alloy", "apoc_circuit_core", "apoc_power_cell", "apoc_blueprint",
        "apoc_potato", "apoc_corn", "apoc_tomato", "apoc_wheat", "apoc_cooked_meat", "apoc_stew", "apoc_bread", "apoc_clean_water",
        "apoc_pickaxe", "apoc_sledgehammer", "apoc_chainsaw", "apoc_wrench_set", "apoc_angle_grinder", "apoc_cutting_torch",
        "apoc_pry_bar", "apoc_pipe_club", "apoc_spear", "apoc_cleaver", "apoc_pipe_shotgun", "apoc_zip_pistol", "apoc_scrap_rifle",
        // APOC_VAULT (sheet looks/bunker_mats.png)
        "apoc_mutagen_gland", "apoc_composite_plate", "apoc_servo_actuator", "apoc_reactor_core", "apoc_antiviral_serum",
        "apoc_vault_case_0", "apoc_vault_case_1", "apoc_vault_case_2"};
    int bad = 0;
    for (const char* id : ids)
        for (int v = 0; v < 2; ++v) {
            anylaser::MeshBuilder mb;
            if (!anyapocalypse::looks::build(mb, id, v)) { std::printf("NO DESIGN %s %d\n", id, v); ++bad; continue; }
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            for (auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], q.pos[j]); hi[j] = std::max(hi[j], q.pos[j]); }
            std::printf("%-22s %c verts=%5zu size=%.2f x %.2f x %.2f m\n", id, 'A' + v, mb.verts.size(), hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]);
            char path[512]; std::snprintf(path, sizeof path, "%s/%s_%c.mesh", out, id, 'a' + v);
            FILE* f = std::fopen(path, "wb");
            // Preview layout only: name length at 12, name, 136 bytes of header, then vertices and indices.
            uint8_t head[16] = {'m', 'e', 's', 'h'}; uint32_t nl = 4; std::memcpy(head + 12, &nl, 4);
            std::fwrite(head, 1, 16, f); std::fwrite("item", 1, 4, f);
            std::vector<uint8_t> pad(136); std::fwrite(pad.data(), 1, pad.size(), f);
            uint32_t n = uint32_t(mb.verts.size() * sizeof(anylaser::MeshVertex)); std::fwrite(&n, 4, 1, f);
            std::fwrite(mb.verts.data(), 1, n, f);
            n = uint32_t(mb.idx.size() * 4); std::fwrite(&n, 4, 1, f); std::fwrite(mb.idx.data(), 1, n, f);
            std::fclose(f);
        }
    return bad;
}
