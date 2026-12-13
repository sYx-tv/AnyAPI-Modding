#pragma once
// Part models made in Blender: turns a glTF binary (.glb) or Wavefront .obj export into an Anymaker part mesh.
//
// Mods have built their part meshes in code so far (anylaser_mesh.h, anybattery_mesh.h, ...). This header lets an
// artist model a part in Blender instead. The rules the artist follows are in docs/development/part-models.md; in
// short:
//   - 1 Blender unit = 1 m. A part cell is 0.08 m and cell (0, 0, 0) is centred on the world origin.
//   - The part's front is Blender's Front view (it faces -Y in Blender), which becomes the part's +Z in game.
//   - Colour comes from materials: a material named PAINT1 .. PAINT10 is a paint slot (the stock body is PAINT1,
//     secondary panels PAINT2); any other material is drawn in its Base Color. Vertex colours (glTF COLOR_0 or OBJ
//     "v x y z r g b") are used where a mesh has them and its material is not a paint slot.
//   - An empty (glTF) or a small object (OBJ) whose name starts with PORT marks a connection face: put it on the
//     outside face of the part where the pipe, shaft or wire meets it. Objects named REF... (the starter file's
//     cell guides) are skipped.
//
// No Windows or game dependencies: tests/part_model_test.cpp runs it on any platform, and AnyModelLab
// (anymodellab_mod.cpp) runs it in game. The output is the 36-byte vertex the game's part meshes use (f32 pos[3],
// u8 rgba[4], f32 uv[2], f32 normal[3]) and triangle indices wound the way the game draws them.
//
// Proven: the .mesh file layout and the vertex format (every generated part mod). Likely: the axis mapping (glTF and
// Blender's OBJ defaults are Y up, -Z forward, which matches the game's Y up, +Z forward and is a rotation, not a
// mirror) - the sample's arrow and "L" mark check it in game.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>
#include "anyapi_asset_json.h"

namespace partmodel {

constexpr double kCell = 0.08;                 // G_VEHICLE_GRID_SIZE
constexpr size_t kMaxTriangles = 60000;        // hard stop; the guide's budget is far lower
constexpr size_t kBudgetTriangles = 6000;      // warn above this (stock parts are a few hundred to ~2000)

struct Vertex { float pos[3]; uint8_t rgba[4]; float uv[2]; float normal[3]; };
static_assert(sizeof(Vertex) == 36, "part mesh vertex");

// The paint tool's slot markers (G_COLOR_REPLACEMENTS): a vertex within colour distance 2 of one of these is drawn in
// the component's paint colour for that slot.
inline constexpr uint8_t kPaintMarkers[10][3] = {
    {153, 0, 0}, {153, 38, 0}, {153, 76, 0}, {153, 114, 0}, {153, 153, 0},
    {76, 153, 0}, {0, 153, 0}, {0, 153, 153}, {0, 0, 153}, {76, 0, 153}};

struct Port {
    std::string name;           // the empty's name, e.g. PORT_fuel
    double at[3]{};             // where it was, in game metres
    int cell[3]{};              // the part cell the face belongs to
    int dir = 0;                // 0 x-, 1 x+, 2 y-, 3 y+, 4 z-, 5 z+
};

struct Model {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;               // three per triangle, in the game's winding
    double bounds[6]{1e9, 1e9, 1e9, -1e9, -1e9, -1e9};
    int cell_min[3]{}, cell_max[3]{};            // the box of cells the part fills (its zone)
    std::vector<Port> ports;
    std::vector<int> paint_slots_used;           // 1-based
    std::vector<std::string> warnings;
    std::string error;                            // empty when the model converted
    size_t triangles() const { return indices.size() / 3; }
    bool ok() const { return error.empty() && !indices.empty(); }
};

// ------------------------------------------------------------------ small maths
struct M4 {   // column-major 4x4, as glTF stores it
    double m[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    static M4 mul(const M4& a, const M4& b) {
        M4 r;
        for (int c = 0; c < 4; ++c)
            for (int row = 0; row < 4; ++row) {
                double s = 0;
                for (int k = 0; k < 4; ++k) s += a.m[k * 4 + row] * b.m[c * 4 + k];
                r.m[c * 4 + row] = s;
            }
        return r;
    }
    void point(const double in[3], double out[3]) const {
        for (int row = 0; row < 3; ++row) out[row] = m[row] * in[0] + m[4 + row] * in[1] + m[8 + row] * in[2] + m[12 + row];
    }
    double det3() const {
        return m[0] * (m[5] * m[10] - m[9] * m[6]) - m[4] * (m[1] * m[10] - m[9] * m[2]) + m[8] * (m[1] * m[6] - m[5] * m[2]);
    }
    // Normals go through the inverse transpose of the 3x3 part (cofactor matrix; the scale is normalised away).
    void normal(const double in[3], double out[3]) const {
        const double a = m[0], b = m[4], c = m[8], d = m[1], e = m[5], f = m[9], g = m[2], h = m[6], i = m[10];
        const double cof[9] = {e * i - f * h, -(d * i - f * g), d * h - e * g,
                               -(b * i - c * h), a * i - c * g, -(a * h - b * g),
                               b * f - c * e, -(a * f - c * d), a * e - b * d};
        for (int row = 0; row < 3; ++row) out[row] = cof[row * 3] * in[0] + cof[row * 3 + 1] * in[1] + cof[row * 3 + 2] * in[2];
        double l = std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]);
        if (det3() < 0) l = -l;
        if (std::fabs(l) > 1e-12) for (int k = 0; k < 3; ++k) out[k] /= l;
    }
};

inline uint8_t to_srgb_byte(double linear) {
    linear = std::clamp(linear, 0.0, 1.0);
    double s = linear <= 0.0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
    return uint8_t(std::lround(std::clamp(s, 0.0, 1.0) * 255));
}

