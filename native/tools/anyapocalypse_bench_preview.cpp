// Writes every AnyApocalypse bench look (A and B) to <out>/<id>_<a|b>.mesh for the preview renderer.
#include "anyapocalypse_bench_mesh.h"
#include "anyapocalypse_logic.h"
#include <cstdio>
#include <vector>
int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : ".";
    for (const auto& p : anyapocalypse::logic::kParts) {
        if (p.kind == anyapocalypse::logic::PartKind::Base || int(p.kind) >= int(anyapocalypse::logic::PartKind::Firebox)) continue;   // steam: tools/anyapocalypse_steam_preview.cpp
        for (int v = 0; v < 2; ++v) {
            anylaser::MeshBuilder mb;
            const double c = 1.0 / 12;
            if (!anyapocalypse::looks::build_bench(mb, p.id, v, {p.cells[0] * c, p.cells[1] * c, p.cells[2] * c})) { std::printf("NO DESIGN %s %d\n", p.id, v); continue; }
            std::printf("%s %c verts=%zu\n", p.id, 'A' + v, mb.verts.size());
            char path[512]; std::snprintf(path, sizeof path, "%s/%s_%c.mesh", out, p.id, 'a' + v);
            FILE* f = std::fopen(path, "wb");
            uint8_t head[16] = {'m', 'e', 's', 'h'}; uint32_t nl = 4; std::memcpy(head + 12, &nl, 4);
            std::fwrite(head, 1, 16, f); std::fwrite("part", 1, 4, f);
            std::vector<uint8_t> pad(136); std::fwrite(pad.data(), 1, pad.size(), f);
            uint32_t n = uint32_t(mb.verts.size() * sizeof(anylaser::MeshVertex)); std::fwrite(&n, 4, 1, f); std::fwrite(mb.verts.data(), 1, n, f);
            n = uint32_t(mb.idx.size() * 4); std::fwrite(&n, 4, 1, f); std::fwrite(mb.idx.data(), 1, n, f);
            std::fclose(f);
        }
    }
}
