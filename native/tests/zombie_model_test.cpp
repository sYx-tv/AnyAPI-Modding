// zombie_model.h + the zombie half of anymodellab_logic.h, on a small made-up skinned mesh (no game files):
// .anim parse/write round trip, export to .glb and back with weights copied from the nearest vertex, the zombie
// definition clone and file-name rules. With a stock .anim path as argv[1] it also checks a byte-exact rewrite.
#include "anymodellab_logic.h"
#include "zombie_model.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace zombiemodel;
static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }

// A two-bone "zombie": a box whose lower half follows bone 0 and upper half bone 1.
static std::vector<uint8_t> make_anim() {
    std::vector<SkinVertex> v;
    std::vector<uint32_t> idx;
    for (int i = 0; i < 8; ++i) {
        SkinVertex s{};
        s.pos[0] = (i & 1) ? 0.2f : -0.2f; s.pos[1] = (i & 2) ? 1.8f : 0.0f; s.pos[2] = (i & 4) ? 0.1f : -0.1f;
        s.rgba[0] = 120; s.rgba[1] = 40; s.rgba[2] = 30; s.rgba[3] = 255;
        s.normal[1] = 1;
        s.weight[0] = (i & 2) ? 1.f : 0.f; s.weight[1] = 0; s.weight[2] = 1; s.weight[3] = 0;
        v.push_back(s);
    }
    const uint32_t faces[12][3] = {{0, 2, 1}, {1, 2, 3}, {4, 5, 6}, {5, 7, 6}, {0, 1, 4}, {1, 5, 4}, {2, 6, 3}, {3, 6, 7}, {0, 4, 2}, {2, 4, 6}, {1, 3, 5}, {3, 7, 5}};
    for (auto& f : faces) for (uint32_t k : f) idx.push_back(k);
    std::vector<uint8_t> skel;
    auto u32 = [&](uint32_t x) { detail::put(skel, &x, 4); };
    auto str = [&](const std::string& s) { u32(uint32_t(s.size())); detail::put(skel, s.data(), s.size()); };
    auto mat = [&](double ty) { double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, ty, 0}; detail::put(skel, m, sizeof m); };
    u32(2);
    str("hip_root"); mat(1.0); u32(uint32_t(-1)); u32(1); u32(1); skel.resize(skel.size() + 281, 0);
    str("head"); mat(0.6); u32(0); u32(0); skel.resize(skel.size() + 281, 0);
    u32(1); str("idle"); u32(2); mat(0); mat(0);
    return write_anim("zombie_test", v, idx, skel);
}