inline std::string lower(std::string s) { for (char& c : s) c = char(std::tolower((unsigned char)c)); return s; }
inline bool starts_with_ci(const std::string& s, const char* prefix) {
    size_t n = std::strlen(prefix);
    return s.size() >= n && lower(s.substr(0, n)) == lower(prefix);
}

// "PAINT1", "paint_2", "Paint 3.001" -> slot 1..10; 0 when the name is not a paint slot.
inline int paint_slot(const std::string& material) {
    if (!starts_with_ci(material, "paint")) return 0;
    size_t i = 5;
    while (i < material.size() && (material[i] == '_' || material[i] == ' ' || material[i] == '-')) ++i;
    int n = 0, digits = 0;
    while (i < material.size() && std::isdigit((unsigned char)material[i]) && digits < 3) { n = n * 10 + (material[i] - '0'); ++i; ++digits; }
    return digits && n >= 1 && n <= 10 ? n : 0;
}

// A plain colour that lands within distance 2 of a paint marker would be painted by accident: move it away.
inline void keep_off_markers(uint8_t c[3], bool& moved) {
    for (auto& mk : kPaintMarkers) {
        int dr = c[0] - mk[0], dg = c[1] - mk[1], db = c[2] - mk[2];
        if (dr * dr + dg * dg + db * db <= 4) { c[2] = uint8_t(mk[2] > 127 ? mk[2] - 4 : mk[2] + 4); moved = true; }
    }
}

// ------------------------------------------------------------------ the builder both readers feed
struct Material { std::string name; double linear[4]{0.8, 0.8, 0.8, 1}; };

class Builder {
public:
    Model model;
    std::map<std::string, bool> marker_warned;
    bool moved_colour = false;

    // One triangle in game space (glTF/Blender-export space: Y up, front +Z), wound counter-clockwise seen from
    // outside, as glTF and OBJ store them. The game draws the other winding, so it is stored reversed.
    void triangle(const double p[3][3], const double n[3][3], bool have_normals, const uint8_t colour[3][3]) {
        double fn[3];
        double e1[3] = {p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]};
        double e2[3] = {p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]};
        fn[0] = e1[1] * e2[2] - e1[2] * e2[1]; fn[1] = e1[2] * e2[0] - e1[0] * e2[2]; fn[2] = e1[0] * e2[1] - e1[1] * e2[0];
        double l = std::sqrt(fn[0] * fn[0] + fn[1] * fn[1] + fn[2] * fn[2]);
        if (!(l > 1e-14)) return;   // degenerate
        for (double& v : fn) v /= l;
        uint32_t base = uint32_t(model.vertices.size());
        for (int k = 0; k < 3; ++k) {
            Vertex v{};
            for (int j = 0; j < 3; ++j) {
                v.pos[j] = float(p[k][j]);
                model.bounds[j] = std::min(model.bounds[j], p[k][j]);
                model.bounds[3 + j] = std::max(model.bounds[3 + j], p[k][j]);
                v.normal[j] = float(have_normals ? n[k][j] : fn[j]);
            }
            v.rgba[0] = colour[k][0]; v.rgba[1] = colour[k][1]; v.rgba[2] = colour[k][2]; v.rgba[3] = 255;
            model.vertices.push_back(v);
        }
        model.indices.push_back(base); model.indices.push_back(base + 2); model.indices.push_back(base + 1);
    }

    // The colour a vertex gets: paint slot marker, else vertex colour, else the material's Base Color.
    void colour_for(const Material* mat, const double* vertex_linear, uint8_t out[3]) {
        int slot = mat ? paint_slot(mat->name) : 0;
        if (slot) {
            std::memcpy(out, kPaintMarkers[slot - 1], 3);
            if (std::find(model.paint_slots_used.begin(), model.paint_slots_used.end(), slot) == model.paint_slots_used.end()) model.paint_slots_used.push_back(slot);
            return;
        }
        double c[3] = {0.8, 0.8, 0.8};
        if (mat) for (int j = 0; j < 3; ++j) c[j] = mat->linear[j];
        if (vertex_linear) for (int j = 0; j < 3; ++j) c[j] = vertex_linear[j] * (mat ? mat->linear[j] : 1.0);
        for (int j = 0; j < 3; ++j) out[j] = to_srgb_byte(c[j]);
        keep_off_markers(out, moved_colour);
    }

    void port(const std::string& name, const double at[3]) {
        Port p; p.name = name;
        for (int j = 0; j < 3; ++j) p.at[j] = at[j];
        model.ports.push_back(p);
    }

    Model finish() {
        Model& m = model;
        if (!m.error.empty()) return m;
        if (m.indices.empty()) { m.error = "no triangles found (is the part a mesh object, and was it exported?)"; return m; }
        if (m.triangles() > kMaxTriangles) { m.error = "too many triangles (" + std::to_string(m.triangles()) + "); keep a part under " + std::to_string(kBudgetTriangles); return m; }
        if (m.triangles() > kBudgetTriangles) m.warnings.push_back(std::to_string(m.triangles()) + " triangles is heavy for one part; aim for under " + std::to_string(kBudgetTriangles));
        if (moved_colour) m.warnings.push_back("a plain colour was almost a paint-slot colour; it was nudged so it does not paint (use PAINT1..PAINT10 materials for paintable areas)");
        // The cells the part fills. A face sitting exactly on a cell edge does not spill into the next cell.
        // Up to 4 mm of overhang (bolt heads, handles) is allowed before the part takes another cell.
        const double eps = 0.004;
        for (int j = 0; j < 3; ++j) {
            m.cell_min[j] = int(std::floor((m.bounds[j] + eps) / kCell + 0.5));
            m.cell_max[j] = int(std::ceil((m.bounds[3 + j] - eps) / kCell - 0.5));
            if (m.cell_max[j] < m.cell_min[j]) m.cell_max[j] = m.cell_min[j];
        }
        double size[3];
        for (int j = 0; j < 3; ++j) size[j] = m.bounds[3 + j] - m.bounds[j];
        if (size[0] > 4 || size[1] > 4 || size[2] > 4)
            m.warnings.push_back("the part is over 4 m across; Blender units must be metres (a 1x1x1 cell part is 0.08 m)");
        if (std::max({size[0], size[1], size[2]}) < 0.02)
            m.warnings.push_back("the part is under 2 cm across; was it modelled in centimetres or scaled down on export?");
        double c[3] = {(m.bounds[0] + m.bounds[3]) / 2, (m.bounds[1] + m.bounds[4]) / 2, (m.bounds[2] + m.bounds[5]) / 2};
        for (int j = 0; j < 3; ++j)
            if (std::fabs(c[j]) > 1.5) { m.warnings.push_back("the part is far from the world origin; build it around (0, 0, 0)"); break; }
        // Ports: snap each to the outside face of the zone it sits on.
        for (Port& p : m.ports) {
            int best = -1; double best_d = 1e9;
            for (int axis = 0; axis < 3; ++axis)
                for (int side = 0; side < 2; ++side) {
                    double face = side ? (m.cell_max[axis] + 0.5) * kCell : (m.cell_min[axis] - 0.5) * kCell;
                    double d = std::fabs(p.at[axis] - face);
                    if (d < best_d) { best_d = d; best = axis * 2 + side; }
                }
            p.dir = best;
            int axis = best / 2;
            for (int j = 0; j < 3; ++j) {
                int cell = int(std::lround(p.at[j] / kCell));
                p.cell[j] = std::clamp(cell, m.cell_min[j], m.cell_max[j]);
            }
            p.cell[axis] = best % 2 ? m.cell_max[axis] : m.cell_min[axis];
            if (best_d > kCell * 0.35)
                m.warnings.push_back(p.name + " is not on the outside of the part; it was moved to the nearest outside face");
        }
        std::sort(m.paint_slots_used.begin(), m.paint_slots_used.end());
        return m;
    }
};

