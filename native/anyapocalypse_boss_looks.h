#pragma once
// AnyApocalypse bunker boss gear, the nine looks Nate picked (anyapocalypse_boss_mesh.h: picked_boss), fitted to
// the stock body's measured surface (Fit) and bound to its bones, then skinned into a copy of the stock .anim
// (build_boss). Detail pass 2026-12-09 (Nate: "make them so much better and like detailed like the real ones are"):
// bevelled plates that follow the body, straps with stitching and buckles, rivets and hex bolts, glass with rims,
// ribbed hoses, cables with connectors, torn cloth edges, dents, worn paint, grime and blood.
#include "anyapocalypse_boss_mesh.h"

namespace anyapocalypse::looks::bosses {
using namespace pal;

// Helpers on the fit ------------------------------------------------------------------
inline double a_of(const Wrap& w, V3 d) { d = d - w.ax * dot(d, w.ax); return std::atan2(dot(d, w.side), dot(d, w.zero)); }
inline double ty(const Wrap& w, double y) { return (y - w.o.y) / w.len; }                  // t of a world height (upright wraps)
inline std::function<double(double)> K(double v) { return [v](double) { return v; }; }
inline V3 lerp3(V3 a, V3 b, double t) { return a + (b - a) * t; }
// Rivets or bolts in a row on a wrap (t, a from p0 to p1), n of them.
inline void rivet_row(Gear& g, const Wrap& w, double off, std::pair<double, double> p0, std::pair<double, double> p1, int n, double r, const Paint& pt, bool hex = false, double k = 0) {
    for (int i = 0; i < n; ++i) {
        double f = n == 1 ? 0.5 : double(i) / (n - 1);
        double t = p0.first + (p1.first - p0.first) * f, a = p0.second + (p1.second - p0.second) * f;
        rivet(g, w.at(t, a, off, k), w.normal(t, a, off, k), r, pt, hex);
    }
}
// Weld beads along a path: overlapping flattened blobs, heat tint toward the ends.
inline void weld(Gear& g, const std::vector<V3>& path, std::function<V3(V3)> nrm, double r, uint32_t seed) {
    Paint p = metal(rgb(96, 90, 84), rgb(150, 140, 120), 0.2, 0.5, seed); p.mottle = 0.3;
    for (size_t i = 1; i < path.size(); ++i) {
        V3 a = path[i - 1], b = path[i]; double L = std::sqrt(dot(b - a, b - a));
        int n = std::max(1, int(L / (r * 1.3)));
        for (int k = 0; k < n; ++k) {
            V3 c = lerp3(a, b, (k + 0.5) / n), nn = nrm(c), d = norm(b - a);
            ellipsoid(g, c, d, nn, {r * 1.1, r * 0.55, r * 0.9}, p, 0.25, seed + uint32_t(i * 7 + k), 6, 4);
        }
    }
}
// A chain of oval links from a along dir, alternating planes.
inline void chain(Gear& g, V3 a, V3 dir, V3 side, int links, double size, const Paint& pt) {
    dir = norm(dir); side = norm(side - dir * dot(side, dir)); V3 other = cross(dir, side);
    for (int i = 0; i < links; ++i) {
        V3 c = a + dir * (size * 1.45 * i);
        ring(g, c, i % 2 ? side : other, size * 0.55, size * 0.16, pt, 1.6, dir, 14);
    }
}
// A lens: domed glass in a metal rim with a back cup; glows when lit.
inline void lens(Gear& g, V3 c, V3 n, double r, C glass_c, const Paint& rim, bool lit) {
    n = norm(n); V3 t = norm(cross(n, std::fabs(n.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0}));
    cylinder(g, c - n * (r * 0.5), c + n * (r * 0.05), r * 1.12, r * 0.12, rim, 16);
    ring(g, c + n * (r * 0.08), n, r * 1.02, r * 0.16, rim, 1, {0, 0, 0}, 18);
    uint8_t keep = g.lit; g.lit = lit ? 1 : 0;
    Paint gp = paint(glass_c, 0, 0.1, 7); gp.mottle = 0.08;
    rbox(g, c + n * (r * 0.06), t, n, {r * 0.95, r * 0.28, r * 0.95}, 1.0, gp, 12, 6);
    g.lit = keep;
}

// The looks ----------------------------------------------------------------------------
inline void orderly(Gear& g, const Fit& f) {   // A: a burst straitjacket, buckled straps, restraint cuffs with chain, surgical mask
    const Wrap& T = f.torso;
    Paint jacket = cloth(rgb(150, 142, 120), 0.6, 3, 0.5); jacket.dirt = rgb(70, 60, 44); jacket.blood = rgb(96, 20, 16);
    Paint strapp = paint(rgb(92, 64, 40), 0.2, 0.4, 5); strapp.mottle = 0.18;
    Paint buck = metal(rgb(150, 150, 146), rgb(200, 200, 196), 0.3, 0.35, 9);
    Paint brass_p = metal(brass, rgb(220, 190, 120), 0.3, 0.4, 4);
    double jt = 0.007, joff = 0.008;
    g.skin();
    // the jacket: two halves split open down the front, torn hem; long sleeves torn below the elbow
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1, ac = sg * 1.62, tc = 0.52;
        double rr = T.radius(tc, ac) + joff;
        Outline o = torn(rrect(1.42 * rr, 0.31 * T.len, 4), -kPi / 2, 1.3, 0.38, 11 + s);
        pad(g, on_wrap(T, tc, ac, joff), o, jt, 0.004, jacket, [](double x, double y) { return 0.0016 * (0.5 + 0.5 * std::sin(x * 70 + y * 25)); }, 40);
    }
    for (int i = 0; i < 2; ++i) {
        const Wrap& Ar = f.arm[i];
        band(g, Ar, K(0.3), K(1.02), 0.004, 0.005, jacket, 0.3, 26);
        band(g, f.fore[i], K(-0.02), [i](double a) { return 0.55 - 0.1 * (0.5 + 0.5 * std::sin(a * 5 + i)) - 0.07 * hrand(int(a * 4), i, 0, 3); }, 0.004, 0.005, jacket, 0.3, 26);
        // the sleeve's buckled strap above the elbow
        std::vector<std::pair<double, double>> loop; for (int k = 0; k < 12; ++k) loop.push_back({0.62, k * kPi / 6});
        strap(g, {&Ar, loop, 0.01, 0.3}, 0.03, 0.005, strapp, true);
        double at = a_of(Ar, {0, 1, 0.4});
        buckle(g, Ar.at(0.62, at, 0.016, 0.3), Ar.dir(at + kPi / 2), Ar.normal(0.62, at, 0.02, 0.3), 0.03, buck);
    }
    // three body straps, buckled at the front-right, ends hanging loose, brass grommets
    for (int j = 0; j < 3; ++j) {
        double t = 0.3 + 0.19 * j, off = joff + jt + 0.002;
        std::vector<std::pair<double, double>> loop; for (int k = 0; k < 16; ++k) loop.push_back({t + 0.012 * std::sin(k * kPi / 8), k * kPi / 8});
        strap(g, {&T, loop, off}, 0.036, 0.006, strapp, true);
        double ab = 0.55 - 0.12 * j;
        V3 bc = T.at(t, ab, off + 0.007), bn = T.normal(t, ab, off);
        buckle(g, bc, T.dir(ab + kPi / 2), bn, 0.036, buck);
        // the loose end, curling down from the buckle
        std::vector<std::pair<double, double>> end = {{t, ab + 0.12}, {t - 0.05, ab + 0.2}, {t - 0.12, ab + 0.22}, {t - 0.17, ab + 0.17}};
        strap(g, {&T, end, off + 0.009}, 0.034, 0.005, strapp, false);
        for (int q = 0; q < 4; ++q) rivet(g, T.at(t, ab - 0.35 - 0.14 * q, off + 0.006), T.normal(t, ab - 0.35 - 0.14 * q, off), 0.0045, brass_p);
    }
    // the restraint cuffs: padded leather with a buckled strap, a D-ring and the broken chain
    for (int i = 0; i < 2; ++i) {
        const Wrap& F = f.fore[i];
        g.on(i ? A::kLElbow : A::kRElbow);
        band(g, F, K(0.66), K(0.94), 0.004, 0.014, paint(rgb(70, 48, 32), 0.25, 0.45, 21 + i), 0.5, 28);
        std::vector<std::pair<double, double>> loop; for (int k = 0; k < 12; ++k) loop.push_back({0.8, k * kPi / 6});
        strap(g, {&F, loop, 0.019, 0.5}, 0.022, 0.004, paint(rgb(50, 34, 22), 0.2, 0.4, 23), true);
        double au = a_of(F, {0, 1, 0}), ad = au + kPi;
        buckle(g, F.at(0.8, au, 0.026, 0.5), F.dir(au + kPi / 2), F.normal(0.8, au, 0.026, 0.5), 0.022, buck);
        V3 dr = F.at(0.8, ad, 0.03, 0.5);
        ring(g, dr, F.dir(ad + kPi / 2), 0.014, 0.0028, buck, 1.2, F.ax, 16);   // the D-ring
        chain(g, dr + F.ax * 0.02 + F.dir(ad) * 0.01, F.ax * 0.8 + F.dir(ad) * 0.6, F.dir(ad + kPi / 2), 6, 0.02, metal(rgb(110, 112, 114), rgb(170, 170, 170), 0.4, 0.5, 31 + i));
        rivet_row(g, F, 0.018, {0.7, ad - 0.5}, {0.7, ad + 0.5}, 3, 0.004, brass_p);
    }
    // the surgical mask: pleated, torn at one corner, ear loops
    const Wrap& H = f.head;
    g.on(A::kHead);
    double tm = ty(H, f.j[A::kHead].y + 0.035), rm = H.radius(tm, 0) + 0.005;
    Paint mask = cloth(rgb(120, 150, 146), 0.45, 41, 0.4);
    Outline mo = torn(rrect(0.088, 0.046, 4), -2.3, 0.7, 0.35, 43);
    pad(g, on_wrap(H, tm, 0, 0.005, 0.25), mo, 0.003, 0.002, mask, [](double, double y) { return 0.0018 * (0.5 + 0.5 * std::cos(y * 2 * kPi / 0.022)); }, 32);
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1, a0 = sg * 0.088 / rm;
        std::vector<std::pair<double, double>> loop = {{tm + 0.02 / H.len, a0}, {tm + 0.05 / H.len, sg * 1.2}, {tm + 0.06 / H.len, sg * 1.55}, {tm - 0.0 / H.len, sg * 1.62}, {tm - 0.03 / H.len, a0}};
        Sweep e; e.pts = path_pts({&H, loop, 0.006, 0.25}, 0); e.r = [](double) { return 0.0018; }; e.sides = 5;
        sweep(g, e, paint(rgb(220, 220, 214), 0, 0.3, 45));
    }
    // a patient tag clipped to the jacket, a hospital wristband
    g.on(A::kSpineB);
    double tt = 0.68, at = -0.55;
    V3 tn = T.normal(tt, at, 0.02), tc = T.at(tt, at, joff + jt + 0.004);
    rbox(g, tc, T.dir(at + kPi / 2), {0, 1, 0}, {0.032, 0.022, 0.0025}, 0.25, paint(rgb(226, 222, 206), 0, 0.3, 51));
    rbox(g, tc + tn * 0.003, T.dir(at + kPi / 2), {0, 1, 0}, {0.028, 0.006, 0.0012}, 0.3, paint(rgb(170, 40, 40), 0, 0.2, 52));
    rbox(g, tc + V3{0, 0.024, 0} + tn * 0.002, T.dir(at + kPi / 2), {0, 1, 0}, {0.008, 0.007, 0.003}, 0.5, buck);
    g.on(A::kRElbow);
    band(g, f.fore[0], K(0.97), K(1.0), 0.004, 0.003, paint(rgb(230, 230, 224), 0, 0.3, 53), 0.6, 20);
}

