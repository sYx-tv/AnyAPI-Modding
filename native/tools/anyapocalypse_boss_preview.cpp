// Builds every AnyApocalypse bunker boss (the picked look) on the real stock body, the same way the mod does in game:
// <out>/<id>.anim (the boss's .anim: stock body + our gear, scaled), <out>/<id>.glow (one byte per vertex: bright
// paint), and <out>/bosses.txt (counts). The stock zombie looks are private game data: point it at a copy of the
// game's rom/animations folder unpacked under /tmp and keep the output under /tmp (it holds the stock mesh).
// Build: g++ -std=c++20 -O2 -I native native/tools/anyapocalypse_boss_preview.cpp -o /tmp/apoc_bosses
// Run:   /tmp/apoc_bosses <stock animations dir: has zombie/zombie/zombie_a.anim, venom_zombie/venom_zombie/venom_zombie.anim> <out dir>
// Sheet: python3 native/tools/anyapocalypse_boss_sheet.py <out dir> <png dir>
#include "anyapocalypse_boss_looks.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace B = anyapocalypse::looks::bosses;
static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static bool dump(const std::string& p, const std::vector<uint8_t>& b) {
    FILE* f = std::fopen(p.c_str(), "wb"); if (!f) return false;
    std::fwrite(b.data(), 1, b.size(), f); std::fclose(f); return true;
}
int main(int argc, char** argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: %s <stock animations dir> <out dir>\n", argv[0]); return 2; }
    std::string src = argv[1], out = argv[2];
    FILE* sum = std::fopen((out + "/bosses.txt").c_str(), "w");
    int bad = 0;
    for (const auto& b : anyapocalypse::logic::kBosses) {
        std::string rel = std::string(b.base) == "acid" ? "venom_zombie/venom_zombie/venom_zombie" : std::string("zombie/zombie/zombie_") + B::boss_body(b.id);
        std::string body = slurp(src + "/" + rel + ".anim"), lod = slurp(src + "/" + rel + "_lod.anim");
        B::BossAnim a = B::build_boss(b, body, lod);
        if (!a.error.empty()) { std::printf("%-22s FAILED: %s (%s)\n", b.id, a.error.c_str(), rel.c_str()); ++bad; continue; }
        dump(out + "/" + b.id + ".anim", a.bytes);
        dump(out + "/" + b.id + ".glow", a.glow);
        if (!a.lod.empty()) dump(out + "/" + b.id + "_lod.anim", a.lod);
        std::printf("%-22s pick %c body %-26s gear %6zu tris %6zu verts  lod %s\n", b.id, 'A' + B::picked_boss(b.id), rel.c_str(), a.gear_tris, a.gear_verts, a.lod.empty() ? "no" : "yes");
        if (sum) std::fprintf(sum, "%s %c %s %zu %zu\n", b.id, 'A' + B::picked_boss(b.id), rel.c_str(), a.gear_tris, a.gear_verts);
#ifdef APOC_BOSS_PROFILE
        for (auto& [k, n] : B::profile()) std::printf("    %-10s %6zu\n", k.c_str(), n);
        B::profile().clear();
#endif
        if (a.gear_tris >= 25000) { std::printf("  over the 25k triangle budget\n"); ++bad; }
    }
    if (sum) std::fclose(sum);
    return bad ? 1 : 0;
}
