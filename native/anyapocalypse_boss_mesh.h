#pragma once
// AnyApocalypse bunker boss looks, phase 1 (Nate approves before anything ships): two options (A = 0, B = 1) per
// boss in L::kBosses, built from simple shapes like the item looks.
//
// What the game can show (static reading, no game here): a zombie is drawn as ONE skinned stock mesh picked from its
// definition's anim list (client_scene.actor_zombie.render -> render_util.push_zombie_anim_instance: no tint, no
// clothing, no wearables). So a boss in game = a stock zombie body (its mesh variant, scaled by a render-transform
// hook) + our own static meshes drawn on its bones (head, spine_b, the limb bones the definition resolves) through
// render_util.push_mesh_nodes_vehicle_component (coloured) and the _additive variant (glowing) + the definition's
// eye shine. Only the GEAR and GLOW meshes here would ship. The BODY is a stand-in for the stock zombie meshes,
// which are not in the cloud: proportions of an adult zombie (about 1.75 m, hunched), torn shirt and trousers like
// the stock walker, a swollen bare body for the acid (venom) kind. Units are metres, y up, the boss faces +z.
// tools/anyapocalypse_boss_preview.cpp writes every look to mesh files for the preview sheets.
#include "anyapocalypse_item_mesh.h"
#include "anyapocalypse_logic.h"