inline void incubator(Gear& g, const Fit& f) {   // B: a cracked bio-hazard canister on its back, hoses into the chest, gas mask
    const Wrap& T = f.torso;
    Paint web = cloth(rgb(58, 60, 46), 0.4, 61); web.mottle = 0.12;
    Paint buck = metal(rgb(60, 62, 64), rgb(150, 150, 150), 0.4, 0.3, 62);
    Paint yel = metal(rgb(206, 164, 34), rgb(130, 124, 116), 0.5, 0.45, 63); yel.stripe_w = 0.06; yel.stripe_dir = norm(V3{1, 1, 0}); yel.stripe = rgb(30, 28, 24);
    Paint yel_plain = metal(rgb(206, 164, 34), rgb(130, 124, 116), 0.55, 0.5, 64);
    Paint steel_p = metal(rgb(120, 124, 128), rgb(180, 184, 188), 0.3, 0.45, 65);
    Paint rub = paint(rgb(34, 34, 36), 0.1, 0.35, 66); rub.bare = rgb(70, 70, 72);
    C green = rgb(150, 255, 70);
    double off = 0.012;
    // harness: shoulder straps, chest strap and waist belt
    g.skin();
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1;
        std::vector<std::pair<double, double>> p = {{0.2, sg * 0.42}, {0.5, sg * 0.45}, {0.78, sg * 0.6}, {0.95, sg * 1.05}, {0.97, sg * 1.6}, {0.9, sg * 2.2}, {0.62, sg * 2.62}, {0.3, sg * 2.7}};
        strap(g, {&T, p, off}, 0.045, 0.006, web, false);
    }
    {
        std::vector<std::pair<double, double>> belt; for (int k = 0; k < 16; ++k) belt.push_back({0.17, k * kPi / 8});
        strap(g, {&T, belt, off}, 0.05, 0.007, web, true);
        buckle(g, T.at(0.17, 0.0, off + 0.008), {1, 0, 0}, T.normal(0.17, 0, off), 0.05, buck);
        std::vector<std::pair<double, double>> cs = {{0.62, -0.5}, {0.63, -0.25}, {0.635, 0}, {0.63, 0.25}, {0.62, 0.5}};
        strap(g, {&T, cs, off + 0.007}, 0.03, 0.005, web, false);
        buckle(g, T.at(0.635, 0.0, off + 0.013), {1, 0, 0}, T.normal(0.635, 0, off), 0.03, buck);
    }
    // the canister on a back plate
    g.on(A::kSpineB);
    double tb = 0.56;
    V3 bn = T.normal(tb, kPi, off), bp = T.at(tb, kPi, off);
    rbox(g, bp + bn * 0.012, {1, 0, 0}, {0, 1, 0}, {0.13, 0.17, 0.012}, 0.25, metal(rgb(58, 62, 58), rgb(140, 140, 136), 0.4, 0.4, 60));
    double R = 0.1, H2 = 0.21;
    V3 cc = bp + bn * (0.024 + R), up{0, 1, 0};
    cylinder(g, cc - up * H2, cc + up * H2, R, 0.035, yel_plain, 24);
    for (int e = 0; e < 2; ++e) cylinder(g, cc + up * (e ? H2 - 0.04 : -H2 + 0.012), cc + up * (e ? H2 - 0.012 : -H2 + 0.04), R + 0.002, 0.002, yel, 32);
    for (int e = 0; e < 2; ++e) {   // end bands, bolt rings
        double sy = e ? 1 : -1;
        ring(g, cc + up * (sy * (H2 - 0.05)), up, R + 0.004, 0.006, steel_p, 1, {0, 0, 0}, 28);
        for (int q = 0; q < 8; ++q) { double a = q * kPi / 4 + 0.2; V3 d{std::cos(a), 0, std::sin(a)}; rivet(g, cc + up * (sy * (H2 - 0.05)) + d * (R + 0.008), d, 0.005, steel_p, true); }
    }
    for (int e = 0; e < 2; ++e) {   // the mounting bands round the canister to the plate
        V3 c = cc + up * (e ? 0.09 : -0.09);
        ring(g, c, up, R + 0.006, 0.005, paint(rgb(40, 40, 40), 0.2, 0.3, 67), 1, {0, 0, 0}, 28);
        rbox(g, lerp3(c, bp, 0.5) + bn * 0.02, {1, 0, 0}, up, {0.03, 0.008, R * 0.5}, 0.3, steel_p);
    }
    {   // the window: glowing culture behind a riveted frame, and the crack seeping
        V3 out = norm(bn - up * dot(bn, up)), side = norm(cross(up, out));
        FrameFn fw = bent(cc + out * R, side, up, R);
        g.lit = 1;
        pad(g, fw, rrect(0.03, 0.12, 6), 0.002, 0.001, paint(green, 0, 0.05, 68), nullptr, 20);
        g.lit = 0;
        Sweep fr; fr.closed = true; fr.sides = 6; fr.r = [](double) { return 0.006; };
        for (int k = 0; k < 16; ++k) { auto p = rrect(0.034, 0.124, 6)(k * kPi / 8); fr.pts.push_back(fw(p.first, p.second, 0.003)); }
        sweep(g, fr, steel_p);
        for (int k = 0; k < 6; ++k) { auto p = rrect(0.036, 0.126, 6)(k * kPi / 3 + 0.3); rivet(g, fw(p.first, p.second, 0.008), out, 0.004, steel_p); }
        // the crack: a jagged dark line across the hazard paint, glowing ooze along it
        std::vector<V3> crack; double cy = 0.05;
        for (int k = 0; k <= 7; ++k) { double x = 0.045 + k * 0.012, y = cy + 0.02 * std::sin(k * 2.3) - k * 0.006; crack.push_back(fw(x * 0 + std::min(0.09, x), y, 0.0005)); }
        stitches(g, crack, [out](V3) { return out; }, 0.004, 0.006, rgb(20, 24, 14));
        g.lit = 1;
        for (int k = 1; k < 7; k += 2) ellipsoid(g, crack[size_t(k)] - up * 0.01, up, out, {0.004, 0.012, 0.004}, paint(rgb(130, 230, 60), 0, 0, 69), 0.2, 70 + k, 6, 5);
        g.lit = 0;
    }
    {   // valve with hand wheel and a pressure gauge on top
        V3 top = cc + up * H2;
        cylinder(g, top - up * 0.01, top + up * 0.05, 0.02, 0.004, steel_p, 12);
        ring(g, top + up * 0.055, up, 0.032, 0.004, paint(rgb(170, 40, 30), 0.4, 0.3, 71), 1, {0, 0, 0}, 20);
        for (int q = 0; q < 3; ++q) { double a = q * 2 * kPi / 3; tube(g, {top + up * 0.055, top + up * 0.055 + V3{std::cos(a), 0, std::sin(a)} * 0.03}, 0.003, steel_p, 6); }
        V3 gc = top + V3{0.05, 0.015, 0} + up * 0.0;
        cylinder(g, gc - bn * 0.0, gc + bn * 0.016, 0.022, 0.004, steel_p, 16);
        lens(g, gc + bn * 0.017, bn, 0.018, rgb(200, 210, 200), steel_p, false);
        rbox(g, gc + bn * 0.02 + V3{0.004, 0.004, 0}, norm(V3{1, 1, 0}), bn, {0.009, 0.0012, 0.0008}, 0.4, paint(rgb(180, 30, 30), 0, 0, 72));
    }
    // the hoses over the shoulders into chest ports
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1;
        V3 a0 = cc + up * (H2 - 0.02) + V3{sg * 0.07, 0, 0} + bn * 0.02;
        V3 port = T.at(0.66, sg * 0.32, 0.004), pn = T.normal(0.66, sg * 0.32, 0.004);
        g.on(A::kSpineB);
        cylinder(g, port - pn * 0.006, port + pn * 0.014, 0.03, 0.004, steel_p, 18);   // the port flange
        for (int q = 0; q < 5; ++q) { double a = q * 2 * kPi / 5; V3 tq = norm(cross(pn, {0, 1, 0})), bq = cross(pn, tq); rivet(g, port + pn * 0.015 + (tq * std::cos(a) + bq * std::sin(a)) * 0.022, pn, 0.0035, steel_p, true); }
        ellipsoid(g, port - pn * 0.004, norm(cross(pn, {0, 1, 0})), {0, 1, 0}, {0.042, 0.04, 0.012}, paint(rgb(140, 110, 74), 0, 0.3, 73 + s), 0.3, 74 + s, 12, 6);   // swollen flesh round it
        cylinder(g, port + pn * 0.012, port + pn * 0.035, 0.019, 0.003, steel_p, 14);
        g.skin();
        std::vector<V3> hp = {a0, a0 + up * 0.06 + bn * 0.03, T.at(0.99, sg * 2.1, 0.07), T.at(1.02, sg * 1.5, 0.06), T.at(0.93, sg * 0.9, 0.05), T.at(0.8, sg * 0.5, 0.06), port + pn * 0.07, port + pn * 0.035};
        hose(g, hp, 0.014, 0.016, 0.18, rub, 8);
        ring(g, port + pn * 0.04, pn, 0.018, 0.003, steel_p, 1, {0, 0, 0}, 16);
    }
    // the gas mask: rubber face piece, two green lenses in steel rims, a ribbed filter, head straps
    const Wrap& H = f.head;
    g.on(A::kHead);
    double hy0 = f.j[A::kHead].y;
    double tf = ty(H, hy0 + 0.06);
    Paint mask = paint(rgb(44, 46, 42), 0.15, 0.4, 81); mask.bare = rgb(80, 82, 76); mask.mottle = 0.18;
    pad(g, on_wrap(H, tf, 0, 0.006, 0.35), rrect(0.105, 0.078, 3), 0.009, 0.005, mask, nullptr, 28);
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1, te = ty(H, hy0 + 0.1), ae = sg * 0.4;
        lens(g, H.at(te, ae, 0.017, 0.35), H.normal(te, ae, 0.017, 0.35) * 0.8 + V3{0, 0, 0.2}, 0.024, green, steel_p, true);
    }
    double tfm = ty(H, hy0 + 0.02);
    V3 fc = H.at(tfm, 0, 0.014, 0.35), fn = norm(H.normal(tfm, 0, 0.014, 0.35) + V3{0, -0.35, 0});
    cylinder(g, fc, fc + fn * 0.03, 0.022, 0.004, mask, 16);
    Paint olive_p = metal(rgb(78, 84, 56), rgb(140, 140, 120), 0.4, 0.35, 82);
    cylinder(g, fc + fn * 0.026, fc + fn * 0.085, 0.036, 0.006, olive_p, 22);
    for (int q = 0; q < 4; ++q) ring(g, fc + fn * (0.035 + q * 0.013), fn, 0.037, 0.0025, olive_p, 1, {0, 0, 0}, 22);
    for (int q = 0; q < 7; ++q) { double a = q * 2 * kPi / 7; V3 tq = norm(cross(fn, {0, 1, 0})), bq = cross(fn, tq);
        rbox(g, fc + fn * 0.0855 + (tq * std::cos(a) + bq * std::sin(a)) * 0.02, tq, bq, {0.0035, 0.0035, 0.0012}, 1.0, paint(rgb(16, 16, 16), 0, 0, 83), 6, 4); }
    for (int s = 0; s < 2; ++s) { double sg = s ? -1 : 1; V3 vc = H.at(ty(H, hy0 + 0.025), sg * 0.75, 0.014, 0.35), vn = H.normal(ty(H, hy0 + 0.025), sg * 0.75, 0.014, 0.35);
        cylinder(g, vc, vc + vn * 0.018, 0.014, 0.003, mask, 12); }
    for (int k = 0; k < 2; ++k) {   // straps round the back of the head
        double t0 = ty(H, hy0 + (k ? 0.12 : 0.04)), t1 = ty(H, hy0 + (k ? 0.15 : 0.03));
        std::vector<std::pair<double, double>> p; for (int q = 0; q <= 10; ++q) { double a = 1.05 + q * (2 * kPi - 2.1) / 10; p.push_back({t0 + (t1 - t0) * std::sin(q * kPi / 10), a}); }
        strap(g, {&H, p, 0.007, 0.35}, 0.018, 0.004, rub, false);
        buckle(g, H.at(t0, 1.3, 0.013, 0.35), H.dir(1.3 + kPi / 2) * -1, H.normal(t0, 1.3, 0.013, 0.35), 0.018, buck);
    }
}