// ------------------------------------------------------------------ glTF binary (.glb)
namespace gltf {
using assetjson::Value;

struct Reader {
    const Value& doc;
    std::string_view bin;
    std::string& error;

    bool accessor(int index, int want_components, std::vector<double>& out, size_t& count) {
        const Value& accs = doc.get("accessors");
        if (accs.kind != 'a' || index < 0 || size_t(index) >= accs.array.size()) { error = "bad accessor"; return false; }
        const Value& a = accs.array[size_t(index)];
        if (a.get("sparse").kind != 'n') { error = "sparse accessors are not supported (turn off Compression in the exporter)"; return false; }
        std::string type = a.get("type").text;
        int comps = type == "SCALAR" ? 1 : type == "VEC2" ? 2 : type == "VEC3" ? 3 : type == "VEC4" ? 4 : 0;
        if (!comps || (want_components && comps < want_components)) { error = "unexpected accessor type " + type; return false; }
        int ct = int(a.get("componentType").number);
        int csize = ct == 5126 || ct == 5125 ? 4 : ct == 5123 || ct == 5122 ? 2 : ct == 5121 || ct == 5120 ? 1 : 0;
        if (!csize) { error = "unsupported component type"; return false; }
        bool norm = a.get("normalized").kind == 'b' && a.get("normalized").number != 0;
        count = size_t(a.get("count").number);
        if (count > 4000000) { error = "accessor too large"; return false; }
        out.assign(count * size_t(comps), 0.0);
        if (a.get("bufferView").kind != 'd') return true;   // all zeros
        const Value& views = doc.get("bufferViews");
        size_t vi = size_t(a.get("bufferView").number);
        if (views.kind != 'a' || vi >= views.array.size()) { error = "bad buffer view"; return false; }
        const Value& v = views.array[vi];
        if (v.get("buffer").number != 0) { error = "only one embedded buffer is supported (export as glTF Binary .glb)"; return false; }
        size_t start = size_t(v.get("byteOffset").number) + size_t(a.get("byteOffset").number);
        size_t stride = v.get("byteStride").kind == 'd' ? size_t(v.get("byteStride").number) : size_t(comps * csize);
        size_t need = count ? start + (count - 1) * stride + size_t(comps * csize) : start;
        if (need > bin.size() || need > size_t(v.get("byteOffset").number + v.get("byteLength").number)) { error = "accessor runs past its buffer"; return false; }
        for (size_t i = 0; i < count; ++i)
            for (int c = 0; c < comps; ++c) {
                const char* p = bin.data() + start + i * stride + size_t(c * csize);
                double x = 0;
                switch (ct) {
                case 5126: { float f; std::memcpy(&f, p, 4); x = f; break; }
                case 5125: { uint32_t u; std::memcpy(&u, p, 4); x = u; break; }
                case 5123: { uint16_t u; std::memcpy(&u, p, 2); x = norm ? u / 65535.0 : u; break; }
                case 5122: { int16_t s; std::memcpy(&s, p, 2); x = norm ? std::max(s / 32767.0, -1.0) : s; break; }
                case 5121: { uint8_t u = uint8_t(*p); x = norm ? u / 255.0 : u; break; }
                case 5120: { int8_t s = int8_t(*p); x = norm ? std::max(s / 127.0, -1.0) : s; break; }
                }
                out[i * size_t(comps) + size_t(c)] = x;
            }
        if (want_components == 0) want_components = comps;
        if (comps != want_components) {   // e.g. RGBA colours read as RGB: keep the first components
            std::vector<double> cut(count * size_t(want_components));
            for (size_t i = 0; i < count; ++i) for (int c = 0; c < want_components; ++c) cut[i * size_t(want_components) + size_t(c)] = out[i * size_t(comps) + size_t(c)];
            out.swap(cut);
        }
        return true;
    }
};

inline M4 local_matrix(const Value& node) {
    M4 r;
    const Value& mat = node.get("matrix");
    if (mat.kind == 'a' && mat.array.size() == 16) { for (int i = 0; i < 16; ++i) r.m[i] = mat.array[size_t(i)].number; return r; }
    double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, s[3] = {1, 1, 1};
    auto get = [&](const char* key, double* dst, size_t n) { const Value& v = node.get(key); if (v.kind == 'a' && v.array.size() == n) for (size_t i = 0; i < n; ++i) dst[i] = v.array[i].number; };
    get("translation", t, 3); get("rotation", q, 4); get("scale", s, 3);
    double x = q[0], y = q[1], z = q[2], w = q[3];
    double rot[9] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w),
                     2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w),
                     2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};   // column-major columns
    for (int c = 0; c < 3; ++c) for (int row = 0; row < 3; ++row) r.m[c * 4 + row] = rot[c * 3 + row] * s[c];
    r.m[12] = t[0]; r.m[13] = t[1]; r.m[14] = t[2];
    return r;
}
}  // namespace gltf

