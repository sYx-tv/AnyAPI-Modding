#pragma once
// AnyApocalypse bunker boss looks (Nate picked one of two options per boss, 2026-12-09; picked_boss below).
//
// The boss body is the stock zombie body itself (a copy of the player's own stock .anim, anyapocalypse_boss_anim.h);
// what is ours is the gear, modelled here against that body: every piece is fitted to the body's measured surface
// (a Wrap: the body's radius around a bone axis, per height and angle, taken from the stock vertices at start-up) in
// the rest pose, and bound either rigidly to one bone (helmets, plates, tanks: they do not bend) or to the bones of
// the nearest body vertex (cloth, straps, hoses: they follow the skin like AnyModelLab's skin_like). The gear is then
// skinned into the boss's own .anim, so it animates with the body through the game's own zombie pipeline.
// Glowing parts are bright paint (the zombie pipeline has no additive pass for the body; the eye shine glows).
// Units are metres, y up, the body faces +z, right_* bones on +x. Budget: under 25k triangles of gear per boss.
// tools/anyapocalypse_boss_preview.cpp builds every boss for the preview sheets.
#include "anyapocalypse_item_mesh.h"
#include "anyapocalypse_logic.h"
#include "anyapocalypse_boss_anim.h"
#include <functional>
#include <map>