inline void mother(Gear& g, const Fit& f) {   // A: a hive of glowing pods along the spine and shoulders, a cracked containment collar
    const Wrap& T = f.torso;
    C core = rgb(150, 255, 80);
    Paint mound = paint(rgb(120, 88, 70), 0, 0.3, 91); mound.mottle = 0.3; mound.gore = 0.4; mound.blood = rgb(110, 30, 26);
    Paint memb = paint(rgb(150, 160, 84), 0, 0.25, 92); memb.mottle = 0.35; memb.freq = 30; memb.dirt = rgb(70, 50, 40);
    Paint vein = paint(rgb(86, 34, 52), 0, 0.2, 93); vein.mottle = 0.3;
    Paint lip = paint(rgb(160, 96, 84), 0, 0.3, 94); lip.mottle = 0.3;
    auto pod = [&](const Wrap& w, double t, double a, double size, uint32_t seed, int bone) {
        g.on(bone);
        V3 n = w.normal(t, a, 0), base = w.at(t, a, -0.004);
        V3 up = norm(n * 0.75 + V3{0, 0.45, 0}), tn = norm(cross(up, w.ax)); if (dot(tn, tn) < 0.5) tn = norm(cross(up, {1, 0, 0}));
        double h = 0.04 + hrand(int(seed), 1, 0, 9) * 0.03;
        ellipsoid(g, base, tn, n, {size * 1.25, size * 0.45, size * 1.25}, mound, 0.25, seed, 10, 6);
        V3 c = base + up * (size * 0.6 + h * 0.4);
        ellipsoid(g, c, tn, up, {size * 0.8, size * 1.15, size * 0.8}, memb, 0.18, seed + 1, 12, 8);
        V3 tip = c + up * (size * 0.95);
        g.lit = 1; ellipsoid(g, tip, tn, up, {size * 0.42, size * 0.3, size * 0.42}, paint(core, 0, 0, seed), 0.15, seed + 2, 8, 5); g.lit = 0;
        if (size > 0.035) ring(g, tip - up * (size * 0.08), up, size * 0.45, size * 0.12, lip, 1, {0, 0, 0}, 12);
    };
    // pods along the spine: a staggered double row, bigger in the middle, the odd one on the flanks
    int seed = 100;
    for (int i = 0; i < 12; ++i) {
        double t = 0.34 + 0.055 * i, a = kPi + (i % 2 ? 0.28 : -0.28) + 0.08 * std::sin(i * 1.7);
        double size = 0.032 + 0.022 * std::sin(kPi * (i + 1) / 13.0) + 0.006 * hrand(i, 2, 0, 3);
        pod(T, t, a, size, uint32_t(seed += 3), t > 0.55 ? A::kSpineB : A::kSpineA);
    }
    for (int i = 0; i < 3; ++i) pod(T, 0.5 + 0.12 * i, kPi + (i % 2 ? 0.75 : -0.8), 0.024, uint32_t(seed += 3), A::kSpineB);
    for (int s = 0; s < 2; ++s) {   // clusters on the shoulders
        const Wrap& Ar = f.arm[s];
        double atop = a_of(Ar, {0, 1, -0.3});
        for (int j = 0; j < 3; ++j) pod(Ar, 0.18 + 0.13 * j, atop + (j - 1) * 0.5, 0.026 - 0.003 * j, uint32_t(seed += 3), s ? A::kLShoulder : A::kRShoulder);
    }
    // veins between the pods, over the shoulders and down the flanks
    g.skin();
    for (int k = 0; k < 9; ++k) {
        double a0 = kPi + (k - 4) * 0.22, t0 = 0.3 + 0.07 * (k % 3);
        std::vector<std::pair<double, double>> p;
        for (int q = 0; q <= 6; ++q) p.push_back({t0 + q * (0.08 + 0.01 * (k % 2)), a0 + 0.35 * std::sin(q * 0.9 + k) * (k % 2 ? 1 : -1) + (a0 - kPi) * q * 0.3});
        Sweep v; v.pts = path_pts({&T, p, 0.001}, 0); v.sides = 6; v.r = [k](double s) { return 0.0055 - 0.0035 * s + 0.0008 * (k % 3); };
        sweep(g, v, vein);
    }
    // the containment collar, cracked open at the front, hinge at the back, status light, warning label, a broken chain
    g.on(A::kNeck);
    double cy = f.j[A::kNeck].y - 0.025, tcol = ty(f.head, cy);
    double rc = 0; for (int q = 0; q < 16; ++q) rc = std::max(rc, f.head.radius(std::clamp(tcol, 0.0, 0.2), q * kPi / 8));
    rc = std::max(rc, std::max(T.radius(1.0, 0), T.radius(1.0, kPi))) + 0.02;
    V3 cc{f.j[A::kNeck].x, cy, f.head.o.z};
    Paint steel_p = metal(rgb(92, 98, 100), rgb(170, 174, 176), 0.5, 0.45, 95);
    Sweep col; col.hw = 0.016; col.hh = 0.03; col.n = 5; col.sides = 14; col.caps = true;
    for (int q = 0; q <= 14; ++q) { double a = 0.42 + q * (2 * kPi - 0.84) / 14; col.pts.push_back(cc + V3{std::sin(a), 0, std::cos(a)} * rc); }
    col.up = [](double) { return V3{0, 1, 0}; };
    col.r = [](double s) { return (s < 0.04 || s > 0.96) ? 0.85 : 1.0; };
    sweep(g, col, steel_p);
    for (int q = 0; q < 10; ++q) { double a = 0.6 + q * (2 * kPi - 1.2) / 9; V3 d{std::sin(a), 0, std::cos(a)}; rivet(g, cc + d * (rc + 0.016) + V3{0, 0.017, 0}, d, 0.0045, steel_p, true); rivet(g, cc + d * (rc + 0.016) - V3{0, 0.017, 0}, d, 0.0045, steel_p, true); }
    cylinder(g, cc + V3{0, -0.035, -(rc + 0.02)}, cc + V3{0, 0.035, -(rc + 0.02)}, 0.012, 0.003, steel_p, 12);   // hinge
    {   // status light housing and label on the right side
        V3 d = norm(V3{0.95, 0, 0.3}), p = cc + d * (rc + 0.02);
        rbox(g, p, norm(cross({0, 1, 0}, d)), {0, 1, 0}, {0.02, 0.016, 0.012}, 0.3, paint(rgb(40, 40, 42), 0.3, 0.3, 96));
        g.lit = 1; ellipsoid(g, p + d * 0.012, norm(cross({0, 1, 0}, d)), {0, 1, 0}, {0.007, 0.007, 0.004}, paint(rgb(255, 40, 30), 0, 0, 97), 0, 1, 8, 5); g.lit = 0;
        V3 d2 = norm(V3{-0.9, 0, 0.45});
        FrameFn lf = flat(cc + d2 * (rc + 0.0165), norm(cross({0, 1, 0}, d2)) * -1, {0, 1, 0});
        Paint lab = paint(rgb(214, 172, 36), 0.3, 0.4, 98); lab.stripe_w = 0.012; lab.stripe = rgb(30, 28, 24); lab.stripe_dir = norm(V3{1, 1, 1});
        pad(g, lf, rrect(0.022, 0.012, 6), 0.001, 0.0005, lab, nullptr, 16);
        // the jagged broken ends at the front: a bent tongue and a chain hanging off it
        V3 e0 = cc + V3{std::sin(0.42), 0, std::cos(0.42)} * rc;
        chain(g, e0 + V3{0, -0.03, 0.01}, {0.1, -1, 0.25}, {1, 0, 0}, 5, 0.016, metal(rgb(100, 100, 100), rgb(170, 170, 170), 0.4, 0.5, 99));
    }
    // tendrils trailing from the lower back
    g.on(A::kHipRoot);
    for (int k = 0; k < 3; ++k) {
        double a = kPi + (k - 1) * 0.35;
        V3 p0 = T.at(0.3, a, -0.01), n = T.normal(0.3, a, 0);
        Sweep s; s.sides = 8;
        s.pts = {p0, p0 + n * 0.06 + V3{0, -0.06, 0}, p0 + n * 0.12 + V3{(k - 1) * 0.06, -0.22, 0}, p0 + n * 0.16 + V3{(k - 1) * 0.1, -0.42, 0.02}, p0 + n * 0.14 + V3{(k - 1) * 0.14, -0.56 + 0.04 * k, 0.07}};
        s.r = [k](double t) { return 0.022 * (1 - t) + 0.003 + 0.003 * std::sin(t * 30 + k) * (1 - t); };
        sweep(g, s, mound);
    }
}

// a riot helmet / hard hat / welded dome: tlo per angle as heights over the head bone, front and back
inline std::function<double(double)> helm_edge(const Fit& f, double front_dy, double side_dy, double back_dy) {
    const Wrap* H = &f.head; double hy = f.j[A::kHead].y;
    return [=](double a) {
        double c = std::cos(a);
        double dy = c >= 0 ? side_dy + (front_dy - side_dy) * c * c : side_dy + (back_dy - side_dy) * c * c;
        return ty(*H, hy + dy);
    };
}

// plate carrier (Sergeant): front and back plates in a cover, cummerbund, shoulder straps, webbing, pouches
inline void plate_carrier(Gear& g, const Fit& f, const Paint& cov, const Paint& web, const Paint& buck, double plate_off) {
    const Wrap& T = f.torso;
    for (int s = 0; s < 2; ++s) {
        g.on(A::kSpineB);
        double ac = s ? kPi : 0;
        auto o = poly({{-0.15, -0.16}, {0.15, -0.16}, {0.16, 0.08}, {0.09, 0.15}, {-0.09, 0.15}, {-0.16, 0.08}});
        pad(g, on_wrap(T, 0.6, ac, plate_off, 0.4), o, 0.026, 0.008, cov, nullptr, 28);
        // webbing rows with bar-tacks
        for (int r = 0; r < 3; ++r) {
            double y = -0.13 + r * 0.03;
            pad(g, on_wrap(T, 0.6 + y / T.len, ac, plate_off + 0.026, 0.4), rrect(0.14, 0.0085, 6), 0.0025, 0.001, web, nullptr, 16);
            for (int q = 0; q < 6; ++q) {
                double x = -0.12 + q * 0.048;
                FrameFn F = on_wrap(T, 0.6, ac, plate_off + 0.0285, 0.4);
                stitches(g, {F(x, y - 0.007, 0.0005), F(x, y + 0.007, 0.0005)}, [&](V3) { return T.normal(0.6, ac, plate_off); }, 0.004, 0.003, rgb(30, 30, 30));
            }
        }
    }
    g.skin();
    std::vector<std::pair<double, double>> belt; for (int k = 0; k < 16; ++k) belt.push_back({0.33, k * kPi / 8});
    strap(g, {&T, belt, 0.01, 0.4}, 0.11, 0.012, cov, true);
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1;
        std::vector<std::pair<double, double>> p = {{0.72, sg * 0.42}, {0.88, sg * 0.55}, {1.0, sg * 0.95}, {1.02, sg * 1.6}, {0.97, sg * 2.2}, {0.86, sg * 2.62}, {0.72, sg * 2.75}};
        strap(g, {&T, p, plate_off + 0.004, 0.4}, 0.06, 0.012, cov, false);
        buckle(g, T.at(0.84, sg * 0.5, plate_off + 0.018, 0.4), {0, 1, 0}, T.normal(0.84, sg * 0.5, plate_off, 0.4), 0.03, buck);
    }
}

inline void sergeant(Gear& g, const Fit& f) {   // B: riot helmet with a cracked visor, shoulder guards, riot-shield arm plate, carrier with collar
    const Wrap& T = f.torso; const Wrap& H = f.head;
    double hy = f.j[A::kHead].y;
    Paint shell = metal(rgb(30, 34, 40), rgb(96, 100, 106), 0.4, 0.35, 111); shell.mottle = 0.1;
    Paint cov = cloth(rgb(36, 40, 44), 0.4, 112, 0.25); cov.mottle = 0.16;
    Paint web = cloth(rgb(28, 30, 32), 0.3, 113);
    Paint buck = metal(rgb(50, 52, 54), rgb(140, 140, 140), 0.4, 0.3, 114);
    Paint steel_p = metal(rgb(120, 124, 128), rgb(180, 184, 188), 0.3, 0.45, 115);
    Paint poly_p = paint(rgb(150, 166, 172), 0.15, 0.3, 116); poly_p.mottle = 0.08; poly_p.bare = rgb(200, 206, 210);
    Paint visor_p = paint(rgb(40, 50, 58), 0.1, 0.12, 126); visor_p.mottle = 0.12; visor_p.bare = rgb(150, 170, 180);
    // helmet: shell over a padded liner, a neck guard, vents, a visor down over the face
    g.on(A::kHead);
    band(g, H, helm_edge(f, 0.125, 0.07, 0.0), nullptr, 0.02, 0.009, shell, 0.65, 40, true);
    g.clip(H, 0.02, 0.65, helm_edge(f, 0.125, 0.07, 0.0));
    for (int q = 0; q < 3; ++q) {   // vents on top
        double a = (q - 1) * 0.5;
        pad(g, on_wrap(H, 0.88, a + kPi, 0.029, 0.65), rrect(0.012, 0.005, 6), 0.0015, 0.0007, paint(rgb(14, 14, 16), 0, 0, 117), nullptr, 12);
    }
    pad(g, on_wrap(H, ty(H, hy - 0.005), kPi, 0.03, 0.5), torn(rrect(0.1, 0.035, 4), -kPi / 2, 0.6, 0.12, 118), 0.006, 0.003, cov, nullptr, 28);
    {
        double tv = ty(H, hy + 0.06), Rv = H.radius_s(tv, 0, 0.65) + 0.036;
        V3 vc = H.at(tv, 0, 0.036, 0.65);
        FrameFn fv0 = bent(vc, {1, 0, 0}, norm(V3{0, 1, -0.22}), Rv);
        FrameFn fv = [fv0](double x, double y, double h) { return fv0(x, y, h + 0.25 * (0.07 - y) * (0.07 - y)); };
        auto vo = poly({{-0.1, -0.06}, {0.04, -0.072}, {0.07, -0.05}, {0.1, -0.04}, {0.105, 0.07}, {-0.105, 0.07}});   // a chunk gone at the lower right
        g.lit = 0;
        pad(g, fv, vo, 0.004, 0.002, visor_p, nullptr, 28);
        Sweep gk; gk.sides = 8; gk.r = [](double) { return 0.005; };
        for (int k = 0; k <= 8; ++k) gk.pts.push_back(fv(-0.106 + k * 0.0265, 0.07, 0.004));
        sweep(g, gk, paint(rgb(20, 20, 20), 0.1, 0.3, 119));
        std::vector<V3> c1 = {fv(0.06, -0.045, 0.0055), fv(0.03, -0.02, 0.0055), fv(0.035, 0.005, 0.0055), fv(0.0, 0.025, 0.0055), fv(-0.03, 0.03, 0.0055), fv(-0.06, 0.055, 0.0055)};
        std::vector<V3> c2 = {fv(0.035, 0.005, 0.0055), fv(0.07, 0.02, 0.0055), fv(0.09, 0.045, 0.0055)};
        V3 vn = norm(fv(0, 0, 1) - fv(0, 0, 0));
        stitches(g, c1, [vn](V3) { return vn; }, 0.0035, 0.0045, rgb(220, 226, 230));
        stitches(g, c2, [vn](V3) { return vn; }, 0.0035, 0.0045, rgb(220, 226, 230));
        for (int s = 0; s < 2; ++s) {   // hinge pivots
            double a = (s ? -1 : 1) * 1.45, th = ty(H, hy + 0.08);
            V3 p = H.at(th, a, 0.03, 0.65), n = H.normal(th, a, 0.03, 0.65);
            cylinder(g, p - n * 0.002, p + n * 0.01, 0.018, 0.004, shell, 16);
            rivet(g, p + n * 0.01, n, 0.006, steel_p, true);
        }
    }
    // the carrier with its high collar
    plate_carrier(g, f, cov, web, buck, 0.016);
    g.skin();
    band(g, T, K(0.9), K(1.0), 0.02, 0.012, cov, 0.3, 28);
    g.on(A::kSpineB);
    for (int q = 0; q < 3; ++q) {   // magazine pouches and the radio
        double x = -0.075 + q * 0.075;
        FrameFn F = on_wrap(T, 0.6, 0, 0.042, 0.4);
        V3 c = F(x, -0.085, 0.022), n = norm(F(x, -0.085, 1) - F(x, -0.085, 0));
        rbox(g, c, {1, 0, 0}, {0, 1, 0}, {0.03, 0.055, 0.02}, 0.3, cov);
        V3 fc = c + V3{0, 0.04, 0} + n * 0.02;
        pad(g, flat(fc, {1, 0, 0}, norm(V3{0, 1, 0} - n * 0.3)), rrect(0.031, 0.02, 5), 0.004, 0.002, web, nullptr, 16);
        rivet(g, fc + n * 0.005 - V3{0, 0.012, 0}, n, 0.0045, buck);
    }
    {
        FrameFn F = on_wrap(T, 0.66, -0.55, 0.042, 0.4);
        V3 c = F(0, 0.0, 0.02), n = norm(F(0, 0, 1) - F(0, 0, 0));
        rbox(g, c, norm(T.dir(-0.55 + kPi / 2)), {0, 1, 0}, {0.026, 0.05, 0.018}, 0.3, paint(rgb(40, 42, 40), 0.3, 0.3, 120));
        tube(g, {c + V3{0.012, 0.05, 0}, c + V3{0.014, 0.12, -0.005}, c + V3{0.02, 0.2, -0.02}, c + V3{0.03, 0.27, -0.05}}, 0.0035, paint(rgb(20, 20, 20), 0, 0.2, 121), 6);
        Sweep cord; cord.sides = 6; cord.r = [](double) { return 0.0035; };
        for (int k = 0; k <= 24; ++k) { double a = k * 0.9; cord.pts.push_back(c + V3{-0.02, 0.0, 0} + V3{-0.004 * k, 0.012 * std::sin(a), 0.012 * std::cos(a)} + n * 0.02 + V3{0, 0.006 * k, 0}); }
        sweep(g, cord, paint(rgb(20, 20, 20), 0, 0.2, 122));
        rbox(g, c + V3{-0.11, 0.15, 0} + n * 0.02, {1, 0, 0}, {0, 1, 0}, {0.016, 0.026, 0.012}, 0.35, paint(rgb(30, 30, 30), 0.3, 0.3, 123));   // the hand mic on the strap
    }
    // shoulder guards: three overlapping lames, riveted, strapped round the arm
    for (int i = 0; i < 2; ++i) {
        const Wrap& Ar = f.arm[i];
        g.on(i ? A::kLShoulder : A::kRShoulder);
        double atop = a_of(Ar, {0, 1, 0.1});
        for (int j = 0; j < 3; ++j) {
            double t = 0.2 + 0.15 * j, off = 0.022 - 0.004 * j;
            pad(g, on_wrap(Ar, t, atop, off, 0.5), rrect(0.11 - 0.012 * j, 0.052, 4), 0.008, 0.004, shell, nullptr, 30);
            for (int s = 0; s < 2; ++s) { double x = (s ? -1 : 1) * (0.085 - 0.012 * j); FrameFn F = on_wrap(Ar, t, atop, off, 0.5); rivet(g, F(x, 0.02, 0.008), norm(F(x, 0.02, 1) - F(x, 0.02, 0)), 0.004, steel_p); }
        }
        std::vector<std::pair<double, double>> loop; for (int k = 0; k < 12; ++k) loop.push_back({0.72, k * kPi / 6});
        g.skin();
        strap(g, {&Ar, loop, 0.008, 0.5}, 0.028, 0.005, web, true);
        double ab = a_of(Ar, {0, 0, 1});
        buckle(g, Ar.at(0.72, ab, 0.016, 0.5), Ar.ax, Ar.normal(0.72, ab, 0.016, 0.5), 0.028, buck);
    }
    // the riot shield strapped on the left forearm (outer side)
    const Wrap& F = f.fore[1];
    g.on(A::kLElbow);
    double ao = a_of(F, {-1, 0.25, 0.15}), tcs = 0.55;
    V3 sc = F.at(tcs, ao, 0.035), sn = F.normal(tcs, ao, 0.035), sx = norm(cross(F.ax, sn));
    FrameFn fs = bent(sc, sx, F.ax * -1, 0.3);
    auto so = rrect(0.15, 0.27, 4);
    pad(g, fs, so, 0.009, 0.004, poly_p, [](double x, double y) { return 0.0012 * std::exp(-((x - 0.05) * (x - 0.05) + (y + 0.08) * (y + 0.08)) / 0.0015); }, 40);
    Sweep rim; rim.closed = true; rim.sides = 8; rim.r = [](double) { return 0.0065; };
    for (int k = 0; k < 28; ++k) { auto p = so(k * 2 * kPi / 28); rim.pts.push_back(fs(p.first * 0.985, p.second * 0.985, 0.0045)); }
    sweep(g, rim, paint(rgb(22, 22, 22), 0.1, 0.35, 124));
    pad(g, fs, rrect(0.13, 0.022, 8), 0.0105, 0.001, paint(rgb(220, 220, 214), 0.3, 0.3, 125), nullptr, 24);   // the white band
    std::vector<V3> sc1 = {fs(-0.08, 0.15, 0.0095), fs(-0.05, 0.1, 0.0095), fs(-0.06, 0.06, 0.0095), fs(-0.02, 0.02, 0.0095)};
    stitches(g, sc1, [&](V3) { return sn; }, 0.003, 0.004, rgb(230, 236, 240));
    for (int k = 0; k < 2; ++k) {
        double t = 0.3 + 0.42 * k;
        std::vector<std::pair<double, double>> loop; for (int q = 0; q < 12; ++q) loop.push_back({t, q * kPi / 6});
        strap(g, {&F, loop, 0.006, 0.5}, 0.03, 0.005, web, true);
        double ab = ao + kPi;
        buckle(g, F.at(t, ab, 0.013, 0.5), F.ax, F.normal(t, ab, 0.013, 0.5), 0.03, buck);
        for (int s = 0; s < 2; ++s) { V3 p = fs((s ? -1 : 1) * 0.04, (0.55 - t) * F.len, 0.009); rivet(g, p, sn, 0.005, steel_p, true); }
    }
}

