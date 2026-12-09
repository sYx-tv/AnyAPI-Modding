// Writes the AnyApocalypse mining looks (Drill Head, Ore Bin: A and B) and the gunsmithing part looks (gun parts,
// brass, lead: A and B) to <out>/<id>_<a|b>.mesh for the preview sheets (tools/anyapocalypse_looks_sheet.py).
// Build: g++ -std=c++20 -I native native/tools/anyapocalypse_drill_preview.cpp -o /tmp/apoc_drills && /tmp/apoc_drills /tmp/dm
#include "anyapocalypse_drill_mesh.h"
#include "anyapocalypse_item_mesh.h"
#include <cstdio>
#include <vector>
static bool save(const char* out, const char* id, int v, const anylaser::MeshBuilder& mb) {
    char path[512]; std::snprintf(path, sizeof path, "%s/%s_%c.mesh", out, id, 'a' + v);
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    // Preview layout only: name length at 12, name, 136 bytes of header, then vertices and indices.
    uint8_t head[16] = {'m', 'e', 's', 'h'}; uint32_t nl = 4; std::memcpy(head + 12, &nl, 4);
    std::fwrite(head, 1, 16, f); std::fwrite("part", 1, 4, f);
    std::vector<uint8_t> pad(136); std::fwrite(pad.data(), 1, pad.size(), f);
    uint32_t n = uint32_t(mb.verts.size() * sizeof(anylaser::MeshVertex)); std::fwrite(&n, 4, 1, f); std::fwrite(mb.verts.data(), 1, n, f);
    n = uint32_t(mb.idx.size() * 4); std::fwrite(&n, 4, 1, f); std::fwrite(mb.idx.data(), 1, n, f);
    std::fclose(f);
    return true;
}
int main(int argc, char** argv) {
    namespace L = anyapocalypse::logic;
    const char* out = argc > 1 ? argv[1] : ".";
    int bad = 0;
    for (const auto& p : L::kParts) {
        if (!anyapocalypse::drill::is_ours(p.kind)) continue;
        for (int v = 0; v < 2; ++v) {
            anylaser::MeshBuilder mb;
            const double c = L::cell_metres();
            if (!anyapocalypse::looks::build_drill(mb, p.id, v, {p.cells[0] * c, p.cells[1] * c, p.cells[2] * c})) { std::printf("NO DESIGN %s %d\n", p.id, v); ++bad; continue; }
            anyapocalypse::looks::add_port_fittings(mb, anyapocalypse::drill::drill_faces(p), c);
            std::printf("%-20s %c verts=%zu\n", p.id, 'A' + v, mb.verts.size());
            if (!save(out, p.id, v, mb)) return 1;
        }
    }
    for (const char* id : {"apoc_gun_barrel", "apoc_gun_receiver", "apoc_gun_stock", "apoc_gun_spring", "apoc_brass", "apoc_lead"})
        for (int v = 0; v < 2; ++v) {
            anylaser::MeshBuilder mb;
            if (!anyapocalypse::looks::build(mb, id, v)) { std::printf("NO DESIGN %s %d\n", id, v); ++bad; continue; }
            std::printf("%-20s %c verts=%zu\n", id, 'A' + v, mb.verts.size());
            if (!save(out, id, v, mb)) return 1;
        }
    return bad;
}