namespace anyapocalypse::looks::bosses {
using anylaser::MeshBuilder;
namespace L = anyapocalypse::logic;
namespace A = anyapocalypse::bossanim;
inline constexpr double kPi = 3.14159265358979323846;

// Nate's picks (2026-12-09): Quarantine: The Orderly A, The Incubator B, Mother Culture A. Garrison: Sergeant Rot B,
// The Breacher A, The Colonel B. Reactor: The Lineman A, The Stoker B, The Core Warden A. 0 = A, 1 = B.
inline int picked_boss(const std::string& id) {
    return (id == "apoc_boss_incubator" || id == "apoc_boss_sergeant" || id == "apoc_boss_colonel" || id == "apoc_boss_stoker") ? 1 : 0;
}
// The stock body each boss wears: a zombie_<letter> look for the human kinds, the venom zombie for the acid kind
// (whatever the base definition's anim list names; see anim_for). Picked from the 24 stock looks to suit the gear.
inline char boss_body(const std::string& id) {
    if (id == "apoc_boss_orderly") return 'o';     // pale trousers, thin
    if (id == "apoc_boss_mother") return 'h';      // bald, heavy
    if (id == "apoc_boss_sergeant") return 'n';    // army green
    if (id == "apoc_boss_breacher") return 'k';    // dark work clothes
    if (id == "apoc_boss_colonel") return 'd';     // fatigues
    if (id == "apoc_boss_lineman") return 'r';     // work shirt and cap
    if (id == "apoc_boss_warden") return 'q';      // dark overalls
    return 'a';
}

// ---------------------------------------------------------------- noise and paint
inline uint32_t hash3(int x, int y, int z, uint32_t s) {
    uint32_t h = uint32_t(x) * 73856093u ^ uint32_t(y) * 19349663u ^ uint32_t(z) * 83492791u ^ (s + 1) * 2654435761u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return h;
}
inline double hrand(int x, int y, int z, uint32_t s) { return (hash3(x, y, z, s) & 0xFFFFFF) / double(0x1000000); }
inline double vnoise(V3 p, uint32_t s) {
    int x0 = int(std::floor(p.x)), y0 = int(std::floor(p.y)), z0 = int(std::floor(p.z));
    double fx = p.x - x0, fy = p.y - y0, fz = p.z - z0;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy); fz = fz * fz * (3 - 2 * fz);
    double c[2][2][2];
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) for (int k = 0; k < 2; ++k) c[i][j][k] = hrand(x0 + i, y0 + j, z0 + k, s);
    auto L1 = [](double a, double b, double t) { return a + (b - a) * t; };
    return L1(L1(L1(c[0][0][0], c[1][0][0], fx), L1(c[0][1][0], c[1][1][0], fx), fy), L1(L1(c[0][0][1], c[1][0][1], fx), L1(c[0][1][1], c[1][1][1], fx), fy), fz);
}
inline double fbm(V3 p, uint32_t s) { return (vnoise(p, s) * 0.55 + vnoise(p * 2.03, s + 7) * 0.3 + vnoise(p * 4.1, s + 13) * 0.15); }
inline double clamp01(double x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
inline double smooth(double a, double b, double x) { double t = clamp01((x - a) / (b - a)); return t * t * (3 - 2 * t); }
inline C mix(C a, C b, double t) {
    t = clamp01(t);
    return rgb(int(a.c[0] + (b.c[0] - a.c[0]) * t + 0.5), int(a.c[1] + (b.c[1] - a.c[1]) * t + 0.5), int(a.c[2] + (b.c[2] - a.c[2]) * t + 0.5));
}
inline C scale(C a, double f) { return rgb(std::clamp(int(a.c[0] * f), 0, 255), std::clamp(int(a.c[1] * f), 0, 255), std::clamp(int(a.c[2] * f), 0, 255)); }

// Worn paint: a base colour, mottled, worn through to `bare` at the edges and scratches, grimy low down and in
// noise patches, an optional blood splatter, optional hazard stripes.
struct Paint {
    C base, bare = rgb(120, 116, 110), dirt = rgb(46, 38, 30);
    double mottle = 0.14, wear = 0.3, grime = 0.35, freq = 14;
    uint32_t seed = 1;
    C blood = rgb(84, 14, 12); double gore = 0;
    C stripe = rgb(24, 22, 20); double stripe_w = 0; V3 stripe_dir{0.7, 0.7, 0};
    C at(V3 p, V3 n, double edge) const {
        C c = base;
        if (stripe_w > 0) { double s = dot(p, stripe_dir) / stripe_w; if (s - std::floor(s) < 0.5) c = stripe; }
        double m = fbm(p * freq, seed);
        c = scale(c, 1 + mottle * (m - 0.5) * 2);
        double sc = fbm(p * (freq * 3.1) + V3{3, 1, 2}, seed + 3);
        double w = clamp01(edge * 0.85 + (sc - 0.62) * 2.2) * wear;
        if (w > 0.25) c = mix(c, scale(bare, 0.85 + 0.3 * sc), smooth(0.25, 0.6, w));
        double g = grime * (0.55 * fbm(p * (freq * 0.5) + V3{7, 7, 7}, seed + 5) + 0.45 * clamp01(-n.y * 0.6 + 0.3));
        c = mix(c, dirt, g);
        if (gore > 0) { double b = fbm(p * (freq * 0.8) + V3{1, 9, 4}, seed + 11); if (b > 1 - gore * 0.5) c = mix(c, blood, smooth(1 - gore * 0.5, 1 - gore * 0.35, b)); }
        return c;
    }
};
inline Paint paint(C base, double wear = 0.3, double grime = 0.35, uint32_t seed = 1) { Paint p; p.base = base; p.wear = wear; p.grime = grime; p.seed = seed; p.bare = scale(base, 1.25); return p; }
inline Paint metal(C base, C bare, double wear = 0.45, double grime = 0.4, uint32_t seed = 1) { Paint p = paint(base, wear, grime, seed); p.bare = bare; return p; }
inline Paint cloth(C base, double grime = 0.4, uint32_t seed = 1, double gore = 0) { Paint p = paint(base, 0, grime, seed); p.mottle = 0.22; p.freq = 20; p.gore = gore; return p; }

// ---------------------------------------------------------------- the body fit
// The body's surface around an axis: radius r(t, a) for t in 0..1 along the axis (len metres from o) and the angle a
// around it (0 = zero, the body's front; +pi/2 = side, cross(ax, zero)).
struct Wrap {
    V3 o{0, 0, 0}, ax{0, 1, 0}, zero{0, 0, 1}, side{1, 0, 0};
    double len = 1;
    int nt = 0, na = 0;
    std::vector<double> r;
    double raw(int it, int ia) const { it = std::clamp(it, 0, nt - 1); ia = ((ia % na) + na) % na; return r[size_t(it * na + ia)]; }
    double radius(double t, double a) const {
        if (nt == 0) return 0.05;
        double ft = std::clamp(t, 0.0, 1.0) * (nt - 1), fa = a / (2 * kPi) * na;
        int it = int(std::floor(ft)), ia = int(std::floor(fa));
        double u = ft - it, w = fa - ia;
        return (raw(it, ia) * (1 - w) + raw(it, ia + 1) * w) * (1 - u) + (raw(it + 1, ia) * (1 - w) + raw(it + 1, ia + 1) * w) * u;
    }
    // Rounder than the body: blended toward the mean radius of the ring (helmets, cuffs).
    double radius_s(double t, double a, double k) const {
        if (k <= 0) return radius(t, a);
        double m = 0; for (int i = 0; i < 16; ++i) m += radius(t, i * kPi / 8); m /= 16;
        return std::max(radius(t, a) * (1 - k) + m * k, radius(t, a) - 0.004);
    }
    V3 dir(double a) const { return zero * std::cos(a) + side * std::sin(a); }
    V3 at(double t, double a, double off, double k = 0) const { return o + ax * (t * len) + dir(a) * (radius_s(t, a, k) + off); }
    V3 normal(double t, double a, double off, double k = 0) const {
        const double e = 0.01;
        V3 pt = at(t + e, a, off, k) - at(t - e, a, off, k), pa = at(t, a + e, off, k) - at(t, a - e, off, k);
        V3 n = norm(cross(pa, pt));
        return dot(n, dir(a)) < 0 ? n * -1 : n;
    }
    double t_of(V3 p) const { return dot(p - o, ax) / len; }
};

// The part of a wrap from t = 0 to t1 as a wrap of its own (a hood that ignores spiky hair above t1).
inline Wrap crop(const Wrap& w, double t1) {
    Wrap c = w; c.len = w.len * t1;
    for (int it = 0; it < w.nt; ++it) for (int ia = 0; ia < w.na; ++ia) c.r[size_t(it * w.na + ia)] = w.radius(t1 * it / (w.nt - 1), 2 * kPi * ia / w.na);
    return c;
}

struct Fit {
    V3 j[A::kBoneCount];     // rest-pose bone positions
    Wrap torso, head, arm[2], fore[2], hand[2], thigh[2], shin[2];   // [0] right (+x), [1] left
    double top = 1.8;         // highest point of the head
};

namespace detail {
inline int dominant(const A::SkinVertex& v) { return int(v.weight[2] >= v.weight[3] ? v.weight[0] : v.weight[1]); }
inline V3 pos(const A::SkinVertex& v) { return {v.pos[0], v.pos[1], v.pos[2]}; }
// Measure a Wrap over the vertices `pick` accepts: the largest radius per (t, a) bin, gaps filled, smoothed.
template <class Pick>
Wrap measure(const std::vector<A::SkinVertex>& vs, V3 o, V3 ax, double len, V3 front, int nt, int na, Pick pick) {
    Wrap w; w.o = o; w.ax = norm(ax); w.len = len; w.nt = nt; w.na = na;
    w.zero = norm(front - w.ax * dot(front, w.ax)); w.side = cross(w.ax, w.zero);
    std::vector<double> r(size_t(nt * na), -1);
    for (const auto& v : vs) {
        if (!pick(v)) continue;
        V3 p = pos(v) - o;
        double t = dot(p, w.ax) / len;
        if (t < -0.5 / (nt - 1) || t > 1 + 0.5 / (nt - 1)) continue;
        V3 q = p - w.ax * dot(p, w.ax);
        double rr = std::sqrt(dot(q, q)), a = std::atan2(dot(q, w.side), dot(q, w.zero));
        int it = std::clamp(int(std::lround(t * (nt - 1))), 0, nt - 1), ia = ((int(std::lround(a / (2 * kPi) * na)) % na) + na) % na;
        double& c = r[size_t(it * na + ia)];
        c = std::max(c, rr);
    }
    for (int pass = 0; pass < 64; ++pass) {   // fill the gaps from filled neighbours
        bool any = false;
        std::vector<double> n = r;
        for (int it = 0; it < nt; ++it) for (int ia = 0; ia < na; ++ia) {
            if (r[size_t(it * na + ia)] >= 0) continue;
            double s = 0; int k = 0;
            const int d[4][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}};
            for (auto& dd : d) { int t2 = it + dd[0], a2 = ((ia + dd[1]) % na + na) % na; if (t2 < 0 || t2 >= nt) continue; double x = r[size_t(t2 * na + a2)]; if (x >= 0) { s += x; ++k; } }
            if (k) n[size_t(it * na + ia)] = s / k; else any = true;
        }
        r = n;
        if (!any) break;
    }
    for (double& x : r) if (x < 0) x = 0.05;
    // Smooth (a plate should not follow every cloth fold) but never sink far under the raw surface.
    auto blur = [&](const std::vector<double>& in) {
        std::vector<double> o2(in.size());
        for (int it = 0; it < nt; ++it) for (int ia = 0; ia < na; ++ia) {
            double s = 0, k = 0;
            for (int dt = -1; dt <= 1; ++dt) for (int da = -1; da <= 1; ++da) {
                int t2 = std::clamp(it + dt, 0, nt - 1), a2 = ((ia + da) % na + na) % na;
                double wgt = (dt == 0 ? 2 : 1) * (da == 0 ? 2 : 1);
                s += in[size_t(t2 * na + a2)] * wgt; k += wgt;
            }
            o2[size_t(it * na + ia)] = s / k;
        }
        return o2;
    };
    std::vector<double> s = blur(blur(r));
    for (size_t i = 0; i < s.size(); ++i) s[i] = std::max(s[i], r[i] - 0.008);
    w.r = blur(s);
    return w;
}
}  // namespace detail

