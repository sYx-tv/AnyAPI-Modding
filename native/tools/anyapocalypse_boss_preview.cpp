// Writes every AnyApocalypse bunker boss look (A and B) to mesh files for the preview sheets:
// <out>/<id>_<a|b>_{body,gear,glow}.mesh, plus stock_ref_body.mesh (a plain walker at stock size, for scale).
// Build: g++ -std=c++20 -I native native/tools/anyapocalypse_boss_preview.cpp -o /tmp/apoc_bosses
// Sheet: python3 native/tools/anyapocalypse_boss_sheet.py <out> <png dir>
#include "anyapocalypse_boss_mesh.h"
#include <cstdio>
#include <vector>

namespace B = anyapocalypse::looks::bosses;
static bool write(const char* path, const anylaser::MeshBuilder& mb) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    // Preview layout only: name length at 12, name, 136 bytes of header, then vertices and indices.
    uint8_t head[16] = {'m', 'e', 's', 'h'}; uint32_t nl = 4; std::memcpy(head + 12, &nl, 4);
    std::fwrite(head, 1, 16, f); std::fwrite("boss", 1, 4, f);
    std::vector<uint8_t> pad(136); std::fwrite(pad.data(), 1, pad.size(), f);
    uint32_t n = uint32_t(mb.verts.size() * sizeof(anylaser::MeshVertex)); std::fwrite(&n, 4, 1, f);
    if (n) std::fwrite(mb.verts.data(), 1, n, f);
    n = uint32_t(mb.idx.size() * 4); std::fwrite(&n, 4, 1, f); if (n) std::fwrite(mb.idx.data(), 1, n, f);
    std::fclose(f);
    return true;
}
int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : ".";
    char path[512];
    for (const auto& b : anyapocalypse::logic::kBosses)
        for (int v = 0; v < 2; ++v) {
            B::Look look;
            B::build(look, b, v);
            const char* part[3] = {"body", "gear", "glow"};
            const anylaser::MeshBuilder* m[3] = {&look.body, &look.gear, &look.glow};
            for (int i = 0; i < 3; ++i) { std::snprintf(path, sizeof path, "%s/%s_%c_%s.mesh", out, b.id, 'a' + v, part[i]); write(path, *m[i]); }
            float hi = 0; for (auto& q : look.body.verts) hi = std::max(hi, q.pos[1]);
            std::printf("%-22s %c body=%5zu gear=%5zu glow=%4zu height=%.2f m\n", b.id, 'A' + v, look.body.verts.size(), look.gear.verts.size(), look.glow.verts.size(), hi);
        }
    anylaser::MeshBuilder ref; anyapocalypse::looks::Kit k{ref};
    B::BodyStyle s; s.skin = anyapocalypse::looks::rgb(150, 150, 150); s.shirt = s.skin; s.pants = s.skin; s.shoe = s.skin;
    B::body(k, s);
    std::snprintf(path, sizeof path, "%s/stock_ref_body.mesh", out); write(path, ref);
    return 0;
}