namespace anyapocalypse::looks::bosses {
using anylaser::MeshBuilder;
namespace L = anyapocalypse::logic;

// An ellipsoid with its own axes (u, v, w unit, radii r), optionally only the part with polar angle <= th1 from +v
// (a dome, closed by a flat cap), with a little wobble for flesh.
inline void oblob(Kit& k, V3 c, V3 u, V3 v, V3 w, V3 r, C col, double wobble = 0, uint32_t seed = 1, int seg = 14, double th1 = MeshBuilder::kPi) {
    auto at = [&](int i, int j, V3& p, V3& n) {
        double th = th1 * i / seg, ph = 2 * MeshBuilder::kPi * j / seg;
        double dx = std::sin(th) * std::cos(ph), dy = std::cos(th), dz = std::sin(th) * std::sin(ph);
        uint32_t h = (uint32_t(i) * 73856093u) ^ (uint32_t(j % seg) * 19349663u) ^ (seed * 83492791u);
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        double f = (i == 0 || (i == seg && th1 >= MeshBuilder::kPi - 1e-6)) ? 1.0 : 1.0 + wobble * ((h % 1000) / 1000.0 - 0.5);
        p = c + u * (dx * r.x * f) + v * (dy * r.y * f) + w * (dz * r.z * f);
        n = norm(u * (dx / r.x) + v * (dy / r.y) + w * (dz / r.z));
    };
    for (int i = 0; i < seg; ++i)
        for (int j = 0; j < seg; ++j) {
            V3 p[4], n[4];
            at(i, j, p[0], n[0]); at(i + 1, j, p[1], n[1]); at(i + 1, j + 1, p[2], n[2]); at(i, j + 1, p[3], n[3]);
            uint32_t q[4];
            for (int t = 0; t < 4; ++t) q[t] = k.v(p[t], n[t], col);
            k.b.tri(q[0], q[2], q[1]); k.b.tri(q[0], q[3], q[2]);
        }
    if (th1 < MeshBuilder::kPi - 1e-6) {   // the cap
        V3 cc = c + v * (std::cos(th1) * r.y), nn = v * -1;
        uint32_t c0 = k.v(cc, nn, col);
        for (int j = 0; j < seg; ++j) {
            V3 p0, p1, n0;
            at(seg, j, p0, n0); at(seg, j + 1, p1, n0);
            k.b.tri(c0, k.v(p1, nn, col), k.v(p0, nn, col));
        }
    }
}
// A plate (thin oriented ellipsoid) lying on a surface: centre, normal n, along a, half sizes (a, other, thickness).
inline void plate(Kit& k, V3 c, V3 n, V3 a, double ha, double hb, double t, C col, int seg = 10) {
    n = norm(n); a = norm(a - n * dot(a, n)); V3 b = cross(n, a);
    oblob(k, c, a, n, b, {ha, t, hb}, col, 0, 1, seg);
}
// A curved armour plate: a slab of a cylinder around `axis` through `c` (radius r, from angle a0 to a1 around the
// axis measured from `zero`), height h along the axis, thickness t. Closed.
inline void curved(Kit& k, V3 c, V3 axis, V3 zero, double r, double a0, double a1, double h, double t, C col, int seg = 10) {
    axis = norm(axis); zero = norm(zero - axis * dot(zero, axis)); V3 side = cross(axis, zero);
    auto P = [&](double a, double rr, double y) { return c + (zero * std::cos(a) + side * std::sin(a)) * rr + axis * y; };
    for (int i = 0; i < seg; ++i) {
        double x0 = a0 + (a1 - a0) * i / seg, x1 = a0 + (a1 - a0) * (i + 1) / seg;
        V3 n0 = zero * std::cos(x0) + side * std::sin(x0), n1 = zero * std::cos(x1) + side * std::sin(x1);
        V3 nm = norm(n0 + n1);
        k.quad(P(x0, r + t, -h), P(x1, r + t, -h), P(x1, r + t, h), P(x0, r + t, h), nm, col);   // outside
        k.quad(P(x0, r, h), P(x1, r, h), P(x1, r, -h), P(x0, r, -h), nm * -1, shade(col, 0.7));  // inside
        k.quad(P(x0, r, h), P(x0, r + t, h), P(x1, r + t, h), P(x1, r, h), axis, col);          // top edge
        k.quad(P(x0, r, -h), P(x1, r, -h), P(x1, r + t, -h), P(x0, r + t, -h), axis * -1, col); // bottom edge
    }
    V3 e0 = norm(cross(axis, zero * std::cos(a0) + side * std::sin(a0))), e1 = norm(cross(zero * std::cos(a1) + side * std::sin(a1), axis));
    k.quad(P(a0, r, -h), P(a0, r + t, -h), P(a0, r + t, h), P(a0, r, h), e0 * -1, col);
    k.quad(P(a1, r, h), P(a1, r + t, h), P(a1, r + t, -h), P(a1, r, -h), e1 * -1, col);
}

// ---------------------------------------------------------------- the stand-in body
struct BodyStyle {
    double bulk = 1.0;      // 1 walker, 1.5 tank
    double gaunt = 0.0;     // 0..1: thinner limbs, ribs
    bool venom = false;     // the acid kind's swollen bare body
    C skin = rgb(128, 136, 112), shirt = rgb(92, 84, 74), pants = rgb(52, 58, 70), shoe = rgb(36, 32, 30);
    int reach = 0;          // arm pose: 0 one arm reaching, 1 both arms low (heavy), 2 both reaching
};
// Joint positions of the pose (the bones a static mesh would follow in game: head, neck, spine_b, the arms, legs).
struct Skel {
    V3 pelvis, belly, chest, neck, head, sh[2], el[2], wr[2], hip[2], kn[2], an[2];
    V3 up, fwd, right;      // the chest's frame
};
inline Skel pose(const BodyStyle& s) {
    Skel k;
    double bw = s.bulk;
    double lean = 0.32 + 0.08 * (bw - 1);
    k.up = norm(V3{0, std::cos(lean), std::sin(lean)});
    k.fwd = norm(V3{0, -std::sin(lean), std::cos(lean)});
    k.right = {1, 0, 0};
    k.pelvis = {0, 0.96 - 0.05 * (bw - 1), 0};
    k.belly = k.pelvis + k.up * 0.2;
    k.chest = k.pelvis + k.up * 0.42;
    k.neck = k.chest + k.up * 0.19 + V3{0, 0, 0.03};
    k.head = k.neck + V3{0.02, 0.11, 0.09};
    for (int i = 0; i < 2; ++i) {
        double sx = i == 0 ? 1 : -1;
        k.sh[i] = k.chest + V3{sx * 0.19 * (0.8 + 0.2 * bw) * (1 + 0.25 * (bw - 1)), 0.1, -0.01};
        k.hip[i] = k.pelvis + V3{sx * 0.1 * (0.85 + 0.15 * bw), -0.04, 0};
    }
    // Arms: [0] left (+x), [1] right.
    bool reach_l = s.reach == 2, reach_r = s.reach != 1;
    k.el[1] = k.sh[1] + (reach_r ? V3{-0.04, -0.08, 0.26} : V3{-0.07, -0.27, 0.06});
    k.wr[1] = k.el[1] + (reach_r ? V3{0.02, 0.0, 0.27} : V3{-0.01, -0.24, 0.12});
    k.el[0] = k.sh[0] + (reach_l ? V3{0.04, -0.06, 0.26} : V3{0.06, -0.27, 0.04});
    k.wr[0] = k.el[0] + (reach_l ? V3{-0.02, 0.03, 0.26} : V3{0.01, -0.24, 0.13});
    // Legs: left forward, right back on its toes; knees bent.
    k.kn[0] = k.hip[0] + V3{0.02, -0.44, 0.13};
    k.an[0] = k.kn[0] + V3{0.0, -0.43, -0.05};
    k.kn[1] = k.hip[1] + V3{-0.02, -0.44, -0.04};
    k.an[1] = k.kn[1] + V3{0.0, -0.41, -0.16};
    return k;
}
inline V3 lerp(V3 a, V3 b, double t) { return a + (b - a) * t; }

inline void limb(Kit& k, V3 a, V3 b, double ra, double rb, C col, int seg = 12) {
    k.tube(a, b, ra, rb, col, seg);
    k.blob(b, {rb * 1.05, rb * 1.05, rb * 1.05}, col, 0.05, 7, 8);
}
inline void hand(Kit& k, V3 wr, V3 dir, V3 side, C skin, double s) {
    dir = norm(dir); side = norm(side);
    V3 down = norm(cross(dir, side));
    V3 palm = wr + dir * (0.05 * s);
    oblob(k, palm, dir, down, side, {0.05 * s, 0.022 * s, 0.042 * s}, skin, 0.1, 3, 8);
    for (int f = 0; f < 4; ++f) {   // hooked fingers, clawing
        V3 base = palm + dir * (0.04 * s) + side * ((f - 1.5) * 0.019 * s);
        V3 mid = base + dir * (0.035 * s) + down * (0.012 * s);
        V3 tip = mid + dir * (0.02 * s) + down * (0.03 * s);
        k.tube(base, mid, 0.0095 * s, 0.008 * s, skin, 6, true);
        k.tube(mid, tip, 0.008 * s, 0.005 * s, shade(skin, 0.8), 6, true);
    }
    V3 tb = palm + side * (-0.04 * s) + dir * (-0.01 * s);
    k.tube(tb, tb + dir * (0.04 * s) + side * (-0.015 * s) + down * (0.02 * s), 0.01 * s, 0.007 * s, skin, 6, true);
}
inline void head(Kit& k, const Skel& sk, const BodyStyle& s, C eye_socket) {
    V3 hc = sk.head;
    V3 f = norm(V3{0.05, -0.25, 1}), u = norm(V3{0.08, 1, 0.22}), r = norm(cross(u, f));
    oblob(k, hc, r, u, f, {0.088, 0.112, 0.102}, s.skin, 0.06, 11, 16);                    // skull
    oblob(k, hc + u * 0.055 + f * -0.01, r, u, f, {0.083, 0.06, 0.095}, shade(s.skin, 0.62), 0.25, 12, 10, 1.4);   // matted hair
    V3 jaw = hc + u * -0.085 + f * 0.035 + r * 0.008;
    oblob(k, jaw, r, norm(u + f * 0.6), f, {0.06, 0.03, 0.055}, shade(s.skin, 0.92), 0.08, 13, 10);   // slack jaw
    oblob(k, hc + u * -0.06 + f * 0.07, r, u, f, {0.035, 0.022, 0.02}, rgb(40, 14, 14), 0, 1, 8);     // open mouth
    for (int i = 0; i < 2; ++i) {
        double sx = i == 0 ? 1 : -1;
        oblob(k, hc + r * (sx * 0.034) + u * 0.012 + f * 0.082, r, u, f, {0.022, 0.016, 0.012}, eye_socket, 0, 1, 8);   // sockets
        oblob(k, hc + r * (sx * 0.088) + u * -0.005, r, u, f, {0.012, 0.024, 0.018}, shade(s.skin, 0.85), 0.1, 2, 6);   // ears
    }
    oblob(k, hc + u * -0.01 + f * 0.098, r, u, f, {0.012, 0.022, 0.014}, shade(s.skin, 0.9), 0, 1, 6);   // nose
    limb(k, sk.chest + sk.up * 0.14, sk.neck + V3{0, 0.03, 0.02}, 0.055 * s.bulk, 0.045, s.skin);       // neck
}
inline void body(Kit& k, const BodyStyle& s) {
    Skel sk = pose(s);
    double bw = s.bulk, g = 1 - 0.3 * s.gaunt;
    C torso = s.venom ? s.skin : s.shirt;
    C blood = rgb(70, 18, 16), wound = rgb(120, 40, 36);
    // Torso: chest, belly and pelvis as flesh/cloth masses along the hunched spine.
    oblob(k, sk.chest, sk.right, sk.up, sk.fwd, {0.19 * bw * g + 0.02, 0.17, 0.12 * bw * g + 0.01}, torso, 0.05, 21, 16);
    oblob(k, sk.belly, sk.right, sk.up, sk.fwd, {0.16 * bw * g + 0.02, 0.15, (s.venom ? 0.15 : 0.11) * bw * g}, torso, s.venom ? 0.12 : 0.05, 22, 14);
    oblob(k, sk.pelvis, sk.right, {0, 1, 0}, {0, 0, 1}, {0.165 * (0.9 + 0.1 * bw), 0.11, 0.11 * (0.9 + 0.1 * bw)}, s.pants, 0.03, 23, 14);
    for (int i = 0; i < 2; ++i) k.blob(sk.sh[i], {0.075 * bw, 0.07 * bw, 0.075 * bw}, torso, 0.05, 30 + i, 10);
    if (!s.venom) {
        // torn shirt: a few ragged strips hanging off the hem, a rip showing the belly, blood down the front
        const double at[4] = {-0.9, -0.25, 0.4, 1.2}, len[4] = {0.07, 0.11, 0.05, 0.09};
        for (int i = 0; i < 4; ++i) {
            double a = at[i];
            V3 out = sk.fwd * std::cos(a) + sk.right * std::sin(a);
            V3 c = sk.belly + sk.up * (-0.12 - len[i] * 0.6) + out * (0.15 * bw * g + 0.012);
            plate(k, c, out, V3{0.15 * std::sin(a * 3), -1, 0}, len[i], 0.022 + 0.008 * (i % 2), 0.006, shade(s.shirt, 0.72), 6);
        }
        oblob(k, sk.belly + sk.fwd * (0.1 * bw * g) + sk.right * 0.04 + sk.up * 0.02, sk.right, sk.up, sk.fwd, {0.07, 0.05, 0.03}, s.skin, 0.2, 5, 8);
        oblob(k, sk.belly + sk.fwd * (0.105 * bw * g) + sk.right * 0.05 + sk.up * 0.02, sk.right, sk.up, sk.fwd, {0.03, 0.02, 0.02}, wound, 0.3, 6, 6);
        oblob(k, sk.chest + sk.fwd * (0.125 * bw * g) + sk.right * -0.06 + sk.up * -0.02, sk.right, sk.up, sk.fwd, {0.05, 0.11, 0.012}, blood, 0.3, 7, 8);
    } else {
        // venom: swollen sores and pustules
        for (int i = 0; i < 9; ++i) {
            double a = -1.3 + i * 0.33, y = -0.1 + 0.05 * (i % 4);
            V3 c = sk.belly + sk.up * y + sk.right * (std::sin(a) * 0.17 * bw) + sk.fwd * (std::cos(a) * 0.14 * bw);
            k.blob(c, {0.028 + 0.01 * (i % 3), 0.026, 0.028}, i % 3 ? rgb(150, 150, 70) : wound, 0.3, 50 + i, 8);
        }
    }
    if (s.gaunt > 0.3 && !s.venom)   // ribs through the rip
        for (int i = 0; i < 3; ++i) {
            V3 c = sk.chest + sk.fwd * (0.13 * bw) + sk.up * (-0.04 - 0.04 * i) + sk.right * 0.09;
            k.tube(c + sk.right * -0.04, c + sk.right * 0.04 + sk.fwd * -0.02, 0.008, 0.007, rgb(196, 186, 160), 6);
        }
    // Arms: sleeves on the upper arm (torn at the elbow), bare forearm.
    for (int i = 0; i < 2; ++i) {
        double ra = 0.062 * bw * g, rf = 0.047 * bw * g;
        limb(k, sk.sh[i], sk.el[i], ra + (s.venom ? 0 : 0.008), ra * 0.85 + (s.venom ? 0 : 0.008), s.venom ? s.skin : s.shirt);
        limb(k, sk.el[i], sk.wr[i], rf, rf * 0.75, s.skin);
        V3 dir = sk.wr[i] - sk.el[i];
        hand(k, sk.wr[i], dir, cross(dir, V3{0, 1, 0}) * (i == 0 ? -1 : 1), s.skin, 0.95 + 0.2 * (bw - 1));
    }
    // Legs: trousers, one leg torn to the shin, shoes.
    for (int i = 0; i < 2; ++i) {
        double rt = 0.075 * (0.7 + 0.3 * bw) * g + 0.01, rs = 0.05 * (0.7 + 0.3 * bw) * g + 0.008;
        limb(k, sk.hip[i], sk.kn[i], rt, rt * 0.78, s.pants);
        if (i == 1) {
            limb(k, sk.kn[i], lerp(sk.kn[i], sk.an[i], 0.45), rs + 0.006, rs, s.pants);
            limb(k, lerp(sk.kn[i], sk.an[i], 0.45), sk.an[i], rs - 0.008, rs * 0.7, s.skin);
        } else limb(k, sk.kn[i], sk.an[i], rs, rs * 0.85, s.pants);
        V3 toe = sk.an[i] + V3{0.0, -0.06, 0.12};
        if (i == 1) toe = sk.an[i] + V3{0.0, -0.09, 0.09};   // on its toes
        k.tube(sk.an[i] + V3{0, -0.03, -0.03}, toe, 0.045, 0.04, s.shoe, 10);
    }
    // mottled skin: bruises and rot on the forearms, a gash on the scalp
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 3; ++j) {
            V3 c = lerp(sk.el[i], sk.wr[i], 0.25 + 0.25 * j) + V3{0, 0.036 * bw * g, 0.004 * j};
            k.blob(c, {0.022, 0.012, 0.026}, j == 1 ? rgb(70, 26, 24) : shade(s.skin, 0.62), 0.3, 200 + i * 7 + j, 6);
        }
    head(k, sk, s, rgb(26, 12, 10));
    k.blob(sk.head + V3{-0.04, 0.09, 0.03}, {0.03, 0.012, 0.045}, rgb(96, 30, 26), 0.3, 222, 8);
}

