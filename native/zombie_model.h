#pragma once
// Zombie looks from Blender: a stock zombie .anim out to a .glb an artist can edit, and the edited .glb back into a
// .anim that keeps the stock skeleton and poses.
//
// .anim layout (the .mesh v5 format with a skeleton, game-internals assets.md, checked on all 24 stock zombie
// looks and the venom zombie, 2026-12-09): "mesh" u32 5 u32 node_count; per node: string name, 8 x (u32 data type,
// u32 semantic), u32 material, 5 strings (textures), 6 x f64 bounds, u32 vertex bytes + vertices, u32 index bytes +
// u32 indices. Then the skeleton: u32 bone count, per bone string name, 12 x f64 local mat34 (rotation columns then
// translation), s32 parent, u32 child count + u32 children, 281-byte physics block; u32 pose count, per pose string
// name, bone count x 12 f64, u32 (0). Strings are u32 length + bytes.
// Zombie vertices are 52 bytes: f32 pos[3], u8 rgba[4], f32 uv[2], f32 normal[3], f32 weight[4] where weight =
// (bone a, bone b, share of a, share of b). Stock zombies have one node, 20 bones (root_bone, hip_root, spine_a/b,
// arms, neck, head, legs, toes) and 24 poses (idle, walk_1-4, run_1-4, stalk_1-4, swim_*, attack, jump, latching,
// stun, sleeping). The game blends poses by bone name, so the skeleton bytes are copied unchanged.
//
// Import gives every vertex of the edited model the bone weights (and UV) of the nearest stock vertex, so a reshaped
// body, a recolour or a helmet / armour / extra growth follows the right bones without any rigging in Blender.
// Proven: the layout (parsed and rewritten byte-exact). Likely: that the game draws a rewritten file the same.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "part_model.h"

namespace zombiemodel {

struct SkinVertex { float pos[3]; uint8_t rgba[4]; float uv[2]; float normal[3]; float weight[4]; };
static_assert(sizeof(SkinVertex) == 52, "zombie vertex");
inline constexpr uint32_t kFormat[16] = {3, 1, 5, 2, 2, 3, 3, 4, 4, 6, 0, 0, 0, 0, 0, 0};

struct Bone { std::string name; double local[12]; int parent = -1; double world[3]{}; };

struct Anim {
    std::string name;
    std::vector<SkinVertex> vertices;
    std::vector<uint32_t> indices;              // the game's winding
    std::vector<uint8_t> skeleton;              // bone count .. end of file, copied as is
    std::vector<Bone> bones;
    std::vector<std::string> poses;
    std::string error;
    bool ok() const { return error.empty(); }
};

namespace detail {
struct Cursor {
    std::string_view b; size_t at = 0; bool bad = false;
    bool need(size_t n) { if (bad || at + n > b.size()) { bad = true; return false; } return true; }
    uint32_t u32() { uint32_t v = 0; if (need(4)) { std::memcpy(&v, b.data() + at, 4); at += 4; } return v; }
    int32_t s32() { return int32_t(u32()); }
    double f64() { double v = 0; if (need(8)) { std::memcpy(&v, b.data() + at, 8); at += 8; } return v; }
    std::string str() { uint32_t n = u32(); if (n > 4096 || !need(n)) { bad = true; return {}; } std::string s(b.substr(at, n)); at += n; return s; }
    void skip(size_t n) { if (need(n)) at += n; }
};
inline void put(std::vector<uint8_t>& o, const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); o.insert(o.end(), q, q + n); }
inline void put_u32(std::vector<uint8_t>& o, uint32_t v) { put(o, &v, 4); }
inline void put_str(std::vector<uint8_t>& o, const std::string& s) { put_u32(o, uint32_t(s.size())); put(o, s.data(), s.size()); }
}  // namespace detail

