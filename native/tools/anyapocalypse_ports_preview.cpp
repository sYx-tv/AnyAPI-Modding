// APOC_PORTS check sheet: writes each part that has inputs or outputs (its shipped look, with its port fittings) and
// each powered town machine (its stock zones as grey boxes: no stock mesh needed) to <out>/<name>.mesh, every face
// drawn on top as a coloured square (electric red, data black, liquid blue, gas silver, torque orange), and
// <out>/ports.json, the spec for the preview renderer (two views a part: front-left and back-right).
// Usage: anyapocalypse_ports_preview <out dir> [stock vehicle_component_definitions.json]
#include "anyapocalypse_steam_mesh.h"
#include "anyapocalypse_water_mesh.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <vector>

namespace L = anyapocalypse::logic;
namespace looks = anyapocalypse::looks;

static bool write_mesh(const std::string& path, const anylaser::MeshBuilder& mb) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    uint8_t head[16] = {'m', 'e', 's', 'h'}; uint32_t nl = 4; std::memcpy(head + 12, &nl, 4);
    std::fwrite(head, 1, 16, f); std::fwrite("part", 1, 4, f);
    std::vector<uint8_t> pad(136); std::fwrite(pad.data(), 1, pad.size(), f);
    uint32_t n = uint32_t(mb.verts.size() * sizeof(anylaser::MeshVertex)); std::fwrite(&n, 4, 1, f); std::fwrite(mb.verts.data(), 1, n, f);
    n = uint32_t(mb.idx.size() * 4); std::fwrite(&n, 4, 1, f); std::fwrite(mb.idx.data(), 1, n, f);
    std::fclose(f);
    return true;
}
// The face as a coloured square 3 mm proud of its plane, in look metres (box corner at 0), then moved by `shift`.
static void square(anylaser::MeshBuilder& mb, const L::Face& f, double c, double shift) {
    looks::Kit k{mb};
    looks::FaceRect r = looks::face_rect(f, c);
    const uint8_t cols[5][3] = {{220, 30, 30}, {12, 12, 14}, {40, 110, 230}, {200, 204, 210}, {245, 140, 20}};
    const uint8_t* col = cols[int(f.port)];
    looks::V3 ctr = r.centre + r.n * 0.004;
    double hu = r.hu - 0.004, hv = r.hv - 0.004, hn = 0.002;
    looks::V3 e{std::fabs(r.u.x) * hu + std::fabs(r.v.x) * hv + std::fabs(r.n.x) * hn, std::fabs(r.u.y) * hu + std::fabs(r.v.y) * hv + std::fabs(r.n.y) * hn,
                std::fabs(r.u.z) * hu + std::fabs(r.v.z) * hv + std::fabs(r.n.z) * hn};
    looks::V3 sh{shift, shift, shift};
    k.box(ctr - e + sh, ctr + e + sh, looks::rgb(col[0], col[1], col[2]));
}
static std::string panel(const std::string& title, const std::string& mesh, int yaw) {
    return "{\"title\": \"" + title + "\", \"yaw\": " + std::to_string(yaw) + ", \"pitch\": 24, \"parts\": [{\"mesh\": \"" + mesh + "\"}]}";
}

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    const double c = 1.0 / 12;
    std::vector<std::string> panels;
    for (const auto& p : L::kParts) {
        std::vector<L::Face> faces = anyapocalypse::steam::is_steam(p.kind) ? anyapocalypse::steam::steam_faces(p)
                                     : anyapocalypse::water::is_water(p.kind) ? anyapocalypse::water::water_faces(p) : L::compass_faces(p);
        if (faces.empty()) { std::printf("%s: no inputs or outputs, no faces\n", p.id); continue; }
        anylaser::MeshBuilder mb;
        bool ok = anyapocalypse::steam::is_steam(p.kind) ? looks::build_steam_picked(mb, p.id, p.cells, c)
                  : anyapocalypse::water::is_water(p.kind) ? looks::build_water_picked(mb, p.id, p.cells, c) : looks::build_bench_picked(mb, p.id, p.cells, c);
        if (!ok) { std::printf("%s: no look\n", p.id); continue; }
        for (const auto& f : faces) {
            square(mb, f, c, -c / 2);
            std::printf("%s: %s %s at [%d %d %d] dir %d size %dx%d: %s\n", p.id, L::kPortNames[int(f.port)], f.node ? "node" : "face", f.x, f.y, f.z, f.dir, f.a, f.b, f.what);
        }
        std::string path = out + "/" + p.id + ".mesh";
        if (!write_mesh(path, mb)) return 1;
        panels.push_back(panel(std::string(p.name) + " (front)", path, 215));
        panels.push_back(panel(std::string(p.name) + " (back)", path, 35));
    }
    if (argc > 2) {   // the player's stock file: the town machines' zones, as boxes
        std::ifstream in(argv[2], std::ios::binary);
        std::stringstream ss; ss << in.rdbuf();
        assetjson::Value root;
        try { root = assetjson::Parser(ss.str()).parse(); } catch (const std::exception&) { std::printf("stock file unreadable\n"); return 1; }
        for (const auto& fp : L::kFurniturePorts) {
            anylaser::MeshBuilder mb;
            looks::Kit k{mb};
            for (const auto& d : root.get("definitions").array) {
                if (d.get("id").text != fp.id) continue;
                int n = 0;
                for (const auto& z : d.get("zones").array) {
                    int lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
                    for (int i = 0; i < 3; ++i) {
                        if (z.get("bounds_min").array.size() > size_t(i)) lo[i] = int(z.get("bounds_min").array[size_t(i)].number);
                        if (z.get("bounds_max").array.size() > size_t(i)) hi[i] = int(z.get("bounds_max").array[size_t(i)].number);
                    }
                    bool held = lo[0] == fp.zone_lo[0] && lo[1] == fp.zone_lo[1] && lo[2] == fp.zone_lo[2] && hi[0] == fp.zone_hi[0] && hi[1] == fp.zone_hi[1] && hi[2] == fp.zone_hi[2];
                    k.box({lo[0] * c + 0.002, lo[1] * c + 0.002, lo[2] * c + 0.002}, {(hi[0] + 1) * c - 0.002, (hi[1] + 1) * c - 0.002, (hi[2] + 1) * c - 0.002},
                          held ? looks::rgb(150, 156, 162) : looks::rgb(118 + 9 * (n % 3), 122 + 9 * (n % 3), 128 + 9 * (n % 3)));
                    ++n;
                }
            }
            square(mb, fp.face, c, 0);
            std::printf("%s: electric face at [%d %d %d] dir %d size %dx%d: %s\n", fp.id, fp.face.x, fp.face.y, fp.face.z, fp.face.dir, fp.face.a, fp.face.b, fp.face.what);
            std::string path = out + "/stock_" + fp.id + ".mesh";
            if (mb.verts.empty() || !write_mesh(path, mb)) continue;
            panels.push_back(panel(std::string("town ") + fp.id, path, fp.face.dir == 4 ? 215 : fp.face.dir == 0 ? 235 : 35));
        }
    }
    std::ofstream spec(out + "/ports.json");
    spec << "{\"cols\": 6, \"size\": 320, \"bg\": [214, 218, 222], \"panels\": [";
    for (size_t i = 0; i < panels.size(); ++i) spec << (i ? ", " : "") << panels[i];
    spec << "]}\n";
    std::printf("%zu panels -> %s/ports.json\n", panels.size(), out.c_str());
}
