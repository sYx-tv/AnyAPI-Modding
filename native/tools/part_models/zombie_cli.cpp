// zombie_cli: zombie looks to and from Blender (zombie_model.h).
//   zombie_cli export <stock.anim> <out.glb>
//   zombie_cli import <stock.anim> <edited.glb> <out.anim> [name]
//   zombie_cli check  <file.anim>
#include "zombie_model.h"
#include <cstdio>
#include <fstream>
#include <iterator>

static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
static bool spit(const std::string& p, const std::vector<uint8_t>& d) { std::ofstream f(p, std::ios::binary); f.write(reinterpret_cast<const char*>(d.data()), std::streamsize(d.size())); return bool(f); }

int main(int argc, char** argv) {
    std::string cmd = argc > 1 ? argv[1] : "";
    if (cmd == "check" && argc > 2) {
        auto a = zombiemodel::parse_anim(slurp(argv[2]));
        if (!a.ok()) { std::printf("FAILED: %s\n", a.error.c_str()); return 1; }
        std::printf("%s: %zu vertices, %zu triangles, %zu bones, %zu poses\n", a.name.c_str(), a.vertices.size(), a.indices.size() / 3, a.bones.size(), a.poses.size());
        return 0;
    }
    if (cmd == "export" && argc > 3) {
        auto a = zombiemodel::parse_anim(slurp(argv[2]));
        if (!a.ok()) { std::printf("FAILED: %s\n", a.error.c_str()); return 1; }
        auto glb = zombiemodel::export_glb(a);
        std::printf("wrote %s (%zu bytes)\n", argv[3], glb.size());
        return spit(argv[3], glb) ? 0 : 1;
    }
    if (cmd == "import" && argc > 4) {
        auto a = zombiemodel::parse_anim(slurp(argv[2]));
        if (!a.ok()) { std::printf("FAILED: %s\n", a.error.c_str()); return 1; }
        auto m = partmodel::from_glb(slurp(argv[3]));
        auto r = zombiemodel::skin_like(a, m);
        if (!r.error.empty()) { std::printf("FAILED: %s\n", r.error.c_str()); return 1; }
        for (auto& w : r.warnings) std::printf("warning: %s\n", w.c_str());
        std::string name = argc > 5 ? argv[5] : a.name;
        auto out = zombiemodel::write_anim(name, r.vertices, r.indices, a.skeleton);
        std::printf("wrote %s: %zu vertices, %zu triangles (%zu bytes)\n", argv[4], r.vertices.size(), r.indices.size() / 3, out.size());
        return spit(argv[4], out) ? 0 : 1;
    }
    std::fprintf(stderr, "usage: zombie_cli export <stock.anim> <out.glb> | import <stock.anim> <edited.glb> <out.anim> [name] | check <file.anim>\n");
    return 2;
}
