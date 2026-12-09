// part_model.h + anymodellab_logic.h: the Blender sample converts the same from .glb and .obj, ports snap to the
// right faces, paint slots and colours come out right, and the definition is valid JSON.
//   part_model_test <native/models/anymodellab/sample_firebox.glb> <native/tests/data/part_models/sample_firebox.obj>
#include "anymodellab_logic.h"
#include "anylaser_mesh.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <array>
#include <map>

static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }

static void check_sample(const partmodel::Model& m, bool expect_ports) {
    assert(m.ok());
    assert(m.triangles() > 500 && m.triangles() < 2000);
    for (int j = 0; j < 3; ++j) { assert(m.cell_min[j] == -1); assert(m.cell_max[j] == 1); }   // 3 x 3 x 3 cells
    assert(m.paint_slots_used.size() == 2 && m.paint_slots_used[0] == 1 && m.paint_slots_used[1] == 2);
    // Blender front (-Y) is the game's +Z: the door handle pokes out of the +Z face, past the body.
    assert(m.bounds[5] > 0.12 && m.bounds[2] > -0.121);
    // Up is +Y: the flue cap reaches the top.
    assert(m.bounds[4] > 0.119);
    bool body_paint = false, light_grey = false;
    for (auto& v : m.vertices) {
        if (v.rgba[0] == 153 && v.rgba[1] == 0 && v.rgba[2] == 0) body_paint = true;
        if (v.rgba[0] == 198 && v.rgba[1] == 198 && v.rgba[2] == 198) light_grey = true;
        float l = v.normal[0] * v.normal[0] + v.normal[1] * v.normal[1] + v.normal[2] * v.normal[2];
        assert(l > 0.98f && l < 1.02f);
    }
    assert(body_paint && light_grey);
    // Winding: stored triangles face inward by the right-hand rule (the game's winding), so the sum of
    // (centroid . reversed-normal) over the closed base box is negative.
    double outward = 0;
    for (size_t t = 0; t < m.indices.size(); t += 3) {
        const float* a = m.vertices[m.indices[t]].pos; const float* b = m.vertices[m.indices[t + 1]].pos; const float* c = m.vertices[m.indices[t + 2]].pos;
        double u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        double n[3] = {u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        double cx = (a[0] + b[0] + c[0]) / 3, cy = (a[1] + b[1] + c[1]) / 3, cz = (a[2] + b[2] + c[2]) / 3;
        outward += n[0] * cx + n[1] * cy + n[2] * cz;
    }
    assert(outward < 0);
    if (expect_ports) {
        assert(m.ports.size() == 2);
        for (auto& p : m.ports) {
            if (p.name == "PORT_flue") { assert(p.dir == 3); assert(p.cell[0] == -1 && p.cell[1] == 1 && p.cell[2] == -1); }   // top, back-left
            else { assert(p.name == "PORT_fuel"); assert(p.dir == 4); assert(p.cell[0] == 0 && p.cell[1] == 0 && p.cell[2] == -1); }   // back
        }
    }
}

int main(int argc, char** argv) {
    assert(partmodel::paint_slot("PAINT1") == 1 && partmodel::paint_slot("paint_2") == 2 && partmodel::paint_slot("Paint 10.001") == 10);
    assert(partmodel::paint_slot("PAINT11") == 0 && partmodel::paint_slot("Painted") == 0 && partmodel::paint_slot("Steel") == 0);
    assert(partmodel::to_srgb_byte(0.0) == 0 && partmodel::to_srgb_byte(1.0) == 255 && partmodel::to_srgb_byte(0.2158) == 128);
    uint8_t near[3] = {153, 1, 1}; bool moved = false; partmodel::keep_off_markers(near, moved); assert(moved);
    assert(anymodellab::part_id("Sample Firebox v2.glb") == "anymodellab_sample_firebox_v2");
    assert(anymodellab::part_id("...glb").empty());
    assert(anymodellab::display_name("sample_firebox") == "Sample Firebox");

    // A tiny OBJ: one 1-cell cube with no normals, a mirrored-free quad face check and a PORT cube on +X.
    std::string cube =
        "mtllib x.mtl\no Cube\nv -0.04 -0.04 -0.04\nv 0.04 -0.04 -0.04\nv 0.04 0.04 -0.04\nv -0.04 0.04 -0.04\n"
        "v -0.04 -0.04 0.04\nv 0.04 -0.04 0.04\nv 0.04 0.04 0.04\nv -0.04 0.04 0.04\nusemtl PAINT1\n"
        "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 4 8 7 3\nf 1 5 8 4\nf 2 3 7 6\n"
        "o PORT_side\nv 0.04 0 0\nv 0.041 0 0\nv 0.04 0.001 0\nf 9 10 11\n";
    auto m = partmodel::from_obj(cube, [](const std::string&) { return std::string("newmtl PAINT1\nKd 1 0 0\n"); });
    assert(m.ok() && m.triangles() == 12);
    assert(m.cell_min[0] == 0 && m.cell_max[0] == 0 && m.cell_max[1] == 0);
    assert(m.ports.size() == 1 && m.ports[0].dir == 1 && m.ports[0].cell[0] == 0);
    assert(partmodel::surfaces_json(m) == "[{\"pos\": [0, 0, 0], \"dir\": 1, \"gender\": 2, \"type\": \"port\"}]");
    m.ports.clear();
    std::string all = partmodel::surfaces_json(m);
    assert(all.find("\"size\"") == std::string::npos && std::count(all.begin(), all.end(), '{') == 6);

    std::string glb_path = argc > 1 ? argv[1] : "native/models/anymodellab/sample_firebox.glb";
    std::string obj_path = argc > 2 ? argv[2] : "native/tests/data/part_models/sample_firebox.obj";
    std::string glb = slurp(glb_path);
    assert(!glb.empty());
    auto g = partmodel::from_glb(glb);
    check_sample(g, true);
    std::string dir = obj_path.substr(0, obj_path.find_last_of("/\\") + 1);
    auto o = partmodel::from_obj(slurp(obj_path), [&](const std::string& n) { return slurp(dir + n); });
    check_sample(o, false);
    assert(o.triangles() == g.triangles());

    std::string def = anymodellab::definitions_json({anymodellab::definition("anymodellab_sample_firebox", "Sample Firebox", "sample_firebox.glb", g, "meshes/components/anymodellab_sample_firebox.mesh")});
    auto doc = assetjson::Parser(def).parse();
    const auto& d = doc.get("definitions").array.at(0);
    assert(d.get("id").text == "anymodellab_sample_firebox" && d.get("class").text == "compass_sensor");
    assert(d.get("surfaces").array.size() == 2 && d.get("zones").array.size() == 1);
    assert(partmodel::from_glb("glTF").error.size() && !partmodel::from_glb("nope").ok());
    // Existing meshes: a generated mod mesh (AnyLaser's laser) and the sample go out to .glb and back unchanged.
    {
        anylaser::MeshBuilder lb; anylaser::build_part(lb, 0, true);
        std::vector<partmodel::Vertex> lv(lb.verts.size());
        std::memcpy(lv.data(), lb.verts.data(), lb.verts.size() * 36);
        for (auto* src : {&lv, &g.vertices}) {
            const auto& idx = src == &lv ? lb.idx : g.indices;
            auto file = partmodel::write_static_mesh("x", *src, idx);
            auto parsed = partmodel::parse_static_mesh(std::string_view(reinterpret_cast<const char*>(file.data()), file.size()));
            assert(parsed.error.empty() && parsed.indices.size() == idx.size());
            auto glb2 = partmodel::export_static_glb("x", parsed.vertices, parsed.indices);
            auto back = partmodel::from_glb(std::string_view(reinterpret_cast<const char*>(glb2.data()), glb2.size()));
            assert(back.ok() && back.indices.size() == idx.size());
            // Same colours (paint slots included) and the same winding.
            std::map<std::array<uint8_t, 3>, int> ca, cb;
            for (uint32_t i : idx) ca[{(*src)[i].rgba[0], (*src)[i].rgba[1], (*src)[i].rgba[2]}]++;
            for (uint32_t i : back.indices) cb[{back.vertices[i].rgba[0], back.vertices[i].rgba[1], back.vertices[i].rgba[2]}]++;
            assert(ca == cb);
            double sa = 0, sb = 0;   // signed volume: the winding survives
            auto vol = [](const partmodel::Vertex& p, const partmodel::Vertex& q, const partmodel::Vertex& r) {
                return double(p.pos[0]) * (q.pos[1] * r.pos[2] - q.pos[2] * r.pos[1]) - double(p.pos[1]) * (q.pos[0] * r.pos[2] - q.pos[2] * r.pos[0]) + double(p.pos[2]) * (q.pos[0] * r.pos[1] - q.pos[1] * r.pos[0]); };
            for (size_t t = 0; t < idx.size(); t += 3) sa += vol((*src)[idx[t]], (*src)[idx[t + 1]], (*src)[idx[t + 2]]);
            for (size_t t = 0; t < back.indices.size(); t += 3) sb += vol(back.vertices[back.indices[t]], back.vertices[back.indices[t + 1]], back.vertices[back.indices[t + 2]]);
            assert(std::fabs(sa - sb) < 1e-9 && sa != 0);
        }
    }
    std::puts(partmodel::report(g, "sample_firebox.glb").c_str());
    std::puts("part_model_test: ok");
    return 0;
}