// ---------------------------------------------------------------- our gear
// What would ship: rigid meshes on the head, spine_b (chest), the arm and leg bones. `glow` meshes are drawn
// additive (bright, unlit) in game; here the preview renders them as emissive.
struct Look { MeshBuilder body, gear, glow; double scale = 1.0; C eye{}; double eye_scale = 0; };

inline void strap(Kit& k, V3 a, V3 b, V3 n, double w, C col) { V3 d = b - a; plate(k, (a + b) * 0.5, n, d, std::sqrt(dot(d, d)) * 0.5, w, 0.008, col, 6); }
inline void chain(Kit& k, V3 a, V3 b, int links, C col) {
    for (int i = 0; i < links; ++i) { V3 c = lerp(a, b, (i + 0.5) / links); k.blob(c, {0.012, 0.018, 0.012}, col, 0, 1, 6); }
}
inline void helmet(Kit& k, const Skel& sk, C col, double rim, double r = 1.0) {
    V3 hc = sk.head + V3{0, 0.03, -0.005};
    V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), rr = norm(cross(u, f));
    oblob(k, hc, rr, u, f, V3{0.118, 0.12, 0.13} * r, col, 0, 1, 16, 1.55);
    if (rim > 0) curved(k, hc + u * -0.01, u, f, 0.125 * r, -3.14, 3.14, 0.008, rim, shade(col, 0.85), 24);
}
inline void gas_mask(Kit& k, const Skel& sk, C body, C lens, MeshBuilder* glow_b, C glowc) {
    V3 hc = sk.head;
    V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
    oblob(k, hc + f * 0.05 + u * -0.03, r, u, f, {0.08, 0.075, 0.07}, body, 0, 1, 12);
    k.tube(hc + f * 0.1 + u * -0.07, hc + f * 0.17 + u * -0.1, 0.035, 0.032, shade(body, 0.8), 12);   // filter
    k.tube(hc + f * 0.17 + u * -0.1, hc + f * 0.18 + u * -0.105, 0.036, 0.036, rgb(70, 72, 70), 12);
    for (int i = 0; i < 2; ++i) {
        double sx = i ? -1 : 1;
        V3 c = hc + r * (sx * 0.035) + u * 0.015 + f * 0.105;
        k.tube(c - f * 0.01, c + f * 0.006, 0.024, 0.024, rgb(60, 60, 58), 12);
        if (glow_b) { Kit g{*glow_b}; g.tube(c + f * 0.006, c + f * 0.009, 0.019, 0.019, glowc, 12); }
        else k.tube(c + f * 0.006, c + f * 0.008, 0.019, 0.019, lens, 12);
    }
    curved(k, hc + u * 0.005, norm(u - f * 0.3), f * -1, 0.1, -1.6, 1.6, 0.012, 0.006, rgb(30, 30, 30), 12);   // strap
}
inline void glow_vial(Kit& g, Kit& k, V3 a, V3 b, double r, C glass_c, C fluid, C cap) {
    k.tube(a, a + (b - a) * 0.08, r * 1.1, r * 1.1, cap, 10);
    k.tube(b - (b - a) * 0.08, b, r * 1.1, r * 1.1, cap, 10);
    g.tube(a + (b - a) * 0.1, b - (b - a) * 0.1, r * 0.85, r * 0.85, fluid, 10);
    (void)glass_c;
}