inline Model from_glb(std::string_view bytes) {
    Builder b;
    Model& m = b.model;
    auto u32 = [&](size_t at) { uint32_t v = 0; if (at + 4 <= bytes.size()) std::memcpy(&v, bytes.data() + at, 4); return v; };
    if (bytes.size() < 20 || bytes.substr(0, 4) != "glTF") { m.error = "not a glTF binary (.glb) file"; return m; }
    if (u32(4) != 2) { m.error = "glTF version " + std::to_string(u32(4)) + " is not supported (export glTF 2.0)"; return m; }
    size_t json_len = u32(12);
    if (u32(16) != 0x4E4F534Au || 20 + json_len > bytes.size()) { m.error = "the .glb has no JSON chunk"; return m; }
    std::string_view json = bytes.substr(20, json_len), bin;
    size_t at = 20 + json_len;
    if (at + 8 <= bytes.size() && u32(at + 4) == 0x004E4942u) {
        size_t len = u32(at);
        if (at + 8 + len > bytes.size()) { m.error = "the .glb binary chunk is cut short"; return m; }
        bin = bytes.substr(at + 8, len);
    }
    assetjson::Value doc;
    try { doc = assetjson::Parser(json).parse(); } catch (...) { m.error = "the .glb's JSON could not be read"; return m; }
    for (const auto& ext : doc.get("extensionsRequired").array)
        if (ext.text == "KHR_draco_mesh_compression" || ext.text == "EXT_meshopt_compression") { m.error = "the model is compressed; untick Compression in Blender's glTF export"; return b.finish(); }

    std::vector<Material> mats;
    for (const auto& mv : doc.get("materials").array) {
        Material mat; mat.name = mv.get("name").text;
        const auto& f = mv.get("pbrMetallicRoughness").get("baseColorFactor");
        if (f.kind == 'a' && f.array.size() == 4) for (int i = 0; i < 4; ++i) mat.linear[i] = f.array[size_t(i)].number;
        else mat.linear[0] = mat.linear[1] = mat.linear[2] = 1;
        if (mv.get("pbrMetallicRoughness").get("baseColorTexture").kind == 'o' && !paint_slot(mat.name))
            m.warnings.push_back("material " + mat.name + " uses an image texture; parts are flat colour, so only its Base Color is used");
        mats.push_back(mat);
    }
    gltf::Reader rd{doc, bin, m.error};
    const auto& nodes = doc.get("nodes").array;
    const auto& meshes = doc.get("meshes").array;

    std::function<void(size_t, const M4&, int)> walk = [&](size_t ni, const M4& parent, int depth) {
        if (!m.error.empty() || ni >= nodes.size() || depth > 64) return;
        const auto& node = nodes[ni];
        M4 world = M4::mul(parent, gltf::local_matrix(node));
        std::string name = node.get("name").text;
        if (starts_with_ci(name, "ref")) return;   // REF... objects are guides for the artist, never exported
        if (starts_with_ci(name, "port")) {
            const double o[3] = {0, 0, 0}; double p[3]; world.point(o, p);
            b.port(name, p);
        } else if (node.get("mesh").kind == 'd') {
            size_t mi = size_t(node.get("mesh").number);
            if (mi >= meshes.size()) { m.error = "bad mesh index"; return; }
            bool flip = world.det3() < 0;
            for (const auto& prim : meshes[mi].get("primitives").array) {
                int mode = prim.get("mode").kind == 'd' ? int(prim.get("mode").number) : 4;
                if (mode != 4) { if (!b.marker_warned["mode"]) { m.warnings.push_back("lines or points in the model were skipped"); b.marker_warned["mode"] = true; } continue; }
                const auto& attr = prim.get("attributes");
                if (attr.get("POSITION").kind != 'd') continue;
                std::vector<double> pos, nor, col, ind; size_t n = 0, nn = 0, nc = 0, ni2 = 0;
                if (!rd.accessor(int(attr.get("POSITION").number), 3, pos, n)) return;
                bool have_n = attr.get("NORMAL").kind == 'd' && rd.accessor(int(attr.get("NORMAL").number), 3, nor, nn) && nn == n;
                if (!m.error.empty()) return;
                bool have_c = attr.get("COLOR_0").kind == 'd' && rd.accessor(int(attr.get("COLOR_0").number), 3, col, nc) && nc == n;
                if (!m.error.empty()) return;
                if (prim.get("indices").kind == 'd') { if (!rd.accessor(int(prim.get("indices").number), 1, ind, ni2)) return; }
                else { ind.resize(n); for (size_t i = 0; i < n; ++i) ind[i] = double(i); ni2 = n; }
                const Material* mat = prim.get("material").kind == 'd' && size_t(prim.get("material").number) < mats.size() ? &mats[size_t(prim.get("material").number)] : nullptr;
                for (size_t t = 0; t + 2 < ind.size(); t += 3) {
                    double p[3][3], nv[3][3]; uint8_t c[3][3];
                    bool bad = false;
                    for (int k = 0; k < 3; ++k) {
                        size_t vi = size_t(ind[t + size_t(flip ? (k == 0 ? 0 : 3 - k) : k)]);
                        if (vi >= n) { bad = true; break; }
                        world.point(&pos[vi * 3], p[k]);
                        if (have_n) world.normal(&nor[vi * 3], nv[k]);
                        b.colour_for(mat, have_c ? &col[vi * 3] : nullptr, c[k]);
                    }
                    if (bad) { m.error = "a triangle points past the vertex list"; return; }
                    b.triangle(p, nv, have_n, c);
                }
            }
        }
        for (const auto& child : node.get("children").array) walk(size_t(child.number), world, depth + 1);
    };
    const auto& scenes = doc.get("scenes").array;
    size_t si = doc.get("scene").kind == 'd' ? size_t(doc.get("scene").number) : 0;
    M4 identity;
    if (si < scenes.size()) for (const auto& root : scenes[si].get("nodes").array) walk(size_t(root.number), identity, 0);
    else for (size_t i = 0; i < nodes.size(); ++i) walk(i, identity, 0);   // no scene: every node as a root (rare)
    return b.finish();
}

