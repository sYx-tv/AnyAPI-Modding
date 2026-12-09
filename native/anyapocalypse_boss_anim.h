#pragma once
// AnyApocalypse bunker bosses in game: the boss body is a copy of the player's own stock zombie .anim (read from the
// game folder at start-up, never shipped) with our gear skinned into it, so the gear animates with the body through
// the game's own zombie pipeline (zombie_definition.m_anim_paths -> m_mesh_anims -> push_zombie_anim_instance).
// No render hook: the boss definition's "anim" list names the written file.
//
// .anim layout (the .mesh v5 format with a skeleton; checked on the 24 stock zombie looks and the venom zombie,
// 2026-12-09, the same as AnyModelLab's zombie_model.h): "mesh" u32 5 u32 node_count; per node: string name,
// 16 x u32 vertex format, u32 material, 5 strings (textures, empty on zombies), 6 x f64 bounds, u32 vertex bytes +
// vertices, u32 index bytes + u32 indices (the game's clockwise winding). Then the skeleton: u32 bone count, per
// bone string name, 12 x f64 local mat34 (rotation columns then translation), s32 parent, u32 child count + u32
// children, 281-byte physics block; u32 pose count, per pose string name, u32 n, n x 12 f64 (deltas: posed local =
// rest local x pose local). Strings are u32 length + bytes. Zombie vertices are 52 bytes: f32 pos[3], u8 rgba[4],
// f32 uv[2], f32 normal[3], f32 weight[4] = (bone a, bone b, share a, share b).
//
// Boss size: every bone and pose translation and every vertex is scaled by the boss scale, which scales the whole
// animated body uniformly (S x world x S^-1 for every bone; skinning commutes). The physics block (ragdoll) is kept
// as is. Proven: the layout (parsed and rewritten byte-exact here and in zombie_model.h). Likely: that the game draws
// a written file like a stock one (same format, same bone names, which the definition resolves by name).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace anyapocalypse::bossanim {

struct SkinVertex { float pos[3]; uint8_t rgba[4]; float uv[2]; float normal[3]; float weight[4]; };
static_assert(sizeof(SkinVertex) == 52, "zombie vertex");
inline constexpr uint32_t kFormat[16] = {3, 1, 5, 2, 2, 3, 3, 4, 4, 6, 0, 0, 0, 0, 0, 0};

// The 20 stock zombie bones, in the stock order (looked up by name, so another order still works).
enum BoneId : int {
    kRootBone, kHipRoot, kSpineA, kSpineB, kRShoulder, kRElbow, kRHand, kLShoulder, kLElbow, kLHand, kNeck, kHead,
    kRHip, kRKnee, kRFoot, kRToe, kLHip, kLKnee, kLFoot, kLToe, kBoneCount
};
inline constexpr const char* kBoneNames[kBoneCount] = {
    "root_bone", "hip_root", "spine_a", "spine_b", "right_shoulder", "right_elbow", "right_hand", "left_shoulder", "left_elbow",
    "left_hand", "neck", "head", "right_hip", "right_knee", "right_foot", "right_toe", "left_hip", "left_knee", "left_foot", "left_toe"};

struct Mat34 {
    double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};   // columns x, y, z, then translation
    Mat34 operator*(const Mat34& b) const {
        Mat34 o;
        for (int col = 0; col < 4; ++col)
            for (int row = 0; row < 3; ++row) {
                double s = col == 3 ? m[9 + row] : 0;
                for (int k = 0; k < 3; ++k) s += m[k * 3 + row] * b.m[col * 3 + k];
                o.m[col * 3 + row] = s;
            }
        return o;
    }
    void apply(const double p[3], double out[3]) const {
        for (int r = 0; r < 3; ++r) out[r] = m[r] * p[0] + m[3 + r] * p[1] + m[6 + r] * p[2] + m[9 + r];
    }
};

struct Bone { std::string name; Mat34 local; int parent = -1; size_t local_at = 0; };   // local_at: byte offset of its 12 f64
struct Pose { std::string name; std::vector<Mat34> t; std::vector<size_t> at; };

struct Anim {
    std::string node;
    uint32_t material = 0;
    std::string textures[5];
    std::vector<SkinVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<uint8_t> skeleton;          // bone count .. end of file, as read (offsets below are into this)
    std::vector<Bone> bones;
    std::vector<Pose> poses;
    std::string error;
    bool ok() const { return error.empty(); }
    int bone(const char* name) const { for (size_t i = 0; i < bones.size(); ++i) if (bones[i].name == name) return int(i); return -1; }
    // Rest world transform of every bone (parent chain).
    std::vector<Mat34> rest_world() const {
        std::vector<Mat34> w(bones.size());
        for (size_t i = 0; i < bones.size(); ++i)
            w[i] = (bones[i].parent >= 0 && size_t(bones[i].parent) < i) ? w[size_t(bones[i].parent)] * bones[i].local : bones[i].local;
        return w;
    }
};

namespace detail {
struct Cursor {
    std::string_view b; size_t at = 0; bool bad = false;
    bool need(size_t n) { if (bad || n > b.size() || at > b.size() - n) { bad = true; return false; } return true; }
    uint32_t u32() { uint32_t v = 0; if (need(4)) { std::memcpy(&v, b.data() + at, 4); at += 4; } return v; }
    double f64() { double v = 0; if (need(8)) { std::memcpy(&v, b.data() + at, 8); at += 8; } return v; }
    std::string str() { uint32_t n = u32(); if (n > 4096 || !need(n)) { bad = true; return {}; } std::string s(b.substr(at, n)); at += n; return s; }
    void skip(size_t n) { if (need(n)) at += n; }
};
inline void put(std::vector<uint8_t>& o, const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); o.insert(o.end(), q, q + n); }
inline void put_u32(std::vector<uint8_t>& o, uint32_t v) { put(o, &v, 4); }
inline void put_str(std::vector<uint8_t>& o, const std::string& s) { put_u32(o, uint32_t(s.size())); put(o, s.data(), s.size()); }
}  // namespace detail