// Plate-carrier vest with pouches (soldiers).
inline void vest(Kit& k, const Skel& sk, double bw, C col, C pouch, bool collar) {
    V3 c = sk.chest + sk.up * -0.05;
    curved(k, c, sk.up, sk.fwd, 0.15 * bw + 0.03, -1.25, 1.25, 0.15, 0.03, col, 14);       // front plate
    curved(k, c, sk.up, sk.fwd * -1, 0.14 * bw + 0.03, -1.1, 1.1, 0.14, 0.025, shade(col, 0.9), 14);   // back
    for (int i = 0; i < 3; ++i) {
        V3 p = c + sk.fwd * (0.15 * bw + 0.07) + sk.up * -0.09 + sk.right * ((i - 1) * 0.075);
        k.obox(p, sk.right, sk.fwd, {0.032, 0.012, 0.05}, pouch);   // magazine pouches
        k.obox(p + sk.up * 0.05, sk.right, sk.fwd, {0.034, 0.016, 0.008}, shade(pouch, 0.8));
    }
    for (int i = 0; i < 2; ++i) {
        double sx = i ? -1 : 1;
        strap(k, sk.chest + sk.right * (sx * 0.1) + sk.fwd * (0.13 * bw) + sk.up * 0.1, sk.chest + sk.right * (sx * 0.1) + sk.fwd * (-0.12 * bw) + sk.up * 0.1,
              sk.up, 0.025, shade(col, 0.8));
    }
    if (collar) curved(k, sk.neck + sk.up * -0.03, sk.up, sk.fwd, 0.09, -2.2, 2.2, 0.035, 0.025, shade(col, 0.85), 16);
}
inline void pauldron(Kit& k, const Skel& sk, int i, double bw, C col, double size = 1.0) {
    V3 d = norm(V3{i ? -1.0 : 1.0, 0.0, 0.0});
    V3 down = norm(sk.el[i] - sk.sh[i]);
    V3 c = sk.sh[i] + V3{0, 0.035, 0} + d * 0.015;
    V3 axis = norm(V3{0, 1, 0} * 0.8 + d * 0.6);   // tilted out over the shoulder
    V3 fw = norm(cross(d, axis) * -1);
    for (int j = 0; j < 3; ++j)   // three overlapping lames down the upper arm
        oblob(k, c + down * (0.045 * j * size) - axis * (0.01 * j), d, axis, fw, V3{0.085 * bw, 0.06 * bw, 0.095 * bw} * (size * (1.0 - 0.1 * j)),
              j ? shade(col, 0.85 - 0.05 * j) : col, 0, 1, 14, 1.35);
}
inline void bracer(Kit& k, const Skel& sk, int i, double r, C col) {
    k.tube(lerp(sk.el[i], sk.wr[i], 0.2), lerp(sk.el[i], sk.wr[i], 0.85), r, r * 0.9, col, 12);
}
inline void tank_pack(Kit& k, Kit* g, const Skel& sk, double bw, C body, C band, C fluid, int n) {
    V3 back = sk.chest + sk.fwd * (-(0.13 * bw + 0.08)) + sk.up * -0.02;
    for (int i = 0; i < n; ++i) {
        V3 c = back + sk.right * ((i - (n - 1) * 0.5) * 0.11);
        V3 a = c + sk.up * -0.17, b = c + sk.up * 0.17;
        if (g && fluid.c[0] + fluid.c[1] + fluid.c[2] > 0) { k.tube(a, a + sk.up * 0.05, 0.055, 0.055, body, 14); k.tube(b - sk.up * 0.05, b, 0.055, 0.045, body, 14);
            g->tube(a + sk.up * 0.05, b - sk.up * 0.05, 0.05, 0.05, fluid, 14); }
        else k.tube(a, b, 0.055, 0.05, body, 14);
        k.tube(c + sk.up * 0.04, c + sk.up * 0.055, 0.058, 0.058, band, 14);
    }
    strap(k, back + sk.up * 0.12 + sk.right * -0.13, back + sk.up * 0.12 + sk.right * 0.13, sk.fwd * -1, 0.02, rgb(40, 36, 30));
}