inline void breacher(Gear& g, const Fit& f) {   // A: welded breaching face plate (one glowing slit), heavy plates, a door ram fused to the right arm
    const Wrap& T = f.torso; const Wrap& H = f.head;
    double hy = f.j[A::kHead].y;
    Paint plate = metal(rgb(86, 84, 80), rgb(150, 148, 142), 0.5, 0.5, 131); plate.dirt = rgb(70, 40, 24); plate.grime = 0.5; plate.mottle = 0.22;
    Paint rusty = metal(rgb(112, 64, 38), rgb(150, 140, 130), 0.3, 0.45, 132); rusty.mottle = 0.3;
    Paint dark = metal(rgb(48, 50, 52), rgb(130, 132, 134), 0.45, 0.4, 133);
    Paint leather_p = paint(rgb(60, 42, 28), 0.2, 0.45, 134);
    Paint buck = metal(rgb(70, 70, 70), rgb(160, 160, 160), 0.4, 0.4, 135);
    Paint hz = metal(rgb(206, 164, 34), rgb(120, 116, 110), 0.55, 0.5, 136); hz.stripe_w = 0.05; hz.stripe = rgb(26, 24, 22);
    auto dents = [](uint32_t seed) {
        return [seed](double x, double y) { double d = 0; for (int i = 0; i < 4; ++i) { double cx = (hrand(i, 0, 0, seed) - 0.5) * 0.2, cy = (hrand(i, 1, 0, seed) - 0.5) * 0.2; d += 0.004 * std::exp(-((x - cx) * (x - cx) + (y - cy) * (y - cy)) / 0.0009); } return d; };
    };
    // the welded helmet and face plate
    g.on(A::kHead);
    g.clip(H, 0.018, 0.55, helm_edge(f, 0.01, -0.01, -0.03));
    band(g, H, helm_edge(f, 0.01, -0.01, -0.03), nullptr, 0.018, 0.012, plate, 0.55, 40, true, [](double t, double a) { return 0.003 * std::exp(-((t - 0.8) * (t - 0.8) / 0.01 + (a - 2.2) * (a - 2.2) / 0.1)); });
    double ts = ty(H, hy + 0.1), Rf = H.radius_s(ts, 0, 0.55) + 0.03;
    V3 fc = H.at(ts, 0, 0.03, 0.55);
    FrameFn ff = bent(fc, {1, 0, 0}, {0, 1, 0}, Rf);
    pad(g, ff, [](double u) { auto p = rrect(0.1, 0.045, 4)(u); return std::make_pair(p.first, p.second + 0.055); }, 0.014, 0.004, plate, nullptr, 32);   // brow
    pad(g, ff, [](double u) { auto p = rrect(0.092, 0.058, 4)(u); return std::make_pair(p.first, p.second - 0.07); }, 0.016, 0.005, plate, dents(137), 32);   // jaw
    g.lit = 1; pad(g, bent(fc, {1, 0, 0}, {0, 1, 0}, Rf), rrect(0.075, 0.009, 6), 0.002, 0.001, paint(rgb(255, 150, 50), 0, 0, 138), nullptr, 20); g.lit = 0;
    V3 fn = norm(ff(0, 0, 1) - ff(0, 0, 0));
    std::vector<V3> seam1, seam2;
    for (int k = 0; k <= 10; ++k) { double x = -0.095 + k * 0.019; seam1.push_back(ff(x, 0.1, 0.012)); seam2.push_back(ff(x, -0.126, 0.014)); }
    weld(g, seam1, [fn](V3) { return fn; }, 0.006, 139); weld(g, seam2, [fn](V3) { return fn; }, 0.006, 140);
    for (int s = 0; s < 2; ++s) for (int k = 0; k < 3; ++k) { double x = (s ? -1 : 1) * 0.085, y = -0.13 + k * 0.035; V3 p = ff(x, y, 0.016); rivet(g, p, fn, 0.006, rusty, true); }
    ring(g, H.o + H.ax * (H.len + 0.04), {1, 0, 0}, 0.018, 0.005, dark, 1, {0, 1, 0}, 16);   // lifting eye
    // heavy plates: chest, back, belly lames, gorget, riveted, welded, dented
    for (int s = 0; s < 2; ++s) {
        g.on(A::kSpineB);
        double ac = s ? kPi : 0;
        auto o = poly({{-0.17, -0.12}, {0.17, -0.12}, {0.18, 0.06}, {0.11, 0.15}, {-0.11, 0.15}, {-0.18, 0.06}});
        pad(g, on_wrap(T, 0.63, ac, 0.02, 0.4), o, 0.032, 0.01, s ? rusty : plate, dents(141 + s), 28);
        FrameFn F = on_wrap(T, 0.63, ac, 0.02, 0.4);
        for (int k = 0; k < 6; ++k) { auto p = o(k * kPi / 3 + 0.5); V3 q = F(p.first * 0.85, p.second * 0.85, 0.03); rivet(g, q, norm(F(p.first * 0.85, p.second * 0.85, 1) - F(p.first * 0.85, p.second * 0.85, 0)), 0.007, rusty, true); }
        if (!s) pad(g, on_wrap(T, 0.63, 0, 0.052, 0.4), rrect(0.06, 0.012, 6), 0.002, 0.001, hz, nullptr, 20);
    }
    for (int j = 0; j < 3; ++j) {
        g.on(A::kSpineA);
        double t = 0.43 - 0.1 * j;
        pad(g, on_wrap(T, t, 0, 0.022 + 0.004 * j, 0.3), rrect(0.15 - 0.01 * j, 0.045, 4), 0.012, 0.005, plate, dents(150 + j), 28);
        FrameFn F = on_wrap(T, t, 0, 0.022 + 0.004 * j, 0.3);
        for (int s = 0; s < 2; ++s) rivet(g, F((s ? -1 : 1) * 0.12, 0.0, 0.012), norm(F(0.12, 0, 1) - F(0.12, 0, 0)), 0.006, rusty, true);
    }
    g.on(A::kSpineB);
    band(g, T, K(0.88), K(1.02), 0.028, 0.02, plate, 0.35, 32);
    rivet_row(g, T, 0.05, {0.95, -1.0}, {0.95, 1.0}, 5, 0.006, rusty, true, 0.35);
    // straps holding them: leather over the shoulders, side buckles
    g.skin();
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1;
        std::vector<std::pair<double, double>> p = {{0.76, sg * 0.5}, {0.92, sg * 0.75}, {1.0, sg * 1.2}, {1.0, sg * 1.8}, {0.92, sg * 2.4}, {0.76, sg * 2.65}};
        strap(g, {&T, p, 0.054, 0.4}, 0.05, 0.008, leather_p, false);
        std::vector<std::pair<double, double>> side = {{0.55, sg * 1.05}, {0.55, sg * 1.35}, {0.55, sg * 1.62}, {0.55, sg * 1.9}, {0.55, sg * 2.1}};
        strap(g, {&T, side, 0.02, 0.3}, 0.04, 0.007, leather_p, false);
        buckle(g, T.at(0.55, sg * 1.5, 0.028, 0.3), {0, 0, 1}, T.normal(0.55, sg * 1.5, 0.028, 0.3), 0.04, buck);
    }
    // pauldrons: big stacked lames with a ridge
    for (int i = 0; i < 2; ++i) {
        const Wrap& Ar = f.arm[i];
        g.on(i ? A::kLShoulder : A::kRShoulder);
        double atop = a_of(Ar, {0, 1, 0});
        for (int j = 0; j < 3; ++j) {
            double t = 0.16 + 0.16 * j, off = 0.03 - 0.005 * j;
            pad(g, on_wrap(Ar, t, atop, off, 0.5), rrect(0.125 - 0.015 * j, 0.06, 4), 0.012, 0.005, j ? rusty : plate, dents(160 + uint32_t(i * 3 + j)), 30);
            rivet_row(g, Ar, off + 0.012, {t - 0.02, atop - 0.95 + 0.1 * j}, {t - 0.02, atop + 0.95 - 0.1 * j}, 4, 0.0055, rusty, true, 0.5);
        }
        Sweep rid; rid.sides = 8; rid.r = [](double s) { return 0.009 * (0.6 + 0.4 * std::sin(s * kPi)); };
        for (int k = 0; k <= 6; ++k) rid.pts.push_back(Ar.at(0.05 + k * 0.06, atop, 0.045, 0.5));
        sweep(g, rid, plate);
    }
    // the door ram, fused to the right forearm: brackets round the arm, a dented striking face, handles, stencil band
    const Wrap& F = f.fore[0];
    g.on(A::kRElbow);
    double ao = a_of(F, {0.3, 0.9, 0.2});
    V3 n0 = F.dir(ao);
    double rr = 0.062, base_r = F.radius(0.5, ao);
    V3 a0 = F.o + F.ax * (0.05 * F.len) + n0 * (base_r + rr + 0.01), a1 = a0 + F.ax * 0.56;
    cylinder(g, a0, a1, rr, 0.01, dark, 24);
    cylinder(g, a1 - F.ax * 0.01, a1 + F.ax * 0.035, rr + 0.016, 0.008, plate, 24);
    for (int q = 0; q < 8; ++q) { double a = q * kPi / 4; V3 d = n0 * std::cos(a) + cross(F.ax, n0) * std::sin(a); rivet(g, a1 + F.ax * 0.035 + d * (rr + 0.004), F.ax, 0.006, rusty, true); }
    {   // stencil band
        Paint hb = hz; hb.stripe_dir = norm(F.ax + n0);
        cylinder(g, a1 - F.ax * 0.12, a1 - F.ax * 0.05, rr + 0.002, 0.002, hb, 24);
    }
    for (int k = 0; k < 2; ++k) {
        double t = 0.28 + 0.45 * k;
        band(g, F, K(t - 0.06), K(t + 0.06), 0.006, 0.012, plate, 0.4, 24);
        V3 b0 = F.at(t, ao, 0.018), b1 = a0 + F.ax * (t * F.len - 0.05 * F.len) - n0 * rr * 0.8;
        rbox(g, lerp3(b0, b1, 0.5), F.ax, n0, {0.03, std::sqrt(dot(b1 - b0, b1 - b0)) * 0.5 + 0.006, 0.02}, 0.3, plate);
        weld(g, {b1 - F.ax * 0.03, b1 + F.ax * 0.03}, [n0](V3) { return n0; }, 0.005, 170 + uint32_t(k));
        // flesh swelling over the bracket
        ellipsoid(g, F.at(t + 0.08, ao + 0.9, 0.004), F.ax, F.dir(ao + 0.9), {0.03, 0.012, 0.025}, paint(rgb(140, 76, 66), 0, 0.3, 172 + k), 0.3, 173 + k, 10, 6);
    }
    for (int k = 0; k < 2; ++k) {   // handles
        V3 h0 = a0 + F.ax * (0.12 + 0.24 * k) + n0 * (rr), h1 = h0 + F.ax * 0.11;
        tube(g, {h0, h0 + n0 * 0.06, h1 + n0 * 0.06, h1}, 0.008, dark, 8);
    }
    // knee plates
    for (int i = 0; i < 2; ++i) {
        const Wrap& S = f.shin[i];
        g.on(i ? A::kLKnee : A::kRKnee);
        pad(g, on_wrap(S, 0.06, 0, 0.012, 0.3), rrect(0.07, 0.075, 4), 0.014, 0.006, plate, dents(180 + uint32_t(i)), 28);
        g.skin();
        std::vector<std::pair<double, double>> loop; for (int k = 0; k < 12; ++k) loop.push_back({0.18, k * kPi / 6});
        strap(g, {&S, loop, 0.008, 0.4}, 0.03, 0.005, leather_p, true);
    }
}