// The fit of one stock body (bone names already checked by the caller: bone[] maps our ids to the file's).
inline Fit measure_fit(const A::Anim& a, const int bone[A::kBoneCount]) {
    Fit f;
    std::vector<A::Mat34> w = a.rest_world();
    for (int i = 0; i < A::kBoneCount; ++i) f.j[i] = {w[size_t(bone[i])].m[9], w[size_t(bone[i])].m[10], w[size_t(bone[i])].m[11]};
    std::vector<int> dom(a.vertices.size());
    std::vector<int> ours(a.bones.size(), -1);
    for (int i = 0; i < A::kBoneCount; ++i) ours[size_t(bone[i])] = i;
    f.top = 0;
    double hz0 = 1e9, hz1 = -1e9, tz0 = 1e9, tz1 = -1e9;
    for (const auto& v : a.vertices) {
        int d = ours[size_t(detail::dominant(v))];
        if (d == A::kHead) { f.top = std::max(f.top, double(v.pos[1])); hz0 = std::min(hz0, double(v.pos[2])); hz1 = std::max(hz1, double(v.pos[2])); }
        if ((d == A::kSpineA || d == A::kSpineB) && std::fabs(v.pos[0]) < 0.12) { tz0 = std::min(tz0, double(v.pos[2])); tz1 = std::max(tz1, double(v.pos[2])); }
    }
    auto D = [&](const A::SkinVertex& v) { return ours[size_t(detail::dominant(v))]; };
    const V3 front{0, 0, 1};
    {   // torso: from below the belt to the base of the neck
        double y0 = f.j[A::kHipRoot].y - 0.13, y1 = f.j[A::kNeck].y + 0.03;
        V3 o{0, y0, (tz0 + tz1) * 0.5};
        double sx = std::fabs(f.j[A::kRShoulder].x) + 0.02;
        f.torso = detail::measure(a.vertices, o, {0, 1, 0}, y1 - y0, front, 18, 28, [&](const A::SkinVertex& v) {
            int d = D(v);
            if (d == A::kHipRoot || d == A::kSpineA || d == A::kSpineB || d == A::kNeck) return std::fabs(v.pos[0]) < sx;
            if (d == A::kRHip || d == A::kLHip) return double(v.pos[1]) > y0 - 0.02;
            return false;
        });
    }
    {   // head: from the neck to the crown
        double y0 = f.j[A::kNeck].y - 0.03;
        V3 o{f.j[A::kHead].x, y0, (hz0 + hz1) * 0.5};
        f.head = detail::measure(a.vertices, o, {0, 1, 0}, f.top - y0, front, 16, 28, [&](const A::SkinVertex& v) {
            int d = D(v); return d == A::kHead || (d == A::kNeck && double(v.pos[1]) > y0);
        });
    }
    auto limb = [&](int b0, int b1, double t0, double t1, double extra, std::initializer_list<int> set, int nt) {
        V3 p0 = f.j[b0], p1 = b1 >= 0 ? f.j[b1] : f.j[b0];
        V3 d = p1 - p0;
        if (b1 < 0 || dot(d, d) < 1e-6) { d = f.j[b0] - f.j[b0 - 1]; d = norm(d) * extra; }
        double L0 = std::sqrt(dot(d, d));
        V3 ax = norm(d);
        V3 o = p0 + ax * (t0 * L0);
        std::vector<int> s(set);
        return detail::measure(a.vertices, o, ax, (t1 - t0) * L0, front, nt, 20, [&](const A::SkinVertex& v) {
            int dd = D(v); for (int x : s) if (dd == x) return true; return false;
        });
    };
    for (int i = 0; i < 2; ++i) {
        int sh = i ? A::kLShoulder : A::kRShoulder, el = sh + 1, ha = sh + 2;
        int hip = i ? A::kLHip : A::kRHip, kn = hip + 1, ft = hip + 2;
        f.arm[i] = limb(sh, el, -0.35, 1.0, 0, {sh}, 14);
        f.fore[i] = limb(el, ha, -0.08, 1.02, 0, {el}, 12);
        f.hand[i] = limb(ha, -1, 0.0, 1.0, 0.2, {ha}, 10);
        f.thigh[i] = limb(hip, kn, -0.12, 1.0, 0, {hip}, 14);
        f.shin[i] = limb(kn, ft, -0.04, 1.0, 0, {kn}, 14);
    }
    return f;
}