inline void build_gear(Look& lk, Kit& k, Kit& g, const Skel& sk, const BodyStyle& st, const std::string& id, int v) {
    using namespace col;
    double bw = st.bulk;
    const C olive_d = rgb(78, 84, 56), khaki = rgb(120, 110, 80), steel_d = rgb(98, 102, 106), hazard = rgb(214, 172, 36);
    const C lead = rgb(84, 88, 92), rustc = rgb(122, 70, 42), leather = rgb(74, 52, 36), canvas = rgb(150, 140, 110);
    if (id == "apoc_boss_orderly") {
        if (v == 0) {   // A: a burst straitjacket: buckled straps, cuffs with chain, surgical mask
            for (int i = 0; i < 3; ++i) {
                V3 c = sk.chest + sk.up * (0.06 - 0.11 * i);
                curved(k, c, sk.up, sk.fwd, 0.16 * bw + 0.02 - 0.01 * i, -1.5, 1.5, 0.018, 0.008, white, 14);
                k.obox(c + sk.fwd * (0.165 * bw + 0.02), sk.right, sk.fwd, {0.02, 0.006, 0.016}, steel);
            }
            for (int i = 0; i < 2; ++i) {
                V3 c = lerp(sk.el[i], sk.wr[i], 0.85);
                k.tube(c - norm(sk.wr[i] - sk.el[i]) * 0.025, c + norm(sk.wr[i] - sk.el[i]) * 0.025, 0.05, 0.05, rgb(200, 196, 180), 12);
                chain(k, c + V3{0, -0.04, 0}, c + V3{0.02 * (i ? 1 : -1), -0.22, -0.03}, 7, steel_d);
            }
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            oblob(k, hc + f * 0.07 + u * -0.055, r, u, f, {0.075, 0.05, 0.045}, rgb(140, 176, 170), 0, 1, 10);   // torn surgical mask
            curved(k, hc + u * -0.02, norm(u - f * 0.2), f * -1, 0.095, -1.7, 1.7, 0.008, 0.004, white, 12);
        } else {        // B: a steel bite cage, IV bag on a chest strap (glowing green), syringes in the back
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            for (int i = 0; i < 5; ++i) {
                double a = -0.9 + 0.45 * i;
                V3 p0 = hc + u * 0.01 + (f * std::cos(a) + r * std::sin(a)) * 0.115, p1 = hc + u * -0.13 + (f * std::cos(a) + r * std::sin(a)) * 0.095;
                k.rod(p0, p1, 0.006, steel_d, 6);
            }
            curved(k, hc + u * 0.01, u, f, 0.115, -1.0, 1.0, 0.008, 0.006, steel_d, 12);
            curved(k, hc + u * -0.13, u, f, 0.095, -1.0, 1.0, 0.008, 0.006, steel_d, 12);
            strap(k, sk.sh[0] + sk.fwd * 0.06, sk.belly + sk.right * -0.15 + sk.fwd * (0.12 * bw), sk.fwd, 0.022, rgb(200, 196, 180));
            V3 bag = sk.chest + sk.fwd * (0.15 * bw + 0.04) + sk.right * 0.06 + sk.up * -0.02;
            oblob(g, bag, sk.right, sk.up, sk.fwd, {0.05, 0.075, 0.025}, rgb(120, 255, 90), 0, 1, 10);
            k.tube(bag + sk.up * -0.075, sk.neck + sk.right * -0.05 + sk.fwd * 0.05, 0.006, 0.006, rgb(190, 220, 200), 6);
            for (int i = 0; i < 4; ++i) {
                V3 c = sk.chest + sk.fwd * -(0.12 * bw) + sk.right * (-0.08 + 0.05 * i) + sk.up * (0.03 * (i % 2));
                V3 d = norm(sk.fwd * -1 + sk.up * 0.4 + sk.right * (0.2 * (i - 1.5)));
                k.tube(c, c + d * 0.07, 0.009, 0.009, rgb(220, 230, 230), 8);
                k.rod(c + d * 0.07, c + d * 0.085, 0.012, white, 8);
                k.rod(c - d * 0.035, c, 0.002, steel, 4);
            }
        }
    } else if (id == "apoc_boss_incubator") {
        if (v == 0) {   // A: glowing egg sacs clustered on the back and shoulder, tendril tubes into the spine
            for (int i = 0; i < 9; ++i) {
                V3 c = sk.chest + sk.fwd * -(0.15 * bw + 0.03 * (i % 3)) + sk.right * (-0.1 + 0.03 * i) + sk.up * (0.12 - 0.05 * (i % 4));
                double r = 0.04 + 0.015 * (i % 3);
                k.blob(c, {r * 1.08, r * 1.08, r * 1.08}, rgb(110, 120, 60), 0.15, 70 + i, 10);
                g.blob(c + sk.fwd * -0.012, {r * 0.85, r * 0.85, r * 0.85}, rgb(190, 255, 60), 0, 1, 10);
            }
            for (int i = 0; i < 4; ++i) {
                V3 a = sk.sh[0] + V3{0.02 * i, 0.04, -0.03 * i};
                k.blob(a, {0.035, 0.035, 0.035}, rgb(110, 120, 60), 0.2, 90 + i, 8);
                g.blob(a + V3{0.01, 0.01, 0}, {0.026, 0.026, 0.026}, rgb(190, 255, 60), 0, 1, 8);
            }
            for (int i = 0; i < 3; ++i) k.tube(sk.chest + sk.fwd * -(0.12 * bw) + sk.up * (0.1 - 0.08 * i), sk.belly + sk.fwd * -(0.14 * bw) + sk.right * (0.05 * (i - 1)), 0.012, 0.008, rgb(90, 60, 50), 8);
        } else {        // B: a cracked bio-hazard canister on its back, hoses into the chest, a gas mask with green lenses
            V3 back = sk.chest + sk.fwd * -(0.15 * bw + 0.1);
            k.tube(back + sk.up * -0.2, back + sk.up * -0.15, 0.1, 0.1, hazard, 18);
            g.tube(back + sk.up * -0.15, back + sk.up * 0.13, 0.09, 0.09, rgb(160, 255, 60), 18);
            k.tube(back + sk.up * 0.13, back + sk.up * 0.2, 0.1, 0.085, hazard, 18);
            for (int i = 0; i < 4; ++i) { double a = i * 1.57 + 0.4; V3 o = (sk.right * std::cos(a) + sk.fwd * std::sin(a)) * 0.095;
                k.rod(back + sk.up * -0.15 + o, back + sk.up * 0.13 + o, 0.008, steel_d, 6); }
            for (int i = 0; i < 2; ++i) {
                V3 s0 = back + sk.up * 0.18 + sk.right * (i ? -0.05 : 0.05);
                V3 m = sk.sh[i] + V3{0, 0.12, 0};
                V3 e = sk.chest + sk.fwd * (0.14 * bw) + sk.right * (i ? -0.05 : 0.05);
                k.tube(s0, m, 0.016, 0.016, rgb(40, 40, 40), 8); k.tube(m, e, 0.016, 0.016, rgb(40, 40, 40), 8);
            }
            gas_mask(k, sk, rgb(52, 58, 50), glass, &lk.glow, rgb(170, 255, 70));
        }
    } else if (id == "apoc_boss_mother") {
        if (v == 0) {   // A: a hive of glowing pods along the spine and shoulders, a cracked containment collar
            for (int i = 0; i < 14; ++i) {
                double t = i / 13.0;
                V3 c = lerp(sk.belly, sk.neck, t) + sk.fwd * -(0.15 * bw + 0.04 * std::sin(i * 1.7)) + sk.right * (0.1 * std::sin(i * 2.3));
                double r = 0.045 + 0.025 * ((i * 7) % 3);
                k.blob(c, {r * 1.1, r * 1.2, r * 1.1}, rgb(94, 100, 70), 0.2, 100 + i, 10);
                g.blob(c + sk.fwd * -0.015, {r * 0.8, r * 0.9, r * 0.8}, rgb(140, 255, 70), 0, 1, 10);
            }
            for (int i = 0; i < 2; ++i) for (int j = 0; j < 3; ++j) {
                V3 c = sk.sh[i] + V3{(i ? -1 : 1) * 0.03 * j, 0.06 + 0.02 * j, -0.04 * j};
                k.blob(c, {0.04, 0.045, 0.04}, rgb(94, 100, 70), 0.2, 130 + j, 8);
                g.blob(c + V3{0, 0.01, -0.01}, {0.03, 0.034, 0.03}, rgb(140, 255, 70), 0, 1, 8);
            }
            curved(k, sk.neck + sk.up * -0.04, sk.up, sk.fwd, 0.1 * bw, -2.4, 1.9, 0.04, 0.02, steel_d, 18);   // the collar, broken open
            k.obox(sk.neck + sk.up * -0.04 + sk.fwd * (0.1 * bw + 0.02), sk.right, sk.fwd, {0.03, 0.01, 0.03}, red);
            for (int i = 0; i < 3; ++i) k.tube(sk.chest + sk.fwd * -(0.17 * bw) + sk.right * (0.06 * (i - 1)), sk.pelvis + sk.fwd * -0.35 + V3{0.1 * (i - 1), -0.55, -0.1}, 0.02, 0.006, rgb(80, 54, 46), 8);   // tendrils trailing
        } else {        // B: the shattered containment tank it broke out of, worn as a cage; a glowing culture core
            V3 c = sk.chest + sk.up * -0.05;
            for (int i = 0; i < 2; ++i) curved(k, c + sk.up * (i ? 0.2 : -0.2), sk.up, sk.fwd, 0.2 * bw + 0.05, -3.14, 3.14, 0.02, 0.02, steel_d, 28);
            for (int i = 0; i < 6; ++i) { double a = i * 1.047; V3 o = (sk.right * std::cos(a) + sk.fwd * std::sin(a)) * (0.2 * bw + 0.06);
                k.rod(c + o + sk.up * -0.2, c + o + sk.up * (i % 2 ? 0.2 : 0.05), 0.012, steel_d, 8); }
            for (int i = 0; i < 4; ++i) { double a = i * 1.57 + 0.6; V3 o = (sk.right * std::cos(a) + sk.fwd * std::sin(a)) * (0.2 * bw + 0.06);
                plate(k, c + o + sk.up * -0.1, o, sk.up, 0.08, 0.05, 0.004, rgb(150, 190, 180), 6); }   // glass shards
            V3 core = sk.chest + sk.fwd * (0.15 * bw + 0.02) + sk.up * -0.03;
            g.blob(core, {0.07, 0.07, 0.05}, rgb(150, 255, 80), 0, 1, 12);
            for (int i = 0; i < 5; ++i) { double a = i * 1.256; k.tube(core + (sk.right * std::cos(a) + sk.up * std::sin(a)) * 0.07, core + (sk.right * std::cos(a) + sk.up * std::sin(a)) * 0.16 + sk.fwd * -0.04, 0.012, 0.007, rgb(80, 54, 46), 8); }
        }
    } else if (id == "apoc_boss_sergeant") {
        if (v == 0) {   // A: steel helmet, plate carrier with pouches, gas mask on the hip
            helmet(k, sk, olive_d, 0.03);
            vest(k, sk, bw, olive_d, khaki, false);
            V3 hp = sk.pelvis + sk.right * 0.17 + V3{0, -0.04, 0.02};
            oblob(k, hp, sk.right, {0, 1, 0}, {0, 0, 1}, {0.03, 0.06, 0.05}, rgb(60, 66, 56), 0, 1, 10);
            k.tube(hp + V3{0.0, -0.03, 0.04}, hp + V3{0.0, -0.06, 0.09}, 0.025, 0.025, rgb(70, 72, 70), 10);
            strap(k, sk.sh[1] + sk.fwd * 0.08, hp + V3{-0.02, 0.05, 0.05}, sk.fwd, 0.015, rgb(40, 40, 36));
        } else {        // B: riot helmet with a cracked visor, shoulder guards, a riot-shield arm plate
            helmet(k, sk, rgb(40, 44, 48), 0.0, 1.06);
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1});
            curved(k, hc + u * -0.005, u, f, 0.13, -1.3, 1.3, 0.07, 0.006, rgb(120, 150, 160), 16);
            vest(k, sk, bw, rgb(40, 44, 48), rgb(54, 58, 62), true);
            for (int i = 0; i < 2; ++i) pauldron(k, sk, i, bw, rgb(40, 44, 48), 0.9);
            V3 a = lerp(sk.el[1], sk.wr[1], 0.5), d = norm(sk.wr[1] - sk.el[1]);
            plate(k, a + V3{-0.06, 0, 0}, V3{-1, 0, 0.2}, d, 0.24, 0.15, 0.012, rgb(150, 170, 180), 12);   // riot shield strapped on
            k.obox(a + V3{-0.075, 0.02, 0.04}, d, V3{-1, 0, 0}, {0.08, 0.025, 0.004}, white);
        }
    } else if (id == "apoc_boss_breacher") {
        if (v == 0) {   // A: welded breaching face plate (one slit), heavy plates, a door ram fused to the right arm
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            curved(k, hc + u * -0.01, u, f, 0.12, -1.7, 1.7, 0.13, 0.012, steel_d, 18);
            oblob(k, hc + u * 0.04, r, u, f, {0.125, 0.11, 0.13}, steel_d, 0, 1, 14, 1.5);
            g.obox(hc + f * 0.134 + u * 0.015, r, f, {0.07, 0.006, 0.008}, rgb(255, 140, 40));   // the slit shows its eyes
            for (int i = 0; i < 5; ++i) k.blob(hc + f * 0.125 + u * (-0.1 + 0.05 * i) + r * 0.1, {0.01, 0.01, 0.01}, rustc, 0, 1, 6);
            vest(k, sk, bw, steel_d, rustc, true);
            for (int i = 0; i < 2; ++i) pauldron(k, sk, i, bw, steel_d, 1.1);
            V3 w = sk.wr[1], d = norm(sk.wr[1] - sk.el[1]);
            k.tube(w - d * 0.05, w + d * 0.4, 0.07, 0.07, rgb(60, 62, 66), 16);   // the ram
            k.tube(w + d * 0.4, w + d * 0.43, 0.085, 0.085, steel, 16);
            for (int i = 0; i < 2; ++i) k.tube(w + d * (0.05 + 0.25 * i) + V3{0, 0.08, 0}, w + d * (0.05 + 0.25 * i) + V3{0, 0.12, 0}, 0.015, 0.015, steel_d, 8);
            k.rod(w + d * 0.05 + V3{0, 0.12, 0}, w + d * 0.3 + V3{0, 0.12, 0}, 0.015, steel_d, 8);
        } else {        // B: a bomb-disposal suit: huge collar, chest plate, knee plates, visor helmet
            helmet(k, sk, rgb(70, 80, 60), 0.0, 1.15);
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1});
            curved(k, hc + u * -0.015, u, f, 0.14, -1.2, 1.2, 0.06, 0.008, rgb(30, 36, 40), 16);
            curved(k, sk.neck + sk.up * -0.02, sk.up, sk.fwd, 0.13, -3.14, 3.14, 0.06, 0.05, rgb(70, 80, 60), 24);
            curved(k, sk.chest + sk.up * -0.08, sk.up, sk.fwd, 0.16 * bw + 0.06, -1.1, 1.1, 0.24, 0.05, rgb(84, 94, 72), 14);   // the blast plate
            for (int i = 0; i < 2; ++i) {
                pauldron(k, sk, i, bw, rgb(70, 80, 60), 1.2);
                V3 kn = sk.kn[i] + V3{0, 0, 0.06};
                oblob(k, kn, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.075, 0.09, 0.05}, rgb(84, 94, 72), 0, 1, 10);
                bracer(k, sk, i, 0.07 * bw, rgb(70, 80, 60));
            }
        }
    } else if (id == "apoc_boss_colonel") {
        if (v == 0) {   // A: officer's peaked cap, heavy plates, epaulettes, a radio pack with a whip antenna
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            oblob(k, hc + u * 0.06, r, u, f, {0.12, 0.06, 0.13}, olive_d, 0, 1, 14);
            k.tube(hc + u * 0.01, hc + u * 0.06, 0.1, 0.105, rgb(40, 36, 30), 16);
            plate(k, hc + u * 0.02 + f * 0.11, norm(u + f * 0.3), f, 0.06, 0.09, 0.006, black, 10);
            k.obox(hc + u * 0.06 + f * 0.11, r, f, {0.02, 0.02, 0.004}, gold);
            vest(k, sk, bw, olive_d, khaki, true);
            for (int i = 0; i < 2; ++i) {
                pauldron(k, sk, i, bw, olive_d, 1.0);
                for (int j = 0; j < 3; ++j) k.rod(sk.sh[i] + V3{(i ? -1 : 1) * (0.04 + 0.03 * j), 0.08, 0.05}, sk.sh[i] + V3{(i ? -1 : 1) * (0.04 + 0.03 * j), 0.0, 0.08}, 0.006, gold, 6);
            }
            for (int j = 0; j < 4; ++j) k.obox(sk.chest + sk.fwd * (0.16 * bw + 0.06) + sk.up * 0.07 + sk.right * (-0.05 + 0.025 * j), sk.right, sk.fwd, {0.01, 0.004, 0.015}, j % 2 ? red : gold);
            V3 back = sk.chest + sk.fwd * -(0.15 * bw + 0.1);
            k.obox(back, sk.right, sk.up, {0.13, 0.17, 0.07}, rgb(64, 70, 50));
            k.obox(back + sk.up * 0.1 + sk.fwd * -0.07, sk.right, sk.up, {0.08, 0.04, 0.01}, rgb(40, 40, 40));
            g.blob(back + sk.up * 0.1 + sk.fwd * -0.082 + sk.right * 0.05, {0.012, 0.012, 0.008}, rgb(255, 40, 30), 0, 1, 6);
            k.rod(back + sk.up * 0.17 + sk.right * 0.1, back + sk.up * 0.55 + sk.right * 0.13 + sk.fwd * -0.08, 0.005, rgb(30, 30, 30), 6);
        } else {        // B: improvised power armour: big pauldrons with rebar spikes, a red-optic visor, a gorget
            helmet(k, sk, rgb(60, 52, 44), 0.02, 1.08);
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            k.obox(hc + f * 0.12 + u * 0.01, r, f, {0.085, 0.018, 0.012}, rgb(30, 30, 30));
            for (int i = 0; i < 2; ++i) g.tube(hc + f * 0.128 + u * 0.012 + r * (i ? -0.04 : 0.04), hc + f * 0.136 + u * 0.012 + r * (i ? -0.04 : 0.04), 0.016, 0.016, rgb(255, 40, 30), 10);
            curved(k, sk.neck + sk.up * -0.03, sk.up, sk.fwd, 0.11, -3.14, 3.14, 0.05, 0.03, rgb(60, 52, 44), 24);
            vest(k, sk, bw, rgb(60, 52, 44), rustc, false);
            curved(k, sk.chest, sk.up, sk.fwd, 0.16 * bw + 0.07, -0.8, 0.8, 0.12, 0.03, rgb(80, 70, 58), 12);
            for (int i = 0; i < 2; ++i) {
                pauldron(k, sk, i, bw, rgb(60, 52, 44), 1.35);
                for (int j = 0; j < 3; ++j) { V3 b0 = sk.sh[i] + V3{(i ? -1 : 1) * (0.04 + 0.04 * j), 0.1, -0.04 + 0.04 * j};
                    k.tube(b0, b0 + V3{(i ? -1 : 1) * 0.05, 0.18 - 0.03 * j, -0.02}, 0.012, 0.003, rustc, 6); }
                bracer(k, sk, i, 0.062 * bw, rgb(60, 52, 44));
            }
        }
    } else if (id == "apoc_boss_lineman") {
        if (v == 0) {   // A: hard hat with a working lamp, coiled cable over the shoulder, tool belt, rubber gloves
            helmet(k, sk, hazard, 0.025, 1.0);
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1});
            k.tube(hc + u * 0.08 + f * 0.11, hc + u * 0.08 + f * 0.14, 0.025, 0.025, rgb(40, 40, 40), 10);
            g.tube(hc + u * 0.08 + f * 0.14, hc + u * 0.08 + f * 0.145, 0.02, 0.02, rgb(255, 240, 200), 10);
            for (int i = 0; i < 4; ++i) curved(k, sk.chest + sk.up * 0.02, norm(sk.right * 0.7 + sk.up * 0.7), sk.fwd,
                                             0.215 * bw + 0.012 * i, -3.14, 3.14, 0.008, 0.012, i % 2 ? rgb(30, 30, 30) : rgb(170, 60, 30), 24);
            curved(k, sk.pelvis + V3{0, 0.06, 0}, {0, 1, 0}, {0, 0, 1}, 0.16 * (0.9 + 0.1 * bw) + 0.01, -3.14, 3.14, 0.025, 0.012, leather, 24);
            for (int i = 0; i < 3; ++i) k.obox(sk.pelvis + V3{0.15 - 0.04 * i, 0.03, 0.1 - 0.03 * i}, {1, 0, 0}, {0, 0, 1}, {0.025, 0.018, 0.04}, shade(leather, 0.85));
            k.rod(sk.pelvis + V3{-0.16, 0.06, 0.05}, sk.pelvis + V3{-0.17, -0.16, 0.08}, 0.012, steel, 8);   // a wrench
            for (int i = 0; i < 2; ++i) k.tube(lerp(sk.el[i], sk.wr[i], 0.55), sk.wr[i] + norm(sk.wr[i] - sk.el[i]) * 0.03, 0.05, 0.055, rgb(190, 60, 40), 12);
        } else {        // B: climbing harness, welding goggles, a live cable wrapped round the left arm, arcing blue
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            for (int i = 0; i < 2; ++i) { V3 c = hc + r * (i ? -0.036 : 0.036) + u * 0.02 + f * 0.1;
                k.tube(c - f * 0.01, c + f * 0.02, 0.025, 0.025, rgb(40, 40, 40), 12); g.tube(c + f * 0.02, c + f * 0.023, 0.02, 0.02, rgb(120, 200, 255), 12); }
            curved(k, hc + u * 0.02, u, f * -1, 0.098, -1.8, 1.8, 0.01, 0.005, rgb(30, 30, 30), 12);
            for (int i = 0; i < 2; ++i) strap(k, sk.sh[i] + sk.fwd * 0.07, sk.hip[i] + sk.fwd * 0.1 + V3{0, 0.05, 0}, sk.fwd, 0.022, hazard);
            curved(k, sk.pelvis + V3{0, 0.04, 0}, {0, 1, 0}, {0, 0, 1}, 0.17, -3.14, 3.14, 0.03, 0.012, hazard, 24);
            k.tube(sk.pelvis + V3{0.0, 0.0, 0.17}, sk.pelvis + V3{0.0, -0.05, 0.19}, 0.025, 0.025, steel, 10);   // a carabiner
            V3 a = sk.el[0], b = sk.wr[0];
            for (int i = 0; i < 6; ++i) { V3 c = lerp(a, b, 0.1 + 0.14 * i);
                curved(k, c, norm(b - a), {0, 1, 0}, 0.05, -3.14, 3.14, 0.008, 0.01, rgb(30, 30, 30), 14); }
            k.tube(b, b + V3{0.03, -0.25, 0.05}, 0.01, 0.01, rgb(30, 30, 30), 8);
            for (int i = 0; i < 5; ++i) { V3 p = b + V3{0.03, -0.25, 0.05} + V3{0.02 * std::sin(i * 2.1), -0.025 * i, 0.02 * std::cos(i * 1.3)};
                g.rod(p, p + V3{0.02 * std::cos(i * 1.9), -0.03, 0.015}, 0.005, rgb(140, 200, 255), 5); }
        }
    } else if (id == "apoc_boss_stoker") {
        if (v == 0) {   // A: welding mask, a scorched leather apron of plates, embers glowing in the chest cracks
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            curved(k, hc + u * -0.02 + f * 0.01, u, f, 0.115, -1.4, 1.4, 0.12, 0.01, rgb(40, 40, 40), 16);
            g.obox(hc + f * 0.128 + u * 0.01, r, f, {0.05, 0.02, 0.003}, rgb(255, 150, 40));
            curved(k, sk.belly + sk.up * -0.05, sk.up, sk.fwd, 0.17 * bw + 0.02, -1.0, 1.0, 0.27, 0.014, leather, 14);   // apron
            for (int i = 0; i < 4; ++i) k.obox(sk.belly + sk.fwd * (0.18 * bw + 0.01) + sk.up * (0.15 - 0.1 * i), sk.right, sk.fwd, {0.12 * bw, 0.006, 0.035}, steel_d);
            for (int i = 0; i < 7; ++i) { V3 c = sk.chest + sk.fwd * (0.12 * bw) + sk.right * (-0.12 + 0.04 * i) + sk.up * (0.08 - 0.03 * (i % 3));
                plate(g, c, sk.fwd, sk.up + sk.right * (0.5 * ((i % 2) * 2 - 1)), 0.03, 0.006, 0.004, rgb(255, 120, 30), 6); }
            bracer(k, sk, 1, 0.065 * bw, rgb(150, 150, 150));
            plate(k, lerp(sk.el[1], sk.wr[1], 0.5) + V3{-0.07, 0, 0}, V3{-1, 0, 0.3}, sk.wr[1] - sk.el[1], 0.17, 0.11, 0.01, rgb(190, 190, 184), 10);   // heat shield
        } else {        // B: breathing tanks on its back, a heat-suit hood, a glowing furnace grate in its chest
            tank_pack(k, &g, sk, bw, rgb(160, 50, 30), steel, rgb(0, 0, 0), 2);
            helmet(k, sk, rgb(200, 196, 180), 0.0, 1.12);
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1});
            curved(k, hc + u * -0.01, u, f, 0.135, -1.0, 1.0, 0.05, 0.006, rgb(200, 150, 60), 14);   // gold visor
            curved(k, sk.neck + sk.up * -0.05, sk.up, sk.fwd, 0.13, -3.14, 3.14, 0.06, 0.012, rgb(200, 196, 180), 24);
            V3 grate = sk.chest + sk.fwd * (0.13 * bw + 0.02) + sk.up * -0.04;
            plate(g, grate - sk.fwd * 0.01, sk.fwd, sk.up, 0.1, 0.09, 0.01, rgb(255, 110, 20), 10);
            for (int i = 0; i < 5; ++i) k.obox(grate + sk.up * (-0.08 + 0.04 * i) + sk.fwd * 0.012, sk.right, sk.fwd, {0.1, 0.006, 0.007}, rgb(40, 38, 36));
            for (int i = 0; i < 2; ++i) k.tube(sk.chest + sk.fwd * -(0.13 * bw + 0.06) + sk.up * 0.17 + sk.right * (i ? -0.06 : 0.06), sk.head + V3{(i ? -0.05 : 0.05), -0.08, -0.03}, 0.014, 0.014, rgb(40, 40, 40), 8);
        }
    } else if (id == "apoc_boss_warden") {
        if (v == 0) {   // A: lead shielding plates bolted on, a reactor core in its chest, conduits to a finned pack
            V3 core = sk.chest + sk.fwd * (0.15 * bw + 0.03) + sk.up * -0.02;
            curved(k, sk.chest + sk.up * -0.05, sk.up, sk.fwd, 0.16 * bw + 0.04, -1.3, -0.35, 0.18, 0.04, lead, 8);
            curved(k, sk.chest + sk.up * -0.05, sk.up, sk.fwd, 0.16 * bw + 0.04, 0.35, 1.3, 0.18, 0.04, lead, 8);
            k.tube(core - sk.fwd * 0.04, core + sk.fwd * 0.02, 0.085, 0.085, steel_d, 18);
            g.tube(core + sk.fwd * 0.02, core + sk.fwd * 0.045, 0.065, 0.06, rgb(120, 240, 255), 18);
            for (int i = 0; i < 6; ++i) { double a = i * 1.047; k.blob(core + (sk.right * std::cos(a) + sk.up * std::sin(a)) * 0.075 + sk.fwd * 0.025, {0.011, 0.011, 0.011}, steel, 0, 1, 6); }
            for (int i = 0; i < 2; ++i) pauldron(k, sk, i, bw, lead, 1.2);
            V3 back = sk.chest + sk.fwd * -(0.15 * bw + 0.1);
            k.obox(back, sk.right, sk.up, {0.16, 0.2, 0.08}, rgb(70, 74, 78));
            for (int i = 0; i < 6; ++i) k.obox(back + sk.fwd * -0.09 + sk.up * (-0.15 + 0.06 * i), sk.right, sk.up, {0.15, 0.006, 0.02}, steel);
            for (int i = 0; i < 2; ++i) { V3 s0 = back + sk.up * 0.18 + sk.right * (i ? -0.1 : 0.1);
                k.tube(s0, sk.sh[i] + V3{0, 0.14, -0.02}, 0.022, 0.022, rgb(40, 40, 40), 8);
                k.tube(sk.sh[i] + V3{0, 0.14, -0.02}, core + sk.right * (i ? -0.08 : 0.08), 0.022, 0.022, rgb(40, 40, 40), 8); }
            for (int i = 0; i < 2; ++i) bracer(k, sk, i, 0.07 * bw, lead);
        } else {        // B: a sealed radiation helmet, control rods glowing on its back, hazard-striped plates
            V3 hc = sk.head; V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
            oblob(k, hc + u * 0.01, r, u, f, {0.14, 0.15, 0.15}, rgb(150, 148, 126), 0, 1, 16);
            curved(k, hc + u * 0.02, u, f, 0.142, -0.9, 0.9, 0.04, 0.008, rgb(30, 34, 38), 14);
            g.obox(hc + f * 0.152 + u * 0.02, r, f, {0.075, 0.004, 0.012}, rgb(130, 240, 255));
            curved(k, sk.neck + sk.up * -0.03, sk.up, sk.fwd, 0.13, -3.14, 3.14, 0.05, 0.03, steel_d, 24);
            curved(k, sk.chest + sk.up * -0.05, sk.up, sk.fwd, 0.16 * bw + 0.05, -1.0, 1.0, 0.2, 0.04, hazard, 14);
            for (int i = 0; i < 4; ++i) k.obox(sk.chest + sk.fwd * (0.16 * bw + 0.09) + sk.up * (0.07 - 0.08 * i) + sk.right * (0.03 * i - 0.05), norm(sk.right + sk.up), sk.fwd, {0.07, 0.016, 0.006}, black);   // hazard stripes
            for (int i = 0; i < 2; ++i) pauldron(k, sk, i, bw, hazard, 1.25);
            V3 back = sk.chest + sk.fwd * -(0.15 * bw + 0.06);
            k.obox(back + sk.up * -0.08, sk.right, sk.up, {0.15, 0.06, 0.06}, steel_d);
            for (int i = 0; i < 4; ++i) { V3 b0 = back + sk.up * -0.04 + sk.right * (-0.135 + 0.09 * i) + sk.fwd * (-0.02 * (i % 2));
                k.tube(b0, b0 + sk.up * 0.05, 0.025, 0.025, steel_d, 10);
                g.tube(b0 + sk.up * 0.05, b0 + sk.up * (0.32 + 0.07 * (i % 2)), 0.013, 0.013, rgb(110, 220, 255), 10);
                k.tube(b0 + sk.up * (0.32 + 0.07 * (i % 2)), b0 + sk.up * (0.35 + 0.07 * (i % 2)), 0.02, 0.016, steel_d, 10); }
            for (int i = 0; i < 2; ++i) bracer(k, sk, i, 0.072 * bw, hazard);
        }
    }
    (void)lk;
}