// ------------------------------------------------------------------ Wavefront .obj (+ .mtl)
// Blender's OBJ export with its defaults (Forward -Z, Up Y) gives the same axes as glTF. read_mtl gets the text of a
// material library named by mtllib (empty when it cannot be found: Base Colors then fall back to light grey).
inline Model from_obj(std::string_view text, const std::function<std::string(const std::string&)>& read_mtl = {}) {
    Builder b;
    Model& m = b.model;
    std::map<std::string, Material> mats;
    auto parse_mtl = [&](std::string_view t) {
        Material* cur = nullptr;
        size_t at = 0;
        while (at < t.size()) {
            size_t end = t.find('\n', at); if (end == std::string_view::npos) end = t.size();
            std::string line(t.substr(at, end - at)); at = end + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.rfind("newmtl ", 0) == 0) { std::string n = line.substr(7); cur = &mats[n]; cur->name = n; }
            else if (cur && line.rfind("Kd ", 0) == 0) { double r = 0.8, g = 0.8, bl = 0.8; std::sscanf(line.c_str() + 3, "%lf %lf %lf", &r, &g, &bl); cur->linear[0] = r; cur->linear[1] = g; cur->linear[2] = bl; }
        }
    };
    std::vector<double> v, vc, vn;
    bool any_colour = false;
    const Material* cur = nullptr;
    std::string object;
    struct PendingPort { std::string name; double sum[3]{}; size_t count = 0; };
    std::vector<PendingPort> ports;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at); if (end == std::string_view::npos) end = text.size();
        std::string line(text.substr(at, end - at)); at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.size() < 2 || line[0] == '#') continue;
        const char* s = line.c_str();
        if (line.rfind("v ", 0) == 0) {
            double x = 0, y = 0, z = 0, r = -1, g = -1, bl = -1;
            int got = std::sscanf(s + 2, "%lf %lf %lf %lf %lf %lf", &x, &y, &z, &r, &g, &bl);
            v.push_back(x); v.push_back(y); v.push_back(z);
            vc.push_back(r); vc.push_back(g); vc.push_back(bl);
            if (got >= 6) any_colour = true;
        } else if (line.rfind("vn ", 0) == 0) {
            double x = 0, y = 0, z = 0; std::sscanf(s + 3, "%lf %lf %lf", &x, &y, &z);
            vn.push_back(x); vn.push_back(y); vn.push_back(z);
        } else if (line.rfind("mtllib ", 0) == 0) {
            if (read_mtl) parse_mtl(read_mtl(line.substr(7)));
        } else if (line.rfind("usemtl ", 0) == 0) {
            std::string n = line.substr(7);
            auto it = mats.find(n);
            if (it == mats.end()) { Material mm; mm.name = n; it = mats.emplace(n, mm).first; }
            cur = &it->second;
        } else if (line.rfind("o ", 0) == 0 || line.rfind("g ", 0) == 0) {
            object = line.substr(2);
            if (starts_with_ci(object, "port")) { ports.push_back({}); ports.back().name = object; }
        } else if (line.rfind("f ", 0) == 0) {
            std::vector<std::pair<long, long>> corners;   // (position, normal), 0-based, -1 = none
            const char* p = s + 2;
            while (*p) {
                while (*p == ' ' || *p == '\t') ++p;
                if (!*p) break;
                char* e = nullptr;
                long vi = std::strtol(p, &e, 10), ni = 0;
                if (e == p) break;
                p = e;
                if (*p == '/') { ++p; if (*p != '/') { std::strtol(p, &e, 10); p = e; } if (*p == '/') { ++p; ni = std::strtol(p, &e, 10); p = e; } }
                while (*p && *p != ' ' && *p != '\t') ++p;
                long nv = long(v.size() / 3), nnv = long(vn.size() / 3);
                long pv = vi > 0 ? vi - 1 : nv + vi;
                long pn = ni > 0 ? ni - 1 : ni < 0 ? nnv + ni : -1;
                if (pv < 0 || pv >= nv || pn >= nnv) { m.error = "a face points past the vertex list"; return b.finish(); }
                corners.push_back({pv, pn});
            }
            if (starts_with_ci(object, "ref")) continue;   // REF... guide objects
            bool is_port = !object.empty() && starts_with_ci(object, "port") && !ports.empty();
            if (is_port) {
                for (auto& c : corners) { for (int j = 0; j < 3; ++j) ports.back().sum[j] += v[size_t(c.first) * 3 + size_t(j)]; ports.back().count++; }
                continue;
            }
            for (size_t k = 1; k + 1 < corners.size(); ++k) {   // fan
                const std::pair<long, long> tri[3] = {corners[0], corners[k], corners[k + 1]};
                double pp[3][3], nn[3][3]; uint8_t c[3][3]; bool have_n = true;
                for (int q = 0; q < 3; ++q) {
                    for (int j = 0; j < 3; ++j) pp[q][j] = v[size_t(tri[q].first) * 3 + size_t(j)];
                    if (tri[q].second < 0) have_n = false;
                    else for (int j = 0; j < 3; ++j) nn[q][j] = vn[size_t(tri[q].second) * 3 + size_t(j)];
                    const double* col = any_colour && vc[size_t(tri[q].first) * 3] >= 0 ? &vc[size_t(tri[q].first) * 3] : nullptr;
                    double lin[3];
                    if (col) {   // Blender writes OBJ vertex colours in sRGB; the builder takes linear
                        for (int j = 0; j < 3; ++j) { double sv = std::clamp(col[j], 0.0, 1.0); lin[j] = sv <= 0.04045 ? sv / 12.92 : std::pow((sv + 0.055) / 1.055, 2.4); }
                        col = lin;
                    }
                    b.colour_for(cur, col, c[q]);
                }
                b.triangle(pp, nn, have_n, c);
            }
        }
    }
    for (auto& p : ports)
        if (p.count) { double c[3] = {p.sum[0] / double(p.count), p.sum[1] / double(p.count), p.sum[2] / double(p.count)}; b.port(p.name, c); }
        else m.warnings.push_back(p.name + " has no geometry in the OBJ, so its place is unknown (in OBJ use a small cube named PORT..., or export .glb)");
    return b.finish();
}