// ---------------------------------------------------------------- the gear mesh and its modelling kit
// Headgear that encloses the head (helmets, hoods) tucks the body's head vertices (hair, ears) under its shell.
struct Clip { Wrap w; double off = 0, k = 0; std::function<double(double)> tlo; };
struct Gear {
    MeshBuilder mb;
    std::vector<Clip> clips;
    void clip(const Wrap& w, double off, double k, std::function<double(double)> tlo) { clips.push_back({w, off, k, std::move(tlo)}); }
    std::vector<int16_t> bone;     // per vertex: one of A::BoneId (rigid) or -1 (weights of the nearest body vertex)
    std::vector<uint8_t> glow;     // per vertex: bright paint (shown as emissive on the preview sheets)
    int16_t cur = -1; uint8_t lit = 0;
    void on(int b) { cur = int16_t(b); }
    void skin() { cur = -1; }
    uint32_t v(V3 p, C c) {
        bone.push_back(cur); glow.push_back(lit);
        return mb.vertex(p.x, p.y, p.z, 0, 1, 0, c.c);
    }
    size_t tris() const { return mb.idx.size() / 3; }
};

// One closed (or flat) piece: fixes its winding outward (by signed volume) and gives it smooth normals.
#ifdef APOC_BOSS_PROFILE
inline std::map<std::string, size_t>& profile() { static std::map<std::string, size_t> m; return m; }
#endif
struct Piece {
    Gear& g; size_t v0, i0; bool closed; const char* tag;
    Piece(Gear& gg, bool c = true, const char* t = "other") : g(gg), v0(gg.mb.verts.size()), i0(gg.mb.idx.size()), closed(c), tag(t) {}
    static V3 P(const anylaser::MeshVertex& v) { return {v.pos[0], v.pos[1], v.pos[2]}; }
    void finish(V3 hint = {0, 0, 0}) {
        auto& I = g.mb.idx; auto& Vs = g.mb.verts;
        // stored game winding is (a, c, b) for our counter-clockwise (a, b, c)
        double vol = 0; V3 nsum{0, 0, 0};
        for (size_t k = i0; k + 2 < I.size(); k += 3) {
            V3 a = P(Vs[I[k]]), b = P(Vs[I[k + 2]]), c = P(Vs[I[k + 1]]);
            vol += dot(a, cross(b, c)); nsum = nsum + cross(b - a, c - a);
        }
        bool flip = closed ? vol < 0 : dot(nsum, hint) < 0;
        if (flip) for (size_t k = i0; k + 2 < I.size(); k += 3) std::swap(I[k + 1], I[k + 2]);
        std::vector<V3> acc(Vs.size() - v0, V3{0, 0, 0});
        for (size_t k = i0; k + 2 < I.size(); k += 3) {
            V3 a = P(Vs[I[k]]), b = P(Vs[I[k + 2]]), c = P(Vs[I[k + 1]]);
            V3 n = cross(b - a, c - a);
            for (int q = 0; q < 3; ++q) acc[I[k + q] - v0] = acc[I[k + q] - v0] + n;
        }
#ifdef APOC_BOSS_PROFILE
        profile()[tag] += (I.size() - i0) / 3;
#endif
        for (size_t i = 0; i < acc.size(); ++i) { V3 n = norm(acc[i]); Vs[v0 + i].normal[0] = float(n.x); Vs[v0 + i].normal[1] = float(n.y); Vs[v0 + i].normal[2] = float(n.z); }
    }
};

// A grid surface P(u, v), u and v in 0..1, closed in u and/or v; colour per point.
template <class PF, class CF>
void grid(Gear& g, int nu, int nv, bool cu, bool cv, PF P, CF Col) {
    int cu_n = cu ? nu : nu + 1, cv_n = cv ? nv : nv + 1;
    uint32_t base = uint32_t(g.mb.verts.size());
    for (int j = 0; j < cv_n; ++j)
        for (int i = 0; i < cu_n; ++i) {
            double u = double(i) / nu, v = double(j) / nv;
            V3 p = P(u, v);
            g.v(p, Col(u, v, p));
        }
    auto id = [&](int i, int j) { return base + uint32_t((j % cv_n) * cu_n + (i % cu_n)); };
    for (int j = 0; j < nv; ++j)
        for (int i = 0; i < nu; ++i) {
            uint32_t a = id(i, j), b = id(i + 1, j), c = id(i + 1, j + 1), d = id(i, j + 1);
            g.mb.tri(a, b, c); g.mb.tri(a, c, d);
        }
}

// A frame to build pads on: (x, y) across a surface, h out of it.
using FrameFn = std::function<V3(double x, double y, double h)>;
inline FrameFn flat(V3 c, V3 ex, V3 ey) { ex = norm(ex); ey = norm(ey - ex * dot(ey, ex)); V3 n = cross(ex, ey); return [=](double x, double y, double h) { return c + ex * x + ey * y + n * h; }; }
// Bent around an axis through c + n * -R (a cylinder of radius R): x runs round it.
inline FrameFn bent(V3 c, V3 ex, V3 ey, double R) {
    ex = norm(ex); ey = norm(ey - ex * dot(ey, ex)); V3 n = cross(ex, ey);
    return [=](double x, double y, double h) { double a = x / R; return c + n * -R + (n * std::cos(a) + ex * std::sin(a)) * (R + h) + ey * y; };
}
// On a body wrap: centred at (tc, ac), x round the body in metres, y along it in metres, h from the offset `off`.
inline FrameFn on_wrap(const Wrap& w, double tc, double ac, double off, double k = 0) {
    double rr = std::max(0.03, w.radius_s(tc, ac, k) + off);
    return [&w, tc, ac, off, rr, k](double x, double y, double h) { return w.at(tc + y / w.len, ac + x / rr, off + h, k); };
}