// The body style each boss would use (which stock body variant it would pick), and the whole look.
inline BodyStyle style_of(const L::BossDef& b, int v) {
    BodyStyle s;
    std::string base = b.base;
    if (base == "tank") { s.bulk = 1.5; s.reach = 1; s.skin = rgb(116, 118, 100); s.shirt = rgb(70, 66, 60); s.pants = rgb(44, 46, 50); }
    else if (base == "fast") { s.bulk = 0.92; s.gaunt = 0.7; s.reach = 2; s.skin = rgb(150, 150, 128); s.shirt = rgb(176, 172, 160); s.pants = rgb(60, 66, 76); }
    else if (base == "acid") { s.bulk = 1.25; s.venom = true; s.reach = 0; s.skin = rgb(132, 136, 90); s.pants = rgb(58, 52, 44); }
    else { s.bulk = 1.08; s.reach = 0; }
    if (b.bunker == 1) { s.shirt = rgb(104, 98, 82); s.pants = rgb(66, 68, 62); }          // garrison: old fatigues
    if (b.bunker == 2) { s.shirt = rgb(48, 64, 96); s.pants = rgb(46, 52, 66); }          // reactor: overalls
    if (std::string(b.id) == "apoc_boss_orderly") s.shirt = rgb(150, 182, 172);           // scrubs
    (void)v;
    return s;
}
inline void build(Look& out, const L::BossDef& b, int v) {
    BodyStyle st = style_of(b, v);
    Skel sk = pose(st);
    Kit kb{out.body}, kg{out.gear}, kl{out.glow};
    body(kb, st);
    build_gear(out, kg, kl, sk, st, b.id, v ? 1 : 0);
    out.scale = b.scale;
    out.eye = rgb(b.eye[0], b.eye[1], b.eye[2]);
    out.eye_scale = b.eye_scale;
    // The eye shine (definition fields): two small glints in the sockets, drawn by the game at night.
    V3 u = norm(V3{0.08, 1, 0.22}), f = norm(V3{0.05, -0.25, 1}), r = norm(cross(u, f));
    for (int i = 0; i < 2; ++i) kl.blob(sk.head + r * ((i ? -1 : 1) * 0.034) + u * 0.012 + f * 0.088, {0.009, 0.007, 0.006}, out.eye, 0, 1, 6);
    for (MeshBuilder* m : {&out.body, &out.gear, &out.glow})
        for (auto& q : m->verts) for (int j = 0; j < 3; ++j) q.pos[j] = float(q.pos[j] * b.scale);
}
}  // namespace anyapocalypse::looks::bosses