// ------------------------------------------------------------------ to the game
// The part's surfaces JSON: one "port" face per PORT marker, or (no markers) one per side of the zone, as the
// AnyLaser parts have. size runs along the two other axes in x, y, z order (stock seat: dir 2 size [x, z]).
inline std::string surfaces_json(const Model& m) {
    std::string out = "[";
    auto add = [&](const int pos[3], int dir, int s0, int s1) {
        if (out.size() > 1) out += ", ";
        out += "{\"pos\": [" + std::to_string(pos[0]) + ", " + std::to_string(pos[1]) + ", " + std::to_string(pos[2]) + "]";
        if (s0 != 1 || s1 != 1) out += ", \"size\": [" + std::to_string(s0) + ", " + std::to_string(s1) + "]";
        out += ", \"dir\": " + std::to_string(dir) + ", \"gender\": 2, \"type\": \"port\"}";
    };
    if (!m.ports.empty()) {
        for (const Port& p : m.ports) add(p.cell, p.dir, 1, 1);
    } else {
        for (int dir = 0; dir < 6; ++dir) {
            int axis = dir / 2, a = (axis + 1) % 3, c = (axis + 2) % 3;
            int pos[3] = {m.cell_min[0], m.cell_min[1], m.cell_min[2]};
            if (dir % 2) pos[axis] = m.cell_max[axis];
            int lo = std::min(a, c), hi = std::max(a, c);
            add(pos, dir, m.cell_max[lo] - m.cell_min[lo] + 1, m.cell_max[hi] - m.cell_min[hi] + 1);
        }
    }
    return out + "]";
}

inline std::string zones_json(const Model& m) {
    return "[{\"bounds_min\": [" + std::to_string(m.cell_min[0]) + ", " + std::to_string(m.cell_min[1]) + ", " + std::to_string(m.cell_min[2]) +
           "], \"bounds_max\": [" + std::to_string(m.cell_max[0]) + ", " + std::to_string(m.cell_max[1]) + ", " + std::to_string(m.cell_max[2]) + "]}]";
}

// A plain-text report for the artist (AnyModelLab writes it beside the model).
inline std::string report(const Model& m, const std::string& file) {
    static const char* dirs[6] = {"left (x-)", "right (x+)", "bottom (y-)", "top (y+)", "back (z-)", "front (z+)"};
    std::string r = file + "\n";
    if (!m.ok()) return r + "FAILED: " + (m.error.empty() ? std::string("no triangles") : m.error) + "\n";
    char line[256];
    std::snprintf(line, sizeof line, "OK: %zu triangles, %zu vertices\n", m.triangles(), m.vertices.size()); r += line;
    std::snprintf(line, sizeof line, "size: %.3f x %.3f x %.3f m (x, y, z)\n", m.bounds[3] - m.bounds[0], m.bounds[4] - m.bounds[1], m.bounds[5] - m.bounds[2]); r += line;
    std::snprintf(line, sizeof line, "cells: %d x %d x %d (from %d,%d,%d to %d,%d,%d)\n", m.cell_max[0] - m.cell_min[0] + 1, m.cell_max[1] - m.cell_min[1] + 1, m.cell_max[2] - m.cell_min[2] + 1,
                  m.cell_min[0], m.cell_min[1], m.cell_min[2], m.cell_max[0], m.cell_max[1], m.cell_max[2]); r += line;
    r += "paint slots:";
    if (m.paint_slots_used.empty()) r += " none (the part cannot be painted)";
    for (int s : m.paint_slots_used) r += " PAINT" + std::to_string(s);
    r += "\nports:";
    if (m.ports.empty()) r += " none (every side is a connection face)";
    r += "\n";
    for (const Port& p : m.ports) {
        std::snprintf(line, sizeof line, "  %s -> cell %d,%d,%d, %s face\n", p.name.c_str(), p.cell[0], p.cell[1], p.cell[2], dirs[p.dir]); r += line;
    }
    for (const auto& w : m.warnings) r += "warning: " + w + "\n";
    return r;
}