inline void colonel(Gear& g, const Fit& f) {   // B: improvised power armour: pauldrons with rebar spikes, a red-optic visor, a gorget
    const Wrap& T = f.torso; const Wrap& H = f.head;
    double hy = f.j[A::kHead].y;
    Paint arm = metal(rgb(70, 62, 54), rgb(150, 140, 126), 0.5, 0.45, 191); arm.mottle = 0.2;
    Paint red_p = metal(rgb(120, 34, 28), rgb(150, 130, 120), 0.5, 0.4, 192);
    Paint dark = metal(rgb(30, 30, 32), rgb(100, 100, 104), 0.35, 0.35, 193);
    Paint rebar = metal(rgb(102, 58, 34), rgb(150, 110, 80), 0.3, 0.5, 194); rebar.mottle = 0.35;
    Paint steel_p = metal(rgb(120, 124, 128), rgb(180, 184, 188), 0.3, 0.45, 195);
    Paint gold_p = metal(rgb(200, 164, 64), rgb(240, 220, 150), 0.25, 0.2, 196);
    Paint leather_p = paint(rgb(64, 44, 30), 0.2, 0.45, 197);
    auto dents = [](uint32_t seed) {
        return [seed](double x, double y) { double d = 0; for (int i = 0; i < 3; ++i) { double cx = (hrand(i, 0, 0, seed) - 0.5) * 0.2, cy = (hrand(i, 1, 0, seed) - 0.5) * 0.2; d += 0.004 * std::exp(-((x - cx) * (x - cx) + (y - cy) * (y - cy)) / 0.0012); } return d; };
    };
    // helmet with the visor slab, red optics, ear cans and a red crest
    g.on(A::kHead);
    band(g, H, helm_edge(f, 0.13, 0.0, -0.02), nullptr, 0.022, 0.012, arm, 0.6, 34, true);
    g.clip(H, 0.022, 0.6, helm_edge(f, 0.13, 0.0, -0.02));
    double tv = ty(H, hy + 0.1), Rv = H.radius_s(tv, 0, 0.6) + 0.036;
    FrameFn fv = bent(H.at(tv, 0, 0.036, 0.6), {1, 0, 0}, {0, 1, 0}, Rv);
    pad(g, fv, rrect(0.1, 0.03, 4), 0.02, 0.006, dark, nullptr, 28);
    V3 vn = norm(fv(0, 0, 1) - fv(0, 0, 0));
    for (int s = 0; s < 2; ++s) {
        double x = (s ? -1 : 1) * 0.042;
        V3 p = fv(x, 0.0, 0.02), n = norm(fv(x, 0, 1) - fv(x, 0, 0));
        lens(g, p, n, 0.017, rgb(255, 40, 30), steel_p, true);
    }
    pad(g, bent(H.at(ty(H, hy + 0.02), 0, 0.03, 0.6), {1, 0, 0}, {0, 1, 0}, Rv), rrect(0.075, 0.045, 4), 0.012, 0.005, arm, dents(198), 28);   // jaw guard
    for (int q = 0; q < 5; ++q) pad(g, bent(H.at(ty(H, hy + 0.02), 0, 0.042, 0.6), {1, 0, 0}, {0, 1, 0}, Rv), [q](double u) { auto p = rrect(0.004, 0.03, 6)(u); return std::make_pair(p.first + (q - 2) * 0.022, p.second); }, 0.002, 0.001, paint(rgb(14, 14, 14), 0, 0, 199), nullptr, 10);
    for (int s = 0; s < 2; ++s) {
        double a = (s ? -1 : 1) * kPi / 2, te = ty(H, hy + 0.06);
        V3 p = H.at(te, a, 0.034, 0.6), n = H.normal(te, a, 0.034, 0.6);
        cylinder(g, p - n * 0.004, p + n * 0.02, 0.03, 0.006, arm, 18);
        ring(g, p + n * 0.02, n, 0.028, 0.004, steel_p, 1, {0, 0, 0}, 18);
        if (s) tube(g, {p + n * 0.02, p + n * 0.03 + V3{0, 0.1, -0.03}, p + n * 0.035 + V3{0, 0.2, -0.08}}, 0.003, dark, 6);
    }
    {
        Sweep crest; crest.sides = 10; crest.hw = 0.009; crest.hh = 0.012; crest.n = 4; crest.up = [](double) { return V3{0, 1, 0}; };
        for (int k = 0; k <= 8; ++k) { double a = k <= 4 ? 0 : kPi, t = k <= 4 ? 0.62 + k * 0.095 : 1.0 - (k - 4) * 0.095; crest.pts.push_back(H.at(std::min(t, 0.99), a, 0.036, 0.6)); }
        crest.r = [](double s) { return 0.8 + 0.2 * std::sin(s * kPi); };
        sweep(g, crest, red_p);
    }
    // gorget: two stacked rings, riveted
    g.on(A::kSpineB);
    band(g, T, K(0.85), K(0.94), 0.03, 0.016, arm, 0.35, 26);
    band(g, T, K(0.92), K(1.03), 0.024, 0.016, red_p, 0.35, 26);
    rivet_row(g, T, 0.046, {0.895, -1.2}, {0.895, 1.2}, 7, 0.005, steel_p, true, 0.35);
    // chest plate with a ridge and insignia; abdomen lames; back plate with the power pack
    auto chest = poly({{-0.18, -0.13}, {0.18, -0.13}, {0.2, 0.07}, {0.12, 0.16}, {-0.12, 0.16}, {-0.2, 0.07}});
    pad(g, on_wrap(T, 0.63, 0, 0.022, 0.4), chest, 0.04, 0.012, arm, dents(201), 28);
    {
        Sweep rid; rid.sides = 8; rid.r = [](double s) { return 0.01 * (0.5 + 0.5 * std::sin(s * kPi)); };
        for (int k = 0; k <= 6; ++k) rid.pts.push_back(T.at(0.45 + k * 0.06, 0, 0.06, 0.4));
        sweep(g, rid, arm);
        FrameFn F = on_wrap(T, 0.63, 0, 0.062, 0.4);
        for (int k = 0; k < 2; ++k) {   // stars
            std::vector<std::pair<double, double>> st;
            for (int q = 0; q < 10; ++q) { double a = kPi / 2 + q * kPi / 5, r = q % 2 ? 0.006 : 0.015; st.push_back({std::cos(a) * r, std::sin(a) * r}); }
            FrameFn S = [F, k](double x, double y, double h) { return F(x - 0.11 + k * 0.035, y + 0.09, h); };
            Outline so = [st](double u) {   // star outline by interpolating the polygon in angle
                double a = u - kPi / 2; int i = int(std::floor(a / (kPi / 5))); double fr = a / (kPi / 5) - i;
                auto p0 = st[size_t(((i % 10) + 10) % 10)], p1 = st[size_t((((i + 1) % 10) + 10) % 10)];
                return std::make_pair(p0.first + (p1.first - p0.first) * fr, p0.second + (p1.second - p0.second) * fr);
            };
            pad(g, S, so, 0.002, 0.0008, gold_p, nullptr, 30);
        }
        for (int k = 0; k < 3; ++k) {   // ribbon bar
            C c3[3] = {rgb(150, 30, 30), rgb(40, 60, 140), rgb(200, 170, 60)};
            pad(g, [F, k](double x, double y, double h) { return F(x + 0.07 + k * 0.022, y + 0.1, h); }, rrect(0.01, 0.006, 6), 0.004, 0.0015, paint(c3[k], 0.2, 0.2, 202 + uint32_t(k)), nullptr, 14);
        }
        for (int k = 0; k < 6; ++k) { auto p = chest(k * kPi / 3 + 0.5); V3 q = F(p.first * 0.85, p.second * 0.85, -0.002); rivet(g, q, norm(F(p.first * 0.85, p.second * 0.85, 1) - F(p.first * 0.85, p.second * 0.85, 0)), 0.007, steel_p, true); }
    }
    pad(g, on_wrap(T, 0.62, kPi, 0.022, 0.4), rrect(0.17, 0.15, 4), 0.034, 0.01, arm, dents(205), 28);
    for (int j = 0; j < 3; ++j) {
        g.on(A::kSpineA);
        double t = 0.42 - 0.095 * j;
        pad(g, on_wrap(T, t, 0, 0.026 + 0.004 * j, 0.3), rrect(0.16 - 0.012 * j, 0.042, 4), 0.012, 0.005, j % 2 ? red_p : arm, dents(206 + uint32_t(j)), 22);
    }
    g.on(A::kSpineB);
    V3 bp = T.at(0.62, kPi, 0.056), bn = T.normal(0.62, kPi, 0.056);
    V3 pc = bp + bn * 0.05;
    rbox(g, pc, {1, 0, 0}, {0, 1, 0}, {0.12, 0.13, 0.05}, 0.25, dark);
    for (int k = 0; k < 6; ++k) rbox(g, pc + bn * 0.052 + V3{0, -0.09 + k * 0.036, 0}, {1, 0, 0}, {0, 1, 0}, {0.095, 0.006, 0.006}, 0.4, steel_p);
    g.lit = 1; rbox(g, pc + bn * 0.051 + V3{0.085, 0.11, 0}, {1, 0, 0}, {0, 1, 0}, {0.012, 0.008, 0.004}, 0.5, paint(rgb(255, 60, 30), 0, 0, 208), 8, 5); g.lit = 0;
    g.skin();
    for (int s = 0; s < 2; ++s) {   // power cables from the pack to the pauldrons, with connectors
        double sg = s ? -1 : 1;
        V3 c0 = pc + V3{sg * 0.1, 0.12, 0} + bn * 0.02, c1 = f.arm[s].at(0.2, a_of(f.arm[s], {0, 0.4, -1}), 0.05, 0.5);
        hose(g, {c0, c0 + bn * 0.05 + V3{0, 0.05, 0}, lerp3(c0, c1, 0.6) + V3{0, 0.08, 0} + bn * 0.03, c1}, 0.01, 0.013, 0.12, paint(rgb(24, 24, 26), 0.1, 0.3, 209), 6);
        cylinder(g, c0 - bn * 0.01, c0 + bn * 0.025, 0.016, 0.003, steel_p, 12);
        cylinder(g, c1 + (c0 - c1) * 0.0, c1 + norm(c0 - c1) * 0.03, 0.016, 0.003, steel_p, 12);
    }
    // pauldrons with welded rebar spikes
    for (int i = 0; i < 2; ++i) {
        const Wrap& Ar = f.arm[i];
        g.on(i ? A::kLShoulder : A::kRShoulder);
        double atop = a_of(Ar, {0, 1, 0});
        for (int j = 0; j < 3; ++j) {
            double t = 0.14 + 0.16 * j, off = 0.036 - 0.006 * j;
            pad(g, on_wrap(Ar, t, atop, off, 0.5), rrect(0.14 - 0.016 * j, 0.065, 4), 0.014, 0.006, j == 0 ? red_p : arm, dents(210 + uint32_t(i * 3 + j)), 22);
            rivet_row(g, Ar, off + 0.014, {t - 0.03, atop - 1.0 + 0.1 * j}, {t - 0.03, atop + 1.0 - 0.1 * j}, 4, 0.0055, steel_p, true, 0.5);
        }
        for (int k = 0; k < 3; ++k) {
            double t = 0.1 + 0.1 * k, a = atop + (k - 1) * 0.35;
            V3 p = Ar.at(t, a, 0.05, 0.5), n = Ar.normal(t, a, 0.05, 0.5);
            V3 d = norm(n * 0.8 + V3{0, 0.6, 0} + Ar.ax * -0.25);
            double len = 0.16 - 0.025 * std::abs(k - 1);
            Sweep sp; sp.pts = {p - d * 0.01, p + d * (len * 0.5), p + d * len}; sp.sides = 6; sp.samples = 24;
            sp.r = [len](double s) { double c = std::cos(s * len / 0.012 * 2 * kPi); return (0.009 * (1 - s * 0.85)) * (1 + 0.15 * c * c); };
            sweep(g, sp, rebar);
            weld(g, {p - d * 0.004 + Ar.ax * 0.012, p + Ar.dir(a + kPi / 2) * 0.012, p - Ar.ax * 0.012}, [n](V3) { return n; }, 0.006, 220 + uint32_t(i * 3 + k));
        }
    }
    // bracers with hinge bolts
    for (int i = 0; i < 2; ++i) {
        const Wrap& F = f.fore[i];
        g.on(i ? A::kLElbow : A::kRElbow);
        band(g, F, K(0.18), K(0.86), 0.008, 0.014, arm, 0.45, 22, false, [](double t, double a) { return 0.002 * (0.5 + 0.5 * std::cos(a * 2)) * std::sin(t * kPi); });
        double ao = a_of(F, {0, 1, 0});
        rivet_row(g, F, 0.022, {0.25, ao + kPi / 2}, {0.8, ao + kPi / 2}, 3, 0.006, steel_p, true, 0.45);
        rivet_row(g, F, 0.022, {0.25, ao - kPi / 2}, {0.8, ao - kPi / 2}, 3, 0.006, steel_p, true, 0.45);
    }
    // belt and thigh tassets
    g.skin();
    band(g, T, K(0.12), K(0.2), 0.016, 0.01, leather_p, 0.3, 24);
    g.on(A::kHipRoot);
    rbox(g, T.at(0.16, 0, 0.032), {1, 0, 0}, {0, 1, 0}, {0.035, 0.028, 0.008}, 0.3, gold_p);
    for (int i = 0; i < 2; ++i) {
        const Wrap& Th = f.thigh[i];
        g.on(i ? A::kLHip : A::kRHip);
        double af = a_of(Th, {(i ? -0.3 : 0.3), 0, 1});
        pad(g, on_wrap(Th, 0.26, af, 0.02, 0.3), rrect(0.09, 0.1, 4), 0.012, 0.005, arm, dents(230 + uint32_t(i)), 28);
        rivet_row(g, Th, 0.032, {0.12, af - 0.6}, {0.12, af + 0.6}, 3, 0.005, steel_p, true, 0.3);
    }
}