inline Anim parse(std::string_view bytes) {
    Anim a;
    detail::Cursor c{bytes};
    if (bytes.size() < 12 || bytes.substr(0, 4) != "mesh") { a.error = "not a mesh/anim file"; return a; }
    c.at = 4;
    if (c.u32() != 5) { a.error = "unknown mesh version"; return a; }
    if (c.u32() != 1) { a.error = "expected one mesh node"; return a; }
    a.node = c.str();
    uint32_t fmt[16];
    for (auto& f : fmt) f = c.u32();
    if (c.bad || std::memcmp(fmt, kFormat, sizeof fmt) != 0) { a.error = "not the skinned zombie vertex layout"; return a; }
    a.material = c.u32();
    for (auto& t : a.textures) t = c.str();
    c.skip(48);
    uint32_t vb = c.u32();
    if (c.bad || vb % sizeof(SkinVertex) || !c.need(vb)) { a.error = "bad vertex block"; return a; }
    a.vertices.resize(vb / sizeof(SkinVertex));
    std::memcpy(a.vertices.data(), bytes.data() + c.at, vb); c.at += vb;
    uint32_t ib = c.u32();
    if (c.bad || ib % 12 || !c.need(ib)) { a.error = "bad index block"; return a; }
    a.indices.resize(ib / 4);
    std::memcpy(a.indices.data(), bytes.data() + c.at, ib); c.at += ib;
    for (uint32_t i : a.indices) if (i >= a.vertices.size()) { a.error = "index out of range"; return a; }
    const size_t skel = c.at;
    uint32_t nb = c.u32();
    if (c.bad || nb == 0 || nb > 256) { a.error = "no skeleton"; return a; }
    for (uint32_t i = 0; i < nb && !c.bad; ++i) {
        Bone bone; bone.name = c.str();
        bone.local_at = c.at - skel;
        for (double& m : bone.local.m) m = c.f64();
        bone.parent = int(int32_t(c.u32()));
        uint32_t kids = c.u32(); if (kids > 256) { c.bad = true; break; }
        c.skip(size_t(kids) * 4);
        c.skip(281);
        a.bones.push_back(bone);
    }
    uint32_t np = c.u32();
    if (np > 1024) c.bad = true;
    for (uint32_t i = 0; i < np && !c.bad; ++i) {
        Pose p; p.name = c.str();
        uint32_t n = c.u32(); if (n > 256) { c.bad = true; break; }
        for (uint32_t k = 0; k < n && !c.bad; ++k) { p.at.push_back(c.at - skel); Mat34 m; for (double& x : m.m) x = c.f64(); p.t.push_back(m); }
        a.poses.push_back(p);
    }
    if (c.bad || c.at != bytes.size()) { a.error = "skeleton or poses not as expected"; return a; }
    for (const auto& v : a.vertices) {
        if (!(v.weight[0] >= 0 && v.weight[0] < nb && v.weight[1] >= 0 && v.weight[1] < nb)) { a.error = "vertex weight names a missing bone"; return a; }
    }
    a.skeleton.assign(bytes.begin() + std::ptrdiff_t(skel), bytes.end());
    return a;
}

// The file back out: our vertices and indices on the source's skeleton, every translation scaled by `scale`.
inline std::vector<uint8_t> write(const Anim& src, const std::string& node, const std::vector<SkinVertex>& v, const std::vector<uint32_t>& idx, double scale) {
    using namespace detail;
    std::vector<uint8_t> o;
    put(o, "mesh", 4); put_u32(o, 5); put_u32(o, 1);
    put_str(o, node);
    for (uint32_t f : kFormat) put_u32(o, f);
    put_u32(o, src.material);
    for (const auto& t : src.textures) put_str(o, t);
    double bounds[6] = {1e9, 1e9, 1e9, -1e9, -1e9, -1e9};
    for (auto& x : v) for (int j = 0; j < 3; ++j) { bounds[j] = std::min(bounds[j], double(x.pos[j])); bounds[3 + j] = std::max(bounds[3 + j], double(x.pos[j])); }
    if (v.empty()) for (double& b : bounds) b = 0;
    put(o, bounds, sizeof bounds);
    put_u32(o, uint32_t(v.size() * sizeof(SkinVertex))); put(o, v.data(), v.size() * sizeof(SkinVertex));
    put_u32(o, uint32_t(idx.size() * 4)); put(o, idx.data(), idx.size() * 4);
    std::vector<uint8_t> sk = src.skeleton;
    auto scale_t = [&](size_t at) {
        for (int k = 9; k < 12; ++k) {
            size_t p = at + size_t(k) * 8;
            if (p + 8 > sk.size()) return;
            double d; std::memcpy(&d, sk.data() + p, 8); d *= scale; std::memcpy(sk.data() + p, &d, 8);
        }
    };
    if (scale != 1.0) {
        for (const auto& b : src.bones) scale_t(b.local_at);
        for (const auto& p : src.poses) for (size_t at : p.at) scale_t(at);
    }
    put(o, sk.data(), sk.size());
    return o;
}

}  // namespace anyapocalypse::bossanim
