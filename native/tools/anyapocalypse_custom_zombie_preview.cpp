// Offline check of a custom zombie (anyapocalypse_custom_zombies.h), the same build the mod runs at start-up:
//   g++ -std=c++20 -O2 -I native native/tools/anyapocalypse_custom_zombie_preview.cpp -o /tmp/customz
//   /tmp/customz <stock look .anim> <model .glb> <settings .txt or -> <out .anim>
// Writes the .anim the mod would write (render it with part-models/tools/pose_render.py) and prints the report and
// the definition entry (from a zombie_definitions.json given as a 5th argument, optional). The stock files are the
// player's own game files: keep them and the output out of the repository.
#include <cstdio>
#include <fstream>
#include <iterator>
#include "anyapocalypse_custom_zombies.h"

static std::string slurp(const char* p) { std::ifstream in(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); }

int main(int argc, char** argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: %s stock.anim model.glb settings.txt|- out.anim [zombie_definitions.json]\n", argv[0]); return 2; }
    namespace C = anyapocalypse::customz;
    std::string model = argv[2], file = model.substr(model.find_last_of("/\\") + 1);
    std::string stock = slurp(argv[1]), glb = slurp(argv[2]), settings = std::string(argv[3]) == "-" ? std::string() : slurp(argv[3]);
    C::Built b = C::build(file, stock, glb);
    auto s = C::parse_settings(settings);
    double spawn = C::spawn_weight(s, 1.0);
    if (b.ok() && argc > 5) {
        std::string defs = slurp(argv[5]), err;
        assetjson::Value root = assetjson::Parser(defs).parse();
        std::string e = C::definition_entry(defs, root, b.id, b.name, "animations/apoc/" + b.id + ".anim", s, b.kind, spawn, err);
        std::printf("%s\n", e.empty() ? ("entry FAILED: " + err).c_str() : e.c_str());
    }
    std::printf("%s", C::report(file, b, spawn).c_str());
    if (!b.ok()) return 1;
    std::printf("far vertices (>15 cm from the stock body): %zu\n", b.far_vertices);
    std::ofstream(argv[4], std::ios::binary).write(reinterpret_cast<const char*>(b.anim.data()), std::streamsize(b.anim.size()));
    return 0;
}