inline void lineman(Gear& g, const Fit& f) {   // A: hard hat with a working lamp, coiled cable over the shoulder, tool belt, rubber gauntlets
    const Wrap& T = f.torso; const Wrap& H = f.head;
    double hy = f.j[A::kHead].y;
    Paint hat = metal(rgb(222, 178, 30), rgb(240, 230, 200), 0.3, 0.4, 241); hat.bare = rgb(230, 224, 200); hat.mottle = 0.1;
    Paint dark = metal(rgb(36, 36, 38), rgb(120, 120, 120), 0.3, 0.3, 242);
    Paint steel_p = metal(rgb(130, 134, 138), rgb(190, 194, 198), 0.3, 0.4, 243);
    Paint leather_p = paint(rgb(104, 70, 40), 0.25, 0.45, 244); leather_p.mottle = 0.2;
    Paint rub = paint(rgb(150, 38, 26), 0.15, 0.5, 245); rub.bare = rgb(190, 90, 70); rub.mottle = 0.2;
    // the hard hat: shell with ridges, brim with a peak, stickers, a lamp on a bracket, battery and cable at the back
    g.on(A::kHead);
    auto edge = helm_edge(f, 0.105, 0.095, 0.075);
    band(g, H, edge, nullptr, 0.02, 0.006, hat, 0.75, 40, true);
    g.clip(H, 0.02, 0.75, edge);
    {
        Sweep br; br.closed = true; br.sides = 10; br.hw = 0.004; br.hh = 0.0; br.n = 4;
        br.hw = 0.03; br.hh = 0.004; br.up = [](double) { return V3{0, 1, 0}; };
        for (int q = 0; q < 24; ++q) {
            double a = q * kPi / 12, t = edge(a), c = std::cos(a);
            double ext = c > 0 ? 0.008 + 0.035 * std::pow(c, 3) : 0.008;
            br.pts.push_back(H.at(t, a, 0.026 + 0.006 + ext, 0.75) + V3{0, -0.004 - 0.01 * std::max(0.0, c) * c, 0});
        }
        br.r = [](double) { return 1.0; };
        sweep(g, br, hat);
        for (int k = -1; k <= 1; ++k) {
            Sweep r; r.sides = 8; r.r = [](double s) { return 0.006 * (0.4 + 0.6 * std::sin(s * kPi)); };
            for (int q = 0; q <= 10; ++q) { double t = 0.6 + 0.4 * std::sin(q * kPi / 10); double a = q <= 5 ? k * 0.35 : kPi - k * 0.35; r.pts.push_back(H.at(std::min(t, 0.985), a, 0.026, 0.75)); }
            sweep(g, r, hat);
        }
        C st[3] = {rgb(200, 30, 30), rgb(30, 120, 60), rgb(230, 230, 230)};
        for (int k = 0; k < 3; ++k) { double a = 1.2 + k * 0.55, t = 0.78 - 0.04 * k; pad(g, on_wrap(H, t, a, 0.026, 0.75), rrect(0.012 + 0.004 * (k % 2), 0.01, k == 2 ? 2 : 5), 0.0008, 0.0004, paint(st[k], 0.35, 0.3, 246 + uint32_t(k)), nullptr, 14); }
        double tl = edge(0) + 0.1;
        V3 lp = H.at(tl, 0, 0.026, 0.75), ln = H.normal(tl, 0, 0.026, 0.75);
        rbox(g, lp + ln * 0.008, {1, 0, 0}, {0, 1, 0}, {0.022, 0.02, 0.01}, 0.3, dark);   // the bracket
        V3 lc = lp + ln * 0.026 + V3{0, 0.002, 0};
        cylinder(g, lc - ln * 0.016, lc + ln * 0.016, 0.022, 0.006, dark, 18);
        lens(g, lc + ln * 0.016, norm(ln + V3{0, -0.15, 0}), 0.018, rgb(255, 244, 210), steel_p, true);
        V3 bpk = H.at(edge(kPi) + 0.06, kPi, 0.03, 0.75), bnk = H.normal(edge(kPi) + 0.06, kPi, 0.03, 0.75);
        rbox(g, bpk + bnk * 0.012, {1, 0, 0}, {0, 1, 0}, {0.03, 0.022, 0.012}, 0.3, dark);
        Sweep cab; cab.sides = 6; cab.r = [](double) { return 0.0032; };
        for (int q = 0; q <= 8; ++q) { double a = q * kPi / 8 * 0.98 + 0.03; cab.pts.push_back(H.at(edge(a) + 0.03, a, 0.03, 0.75)); }
        sweep(g, cab, dark);
    }
    // the coiled cable: four loops from the right shoulder to the left hip, tied, a twist-lock plug hanging off
    g.skin();
    Paint cab_b = paint(rgb(28, 28, 30), 0.1, 0.3, 250), cab_o = paint(rgb(200, 90, 30), 0.15, 0.4, 251);
    for (int l = 0; l < 4; ++l) {
        Sweep s; s.closed = true; s.sides = 8; s.r = [](double) { return 0.009; };
        for (int q = 0; q < 24; ++q) {
            double a = q * kPi / 12;
            double t = 0.58 + 0.38 * std::sin(a) + 0.03 * (l - 1.5) * (1 - 0.5 * std::sin(a));
            s.pts.push_back(T.at(std::min(t, 1.06), a, 0.012 + 0.016 * (l % 2) + 0.005 * l, 0.35));
        }
        sweep(g, s, l % 2 ? cab_o : cab_b);
    }
    for (int k = 0; k < 2; ++k) {
        double a = k ? kPi - 0.3 : 0.25;
        double t = 0.58 + 0.38 * std::sin(a);
        std::vector<std::pair<double, double>> tie = {{t - 0.07, a - 0.05}, {t, a}, {t + 0.07, a + 0.05}};
        strap(g, {&T, tie, 0.048, 0.35}, 0.022, 0.004, paint(rgb(40, 40, 40), 0.2, 0.3, 252), false);
    }
    {
        double a = -0.45, t = 0.58 + 0.38 * std::sin(a);
        V3 p0 = T.at(t, a, 0.03, 0.35);
        std::vector<V3> hang = {p0, p0 + V3{0.01, -0.05, 0.04}, p0 + V3{0.0, -0.14, 0.05}, p0 + V3{-0.02, -0.22, 0.03}};
        tube(g, hang, 0.009, cab_b, 8);
        V3 pe = hang.back(), pd = norm(hang.back() - hang[2]);
        cylinder(g, pe, pe + pd * 0.06, 0.02, 0.005, paint(rgb(30, 30, 30), 0.2, 0.3, 253), 16);
        ring(g, pe + pd * 0.02, pd, 0.021, 0.003, cab_o, 1, {0, 0, 0}, 16);
        for (int q = 0; q < 3; ++q) { double ang = q * 2 * kPi / 3; V3 tq = norm(cross(pd, {1, 0, 0})), bq = cross(pd, tq);
            rbox(g, pe + pd * 0.072 + (tq * std::cos(ang) + bq * std::sin(ang)) * 0.01, pd, tq, {0.008, 0.0015, 0.004}, 0.4, metal(brass, rgb(230, 200, 140), 0.2, 0.2, 254), 8, 5); }
    }
    // the tool belt: buckle, pouches, a hammer in its loop, a wrench, a tape measure
    double tb = ty(T, f.j[A::kHipRoot].y + 0.02);
    band(g, T, K(tb - 0.04), K(tb + 0.04), 0.014, 0.008, leather_p, 0.35, 36);
    g.on(A::kHipRoot);
    V3 bc = T.at(tb, 0, 0.022, 0.35), bn = T.normal(tb, 0, 0.022, 0.35);
    buckle(g, bc, {1, 0, 0}, bn, 0.05, steel_p);
    for (int k = 0; k < 3; ++k) {
        double a = 1.0 + 0.42 * k;
        V3 p = T.at(tb - 0.09, a, 0.03, 0.35), n = T.normal(tb - 0.09, a, 0.03, 0.35), x = T.dir(a + kPi / 2);
        rbox(g, p, x, {0, 1, 0}, {0.04 - 0.005 * k, 0.055, 0.022}, 0.3, leather_p);
        pad(g, flat(p + V3{0, 0.045, 0} + n * 0.022, x, norm(V3{0, 1, 0} - n * 0.4)), rrect(0.041 - 0.005 * k, 0.022, 5), 0.004, 0.002, leather_p, nullptr, 16);
        stitches(g, {p + V3{-0.0, 0.05, 0} + n * 0.026 - x * 0.03, p + V3{0, 0.05, 0} + n * 0.026 + x * 0.03}, [n](V3) { return n; }, 0.006, 0.004, rgb(210, 190, 150));
        if (k == 0) {   // pliers handles out of the first pouch
            tube(g, {p + V3{0.005, 0.05, 0}, p + V3{0.012, 0.12, 0.004}}, 0.005, rub, 6);
            tube(g, {p + V3{-0.005, 0.05, 0}, p + V3{-0.012, 0.12, 0.004}}, 0.005, rub, 6);
        }
    }
    {
        double a = -1.25;
        V3 p = T.at(tb - 0.02, a, 0.03, 0.35), n = T.normal(tb - 0.02, a, 0.03, 0.35);
        ring(g, p, {0, 1, 0}, 0.016, 0.004, steel_p, 1, {0, 0, 0}, 14);
        tube(g, {p + V3{0, 0.05, 0}, p + V3{0, -0.2, 0.01}}, 0.011, paint(rgb(150, 110, 70), 0.2, 0.4, 255), 10);
        rbox(g, p + V3{0, 0.065, 0}, norm(n), {0, 1, 0}, {0.06, 0.016, 0.014}, 0.35, steel_p);
        V3 w0 = T.at(tb - 0.05, -1.9, 0.026, 0.35), wn = T.normal(tb - 0.05, -1.9, 0.026, 0.35);
        rbox(g, w0 + V3{0, -0.09, 0} + wn * 0.006, {0, 1, 0}, wn, {0.1, 0.009, 0.004}, 0.4, steel_p);
        ring(g, w0 + V3{0, -0.2, 0} + wn * 0.006, wn, 0.018, 0.006, steel_p, 1, {0, 0, 0}, 14);
        V3 tp = T.at(tb - 0.06, 2.3, 0.03, 0.35), tn = T.normal(tb - 0.06, 2.3, 0.03, 0.35);
        rbox(g, tp + tn * 0.02, T.dir(2.3 + kPi / 2), {0, 1, 0}, {0.032, 0.032, 0.02}, 0.45, hat);
        rivet(g, tp + tn * 0.04, tn, 0.009, dark);
        for (int k = 0; k < 2; ++k) ring(g, T.at(tb - 0.01, kPi + (k ? 0.5 : -0.5), 0.03, 0.35), T.dir(kPi + (k ? 0.5 : -0.5) + kPi / 2), 0.02, 0.004, steel_p, 1.5, {0, 1, 0}, 16);
    }
    // the rubber gauntlets: flared cuffs with a rolled rim, gloves over the hands
    for (int i = 0; i < 2; ++i) {
        g.on(i ? A::kLElbow : A::kRElbow);
        band(g, f.fore[i], K(0.38), K(1.02), 0.012, 0.006, rub, 0.5, 28, false, [](double t, double) { return -0.01 * (1 - t) * (1 - t); });
        ring(g, f.fore[i].o + f.fore[i].ax * (0.38 * f.fore[i].len), f.fore[i].ax, f.fore[i].radius_s(0.38, 0, 1.0) + 0.02, 0.005, rub, 1, {0, 0, 0}, 24);
        g.on(i ? A::kLHand : A::kRHand);
        band(g, f.hand[i], K(-0.05), nullptr, 0.005, 0.005, rub, 0.25, 28, true, [](double t, double a) { return t > 0.5 ? 0.0018 * (0.5 + 0.5 * std::cos(a * 4)) : 0.0; });
    }
}

