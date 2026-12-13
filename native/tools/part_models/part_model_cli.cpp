// part_model_cli: converts a Blender export (.glb or .obj) with part_model.h and prints the artist's report.
//   part_model_cli <model.glb|model.obj> [preview.mesh]
//   part_model_cli export <part.mesh> <out.glb>     (an existing part mesh out to Blender)
// preview.mesh uses a blank header (not the game's), for the preview renderer only; AnyModelLab writes the real one
// in game from a stock mesh's header. Builds anywhere: g++ -std=c++20 -I native -I sdk/include part_model_cli.cpp
#include "part_model.h"
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

static std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), {});
}

int main(int argc, char** argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: part_model_cli <model.glb|model.obj> [preview.mesh] | export <part.mesh> <out.glb>\n"); return 2; }
    if (std::string(argv[1]) == "export" && argc > 3) {   // an existing part mesh out to Blender
        auto m = partmodel::parse_static_mesh(slurp(argv[2]));
        if (!m.error.empty()) { std::printf("FAILED: %s\n", m.error.c_str()); return 1; }
        auto glb = partmodel::export_static_glb("part", m.vertices, m.indices);
        std::ofstream(argv[3], std::ios::binary).write(reinterpret_cast<const char*>(glb.data()), std::streamsize(glb.size()));
        std::printf("wrote %s: %zu triangles\n", argv[3], m.indices.size() / 3);
        return 0;
    }
    std::string path = argv[1], bytes = slurp(path);
    if (bytes.empty()) { std::fprintf(stderr, "cannot read %s\n", path.c_str()); return 2; }
    std::string dir = path.substr(0, path.find_last_of("/\\") + 1);
    bool obj = path.size() > 4 && partmodel::lower(path.substr(path.size() - 4)) == ".obj";
    partmodel::Model m = obj ? partmodel::from_obj(bytes, [&](const std::string& mtl) { return slurp(dir + mtl); }) : partmodel::from_glb(bytes);
    std::fputs(partmodel::report(m, path).c_str(), stdout);
    std::printf("zones: %s\nsurfaces: %s\n", partmodel::zones_json(m).c_str(), partmodel::surfaces_json(m).c_str());
    if (!m.ok()) return 1;
    if (argc > 2) {
        // A blank stand-in header with the layout encode_mesh expects: one dummy vertex and triangle.
        std::vector<uint8_t> blank(16 + 88 + 48);
        std::memcpy(blank.data(), "mesh", 4);
        uint32_t five = 5, one = 1, zero = 0, vb = 36, ib = 12;
        std::memcpy(blank.data() + 4, &five, 4); std::memcpy(blank.data() + 8, &one, 4); std::memcpy(blank.data() + 12, &zero, 4);
        auto put = [&](const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); blank.insert(blank.end(), q, q + n); };
        put(&vb, 4); blank.resize(blank.size() + 36); put(&ib, 4); blank.resize(blank.size() + 12); blank.resize(blank.size() + 8);
        auto out = partmodel::encode_mesh(blank, m, "preview");
        std::ofstream(argv[2], std::ios::binary).write(reinterpret_cast<const char*>(out.data()), std::streamsize(out.size()));
        std::printf("wrote %s (%zu bytes)\n", argv[2], out.size());
    }
    return 0;
}