inline Anim parse_anim(std::string_view bytes) {
    Anim a;
    detail::Cursor c{bytes};
    if (bytes.size() < 12 || bytes.substr(0, 4) != "mesh") { a.error = "not a mesh/anim file"; return a; }
    c.at = 4;
    if (c.u32() != 5) { a.error = "unknown mesh version"; return a; }
    uint32_t nodes = c.u32();
    if (nodes != 1) { a.error = "expected one mesh node, found " + std::to_string(nodes); return a; }
    a.name = c.str();
    uint32_t fmt[16];
    for (auto& f : fmt) f = c.u32();
    if (std::memcmp(fmt, kFormat, sizeof fmt) != 0) { a.error = "not the skinned zombie vertex layout"; return a; }
    c.u32();                                    // material
    for (int i = 0; i < 5; ++i) c.str();        // textures (empty on zombies)
    c.skip(48);                                 // bounds
    uint32_t vb = c.u32();
    if (vb % sizeof(SkinVertex) || !c.need(vb)) { a.error = "bad vertex block"; return a; }
    a.vertices.resize(vb / sizeof(SkinVertex));
    std::memcpy(a.vertices.data(), bytes.data() + c.at, vb); c.at += vb;
    uint32_t ib = c.u32();
    if (ib % 12 || !c.need(ib)) { a.error = "bad index block"; return a; }
    a.indices.resize(ib / 4);
    std::memcpy(a.indices.data(), bytes.data() + c.at, ib); c.at += ib;
    for (uint32_t i : a.indices) if (i >= a.vertices.size()) { a.error = "index out of range"; return a; }
    size_t skel = c.at;
    uint32_t nb = c.u32();
    if (nb == 0 || nb > 256) { a.error = "no skeleton"; return a; }
    for (uint32_t i = 0; i < nb && !c.bad; ++i) {
        Bone bone; bone.name = c.str();
        for (double& m : bone.local) m = c.f64();
        bone.parent = c.s32();
        uint32_t kids = c.u32(); if (kids > 256) { c.bad = true; break; }
        c.skip(size_t(kids) * 4);
        c.skip(281);                            // physics block (ragdoll capsule), copied with the rest
        a.bones.push_back(bone);
    }
    uint32_t np = c.u32();
    for (uint32_t i = 0; i < np && np < 1024 && !c.bad; ++i) { a.poses.push_back(c.str()); uint32_t n = c.u32(); if (n > 256) { c.bad = true; break; } c.skip(size_t(n) * 96); }
    if (c.bad || c.at != bytes.size()) { a.error = "skeleton or poses not as expected"; return a; }
    a.skeleton.assign(bytes.begin() + std::ptrdiff_t(skel), bytes.end());
    // Rest positions of the bones (parent chain of local mat34s), for the artist's bone markers.
    std::vector<std::array<double, 12>> world(nb);
    for (uint32_t i = 0; i < nb; ++i) {
        const Bone& b = a.bones[i];
        std::array<double, 12> w{};
        std::copy(b.local, b.local + 12, w.begin());
        if (b.parent >= 0 && uint32_t(b.parent) < i) {
            const auto& p = world[size_t(b.parent)];
            for (int col = 0; col < 4; ++col)
                for (int row = 0; row < 3; ++row) {
                    double s = col == 3 ? p[9 + row] : 0;
                    for (int k = 0; k < 3; ++k) s += p[k * 3 + row] * b.local[col * 3 + k];
                    w[size_t(col * 3 + row)] = s;
                }
        }
        world[i] = w;
        a.bones[i].world[0] = w[9]; a.bones[i].world[1] = w[10]; a.bones[i].world[2] = w[11];
    }
    return a;
}

// The .anim back out: one node named `name`, our vertices and indices, and the source's skeleton unchanged.
inline std::vector<uint8_t> write_anim(const std::string& name, const std::vector<SkinVertex>& v, const std::vector<uint32_t>& idx, const std::vector<uint8_t>& skeleton) {
    using namespace detail;
    std::vector<uint8_t> o;
    put(o, "mesh", 4); put_u32(o, 5); put_u32(o, 1);
    put_str(o, name);
    for (uint32_t f : kFormat) put_u32(o, f);
    put_u32(o, 0);
    for (int i = 0; i < 5; ++i) put_str(o, "");
    double bounds[6] = {1e9, 1e9, 1e9, -1e9, -1e9, -1e9};
    for (auto& x : v) for (int j = 0; j < 3; ++j) { bounds[j] = std::min(bounds[j], double(x.pos[j])); bounds[3 + j] = std::max(bounds[3 + j], double(x.pos[j])); }
    put(o, bounds, sizeof bounds);
    put_u32(o, uint32_t(v.size() * sizeof(SkinVertex))); put(o, v.data(), v.size() * sizeof(SkinVertex));
    put_u32(o, uint32_t(idx.size() * 4)); put(o, idx.data(), idx.size() * 4);
    put(o, skeleton.data(), skeleton.size());
    return o;
}