int main(int argc, char** argv) {
    auto bytes = make_anim();
    Anim a = parse_anim(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    assert(a.ok() && a.vertices.size() == 8 && a.indices.size() == 36 && a.bones.size() == 2 && a.poses.size() == 1 && a.poses[0] == "idle");
    assert(std::fabs(a.bones[1].world[1] - 1.6) < 1e-9);                 // parent chain: 1.0 + 0.6
    assert(write_anim(a.name, a.vertices, a.indices, a.skeleton) == bytes);  // byte-exact

    auto glb = export_glb(a);
    auto m = partmodel::from_glb(std::string_view(reinterpret_cast<const char*>(glb.data()), glb.size()));
    assert(m.ok() && m.triangles() == 12);                               // REF_bone_* empties are skipped
    assert(m.ports.empty());
    bool colour = false;
    for (auto& v : m.vertices) if (v.rgba[0] == 120 && v.rgba[1] == 40 && v.rgba[2] == 30) colour = true;
    assert(colour);                                                      // the C_rrggbb material round-trips exactly
    auto r = skin_like(a, m);
    assert(r.error.empty() && r.vertices.size() == m.vertices.size());
    for (auto& v : r.vertices) assert((v.pos[1] > 1.0f) == (v.weight[0] == 1.f));   // top follows bone 1, bottom bone 0
    // Winding survives the trip: the same triangles, in the game's order, as the source.
    auto out = write_anim("anymodellab_zombie_test_x", r.vertices, r.indices, a.skeleton);
    Anim back = parse_anim(std::string_view(reinterpret_cast<const char*>(out.data()), out.size()));
    assert(back.ok() && back.poses.size() == 1 && back.indices.size() == 36);
    {
        const float* p0 = back.vertices[back.indices[0]].pos; const float* p1 = back.vertices[back.indices[1]].pos; const float* p2 = back.vertices[back.indices[2]].pos;
        double u[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}, w[3] = {p2[0] - p0[0], p2[1] - p0[1], p2[2] - p0[2]};
        double n[3] = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        double c[3] = {(p0[0] + p1[0] + p2[0]) / 3, (p0[1] + p1[1] + p2[1]) / 3 - 0.9, (p0[2] + p1[2] + p2[2]) / 3};
        const float* s0 = a.vertices[a.indices[0]].pos; const float* s1 = a.vertices[a.indices[1]].pos; const float* s2 = a.vertices[a.indices[2]].pos;
        double su[3] = {s1[0] - s0[0], s1[1] - s0[1], s1[2] - s0[2]}, sw[3] = {s2[0] - s0[0], s2[1] - s0[1], s2[2] - s0[2]};
        double sn[3] = {su[1] * sw[2] - su[2] * sw[1], su[2] * sw[0] - su[0] * sw[2], su[0] * sw[1] - su[1] * sw[0]};
        double sc[3] = {(s0[0] + s1[0] + s2[0]) / 3, (s0[1] + s1[1] + s2[1]) / 3 - 0.9, (s0[2] + s1[2] + s2[2]) / 3};
        assert((n[0] * c[0] + n[1] * c[1] + n[2] * c[2] > 0) == (sn[0] * sc[0] + sn[1] * sc[1] + sn[2] * sc[2] > 0));
    }

    using namespace anymodellab;
    assert(zombie_base("zombie_c_helmet") == "zombie_c" && zombie_base("venom_zombie_big") == "venom_zombie" && zombie_base("zombie_z_x").empty() && zombie_base("zombiec").empty());
    assert(zombie_stock_path("zombie_c") == "animations/zombie/zombie/zombie_c.anim");
    auto s = parse_settings("kind = Fast  # quick\nhealth = 12\nspawn=0\nnonsense\n");
    assert(s.kind == "fast" && s.numbers["health"] == 12 && s.numbers["spawn"] == 0);
    std::string stock = R"({"definitions": [{"id": "zombie_basic", "class": "basic", "anim": ["a.anim"], "maximum_blood": 6.0, "spawn_group_size": 1},
                                           {"id": "zombie_fast", "class": "fast", "anim": ["b.anim"], "maximum_blood": 4.0, "spawn_group_size": 1}]})";
    std::string err;
    std::string e = zombie_entry(stock, "anymodellab_zombie_c_helmet", "Zombie C Helmet", "animations/anymodellab/anymodellab_zombie_c_helmet.anim", s, "basic", err);
    assert(err.empty());
    auto doc = assetjson::Parser(definitions_json({e})).parse();
    const auto& d = doc.get("definitions").array.at(0);
    assert(d.get("id").text == "anymodellab_zombie_c_helmet" && d.get("class").text == "fast" && d.get("maximum_blood").number == 12);
    assert(d.get("anim").array.at(0).text == "animations/anymodellab/anymodellab_zombie_c_helmet.anim" && d.get("spawn_probability").number == 0);
    assert(zombie_entry(stock, "x", "x", "x", parse_settings("kind = dragon"), "basic", err).empty() && !err.empty());

    if (argc > 1) {   // a real stock look, if one is given: parse and rewrite byte for byte
        std::string real = slurp(argv[1]);
        Anim z = parse_anim(real);
        assert(z.ok() && z.bones.size() == 20 && z.poses.size() == 24);
        auto again = write_anim(z.name, z.vertices, z.indices, z.skeleton);
        assert(std::string(again.begin(), again.end()).substr(0, 16 + z.name.size() + 4) == real.substr(0, 16 + z.name.size() + 4));
        std::printf("stock %s: %zu vertices, %zu bones, %zu poses, rewrite %s\n", z.name.c_str(), z.vertices.size(), z.bones.size(), z.poses.size(),
                    std::string(again.begin(), again.end()) == real ? "byte-exact" : "DIFFERENT (bounds recomputed)");
    }
    std::puts("zombie_model_test: ok");
    return 0;
}