inline void stoker(Gear& g, const Fit& f) {   // B: breathing tanks on its back, an aluminised heat hood with a gold visor, a furnace grate in the chest
    const Wrap& T = f.torso;
    double hy = f.j[A::kHead].y;
    const Wrap H = crop(f.head, std::min(1.0, ty(f.head, hy + 0.215)));   // the hood flattens the venom zombie's spikes
    Paint alu = metal(rgb(112, 106, 94), rgb(170, 164, 150), 0.25, 0.6, 261); alu.mottle = 0.3; alu.freq = 24; alu.dirt = rgb(42, 36, 30);
    Paint gold_v = metal(rgb(214, 170, 70), rgb(250, 230, 160), 0.15, 0.2, 262); gold_v.mottle = 0.2;
    Paint red_t = metal(rgb(150, 40, 26), rgb(160, 150, 140), 0.45, 0.45, 263);
    Paint steel_p = metal(rgb(126, 130, 134), rgb(186, 190, 194), 0.3, 0.45, 264);
    Paint iron = metal(rgb(40, 38, 36), rgb(96, 90, 84), 0.3, 0.5, 265); iron.mottle = 0.25;
    Paint rub = paint(rgb(30, 30, 32), 0.1, 0.3, 266); rub.bare = rgb(70, 70, 72);
    Paint web = cloth(rgb(70, 60, 44), 0.45, 267);
    Paint buck = metal(rgb(60, 62, 64), rgb(150, 150, 150), 0.4, 0.3, 268);
    // the hood: wrinkled aluminised cloth over the head, quilted seams, a mantle over the shoulders with a torn hem
    g.on(A::kHead);
    auto wr = [](double t, double a) { return 0.003 * vnoise(V3{t * 12, std::cos(a) * 4, std::sin(a) * 4}, 7) * 2; };
    band(g, H, K(0.02), nullptr, 0.024, 0.006, alu, 0.85, 36, true, wr);
    g.clip(H, 0.024, 0.85, K(0.02));
    for (int k = 0; k < 6; ++k) {
        double a = 0.9 + k * (2 * kPi - 1.8) / 5;
        std::vector<V3> seam; for (int q = 0; q <= 8; ++q) seam.push_back(H.at(0.05 + q * 0.1, a, 0.0305, 0.85));
        stitches(g, seam, [&H](V3 p) { return wrap_normal(H, p, 0.0305, 0.85); }, 0.008, 0.005, rgb(90, 86, 78));
    }
    double tvz = ty(H, hy + 0.075), Rv = H.radius_s(tvz, 0, 0.85) + 0.034;
    FrameFn fv = bent(H.at(tvz, 0, 0.034, 0.85), {1, 0, 0}, {0, 1, 0}, Rv);
    pad(g, fv, rrect(0.1, 0.068, 4), 0.006, 0.003, gold_v, nullptr, 28);
    {
        Sweep gk; gk.closed = true; gk.sides = 8; gk.r = [](double) { return 0.0065; };
        for (int k = 0; k < 24; ++k) { auto p = rrect(0.103, 0.071, 4)(k * kPi / 12); gk.pts.push_back(fv(p.first, p.second, 0.003)); }
        sweep(g, gk, rub);
    }
    g.skin();
    band(g, T, [](double a) { return 0.8 + 0.04 * std::cos(a) - 0.04 * hrand(int(a * 6 + 20), 1, 0, 269) - 0.025 * std::fabs(std::sin(a * 9)); }, K(1.0), 0.026, 0.005, alu, 0.2, 44, false, [](double t, double a) { return 0.003 * vnoise(V3{t * 9, a * 3, 0}, 3); });
    // breathing tanks on a harness
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1;
        std::vector<std::pair<double, double>> p = {{0.3, sg * 0.45}, {0.55, sg * 0.48}, {0.78, sg * 0.62}, {0.93, sg * 1.05}, {0.95, sg * 1.6}, {0.88, sg * 2.2}, {0.6, sg * 2.6}, {0.3, sg * 2.7}};
        strap(g, {&T, p, 0.038}, 0.045, 0.006, web, false);
    }
    {
        std::vector<std::pair<double, double>> belt; for (int k = 0; k < 16; ++k) belt.push_back({0.2, k * kPi / 8});
        strap(g, {&T, belt, 0.014}, 0.05, 0.007, web, true);
        buckle(g, T.at(0.2, 0, 0.022), {1, 0, 0}, T.normal(0.2, 0, 0.014), 0.05, buck);
    }
    g.on(A::kSpineB);
    V3 bn = T.normal(0.55, kPi, 0.03);
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1, R = 0.068;
        V3 base = T.at(0.55, kPi - sg * 0.38, 0.044), c = base + bn * (R + 0.006) + V3{0, 0.02, 0};
        V3 up{0, 1, 0};
        cylinder(g, c - up * 0.2, c + up * 0.2, R, 0.05, red_t, 22);
        for (int k = 0; k < 2; ++k) {
            V3 b = c + up * (k ? 0.1 : -0.1);
            ring(g, b, up, R + 0.004, 0.006, steel_p, 1, {0, 0, 0}, 26);
            rivet(g, b + bn * (R + 0.008), bn, 0.006, steel_p, true);
        }
        V3 top = c + up * 0.2;
        cylinder(g, top - up * 0.01, top + up * 0.045, 0.016, 0.003, steel_p, 12);
        ring(g, top + up * 0.05, up, 0.026, 0.004, paint(rgb(30, 30, 30), 0.2, 0.3, 270), 1, {0, 0, 0}, 18);
        rbox(g, top + up * 0.03 + V3{sg * -0.03, 0, 0}, {1, 0, 0}, up, {0.02, 0.014, 0.014}, 0.35, steel_p);   // regulator
        g.skin();
        V3 h0 = top + up * 0.03 + V3{sg * -0.05, 0, 0};
        V3 mouth = H.at(ty(H, hy + 0.02), sg * 0.55, 0.032, 0.85);
        hose(g, {h0, h0 + up * 0.08 + bn * 0.02, T.at(1.05, kPi - sg * 1.0, 0.07), T.at(1.08, sg * 1.45, 0.07), H.at(ty(H, hy - 0.03), sg * 1.1, 0.05, 0.85), mouth}, 0.012, 0.016, 0.2, rub, 8);
        g.on(A::kHead);
        cylinder(g, mouth - H.normal(ty(H, hy + 0.02), sg * 0.55, 0.032, 0.85) * 0.01, mouth + H.normal(ty(H, hy + 0.02), sg * 0.55, 0.032, 0.85) * 0.012, 0.017, 0.003, steel_p, 14);
        g.on(A::kSpineB);
    }
    // the furnace grate: a cast-iron frame bolted into the chest, bars, the fire behind, soot and embers, heat cracks
    double tg = 0.6;
    FrameFn F = on_wrap(T, tg, 0, 0.004, 0.3);
    V3 gn = norm(F(0, 0, 1) - F(0, 0, 0));
    pad(g, F, torn(rrect(0.15, 0.14, 3), 0, kPi, 0.25, 271), 0.0015, 0.001, paint(rgb(26, 22, 20), 0, 0.2, 272), nullptr, 28);   // soot
    g.lit = 1; pad(g, on_wrap(T, tg, 0, 0.0, 0.3), rrect(0.085, 0.075, 5), 0.006, 0.003, paint(rgb(255, 130, 30), 0, 0, 273), nullptr, 28); g.lit = 0;
    const double fw = 0.1, fh = 0.09, bw = 0.016;
    auto bar = [&](double x0, double y0, double x1, double y1, double r, double h) {
        V3 a = F(x0, y0, h), b = F(x1, y1, h), d = b - a;
        rbox(g, (a + b) * 0.5, norm(d), gn, {std::sqrt(dot(d, d)) * 0.5 + r, r, r * 0.9}, 0.35, iron);
    };
    bar(-fw, fh, fw, fh, bw, 0.016); bar(-fw, -fh, fw, -fh, bw, 0.016); bar(-fw, -fh, -fw, fh, bw, 0.016); bar(fw, -fh, fw, fh, bw, 0.016);
    for (int k = 0; k < 5; ++k) { double y = -fh + (k + 1) * (2 * fh / 6); bar(-fw + 0.01, y, fw - 0.01, y, 0.006, 0.018); }
    for (int k = 0; k < 8; ++k) { double x = (k % 4 - 1.5) * 0.065, y = k < 4 ? fh : -fh; rivet(g, F(x, y, 0.034), gn, 0.006, steel_p, true); }
    g.lit = 1;
    for (int k = 0; k < 9; ++k) { double x = (hrand(k, 0, 0, 274) - 0.5) * 0.26, y = (hrand(k, 1, 0, 274) - 0.5) * 0.24; if (std::fabs(x) < fw + 0.02 && std::fabs(y) < fh + 0.02) continue;
        ellipsoid(g, F(x, y, 0.002), {1, 0, 0}, gn, {0.004, 0.002, 0.004}, paint(rgb(255, 160, 50), 0, 0, 275), 0.3, 276 + k, 6, 4); }
    g.skin();
    for (int k = 0; k < 6; ++k) {
        double a0 = (k - 2.5) * 0.32;
        std::vector<std::pair<double, double>> p; for (int q = 0; q <= 5; ++q) p.push_back({tg + (k % 2 ? 1 : -1) * (0.17 + q * 0.04), a0 + 0.08 * std::sin(q * 1.7 + k) * q});
        Sweep cr; cr.pts = path_pts({&T, p, 0.0005}, 0); cr.sides = 5; cr.r = [](double s) { return 0.0035 * (1 - s) + 0.001; };
        sweep(g, cr, paint(rgb(255, 120, 30), 0, 0, 280 + uint32_t(k)));
    }
    g.lit = 0;
}