// ------------------------------------------------------------------ out to Blender
inline double srgb_to_linear(uint8_t c) { double s = c / 255.0; return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); }

// A .glb with one material per colour (named C_rrggbb, so recolouring is picking a new Base Color) and an empty
// REF_bone_<name> at each bone's rest position (skipped on the way back in).
inline std::vector<uint8_t> export_glb(const Anim& a) {
    std::map<uint32_t, std::vector<uint32_t>> by_colour;   // rgb -> triangle starts
    for (size_t t = 0; t + 2 < a.indices.size(); t += 3) {
        const auto& v = a.vertices[a.indices[t]];
        by_colour[uint32_t(v.rgba[0]) << 16 | uint32_t(v.rgba[1]) << 8 | v.rgba[2]].push_back(uint32_t(t));
    }
    std::vector<uint8_t> bin;
    std::string mats, prims, accs, views;
    auto view = [&](size_t off, size_t len) { if (!views.empty()) views += ","; views += "{\"buffer\":0,\"byteOffset\":" + std::to_string(off) + ",\"byteLength\":" + std::to_string(len) + "}"; };
    int nacc = 0, nview = 0, nmat = 0;
    char buf[512];
    for (auto& [rgb, tris] : by_colour) {
        uint8_t r = uint8_t(rgb >> 16), g = uint8_t(rgb >> 8), b = uint8_t(rgb);
        std::snprintf(buf, sizeof buf, "%s{\"name\":\"C_%02x%02x%02x\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.6f,%.6f,%.6f,1],\"metallicFactor\":0,\"roughnessFactor\":0.9}}",
                      nmat ? "," : "", r, g, b, srgb_to_linear(r), srgb_to_linear(g), srgb_to_linear(b));
        mats += buf;
        // Shared vertices within this colour, so Blender keeps the surface connected.
        std::unordered_map<uint32_t, uint32_t> remap;
        std::vector<float> pos, nor; std::vector<uint32_t> ind;
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        for (uint32_t t : tris) {
            const uint32_t order[3] = {a.indices[t], a.indices[t + 2], a.indices[t + 1]};   // back to counter-clockwise
            for (uint32_t vi : order) {
                auto it = remap.find(vi);
                if (it == remap.end()) {
                    it = remap.emplace(vi, uint32_t(pos.size() / 3)).first;
                    const auto& v = a.vertices[vi];
                    for (int j = 0; j < 3; ++j) { pos.push_back(v.pos[j]); nor.push_back(v.normal[j]); lo[j] = std::min(lo[j], v.pos[j]); hi[j] = std::max(hi[j], v.pos[j]); }
                }
                ind.push_back(it->second);
            }
        }
        size_t at = bin.size();
        detail::put(bin, pos.data(), pos.size() * 4); view(at, pos.size() * 4);
        at = bin.size(); detail::put(bin, nor.data(), nor.size() * 4); view(at, nor.size() * 4);
        at = bin.size(); detail::put(bin, ind.data(), ind.size() * 4); view(at, ind.size() * 4);
        std::snprintf(buf, sizeof buf, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%g,%g,%g],\"max\":[%g,%g,%g]},"
                      "{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},{\"bufferView\":%d,\"componentType\":5125,\"count\":%zu,\"type\":\"SCALAR\"}",
                      nacc ? "," : "", nview, pos.size() / 3, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], nview + 1, nor.size() / 3, nview + 2, ind.size());
        accs += buf;
        std::snprintf(buf, sizeof buf, "%s{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d},\"indices\":%d,\"material\":%d}", nmat ? "," : "", nacc, nacc + 1, nacc + 2, nmat);
        prims += buf;
        nacc += 3; nview += 3; ++nmat;
    }
    std::string nodes = "{\"name\":\"" + a.name + "\",\"mesh\":0}", roots = "0";
    for (size_t i = 0; i < a.bones.size(); ++i) {
        std::snprintf(buf, sizeof buf, ",{\"name\":\"REF_bone_%s\",\"translation\":[%.5f,%.5f,%.5f]}", a.bones[i].name.c_str(), a.bones[i].world[0], a.bones[i].world[1], a.bones[i].world[2]);
        nodes += buf; roots += "," + std::to_string(i + 1);
    }
    while (bin.size() % 4) bin.push_back(0);
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"AnyAPI zombie_model.h\"},\"scene\":0,\"scenes\":[{\"nodes\":[" + roots + "]}],\"nodes\":[" + nodes +
                       "],\"meshes\":[{\"name\":\"" + a.name + "\",\"primitives\":[" + prims + "]}],\"materials\":[" + mats + "],\"accessors\":[" + accs +
                       "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (json.size() % 4) json += ' ';
    std::vector<uint8_t> out;
    detail::put(out, "glTF", 4); detail::put_u32(out, 2); detail::put_u32(out, uint32_t(28 + json.size() + bin.size()));
    detail::put_u32(out, uint32_t(json.size())); detail::put_u32(out, 0x4E4F534Au); detail::put(out, json.data(), json.size());
    detail::put_u32(out, uint32_t(bin.size())); detail::put_u32(out, 0x004E4942u); detail::put(out, bin.data(), bin.size());
    return out;
}