// The game's .mesh file. The header blocks (attribute layout, reserved bytes, trailer) come from a stock part mesh
// read at run time, so no game file ships with a mod (the GpsPart / AnyLaser route). Layout: "mesh" u32 5 u32 1
// u32 name_length name, 88 header bytes, 6 x f64 bounds, u32 vertex bytes + vertices, u32 index bytes + indices,
// 8-byte trailer.
inline std::vector<uint8_t> encode_mesh(const std::vector<uint8_t>& stock, const Model& m, const std::string& name) {
    auto rd = [&](size_t at, uint32_t& out) { if (at + 4 > stock.size()) return false; std::memcpy(&out, stock.data() + at, 4); return true; };
    uint32_t version = 0, name_len = 0, vbytes = 0, ibytes = 0;
    if (!m.ok() || stock.size() < 16 || std::memcmp(stock.data(), "mesh", 4) != 0 || !rd(4, version) || version != 5 || !rd(12, name_len) || name_len > 256) return {};
    size_t bounds_at = 16 + size_t(name_len) + 88, vertex_at = bounds_at + 48;
    if (!rd(vertex_at, vbytes) || vbytes == 0 || vbytes % sizeof(Vertex)) return {};
    size_t index_at = vertex_at + 4 + vbytes;
    if (!rd(index_at, ibytes) || ibytes % 12) return {};
    size_t trailer = index_at + 4 + ibytes;
    if (trailer + 8 != stock.size()) return {};
    std::vector<uint8_t> out;
    auto put = [&](const void* p, size_t k) { auto* q = static_cast<const uint8_t*>(p); out.insert(out.end(), q, q + k); };
    uint32_t u;
    put(stock.data(), 12);
    u = uint32_t(name.size()); put(&u, 4); put(name.data(), name.size());
    put(stock.data() + bounds_at - 88, 88);
    put(m.bounds, sizeof m.bounds);
    u = uint32_t(m.vertices.size() * sizeof(Vertex)); put(&u, 4); put(m.vertices.data(), m.vertices.size() * sizeof(Vertex));
    u = uint32_t(m.indices.size() * 4); put(&u, 4); put(m.indices.data(), m.indices.size() * 4);
    put(stock.data() + trailer, 8);
    return out;
}

// ------------------------------------------------------------------ existing meshes out to Blender and back
// Any static .mesh (stock parts, and the meshes our mods write at start-up) as a .glb: one material per colour,
// named PAINT1..PAINT10 for paint-slot colours and C_rrggbb for the rest, so the file comes back through from_glb
// with the same colours and paint slots. Every node with the 36-byte static layout is read; others are skipped.
inline constexpr uint32_t kStaticFormat[16] = {3, 1, 5, 2, 2, 3, 3, 4, 0, 0, 0, 0, 0, 0, 0, 0};

struct StaticMesh { std::vector<Vertex> vertices; std::vector<uint32_t> indices; size_t skipped_nodes = 0; std::string error; };

inline StaticMesh parse_static_mesh(std::string_view b) {
    StaticMesh m;
    size_t at = 0; bool bad = false;
    auto u32 = [&]() { uint32_t v = 0; if (at + 4 > b.size()) { bad = true; return v; } std::memcpy(&v, b.data() + at, 4); at += 4; return v; };
    auto skip = [&](size_t n) { if (at + n > b.size()) bad = true; else at += n; };
    if (b.size() < 12 || b.substr(0, 4) != "mesh") { m.error = "not a mesh file"; return m; }
    at = 4;
    if (u32() != 5) { m.error = "unknown mesh version"; return m; }
    uint32_t nodes = u32();
    if (nodes == 0 || nodes > 64) { m.error = "bad node count"; return m; }
    for (uint32_t n = 0; n < nodes && !bad; ++n) {
        skip(u32());                                         // name
        uint32_t fmt[16]; for (auto& f : fmt) f = u32();
        u32();                                               // material
        for (int t = 0; t < 5 && !bad; ++t) skip(u32());     // textures
        skip(48);                                            // bounds
        uint32_t stride = 0;
        static const uint32_t sizes[7] = {0, 4, 8, 12, 16, 4, 4};
        for (int k = 0; k < 8; ++k) stride += fmt[k * 2] < 7 ? sizes[fmt[k * 2]] : 0;
        uint32_t vb = u32(); size_t vstart = at; skip(vb);
        uint32_t ib = u32(); size_t istart = at; skip(ib);
        if (bad || !stride || vb % stride || ib % 12) { bad = true; break; }
        if (std::memcmp(fmt, kStaticFormat, sizeof fmt) != 0) { ++m.skipped_nodes; continue; }
        uint32_t base = uint32_t(m.vertices.size()), count = vb / 36;
        m.vertices.resize(base + count);
        std::memcpy(m.vertices.data() + base, b.data() + vstart, vb);
        for (uint32_t i = 0; i < ib / 4; ++i) {
            uint32_t x; std::memcpy(&x, b.data() + istart + size_t(i) * 4, 4);
            if (x >= count) { m.error = "index out of range"; return m; }
            m.indices.push_back(base + x);
        }
    }
    if (bad) m.error = "the mesh file is cut short or not as expected";
    else if (m.indices.empty()) m.error = m.skipped_nodes ? "only skinned or unusual nodes (not a part mesh)" : "no triangles";
    return m;
}

// A one-node static .mesh with the standard part layout and no skeleton (the layout every generated part uses).
inline std::vector<uint8_t> write_static_mesh(const std::string& name, const std::vector<Vertex>& v, const std::vector<uint32_t>& idx) {
    std::vector<uint8_t> o;
    auto put = [&](const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); o.insert(o.end(), q, q + n); };
    auto u32 = [&](uint32_t x) { put(&x, 4); };
    put("mesh", 4); u32(5); u32(1);
    u32(uint32_t(name.size())); put(name.data(), name.size());
    for (uint32_t f : kStaticFormat) u32(f);
    u32(0);
    for (int i = 0; i < 5; ++i) u32(0);
    double bounds[6] = {1e9, 1e9, 1e9, -1e9, -1e9, -1e9};
    for (auto& x : v) for (int j = 0; j < 3; ++j) { bounds[j] = std::min(bounds[j], double(x.pos[j])); bounds[3 + j] = std::max(bounds[3 + j], double(x.pos[j])); }
    put(bounds, sizeof bounds);
    u32(uint32_t(v.size() * 36)); put(v.data(), v.size() * 36);
    u32(uint32_t(idx.size() * 4)); put(idx.data(), idx.size() * 4);
    u32(0); u32(0);                                          // no bones, no poses
    return o;
}