inline void warden(Gear& g, const Fit& f) {   // A: lead shielding plates bolted on, a reactor core in the chest, conduits to a finned pack
    const Wrap& T = f.torso;
    Paint lead_p = metal(rgb(64, 68, 72), rgb(132, 136, 140), 0.45, 0.55, 301); lead_p.mottle = 0.24; lead_p.dirt = rgb(36, 36, 34);
    Paint steel_p = metal(rgb(112, 116, 120), rgb(180, 184, 188), 0.35, 0.45, 302);
    Paint dark = metal(rgb(52, 56, 60), rgb(130, 134, 138), 0.35, 0.4, 303);
    Paint yel = paint(rgb(214, 172, 36), 0.4, 0.4, 304); yel.bare = rgb(150, 146, 140);
    Paint blk = paint(rgb(22, 22, 22), 0.2, 0.2, 305);
    Paint hzs = metal(rgb(214, 172, 36), rgb(140, 136, 130), 0.4, 0.4, 306); hzs.stripe_w = 0.035; hzs.stripe = rgb(24, 22, 20);
    Paint leather_p = paint(rgb(58, 42, 30), 0.2, 0.45, 307);
    Paint buck = metal(rgb(70, 70, 70), rgb(160, 160, 160), 0.4, 0.4, 308);
    C cyan_c = rgb(120, 240, 255);
    auto dents = [](uint32_t seed) {
        return [seed](double x, double y) { double d = 0; for (int i = 0; i < 3; ++i) { double cx = (hrand(i, 0, 0, seed) - 0.5) * 0.14, cy = (hrand(i, 1, 0, seed) - 0.5) * 0.2; d += 0.004 * std::exp(-((x - cx) * (x - cx) + (y - cy) * (y - cy)) / 0.0008); } return d; };
    };
    auto bolted = [&](const Wrap& w, double t, double a, double off, double hx, double hy2, double th, uint32_t seed, double k) {
        Outline o = rrect(hx, hy2, 4);
        pad(g, on_wrap(w, t, a, off, k), o, th, 0.006, lead_p, dents(seed), 24);
        FrameFn F = on_wrap(w, t, a, off, k);
        for (int q = 0; q < 4; ++q) { double x = (q % 2 ? 1 : -1) * (hx - 0.018), y = (q / 2 ? 1 : -1) * (hy2 - 0.018); rivet(g, F(x, y, th), norm(F(x, y, 1) - F(x, y, 0)), 0.0075, steel_p, true); }
    };
    // chest and back plates either side of the core, a belly plate
    g.on(A::kSpineB);
    for (int s = 0; s < 2; ++s) bolted(T, 0.62, (s ? -1 : 1) * 0.85, 0.018, 0.085, 0.14, 0.024, 310 + uint32_t(s), 0.4);
    bolted(T, 0.6, kPi, 0.018, 0.16, 0.15, 0.022, 312, 0.4);
    g.on(A::kSpineA);
    bolted(T, 0.34, 0, 0.02, 0.14, 0.07, 0.02, 313, 0.3);
    {   // the trefoil on the right chest plate
        g.on(A::kSpineB);
        FrameFn F = on_wrap(T, 0.66, 0.85, 0.043, 0.4);
        pad(g, F, rrect(0.034, 0.034, 2), 0.0015, 0.0008, yel, nullptr, 24);
        for (int q = 0; q < 3; ++q) {
            double c = kPi / 2 + q * 2 * kPi / 3;
            std::vector<std::pair<double, double>> w = {{std::cos(c - 0.5) * 0.007, std::sin(c - 0.5) * 0.007}, {std::cos(c - 0.52) * 0.027, std::sin(c - 0.52) * 0.027}, {std::cos(c) * 0.029, std::sin(c) * 0.029}, {std::cos(c + 0.52) * 0.027, std::sin(c + 0.52) * 0.027}, {std::cos(c + 0.5) * 0.007, std::sin(c + 0.5) * 0.007}};
            double cx = std::cos(c) * 0.017, cy = std::sin(c) * 0.017;
            for (auto& p : w) { p.first -= cx; p.second -= cy; }
            pad(g, [F, cx, cy](double x, double y, double h) { return F(x + cx, y + cy, h); }, poly(w), 0.0025, 0.0005, blk, nullptr, 16);
        }
        pad(g, F, rrect(0.0045, 0.0045, 2), 0.0025, 0.0005, blk, nullptr, 12);
    }
    // the reactor core: flange, glowing core under a glass dome, rim, cage bars, a hazard ring
    g.on(A::kSpineB);
    double tc = 0.6;
    V3 cn = T.normal(tc, 0, 0.02, 0.4), cp = T.at(tc, 0, 0.0, 0.4);
    cylinder(g, cp - cn * 0.01, cp + cn * 0.035, 0.095, 0.008, dark, 28);
    {
        Paint hr = hzs; hr.stripe_dir = norm(cross(cn, {0, 1, 0}) + V3{0, 1, 0});
        ring(g, cp + cn * 0.036, cn, 0.082, 0.007, hr, 1, {0, 0, 0}, 28);
    }
    for (int q = 0; q < 8; ++q) { double a = q * kPi / 4 + 0.39; V3 tq = norm(cross(cn, {0, 1, 0})), bq = cross(cn, tq); rivet(g, cp + cn * 0.035 + (tq * std::cos(a) + bq * std::sin(a)) * 0.08, cn, 0.0065, steel_p, true); }
    g.lit = 1;
    cylinder(g, cp + cn * 0.02, cp + cn * 0.06, 0.042, 0.01, paint(cyan_c, 0, 0, 314), 20);
    g.lit = 0;
    lens(g, cp + cn * 0.048, cn, 0.06, rgb(160, 230, 240), steel_p, true);
    for (int q = 0; q < 4; ++q) {
        double a = q * kPi / 4; V3 tq = norm(cross(cn, {0, 1, 0})), bq = cross(cn, tq), d = tq * std::cos(a) + bq * std::sin(a);
        tube(g, {cp + cn * 0.036 + d * 0.07, cp + cn * 0.075 + d * 0.05, cp + cn * 0.09, cp + cn * 0.075 - d * 0.05, cp + cn * 0.036 - d * 0.07}, 0.004, steel_p, 6);
    }
    // the finned pack on the back
    V3 bp = T.at(0.6, kPi, 0.055, 0.4), bn = T.normal(0.6, kPi, 0.055, 0.4);
    V3 pc = bp + bn * 0.05;
    rbox(g, pc, {1, 0, 0}, {0, 1, 0}, {0.13, 0.15, 0.045}, 0.25, dark);
    for (int k = 0; k < 9; ++k) rbox(g, pc + bn * 0.055 + V3{0, -0.12 + k * 0.03, 0}, {1, 0, 0}, {0, 1, 0}, {0.12, 0.004, 0.016}, 0.35, steel_p, 10, 6);
    pad(g, flat(pc + V3{0, 0.152, 0}, {1, 0, 0}, bn * -1), rrect(0.12, 0.035, 6), 0.002, 0.001, hzs, nullptr, 20);
    for (int s = 0; s < 2; ++s) cylinder(g, pc + V3{(s ? -1 : 1) * 0.135, -0.13, 0}, pc + V3{(s ? -1 : 1) * 0.135, 0.13, 0}, 0.014, 0.004, steel_p, 12);
    // the conduits: armoured, ribbed, from the pack over the shoulders into the core, knurled nuts at the ends
    g.skin();
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1;
        V3 c0 = pc + V3{sg * 0.09, 0.15, 0}, c1 = cp + cn * 0.02 + V3{sg * 0.1, 0.03, 0};
        hose(g, {c0, c0 + V3{0, 0.06, 0} + bn * 0.02, T.at(1.03, kPi - sg * 1.0, 0.09), T.at(1.05, sg * 1.45, 0.09), T.at(0.9, sg * 0.75, 0.08), c1 + V3{sg * 0.03, 0.06, 0} + cn * 0.03, c1}, 0.013, 0.008, 0.22, metal(rgb(70, 74, 78), rgb(150, 154, 158), 0.4, 0.45, 309), 8);
        for (int e = 0; e < 2; ++e) { V3 p = e ? c1 : c0, d = e ? norm(V3{sg, 0.6, 0.3}) : V3{0, 1, 0}; hose(g, {p - d * 0.012, p + d * 0.02}, 0.024, 0.004, 0.25, buck, 12); }
    }
    // shoulder plates (two heavy lames), forearm and thigh shields
    for (int i = 0; i < 2; ++i) {
        const Wrap& Ar = f.arm[i];
        g.on(i ? A::kLShoulder : A::kRShoulder);
        double atop = a_of(Ar, {0, 1, 0});
        for (int j = 0; j < 2; ++j) {
            double t = 0.2 + 0.2 * j, off = 0.03 - 0.006 * j;
            pad(g, on_wrap(Ar, t, atop, off, 0.5), rrect(0.12 - 0.015 * j, 0.07, 4), 0.02, 0.006, lead_p, dents(320 + uint32_t(i * 2 + j)), 24);
            rivet_row(g, Ar, off + 0.02, {t, atop - 0.9}, {t, atop + 0.9}, 4, 0.007, steel_p, true, 0.5);
        }
        g.on(i ? A::kLElbow : A::kRElbow);
        band(g, f.fore[i], K(0.15), K(0.85), 0.006, 0.012, lead_p, 0.5, 24);
        double ao = a_of(f.fore[i], {0, 1, 0});
        rivet_row(g, f.fore[i], 0.018, {0.25, ao}, {0.75, ao}, 3, 0.007, steel_p, true, 0.5);
        g.on(i ? A::kLHip : A::kRHip);
        double af = a_of(f.thigh[i], {(i ? -0.3 : 0.3), 0, 1});
        bolted(f.thigh[i], 0.3, af, 0.016, 0.08, 0.11, 0.02, 330 + uint32_t(i), 0.3);
    }
    // harness straps over the shoulders holding the plates, a dosimeter badge clipped on
    g.skin();
    for (int s = 0; s < 2; ++s) {
        double sg = s ? -1 : 1;
        std::vector<std::pair<double, double>> p = {{0.78, sg * 0.42}, {0.93, sg * 0.62}, {1.02, sg * 1.1}, {1.03, sg * 1.7}, {0.95, sg * 2.3}, {0.8, sg * 2.7}};
        strap(g, {&T, p, 0.03, 0.4}, 0.05, 0.008, leather_p, false);
        buckle(g, T.at(0.85, sg * 0.5, 0.046, 0.4), {0, 1, 0}, T.normal(0.85, sg * 0.5, 0.04, 0.4), 0.05, buck);
    }
    g.on(A::kSpineB);
    V3 dp = T.at(0.88, -0.5, 0.05, 0.4), dn = T.normal(0.88, -0.5, 0.05, 0.4);
    rbox(g, dp + dn * 0.006, T.dir(-0.5 + kPi / 2), {0, 1, 0}, {0.018, 0.026, 0.005}, 0.3, paint(rgb(220, 220, 214), 0.2, 0.3, 340));
    pad(g, flat(dp + dn * 0.0115 + V3{0, -0.006, 0}, T.dir(-0.5 + kPi / 2), {0, 1, 0}), rrect(0.011, 0.011, 2), 0.001, 0.0005, paint(rgb(240, 120, 30), 0, 0, 341), nullptr, 14);
}

// ---------------------------------------------------------------- assembly
inline bool build_gear(Gear& g, const Fit& f, const std::string& id, int v) {
    (void)v;   // only the picked option is modelled (the other was turned down); v kept for the call shape
    if (id == "apoc_boss_orderly") orderly(g, f);
    else if (id == "apoc_boss_incubator") incubator(g, f);
    else if (id == "apoc_boss_mother") mother(g, f);
    else if (id == "apoc_boss_sergeant") sergeant(g, f);
    else if (id == "apoc_boss_breacher") breacher(g, f);
    else if (id == "apoc_boss_colonel") colonel(g, f);
    else if (id == "apoc_boss_lineman") lineman(g, f);
    else if (id == "apoc_boss_stoker") stoker(g, f);
    else if (id == "apoc_boss_warden") warden(g, f);
    else return false;
    return true;
}

inline bool bone_map(const A::Anim& a, int out[A::kBoneCount]) {
    for (int i = 0; i < A::kBoneCount; ++i) { out[i] = a.bone(A::kBoneNames[i]); if (out[i] < 0) return false; }
    return true;
}

// Skins the gear into a copy of `body`: rigid pieces get (bone, bone, 1, 0), the rest the weights of the nearest
// body vertex; every vertex the uv of the nearest body vertex. Returns the vertices and indices (game winding).
inline void skin_gear(const A::Anim& body, const int bone[A::kBoneCount], const Gear& g, std::vector<A::SkinVertex>& vs, std::vector<uint32_t>& is) {
    vs = body.vertices; is = body.indices;
    constexpr double cell = 0.04;
    auto key = [](int x, int y, int z) { return (uint64_t(uint32_t(x + 4096)) << 42) ^ (uint64_t(uint32_t(y + 4096)) << 21) ^ uint64_t(uint32_t(z + 4096)); };
    std::unordered_map<uint64_t, std::vector<uint32_t>> grid_;
    for (uint32_t i = 0; i < body.vertices.size(); ++i) {
        const float* p = body.vertices[i].pos;
        grid_[key(int(std::floor(p[0] / cell)), int(std::floor(p[1] / cell)), int(std::floor(p[2] / cell)))].push_back(i);
    }
    auto nearest = [&](const float* p) {
        int cx = int(std::floor(p[0] / cell)), cy = int(std::floor(p[1] / cell)), cz = int(std::floor(p[2] / cell));
        uint32_t best = 0; double bd = 1e18;
        for (int ring_ = 0; ring_ < 40; ++ring_) {
            for (int dx = -ring_; dx <= ring_; ++dx) for (int dy = -ring_; dy <= ring_; ++dy) for (int dz = -ring_; dz <= ring_; ++dz) {
                if (std::max({std::abs(dx), std::abs(dy), std::abs(dz)}) != ring_) continue;
                auto it = grid_.find(key(cx + dx, cy + dy, cz + dz));
                if (it == grid_.end()) continue;
                for (uint32_t i : it->second) {
                    const float* q = body.vertices[i].pos;
                    double d = (p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]);
                    if (d < bd) { bd = d; best = i; }
                }
            }
            if (bd < 1e17 && std::sqrt(bd) <= ring_ * cell) break;
        }
        return best;
    };
    uint32_t base = uint32_t(vs.size());
    for (size_t i = 0; i < g.mb.verts.size(); ++i) {
        const auto& m = g.mb.verts[i];
        A::SkinVertex v{};
        std::memcpy(v.pos, m.pos, 12); std::memcpy(v.rgba, m.rgba, 4); std::memcpy(v.normal, m.normal, 12);
        const A::SkinVertex& s = body.vertices.empty() ? v : body.vertices[nearest(m.pos)];
        std::memcpy(v.uv, s.uv, 8);
        if (g.bone[i] >= 0) { float b = float(bone[g.bone[i]]); v.weight[0] = b; v.weight[1] = b; v.weight[2] = 1; v.weight[3] = 0; }
        else std::memcpy(v.weight, s.weight, 16);
        vs.push_back(v);
    }
    for (uint32_t k : g.mb.idx) is.push_back(base + k);
}

// Pull the head's vertices (hair, ears, spikes) in under enclosing headgear, so nothing pokes through the shell.
inline void apply_clips(A::Anim& body, const int bone[A::kBoneCount], const Gear& g) {
    for (auto& v : body.vertices) {
        int d = detail::dominant(v);
        if (d != bone[A::kHead] && d != bone[A::kNeck]) continue;
        for (const Clip& c : g.clips) {
            V3 p{v.pos[0], v.pos[1], v.pos[2]};
            double t = c.w.t_of(p);
            V3 q = p - c.w.o - c.w.ax * (t * c.w.len);
            double r = std::sqrt(dot(q, q)), a = std::atan2(dot(q, c.w.side), dot(q, c.w.zero));
            if (t < c.tlo(a) + 0.02) continue;
            double rt = c.w.radius_s(std::min(t, 1.0), a, c.k) + c.off - 0.005;
            if (t > 1) { double top = 1 + (c.off * 0.5) / c.w.len; if (t > top) t = top; rt *= 0.6; }
            if (r > rt) q = q * (rt / std::max(r, 1e-6));
            V3 n = c.w.o + c.w.ax * (t * c.w.len) + q;
            v.pos[0] = float(n.x); v.pos[1] = float(n.y); v.pos[2] = float(n.z);
        }
    }
}

struct BossAnim {
    std::vector<uint8_t> bytes, lod;        // the boss's .anim (and _lod, when the stock look has one)
    size_t gear_tris = 0, gear_verts = 0, body_verts = 0;
    std::vector<uint8_t> glow;              // per vertex of the written file (preview only)
    std::string error;
};
// The boss's .anim from the stock look's bytes (and its _lod's, may be empty): gear fitted to that body, scaled.
inline BossAnim build_boss(const L::BossDef& b, std::string_view stock, std::string_view stock_lod = {}) {
    BossAnim out;
    A::Anim body = A::parse(stock);
    if (!body.ok()) { out.error = body.error; return out; }
    int bone[A::kBoneCount];
    if (!bone_map(body, bone)) { out.error = "the stock look lacks a bone the gear needs"; return out; }
    Fit fit = measure_fit(body, bone);
    Gear g;
    if (!build_gear(g, fit, b.id, picked_boss(b.id))) { out.error = "no look for this boss"; return out; }
    std::vector<A::SkinVertex> vs; std::vector<uint32_t> is;
    apply_clips(body, bone, g);
    skin_gear(body, bone, g, vs, is);
    double s = b.scale > 0.5 && b.scale < 3 ? b.scale : 1.0;
    for (auto& v : vs) for (float& p : v.pos) p = float(p * s);
    out.bytes = A::write(body, b.id, vs, is, s);
    out.gear_tris = g.tris(); out.gear_verts = g.mb.verts.size(); out.body_verts = body.vertices.size();
    out.glow.assign(body.vertices.size(), 0); out.glow.insert(out.glow.end(), g.glow.begin(), g.glow.end());
    if (!stock_lod.empty()) {
        A::Anim lod = A::parse(stock_lod);
        int lb[A::kBoneCount];
        if (lod.ok() && bone_map(lod, lb)) {
            apply_clips(lod, lb, g);
            skin_gear(lod, lb, g, vs, is);
            for (auto& v : vs) for (float& p : v.pos) p = float(p * s);
            out.lod = A::write(lod, std::string(b.id) + "_lod", vs, is, s);
        }
    }
    return out;
}
}  // namespace anyapocalypse::looks::bosses