// ------------------------------------------------------------------ back into the game
struct Imported { std::vector<SkinVertex> vertices; std::vector<uint32_t> indices; std::vector<std::string> warnings; std::string error; size_t far_vertices = 0; };

// The edited model (read by partmodel::from_glb, so the same colour rules as parts) skinned from `source`.
inline Imported skin_like(const Anim& source, const partmodel::Model& edited) {
    Imported r;
    if (!edited.ok()) { r.error = edited.error.empty() ? "no triangles" : edited.error; return r; }
    if (source.vertices.empty()) { r.error = "no stock zombie to take the bones from"; return r; }
    // Uniform grid over the stock vertices for nearest-vertex lookups.
    constexpr double cell = 0.04;
    auto key = [](int x, int y, int z) { return (uint64_t(uint32_t(x + 1000000)) * 73856093u) ^ (uint64_t(uint32_t(y + 1000000)) * 19349663u) ^ (uint64_t(uint32_t(z + 1000000)) * 83492791u); };
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid;
    for (uint32_t i = 0; i < source.vertices.size(); ++i) {
        const float* p = source.vertices[i].pos;
        grid[key(int(std::floor(p[0] / cell)), int(std::floor(p[1] / cell)), int(std::floor(p[2] / cell)))].push_back(i);
    }
    auto nearest = [&](const float* p, double& dist) {
        int cx = int(std::floor(p[0] / cell)), cy = int(std::floor(p[1] / cell)), cz = int(std::floor(p[2] / cell));
        uint32_t best = 0; double bd = 1e18;
        for (int ring = 0; ring < 64; ++ring) {
            for (int dx = -ring; dx <= ring; ++dx) for (int dy = -ring; dy <= ring; ++dy) for (int dz = -ring; dz <= ring; ++dz) {
                if (std::max({std::abs(dx), std::abs(dy), std::abs(dz)}) != ring) continue;
                auto it = grid.find(key(cx + dx, cy + dy, cz + dz));
                if (it == grid.end()) continue;
                for (uint32_t i : it->second) {
                    const float* q = source.vertices[i].pos;
                    double d = (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]);
                    if (d < bd) { bd = d; best = i; }
                }
            }
            if (bd < 1e17 && std::sqrt(bd) <= ring * cell) break;   // nothing in a further ring can be nearer
        }
        dist = std::sqrt(bd);
        return best;
    };
    r.vertices.resize(edited.vertices.size());
    for (size_t i = 0; i < edited.vertices.size(); ++i) {
        const auto& e = edited.vertices[i];
        SkinVertex& v = r.vertices[i];
        std::memcpy(v.pos, e.pos, 12); std::memcpy(v.rgba, e.rgba, 4); std::memcpy(v.normal, e.normal, 12);
        double d = 0;
        const SkinVertex& s = source.vertices[nearest(e.pos, d)];
        std::memcpy(v.uv, s.uv, 8); std::memcpy(v.weight, s.weight, 16);
        if (d > 0.15) ++r.far_vertices;
    }
    r.indices = edited.indices;
    if (r.far_vertices) r.warnings.push_back(std::to_string(r.far_vertices) + " vertices are over 15 cm from the stock body; they follow the nearest body part");
    for (int j = 0; j < 3; ++j)
        if (edited.bounds[3 + j] - edited.bounds[j] > 4) { r.warnings.push_back("the model is over 4 m across; Blender units must be metres"); break; }
    if (edited.triangles() > 30000) r.warnings.push_back(std::to_string(edited.triangles()) + " triangles; stock zombies have about 10,000");
    return r;
}

}  // namespace zombiemodel