inline double srgb_to_linear(uint8_t c) { double s = c / 255.0; return s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4); }
inline int marker_slot(const uint8_t c[3]) {
    for (int k = 0; k < 10; ++k) {
        int dr = c[0] - kPaintMarkers[k][0], dg = c[1] - kPaintMarkers[k][1], db = c[2] - kPaintMarkers[k][2];
        if (dr * dr + dg * dg + db * db <= 4) return k + 1;
    }
    return 0;
}

inline std::vector<uint8_t> export_static_glb(const std::string& name, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    std::map<std::string, std::vector<size_t>> groups;                 // material name -> triangle starts
    std::map<std::string, uint32_t> group_rgb;
    for (size_t t = 0; t + 2 < indices.size(); t += 3) {
        const uint8_t* c = vertices[indices[t]].rgba;
        int slot = marker_slot(c);
        char n[16];
        if (slot) std::snprintf(n, sizeof n, "PAINT%d", slot); else std::snprintf(n, sizeof n, "C_%02x%02x%02x", c[0], c[1], c[2]);
        groups[n].push_back(t);
        group_rgb[n] = uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2];
    }
    std::vector<uint8_t> bin;
    auto put = [&](std::vector<uint8_t>& o, const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); o.insert(o.end(), q, q + n); };
    std::string mats, prims, accs, views;
    int nmat = 0, nacc = 0, nview = 0;
    char buf[512];
    for (auto& [mname, tris] : groups) {
        uint32_t rgb = group_rgb[mname];
        int slot = paint_slot(mname);
        uint8_t r = slot ? kPaintMarkers[slot - 1][0] : uint8_t(rgb >> 16), g = slot ? kPaintMarkers[slot - 1][1] : uint8_t(rgb >> 8), bl = slot ? kPaintMarkers[slot - 1][2] : uint8_t(rgb);
        std::snprintf(buf, sizeof buf, "%s{\"name\":\"%s\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.6f,%.6f,%.6f,1],\"metallicFactor\":0,\"roughnessFactor\":0.8}}",
                      nmat ? "," : "", mname.c_str(), srgb_to_linear(r), srgb_to_linear(g), srgb_to_linear(bl));
        mats += buf;
        std::map<uint32_t, uint32_t> remap;
        std::vector<float> pos, nor; std::vector<uint32_t> ind;
        float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
        for (size_t t : tris) {
            const uint32_t order[3] = {indices[t], indices[t + 2], indices[t + 1]};   // back to counter-clockwise
            for (uint32_t vi : order) {
                auto it = remap.find(vi);
                if (it == remap.end()) {
                    it = remap.emplace(vi, uint32_t(pos.size() / 3)).first;
                    for (int j = 0; j < 3; ++j) { pos.push_back(vertices[vi].pos[j]); nor.push_back(vertices[vi].normal[j]); lo[j] = std::min(lo[j], vertices[vi].pos[j]); hi[j] = std::max(hi[j], vertices[vi].pos[j]); }
                }
                ind.push_back(it->second);
            }
        }
        auto view = [&](size_t off, size_t len) { if (!views.empty()) views += ","; views += "{\"buffer\":0,\"byteOffset\":" + std::to_string(off) + ",\"byteLength\":" + std::to_string(len) + "}"; };
        size_t at = bin.size(); put(bin, pos.data(), pos.size() * 4); view(at, pos.size() * 4);
        at = bin.size(); put(bin, nor.data(), nor.size() * 4); view(at, nor.size() * 4);
        at = bin.size(); put(bin, ind.data(), ind.size() * 4); view(at, ind.size() * 4);
        std::snprintf(buf, sizeof buf, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\",\"min\":[%g,%g,%g],\"max\":[%g,%g,%g]},"
                      "{\"bufferView\":%d,\"componentType\":5126,\"count\":%zu,\"type\":\"VEC3\"},{\"bufferView\":%d,\"componentType\":5125,\"count\":%zu,\"type\":\"SCALAR\"}",
                      nacc ? "," : "", nview, pos.size() / 3, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], nview + 1, nor.size() / 3, nview + 2, ind.size());
        accs += buf;
        std::snprintf(buf, sizeof buf, "%s{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d},\"indices\":%d,\"material\":%d}", nmat ? "," : "", nacc, nacc + 1, nacc + 2, nmat);
        prims += buf;
        nacc += 3; nview += 3; ++nmat;
    }
    while (bin.size() % 4) bin.push_back(0);
    std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":\"AnyAPI part_model.h\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"name\":\"" + name +
                       "\",\"mesh\":0}],\"meshes\":[{\"name\":\"" + name + "\",\"primitives\":[" + prims + "]}],\"materials\":[" + mats + "],\"accessors\":[" + accs +
                       "],\"bufferViews\":[" + views + "],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (json.size() % 4) json += ' ';
    std::vector<uint8_t> out;
    auto u32 = [&](uint32_t x) { put(out, &x, 4); };
    put(out, "glTF", 4); u32(2); u32(uint32_t(28 + json.size() + bin.size()));
    u32(uint32_t(json.size())); u32(0x4E4F534Au); put(out, json.data(), json.size());
    u32(uint32_t(bin.size())); u32(0x004E4942u); put(out, bin.data(), bin.size());
    return out;
}

}  // namespace partmodel