// Outlines: a point on the boundary for u in 0..2pi, star-shaped round 0.
using Outline = std::function<std::pair<double, double>(double u)>;
inline Outline rrect(double hx, double hy, double n = 5) {
    return [=](double u) {
        double c = std::cos(u), s = std::sin(u);
        double r = std::pow(std::pow(std::fabs(c) / hx, n) + std::pow(std::fabs(s) / hy, n), -1.0 / n);
        return std::make_pair(c * r, s * r);
    };
}
// Ragged: the part of the edge facing `toward` (radians) torn by up to `depth` of the radius.
inline Outline torn(Outline o, double toward, double spread, double depth, uint32_t seed) {
    return [=](double u) {
        auto p = o(u);
        double d = std::fabs(std::remainder(u - toward, 2 * kPi));
        if (d < spread) {
            double k = 1 - d / spread;
            int cell = int(std::floor(u * 9.0));
            double f = u * 9.0 - cell;
            double jag = hrand(cell, 0, 0, seed) * (1 - f) + hrand(cell + 1, 0, 0, seed) * f;
            double tooth = std::fabs(std::remainder(u * 23.0 + hrand(cell, 1, 0, seed), 1.0)) * 2;
            double s = 1 - depth * k * (0.55 * jag + 0.45 * tooth);
            p.first *= s; p.second *= s;
        }
        return p;
    };
}
inline Outline poly(std::vector<std::pair<double, double>> pts) {   // a convex-ish polygon, rounded by the bevel
    return [pts](double u) {
        double c = std::cos(u), s = std::sin(u), best = 1e9;
        for (size_t i = 0; i < pts.size(); ++i) {   // ray from 0 against each edge
            auto a = pts[i], b = pts[(i + 1) % pts.size()];
            double ex = b.first - a.first, ey = b.second - a.second;
            double den = c * ey - s * ex;
            if (std::fabs(den) < 1e-12) continue;
            double t = (a.first * ey - a.second * ex) / den, q = (a.first * s - a.second * c) / den;
            if (t > 0 && q >= -1e-9 && q <= 1 + 1e-9) best = std::min(best, t);
        }
        if (best > 1e8) best = 0.01;
        return std::make_pair(c * best, s * best);
    };
}

// A pad: a plate of thickness th with a rounded rim (bevel metres) over the outline on a frame; dent(x, y) pushes
// the outer face in. Plates, straps of a set shape, patches, masks, aprons.
inline void pad(Gear& g, const FrameFn& F, const Outline& O, double th, double bevel, const Paint& pt,
                std::function<double(double, double)> dent = nullptr, int nu = 28) {
    Piece pc(g, true, "pad");
    // rows: s (fraction of the outline radius) and h, from the top centre round the rim to the bottom centre
    double rmean = 0; for (int i = 0; i < 8; ++i) { auto p = O(i * kPi / 4); rmean += std::sqrt(p.first * p.first + p.second * p.second); } rmean /= 8;
    double b = std::clamp(bevel / std::max(rmean, 1e-3), 0.02, 0.45);
    std::vector<std::pair<double, double>> rows = {{0, th}, {0.4, th}, {0.75, th}, {1 - b, th}};
    for (int k = 1; k <= 3; ++k) { double a = k * kPi / 4; rows.push_back({1 - b + b * std::sin(a), th * 0.5 + th * 0.5 * std::cos(a)}); }
    rows.push_back({1 - b, 0}); rows.push_back({0, 0});
    int nv = int(rows.size()) - 1;
    grid(g, nu, nv, true, false,
         [&](double u, double v) {
             auto& r = rows[size_t(std::lround(v * nv))];
             auto p = O(u * 2 * kPi);
             double x = p.first * r.first, y = p.second * r.first, h = r.second;
             if (dent && h > th * 0.5) h -= dent(x, y);
             return F(x, y, h);
         },
         [&](double u, double v, V3 p) {
             auto& r = rows[size_t(std::lround(v * nv))];
             double edge = r.second > 0 && r.first < 1 - b + 1e-9 ? smooth(0.6, 1.0, r.first / (1 - b + 1e-9)) * 0.6 : 1.0;
             V3 n = norm(F(0, 0, 1) - F(0, 0, 0));
             (void)u; return pt.at(p, n, edge);
         });
    pc.finish();
}

// A shell round a wrap from tlo(a) to thi(a) (whole way round), thickness th, rolled rims; dome closes it over the
// top of the wrap instead (helmets, hoods). k rounds it toward a circle; dent(t, a) pushes the outer face in.
inline void band(Gear& g, const Wrap& w, std::function<double(double)> tlo, std::function<double(double)> thi, double off, double th,
                 const Paint& pt, double k = 0, int nu = 32, bool dome = false, std::function<double(double, double)> dent = nullptr) {
    Piece pc(g, true, "band");
    struct Row { double f, h, dt; int pole; };   // f: 0 = tlo .. 1 = thi; dt: rim bulge in metres along the axis
    std::vector<Row> rows;
    const int nr = 5;
    for (int i = 0; i <= nr; ++i) rows.push_back({double(i) / nr, th, 0, 0});
    if (dome) { rows.push_back({1, th, 0, 1}); rows.push_back({1, 0, 0, 2}); }
    else for (int q = 1; q <= 3; ++q) { double a = q * kPi / 4; rows.push_back({1, th * 0.5 + th * 0.5 * std::cos(a), std::sin(a) * th * 0.5, 0}); }
    for (int i = 2; i >= 0; --i) rows.push_back({i / 2.0, 0, 0, 0});
    for (int q = 1; q <= 3; ++q) { double a = q * kPi / 4; rows.push_back({0, th * 0.5 - th * 0.5 * std::cos(a), -std::sin(a) * th * 0.5, 0}); }
    int nv = int(rows.size());
    grid(g, nu, nv, true, true,
         [&](double u, double v) {
             const Row& r = rows[size_t(std::lround(v * nv)) % rows.size()];
             double a = u * 2 * kPi;
             if (r.pole) return w.o + w.ax * (w.len + off + r.h + 0.004);
             double t0 = tlo(a), t1 = dome ? 1.0 : thi(a);
             double t = t0 + (t1 - t0) * r.f + r.dt / w.len, h = r.h;
             if (dent && h >= th) h -= dent(t, a);
             return w.at(t, a, off + h, k);
         },
         [&](double u, double v, V3 p) {
             const Row& r = rows[size_t(std::lround(v * nv)) % rows.size()];
             double edge = r.h >= th ? (r.f < 0.12 || (r.f > 0.88 && !dome) ? 0.6 : 0.0) : 1.0;
             return pt.at(p, w.dir(u * 2 * kPi), edge);
         });
    pc.finish();
}

// A tube swept along a smooth path (Catmull-Rom through pts), radius r(s) for s in 0..1 along it; a rounded-rect
// profile (hw x hh) turned so its hh side faces `up(s)` when given (straps on a body), else round. Closed paths make
// rings (rims, belts, chain links).
struct Sweep {
    std::vector<V3> pts; bool closed = false;
    std::function<double(double)> r;            // radius (round) or scale (rect)
    double hw = 0, hh = 0, n = 6;               // rect profile half sizes (0 = round)
    std::function<V3(double)> up;               // profile orientation (rect)
    int sides = 10, samples = 0;
    bool caps = true;
};
inline V3 catmull(const std::vector<V3>& p, bool closed, double s) {
    int n = int(p.size());
    int segs = closed ? n : n - 1;
    double f = std::clamp(s, 0.0, 1.0) * segs;
    int i = std::min(int(f), segs - 1); double t = f - i;
    auto P = [&](int k) { return closed ? p[size_t(((k % n) + n) % n)] : (k < 0 ? p[0] * 2 - p[1] : k >= n ? p[size_t(n - 1)] * 2 - p[size_t(n - 2)] : p[size_t(k)]); };
    V3 p0 = P(i - 1), p1 = P(i), p2 = P(i + 1), p3 = P(i + 2);
    double t2 = t * t, t3 = t2 * t;
    return (p1 * 2 + (p2 - p0) * t + (p0 * 2 - p1 * 5 + p2 * 4 - p3) * t2 + (p1 * 3 - p0 - p2 * 3 + p3) * t3) * 0.5;
}
inline void sweep(Gear& g, const Sweep& sw, const Paint& pt) {
    if (sw.pts.size() < 2) return;
    Piece pc(g, true, "sweep");
    double length = 0;
    for (int i = 0; i < 64; ++i) { V3 d = catmull(sw.pts, sw.closed, (i + 1) / 64.0) - catmull(sw.pts, sw.closed, i / 64.0); length += std::sqrt(dot(d, d)); }
    int ns = sw.samples ? sw.samples : std::clamp(int(length / 0.018), 6, 120);
    // frames: parallel transport (or the up function)
    std::vector<V3> P(size_t(ns + 1)), T(size_t(ns + 1)), N(size_t(ns + 1));
    for (int i = 0; i <= ns; ++i) {
        double s = double(i) / ns;
        P[size_t(i)] = catmull(sw.pts, sw.closed, s);
        double e = 0.5 / ns;
        T[size_t(i)] = norm(catmull(sw.pts, sw.closed, std::min(1.0, s + e)) - catmull(sw.pts, sw.closed, std::max(0.0, s - e)));
    }
    if (sw.closed) T[size_t(ns)] = T[0];
    V3 ref = std::fabs(T[0].y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
    N[0] = norm(cross(cross(T[0], ref), T[0]));
    for (int i = 1; i <= ns; ++i) { V3 n0 = N[size_t(i - 1)]; V3 t = T[size_t(i)]; N[size_t(i)] = norm(n0 - t * dot(n0, t)); }
    if (sw.up) for (int i = 0; i <= ns; ++i) { V3 u = sw.up(double(i) / ns), t = T[size_t(i)]; N[size_t(i)] = norm(u - t * dot(u, t)); }
    auto ring = [&](int i, double ang) {
        V3 t = T[size_t(i)], n = N[size_t(i)], b = cross(t, n);
        double s = double(i) / ns, rs = sw.r ? sw.r(s) : 1.0;
        double c = std::cos(ang), sn = std::sin(ang);
        if (sw.hw > 0) {
            double rr = std::pow(std::pow(std::fabs(c) / sw.hw, sw.n) + std::pow(std::fabs(sn) / sw.hh, sw.n), -1.0 / sw.n);
            return P[size_t(i)] + (b * (c * rr) + n * (sn * rr)) * rs;
        }
        return P[size_t(i)] + (b * c + n * sn) * rs;
    };
    int rows = sw.closed ? ns : ns + 1;
    uint32_t base = uint32_t(g.mb.verts.size());
    for (int i = 0; i < rows; ++i)
        for (int k = 0; k < sw.sides; ++k) {
            V3 p = ring(i, 2 * kPi * k / sw.sides);
            g.v(p, pt.at(p, norm(p - P[size_t(i)]), 0.15));
        }
    auto id = [&](int i, int k) { return base + uint32_t((i % rows) * sw.sides + (k % sw.sides)); };
    for (int i = 0; i < (sw.closed ? ns : ns); ++i)
        for (int k = 0; k < sw.sides; ++k) { g.mb.tri(id(i, k), id(i, k + 1), id(i + 1, k + 1)); g.mb.tri(id(i, k), id(i + 1, k + 1), id(i + 1, k)); }
    if (!sw.closed && sw.caps)
        for (int e = 0; e < 2; ++e) {
            int i = e ? ns : 0;
            uint32_t c = g.v(P[size_t(i)], pt.at(P[size_t(i)], T[size_t(i)], 0.5));
            for (int k = 0; k < sw.sides; ++k) g.mb.tri(c, id(i, k + 1), id(i, k));
        }
    pc.finish();
}
inline void tube(Gear& g, std::vector<V3> pts, double r, const Paint& pt, int sides = 8) {
    Sweep s; s.pts = std::move(pts); s.r = [r](double) { return r; }; s.sides = sides; sweep(g, s, pt);
}
// A ribbed hose: rib pitch and depth (fraction of r).
inline void hose(Gear& g, std::vector<V3> pts, double r, double pitch, double depth, const Paint& pt, int sides = 8) {
    Sweep s; s.pts = std::move(pts); s.sides = std::min(sides, 8);
    double length = 0; for (size_t i = 1; i < s.pts.size(); ++i) { V3 d = s.pts[i] - s.pts[i - 1]; length += std::sqrt(dot(d, d)); }
    double cycles = length / pitch;
    s.samples = std::clamp(int(cycles * 3), 8, 150);
    s.r = [=](double t) { double c = std::cos(t * cycles * 2 * kPi); return r * (1 + depth * c * c); };
    sweep(g, s, pt);
}
// A cylinder with rounded ends (tanks, rams, filters): radius r, end rounding re.
inline void cylinder(Gear& g, V3 a, V3 b, double r, double re, const Paint& pt, int sides = 18) {
    Piece pc(g, true, "cylinder");
    V3 ax = norm(b - a); double len = std::sqrt(dot(b - a, b - a)); re = std::min(re, std::min(r, len * 0.5));
    V3 e1 = norm(cross(ax, std::fabs(ax.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0})), e2 = cross(ax, e1);
    std::vector<std::pair<double, double>> rows;   // (distance along, radius)
    rows.push_back({0, 0});
    for (int k = 0; k <= 3; ++k) { double q = k * kPi / 6; rows.push_back({re - re * std::cos(q), r - re + re * std::sin(q)}); }
    for (int k = 3; k >= 0; --k) { double q = k * kPi / 6; rows.push_back({len - re + re * std::cos(q), r - re + re * std::sin(q)}); }
    rows.push_back({len, 0});
    int nv = int(rows.size()) - 1;
    grid(g, sides, nv, true, false,
         [&](double u, double v) { auto& w = rows[size_t(std::lround(v * nv))]; double q = u * 2 * kPi; return a + ax * w.first + (e1 * std::cos(q) + e2 * std::sin(q)) * w.second; },
         [&](double u, double v, V3 p) { auto& w = rows[size_t(std::lround(v * nv))]; double q = u * 2 * kPi; double edge = (w.second < r - re * 0.3) ? 0.8 : 0.1; return pt.at(p, e1 * std::cos(q) + e2 * std::sin(q), edge); });
    pc.finish();
}
// A ring (rim, clamp, chain link) of radius R round axis n at c, tube radius rt; stretch makes it oval (chain links).
inline void ring(Gear& g, V3 c, V3 n, double R, double rt, const Paint& pt, double stretch = 1, V3 along = {0, 0, 0}, int segs = 14) {
    n = norm(n);
    V3 e1 = norm(dot(along, along) > 0 ? along - n * dot(along, n) : cross(n, std::fabs(n.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0}));
    V3 e2 = cross(n, e1);
    Sweep s; s.closed = true; s.sides = rt > 0.004 ? 7 : 5; s.samples = std::min(segs, rt > 0.004 ? segs : 12);
    for (int i = 0; i < 12; ++i) { double a = i * kPi / 6; s.pts.push_back(c + e1 * (std::cos(a) * R * stretch) + e2 * (std::sin(a) * R)); }
    s.r = [rt](double) { return rt; };
    sweep(g, s, pt);
}
// A rounded box (superellipsoid; e near 0.2 is boxy with soft edges, 1 an ellipsoid).
inline void rbox(Gear& g, V3 c, V3 ex, V3 ey, V3 h, double e, const Paint& pt, int nu = 12, int nv = 8) {
    Piece pc(g, true, "rbox");
    ex = norm(ex); ey = norm(ey - ex * dot(ey, ex)); V3 ez = cross(ex, ey);
    auto sp = [](double x, double p) { return (x < 0 ? -1 : 1) * std::pow(std::fabs(x), p); };
    grid(g, nu, nv, true, false,
         [&](double u, double v) {
             double th = (v - 0.5) * kPi, ph = u * 2 * kPi;
             double x = sp(std::cos(th), e) * sp(std::cos(ph), e), y = sp(std::sin(th), e), z = sp(std::cos(th), e) * sp(std::sin(ph), e);
             return c + ex * (x * h.x) + ey * (y * h.y) + ez * (z * h.z);
         },
         [&](double u, double v, V3 p) {
             double th = (v - 0.5) * kPi, ph = u * 2 * kPi;
             double edge = std::pow(std::fabs(std::cos(ph) * std::sin(ph)) * 2, 2) * 0.7 + std::pow(std::fabs(std::sin(th) * std::cos(th)) * 2, 2) * 0.7;
             return pt.at(p, norm(p - c), std::min(1.0, edge));
         });
    pc.finish();
}
inline void ellipsoid(Gear& g, V3 c, V3 ex, V3 ey, V3 r, const Paint& pt, double wobble = 0, uint32_t seed = 1, int nu = 14, int nv = 9) {
    Piece pc(g, true, "ellipsoid");
    ex = norm(ex); ey = norm(ey - ex * dot(ey, ex)); V3 ez = cross(ex, ey);
    grid(g, nu, nv, true, false,
         [&](double u, double v) {
             double th = (v - 0.5) * kPi, ph = u * 2 * kPi;
             V3 d{std::cos(th) * std::cos(ph), std::sin(th), std::cos(th) * std::sin(ph)};
             double f = 1 + wobble * (vnoise(d * 2.5 + V3{double(seed), 0, 0}, seed) - 0.5) * 2;
             return c + ex * (d.x * r.x * f) + ey * (d.y * r.y * f) + ez * (d.z * r.z * f);
         },
         [&](double, double, V3 p) { return pt.at(p, norm(p - c), 0); });
    pc.finish();
}
// A dome rivet / bolt head sitting on a surface (point p, normal n).
inline void rivet(Gear& g, V3 p, V3 n, double r, const Paint& pt, bool hex = false) {
    n = norm(n);
    V3 t = norm(cross(n, std::fabs(n.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0}));
    if (hex) {
        Sweep s; s.pts = {p - n * (r * 0.2), p + n * (r * 0.55)}; s.sides = 6; s.samples = 1; s.r = [r](double) { return r; };
        sweep(g, s, pt);
        if (r >= 0.0065) rbox(g, p - n * (r * 0.05), t, n, {r * 1.35, r * 0.12, r * 1.35}, 1.0, pt, 8, 3);   // the washer
        return;
    }
    rbox(g, p - n * (r * 0.25), t, n, {r, r * 0.75, r}, 0.9, pt, 7, 4);
}
// Stitches along a path on a surface: short raised dashes (flat quads facing n).
inline void stitches(Gear& g, const std::vector<V3>& path, std::function<V3(V3)> nrm, double spacing, double len, C thread) {
    double acc = 0;
    for (size_t i = 1; i < path.size(); ++i) {
        V3 a = path[i - 1], b = path[i], d = b - a;
        double L = std::sqrt(dot(d, d));
        if (L < 1e-9) continue;
        V3 dir = d * (1 / L);
        for (double s = std::fmod(spacing - acc, spacing); s < L; s += spacing) {
            V3 c = a + dir * s, n = nrm(c), w = norm(cross(n, dir)) * 0.0011;
            V3 h = dir * (len * 0.5), up = n * 0.0006;
            Piece pc(g, false, "stitch");
            uint32_t q0 = g.v(c - h - w + up, thread), q1 = g.v(c + h - w + up, thread), q2 = g.v(c + h + w + up, thread), q3 = g.v(c - h + w + up, thread);
            g.mb.tri(q0, q1, q2); g.mb.tri(q0, q2, q3);
            pc.finish(n);
        }
        acc = std::fmod(acc + L, spacing);
    }
}
// A strap lying on a wrap along a path of (t, a) points: rounded-rect section w x th at offset off, with stitching.
inline V3 wrap_normal(const Wrap& w, V3 q, double off, double k = 0) {
    double tt = w.t_of(q); V3 rr = q - w.o - w.ax * (tt * w.len);
    return w.normal(tt, std::atan2(dot(rr, w.side), dot(rr, w.zero)), off, k);
}
struct WrapPath { const Wrap* w; std::vector<std::pair<double, double>> ta; double off; double k = 0; };
inline std::vector<V3> path_pts(const WrapPath& p, double extra) {
    std::vector<V3> v; for (auto& q : p.ta) v.push_back(p.w->at(q.first, q.second, p.off + extra, p.k)); return v;
}
inline void strap(Gear& g, const WrapPath& p, double width, double th, const Paint& pt, bool closed = false, C thread = rgb(0, 0, 0), bool stitch = true) {
    Sweep s; s.pts = path_pts(p, th * 0.5); s.closed = closed; s.hw = width * 0.5; s.hh = th * 0.5; s.n = 5; s.sides = 8;
    { double L = 0; for (size_t i = 1; i < s.pts.size(); ++i) { V3 d = s.pts[i] - s.pts[i - 1]; L += std::sqrt(dot(d, d)); } if (closed && s.pts.size() > 1) { V3 d = s.pts.front() - s.pts.back(); L += std::sqrt(dot(d, d)); } s.samples = std::clamp(int(L / 0.026), 6, 80); }
    const Wrap* w = p.w; double off = p.off, k = p.k;
    s.up = [w, off, k, &s](double t) { return wrap_normal(*w, catmull(s.pts, s.closed, t), off, k); };
    sweep(g, s, pt);
    if (!stitch) return;
    C th_c = thread.c[0] + thread.c[1] + thread.c[2] ? thread : scale(pt.base, 1.35);
    for (int side = -1; side <= 1; side += 2) {
        std::vector<V3> e;
        int n = std::max(8, int(s.pts.size() * 6));
        for (int i = 0; i <= n; ++i) {
            double t = double(i) / n; if (!closed && (t < 0.02 || t > 0.98)) continue;
            V3 q = catmull(s.pts, closed, t), tn = norm(catmull(s.pts, closed, std::min(1.0, t + 0.01)) - catmull(s.pts, closed, std::max(0.0, t - 0.01)));
            V3 up = s.up(t), b = norm(cross(tn, up));
            e.push_back(q + b * (side * width * 0.36) + up * (th * 0.5));
        }
        stitches(g, e, [w, off, k](V3 q) { return wrap_normal(*w, q, off, k); }, 0.011, 0.006, th_c);
    }
}
// A buckle on a strap: frame, centre bar and tongue; c on the strap's top face, along = strap direction, n = up.
inline void buckle(Gear& g, V3 c, V3 along, V3 n, double width, const Paint& pt) {
    n = norm(n); along = norm(along - n * dot(along, n)); V3 b = cross(n, along);
    double hx = 0.012, hy = width * 0.5 + 0.005, rt = 0.0028;
    Sweep s; s.closed = true; s.sides = 5; s.samples = 24;
    const double cs[][2] = {{1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
    for (auto& q : cs) {   // rounded rectangle through its corners and edge midpoints
        V3 corner = c + n * rt + along * (q[0] * hx) + b * (q[1] * hy);
        s.pts.push_back(corner * 0.85 + (c + n * rt + along * (q[0] * hx)) * 0.15);
        s.pts.push_back(corner * 0.85 + (c + n * rt + b * (q[1] * hy)) * 0.15);
    }
    s.r = [rt](double) { return rt; };
    sweep(g, s, pt);
    tube(g, {c + n * rt + b * hy, c + n * rt - b * hy}, rt * 0.85, pt, 5);                     // the bar
    tube(g, {c + n * (rt * 1.6), c + n * (rt * 1.6) + along * (hx * 1.05)}, rt * 0.7, pt, 5);   // the tongue
}

// ---------------------------------------------------------------- shared colours
namespace pal {
inline const C steel = rgb(132, 136, 140), steel_d = rgb(84, 88, 92), gunmetal = rgb(58, 62, 66), rust = rgb(118, 62, 34), rust_d = rgb(76, 40, 24);
inline const C brass = rgb(176, 140, 70), leather = rgb(82, 56, 36), leather_d = rgb(52, 36, 24), canvas = rgb(186, 178, 152), rubber = rgb(30, 30, 32);
inline const C olive = rgb(78, 84, 56), khaki = rgb(126, 114, 82), black = rgb(26, 26, 28), hazard = rgb(212, 168, 34), lead = rgb(96, 100, 104);
inline const C glass = rgb(120, 150, 150), skin_raw = rgb(132, 78, 70), flesh = rgb(150, 92, 84), blood = rgb(84, 14, 12);
}
}  // namespace anyapocalypse::looks::bosses
