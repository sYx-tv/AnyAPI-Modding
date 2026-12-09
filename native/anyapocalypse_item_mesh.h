#pragma once
// AnyApocalypse item looks: two designs (variant 0 = A, 1 = B) for every material, tool and gun, built from simple
// shapes at start-up (as AnyCareer's Cash and AnyLaser's parts are). Nate picks one per item (2026-12-09: "send me
// 2 of each item and ill approve one"). Units are metres; items sit on y = 0, centred on x and z, longest along x.
// tools/anyapocalypse_item_preview.cpp writes every design to mesh files for the preview sheets.
#include "anylaser_mesh.h"
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <initializer_list>
#include <utility>
#include <vector>
#include <string>

namespace anyapocalypse::looks {
using anylaser::MeshBuilder;

struct V3 { double x, y, z; };
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 norm(V3 a) { double l = std::sqrt(dot(a, a)); return l > 1e-12 ? a * (1 / l) : V3{0, 1, 0}; }

struct C { uint8_t c[3]; };
inline C rgb(int r, int g, int b) { return {{uint8_t(r), uint8_t(g), uint8_t(b)}}; }
inline C shade(C k, double f) { return rgb(std::min(255, int(k.c[0] * f)), std::min(255, int(k.c[1] * f)), std::min(255, int(k.c[2] * f))); }

// A small modelling kit on top of the part mesh builder: boxes and cylinders in any direction, ellipsoids.
struct Kit {
    MeshBuilder& b;
    uint32_t v(V3 p, V3 n, C k) { return b.vertex(p.x, p.y, p.z, n.x, n.y, n.z, k.c); }
    // A quad a b c d listed counter-clockwise seen from outside (normal n).
    void quad(V3 a, V3 bb, V3 c, V3 d, V3 n, C k) {
        uint32_t i0 = v(a, n, k), i1 = v(bb, n, k), i2 = v(c, n, k), i3 = v(d, n, k);
        b.tri(i0, i1, i2); b.tri(i0, i2, i3);
    }
    // A box at `centre` with half sizes h along the axes u, w and their cross (u, up-ish, w).
    // up = z means "lying in the x-y plane": h.y is then the width in that plane and h.z the thickness along z.
    void obox(V3 centre, V3 u, V3 up, V3 h, C k) {
        u = norm(u); V3 w = norm(cross(u, up)); V3 vv = cross(w, u);
        if (std::fabs(up.z) > 0.9 && std::fabs(u.z) < 0.5) { V3 t = vv; vv = w; w = t; }
        V3 ax[3] = {u * h.x, vv * h.y, w * h.z};
        for (int a = 0; a < 3; ++a)
            for (int s = -1; s <= 1; s += 2) {
                V3 n = ax[a] * double(s), p = ax[(a + 1) % 3], q = ax[(a + 2) % 3];
                V3 cc = centre + n;
                V3 c0 = cc - p - q, c1 = cc + p - q, c2 = cc + p + q, c3 = cc - p + q;
                V3 nn = norm(n);
                if (dot(cross(c1 - c0, c2 - c0), nn) > 0) quad(c0, c1, c2, c3, nn, k); else quad(c0, c3, c2, c1, nn, k);
            }
    }
    // A flat plate: the convex outline pts in the x-y plane (either winding), z from -hz to hz. Stocks, grips, frames.
    void slab(std::initializer_list<std::pair<double, double>> outline, double hz, C k) {
        std::vector<std::pair<double, double>> p(outline);
        double area = 0;
        for (size_t i = 0; i < p.size(); ++i) { auto a = p[i], c = p[(i + 1) % p.size()]; area += a.first * c.second - c.first * a.second; }
        if (area < 0) std::reverse(p.begin(), p.end());   // now counter-clockwise seen from +z
        const size_t n = p.size();
        for (int s = -1; s <= 1; s += 2) {
            V3 nn{0, 0, double(s)};
            uint32_t c0 = v({p[0].first, p[0].second, s * hz}, nn, k);
            for (size_t i = 1; i + 1 < n; ++i) {
                uint32_t a = v({p[i].first, p[i].second, s * hz}, nn, k), c = v({p[i + 1].first, p[i + 1].second, s * hz}, nn, k);
                if (s > 0) b.tri(c0, a, c); else b.tri(c0, c, a);
            }
        }
        for (size_t i = 0; i < n; ++i) {
            auto a = p[i], c = p[(i + 1) % n];
            V3 nn = norm(V3{c.second - a.second, -(c.first - a.first), 0});
            quad({a.first, a.second, -hz}, {c.first, c.second, -hz}, {c.first, c.second, hz}, {a.first, a.second, hz}, nn, k);
        }
    }
    void box(V3 lo, V3 hi, C k) { b.box(lo.x, lo.y, lo.z, hi.x, hi.y, hi.z, k.c); }
    // A closed tube from p0 to p1, radii r0 and r1.
    void tube(V3 p0, V3 p1, double r0, double r1, C k, int seg = 16, bool caps = true) {
        V3 ax = norm(p1 - p0);
        V3 ref = std::fabs(ax.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
        V3 e1 = norm(cross(ax, ref)), e2 = cross(ax, e1);
        double len = std::sqrt(dot(p1 - p0, p1 - p0)), slope = (r0 - r1) / (len > 1e-9 ? len : 1);
        for (int i = 0; i < seg; ++i) {
            double a0 = 2 * MeshBuilder::kPi * i / seg, a1 = 2 * MeshBuilder::kPi * (i + 1) / seg;
            V3 d0 = e1 * std::cos(a0) + e2 * std::sin(a0), d1 = e1 * std::cos(a1) + e2 * std::sin(a1);
            V3 n0 = norm(d0 + ax * slope), n1 = norm(d1 + ax * slope);
            uint32_t q0 = v(p0 + d0 * r0, n0, k), q1 = v(p0 + d1 * r0, n1, k), q2 = v(p1 + d1 * r1, n1, k), q3 = v(p1 + d0 * r1, n0, k);
            b.tri(q0, q1, q2); b.tri(q0, q2, q3);
            if (caps) {
                uint32_t c0 = v(p0, ax * -1, k), a = v(p0 + d1 * r0, ax * -1, k), bb = v(p0 + d0 * r0, ax * -1, k);
                b.tri(c0, a, bb);
                uint32_t c1 = v(p1, ax, k), e = v(p1 + d0 * r1, ax, k), f = v(p1 + d1 * r1, ax, k);
                b.tri(c1, e, f);
            }
        }
    }
    void rod(V3 p0, V3 p1, double r, C k, int seg = 12) { tube(p0, p1, r, r, k, seg); }
    // An ellipsoid (radii rx, ry, rz) with an optional lumpy wobble (rocks, potatoes).
    void blob(V3 c, V3 r, C k, double wobble = 0, uint32_t seed = 1, int seg = 12) {
        auto at = [&](int i, int j, V3& p, V3& n) {
            double th = MeshBuilder::kPi * i / seg, ph = 2 * MeshBuilder::kPi * j / seg;
            V3 d{std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)};
            uint32_t h = (uint32_t(i % seg) * 73856093u) ^ (uint32_t(j % seg) * 19349663u) ^ (seed * 83492791u);
            h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
            double f = (i == 0 || i == seg) ? 1.0 : 1.0 + wobble * ((h % 1000) / 1000.0 - 0.5);
            p = c + V3{d.x * r.x * f, d.y * r.y * f, d.z * r.z * f};
            n = norm(V3{d.x / r.x, d.y / r.y, d.z / r.z});
        };
        for (int i = 0; i < seg; ++i)
            for (int j = 0; j < seg; ++j) {
                V3 p[4], n[4];
                at(i, j, p[0], n[0]); at(i + 1, j, p[1], n[1]); at(i + 1, j + 1, p[2], n[2]); at(i, j + 1, p[3], n[3]);
                uint32_t q[4];
                for (int t = 0; t < 4; ++t) q[t] = v(p[t], n[t], k);
                b.tri(q[0], q[2], q[1]); b.tri(q[0], q[3], q[2]);
            }
    }
};

namespace col {
inline const C bark = rgb(92, 64, 40), wood = rgb(176, 132, 84), wood_end = rgb(214, 178, 122), stone = rgb(128, 126, 120);
inline const C iron = rgb(150, 92, 66), copper_ore = rgb(70, 140, 120), coal = rgb(32, 32, 34), sand = rgb(212, 188, 136);
inline const C steel = rgb(170, 176, 182), dark = rgb(46, 48, 52), rust = rgb(146, 82, 48), copper = rgb(196, 112, 64);
inline const C alu = rgb(206, 210, 214), glass = rgb(150, 200, 210), rubber = rgb(30, 30, 32), white = rgb(232, 230, 222);
inline const C red = rgb(186, 44, 36), yellow = rgb(222, 180, 40), green = rgb(70, 120, 60), olive = rgb(92, 98, 62);
inline const C blue = rgb(52, 92, 168), cloth = rgb(156, 140, 112), paper = rgb(64, 104, 170), black = rgb(22, 22, 24);
inline const C orange = rgb(220, 112, 36), board = rgb(36, 110, 60), gold = rgb(212, 176, 70), cyan = rgb(60, 220, 230);
inline const C bread = rgb(196, 140, 74), meat = rgb(122, 52, 40), tomato = rgb(200, 40, 32), corn = rgb(232, 196, 64);
inline const C leaf = rgb(84, 140, 58), potato = rgb(170, 132, 84), wheat = rgb(214, 180, 96), concrete = rgb(160, 160, 154);
}

// ---------------------------------------------------------------- materials
inline void logs(Kit& k, int v) {
    using namespace col;
    if (v == 0) {   // A: a stack of three short logs
        const V3 at[3] = {{0, 0.07, -0.075}, {0, 0.07, 0.075}, {0, 0.2, 0}};
        for (auto p : at) { k.tube(p + V3{-0.3, 0, 0}, p + V3{0.3, 0, 0}, 0.07, 0.07, bark, 14); k.tube(p + V3{0.3, 0, 0}, p + V3{0.302, 0, 0}, 0.06, 0.06, wood_end, 14); k.tube(p + V3{-0.302, 0, 0}, p + V3{-0.3, 0, 0}, 0.06, 0.06, wood_end, 14); }
    } else {        // B: one thick log with a cut end and a stub branch
        k.tube({-0.35, 0.11, 0}, {0.35, 0.1, 0}, 0.11, 0.095, bark, 16);
        k.tube({0.35, 0.1, 0}, {0.352, 0.1, 0}, 0.085, 0.085, wood_end, 16);
        k.tube({0.05, 0.17, 0}, {0.12, 0.3, 0.03}, 0.025, 0.015, bark, 8);
    }
}
inline void rocks(Kit& k, int v, C c, C fleck, bool flecks, uint32_t seed) {
    if (v == 0) {   // A: a pile of three rocks
        k.blob({-0.06, 0.06, 0}, {0.09, 0.06, 0.08}, c, 0.35, seed);
        k.blob({0.07, 0.05, 0.03}, {0.07, 0.05, 0.06}, shade(c, 0.9), 0.35, seed + 1);
        k.blob({0.01, 0.13, -0.01}, {0.06, 0.05, 0.05}, shade(c, 1.08), 0.35, seed + 2);
        if (flecks) for (int i = 0; i < 6; ++i) k.blob({-0.08 + 0.03 * i, 0.08 + 0.02 * (i % 3), 0.06 - 0.02 * (i % 2)}, {0.015, 0.012, 0.015}, fleck, 0.2, seed + 9 + i, 6);
    } else {        // B: one big chunk in a canvas sling
        k.blob({0, 0.1, 0}, {0.14, 0.1, 0.11}, c, 0.45, seed + 5, 10);
        if (flecks) for (int i = 0; i < 8; ++i) k.blob({-0.1 + 0.028 * i, 0.12 + 0.03 * (i % 3) - 0.03, 0.095 * ((i % 2) ? 1 : -1)}, {0.02, 0.016, 0.012}, fleck, 0.2, seed + 20 + i, 6);
        k.box({-0.16, 0, -0.025}, {0.16, 0.012, 0.025}, col::cloth);
    }
}
inline void sack(Kit& k, int v, C bag, C band, C fill) {
    if (v == 0) {   // A: a tied sack
        k.blob({0, 0.12, 0}, {0.14, 0.12, 0.1}, bag, 0.12, 3, 12);
        k.tube({0, 0.22, 0}, {0, 0.27, 0}, 0.04, 0.025, bag, 10);
        k.tube({0, 0.235, 0}, {0, 0.25, 0}, 0.045, 0.045, band, 10);
    } else {        // B: an open bucket of it
        k.tube({0, 0, 0}, {0, 0.2, 0}, 0.1, 0.12, band, 18);
        k.tube({0, 0.19, 0}, {0, 0.205, 0}, 0.11, 0.11, fill, 18);
        k.blob({0, 0.205, 0}, {0.1, 0.03, 0.1}, fill, 0.2, 7, 10);
    }
}
inline void can(Kit& k, int v, C body, C cap, bool barrel) {
    if (barrel) {
        if (v == 0) {   // A: a small drum
            k.tube({0, 0, 0}, {0, 0.36, 0}, 0.13, 0.13, body, 20);
            for (double y : {0.09, 0.27}) k.tube({0, y, 0}, {0, y + 0.015, 0}, 0.135, 0.135, shade(body, 0.7), 20);
            k.rod({0.06, 0.36, 0}, {0.06, 0.375, 0}, 0.02, cap, 8);
        } else {        // B: a glass jug with a cork
            k.tube({0, 0, 0}, {0, 0.18, 0}, 0.09, 0.09, body, 16);
            k.tube({0, 0.18, 0}, {0, 0.25, 0}, 0.09, 0.03, body, 16);
            k.rod({0, 0.25, 0}, {0, 0.29, 0}, 0.025, cap, 8);
        }
        return;
    }
    if (v == 0) {   // A: a jerry can
        k.box({-0.12, 0, -0.06}, {0.12, 0.32, 0.06}, body);
        k.box({-0.1, 0.3, -0.035}, {0.06, 0.34, 0.035}, shade(body, 0.8));
        k.tube({0.08, 0.32, 0}, {0.11, 0.37, 0}, 0.025, 0.02, cap, 10);
        k.box({-0.123, 0.1, -0.061}, {0.123, 0.12, 0.061}, shade(body, 0.75));
    } else {        // B: a round can with a spout
        k.tube({0, 0, 0}, {0, 0.24, 0}, 0.09, 0.09, body, 18);
        k.tube({0, 0.24, 0}, {0, 0.27, 0}, 0.09, 0.05, shade(body, 0.85), 18);
        k.tube({0.03, 0.26, 0}, {0.12, 0.33, 0}, 0.012, 0.008, cap, 8);
        k.rod({-0.08, 0.2, 0}, {-0.12, 0.2, 0}, 0.01, cap, 6);
    }
}
inline void ingots(Kit& k, int v, C c) {
    if (v == 0) {   // A: three bars stacked 2 + 1
        for (int i = 0; i < 2; ++i) k.obox({0, 0.025, -0.045 + 0.09 * i}, {1, 0, 0}, {0, 1, 0}, {0.13, 0.025, 0.04}, c);
        k.obox({0, 0.075, 0}, {1, 0, 0}, {0, 1, 0}, {0.13, 0.025, 0.04}, shade(c, 1.08));
    } else {        // B: bar stock tied together
        for (int i = 0; i < 4; ++i) k.rod({-0.25, 0.025 + 0.045 * (i / 2), -0.025 + 0.05 * (i % 2)}, {0.25, 0.025 + 0.045 * (i / 2), -0.025 + 0.05 * (i % 2)}, 0.022, c, 8);
        for (double x : {-0.15, 0.15}) k.box({x - 0.01, 0, -0.06}, {x + 0.01, 0.1, 0.06}, col::rust);
    }
}
inline void sheets(Kit& k, int v, C c, C trim) {
    if (v == 0) {   // A: a stack of sheets
        for (int i = 0; i < 4; ++i) k.box({-0.18 + 0.01 * i, 0.012 * i, -0.13 + 0.006 * i}, {0.18 + 0.01 * i, 0.012 * i + 0.01, 0.13 + 0.006 * i}, i % 2 ? c : shade(c, 0.9));
        k.box({-0.02, 0, -0.14}, {0.02, 0.06, 0.14}, trim);
    } else {        // B: a roll
        k.tube({-0.18, 0.08, 0}, {0.18, 0.08, 0}, 0.08, 0.08, c, 18);
        k.tube({-0.185, 0.08, 0}, {0.185, 0.08, 0}, 0.02, 0.02, trim, 8);
    }
}
inline void planks(Kit& k, int v) {
    using namespace col;
    if (v == 0) { for (int i = 0; i < 4; ++i) k.box({-0.4, 0.02 * i, -0.06 + (i % 2) * 0.005}, {0.4, 0.02 * i + 0.019, 0.06 + (i % 2) * 0.005}, i % 2 ? wood : shade(wood, 0.92)); }
    else { for (int i = 0; i < 3; ++i) k.box({-0.4, 0, -0.14 + 0.095 * i}, {0.4, 0.025, -0.06 + 0.095 * i}, shade(wood, 0.9 + 0.06 * i)); k.box({-0.3, 0.025, -0.15}, {-0.27, 0.05, 0.15}, rust); k.box({0.27, 0.025, -0.15}, {0.3, 0.05, 0.15}, rust); }
}
inline void scrap(Kit& k, int v) {
    using namespace col;
    if (v == 0) {   // A: bent panels and a pipe
        k.obox({-0.03, 0.03, 0}, {1, 0.2, 0.1}, {0, 1, 0}, {0.14, 0.006, 0.09}, rust);
        k.obox({0.05, 0.07, 0.03}, {0.8, -0.3, 0.5}, {0, 1, 0.2}, {0.1, 0.005, 0.07}, steel);
        k.rod({-0.15, 0.02, 0.08}, {0.17, 0.05, -0.06}, 0.018, dark, 10);
    } else {        // B: a crushed bale
        k.obox({0, 0.08, 0}, {1, 0, 0.1}, {0, 1, 0}, {0.13, 0.08, 0.1}, rust);
        for (int i = 0; i < 5; ++i) k.obox({-0.1 + 0.05 * i, 0.08 + 0.02 * (i % 2), 0.1}, {1, 0.4 * (i % 2), 0}, {0, 1, 0}, {0.03, 0.05, 0.01}, i % 2 ? steel : dark);
        k.box({-0.14, 0.07, -0.11}, {0.14, 0.09, 0.11}, dark);
    }
}
inline void fabric(Kit& k, int v) {
    using namespace col;
    if (v == 0) {   // A: three folded pieces (canvas, denim, flannel), soft folded edges, tied with twine
        const C c[3] = {cloth, rgb(70, 92, 128), rgb(150, 58, 48)};
        for (int i = 0; i < 3; ++i) {
            double y0 = 0.026 * i, y1 = y0 + 0.024, dx = 0.008 * (i % 2 ? -1 : 1), dz = 0.006 * (i - 1);
            k.box({-0.13 + dx, y0, -0.095 + dz}, {0.12 + dx, y1, 0.095 + dz}, c[i]);
            k.tube({0.12 + dx, (y0 + y1) / 2, -0.095 + dz}, {0.12 + dx, (y0 + y1) / 2, 0.095 + dz}, 0.012, 0.012, shade(c[i], 0.92), 12);   // fold
            k.tube({-0.13 + dx, y0 + 0.006, -0.095 + dz}, {-0.13 + dx, y0 + 0.006, 0.095 + dz}, 0.006, 0.006, shade(c[i], 0.85), 8);       // hem
        }
        k.obox({-0.02, 0.0405, 0}, {1, 0, 0}, {0, 1, 0}, {0.006, 0.042, 0.104}, rgb(196, 170, 110));   // twine around
        k.obox({-0.005, 0.0405, 0}, {1, 0, 0}, {0, 1, 0}, {0.142, 0.042, 0.006}, rgb(196, 170, 110));
        k.blob({-0.02, 0.085, 0}, {0.012, 0.007, 0.012}, rgb(196, 170, 110), 0.2, 50, 6);              // knot
    }
    else { k.tube({-0.12, 0.06, 0}, {0.12, 0.06, 0}, 0.06, 0.06, cloth, 16); k.box({-0.02, 0, -0.065}, {0.02, 0.125, 0.065}, rust); }
}
inline void spool(Kit& k, int v, C wire) {
    using namespace col;
    if (v == 0) {   // A: a cable spool
        k.tube({0, 0.07, -0.06}, {0, 0.07, 0.06}, 0.05, 0.05, wire, 18);
        k.tube({0, 0.07, -0.07}, {0, 0.07, -0.06}, 0.075, 0.075, wood, 18);
        k.tube({0, 0.07, 0.06}, {0, 0.07, 0.07}, 0.075, 0.075, wood, 18);
    } else {        // B: a coil of loose wire
        for (int i = 0; i < 10; ++i) {
            double a0 = 2 * MeshBuilder::kPi * i / 10, a1 = 2 * MeshBuilder::kPi * (i + 1) / 10;
            for (int r = 0; r < 3; ++r) k.rod({0.1 * std::cos(a0), 0.012 + 0.016 * r, 0.1 * std::sin(a0)}, {0.1 * std::cos(a1), 0.012 + 0.016 * r, 0.1 * std::sin(a1)}, 0.009, r == 1 ? shade(wire, 0.8) : wire, 6);
        }
    }
}
inline void electronics(Kit& k, int v) {
    using namespace col;
    if (v == 0) {   // A: a circuit board with chips
        k.box({-0.12, 0, -0.08}, {0.12, 0.008, 0.08}, board);
        k.box({-0.06, 0.008, -0.03}, {0.02, 0.018, 0.04}, black);
        for (int i = 0; i < 4; ++i) k.rod({0.05, 0.008, -0.05 + 0.03 * i}, {0.05, 0.03, -0.05 + 0.03 * i}, 0.008, i % 2 ? yellow : blue, 8);
        k.box({-0.12, 0.008, -0.08}, {-0.1, 0.012, 0.08}, gold);
    } else {        // B: a gutted radio
        k.box({-0.12, 0, -0.05}, {0.12, 0.12, 0.05}, dark);
        k.box({-0.1, 0.02, 0.05}, {0.02, 0.1, 0.052}, steel);
        k.tube({0.06, 0.06, 0.05}, {0.06, 0.06, 0.06}, 0.025, 0.025, black, 14);
        k.box({-0.1, 0.12, -0.03}, {0.1, 0.13, 0.03}, board);
    }
}
inline void gunpowder(Kit& k, int v) {
    using namespace col;
    if (v == 0) { k.tube({0, 0, 0}, {0, 0.14, 0}, 0.06, 0.06, rgb(60, 60, 64), 16); k.tube({0, 0.14, 0}, {0, 0.16, 0}, 0.055, 0.03, steel, 16); k.box({-0.061, 0.04, -0.03}, {-0.059, 0.1, 0.03}, red); }
    else { k.blob({0, 0.06, 0}, {0.08, 0.06, 0.07}, rgb(120, 104, 80), 0.1, 4); k.tube({0, 0.1, 0}, {0, 0.14, 0}, 0.03, 0.015, rgb(120, 104, 80), 10); k.tube({0, 0.11, 0}, {0, 0.12, 0}, 0.034, 0.034, black, 10); }
}
inline void military_alloy(Kit& k, int v) {
    using namespace col;
    if (v == 0) { k.obox({0, 0.03, 0}, {1, 0, 0}, {0, 1, 0}, {0.16, 0.03, 0.1}, olive); k.box({-0.1, 0.06, -0.04}, {0.04, 0.062, 0.04}, yellow); k.box({0.06, 0.06, -0.08}, {0.14, 0.062, 0.08}, black); }
    else { for (int i = 0; i < 3; ++i) k.obox({0, 0.02 + 0.04 * i, 0}, {1, 0, 0.05 * i}, {0, 1, 0}, {0.15, 0.018, 0.09}, i == 2 ? olive : shade(olive, 0.85)); k.box({-0.03, 0.1, -0.03}, {0.03, 0.102, 0.03}, white); }
}
inline void circuit_core(Kit& k, int v) {
    using namespace col;
    if (v == 0) { k.box({-0.06, 0, -0.06}, {0.06, 0.12, 0.06}, dark); k.box({-0.04, 0.02, 0.06}, {0.04, 0.1, 0.064}, cyan); k.box({-0.04, 0.12, -0.04}, {0.04, 0.125, 0.04}, gold); }
    else { k.tube({0, 0, 0}, {0, 0.14, 0}, 0.05, 0.05, glass, 6); k.tube({0, 0.02, 0}, {0, 0.12, 0}, 0.03, 0.03, cyan, 6); k.tube({0, 0.14, 0}, {0, 0.16, 0}, 0.055, 0.055, steel, 6); k.tube({0, -0.0, 0}, {0, 0.02, 0}, 0.055, 0.055, steel, 6); }
}
inline void power_cell(Kit& k, int v) {
    using namespace col;
    if (v == 0) { k.tube({0, 0, 0}, {0, 0.2, 0}, 0.045, 0.045, olive, 16); k.tube({0, 0.2, 0}, {0, 0.215, 0}, 0.02, 0.02, steel, 10); k.tube({0, 0.08, 0}, {0, 0.12, 0}, 0.046, 0.046, yellow, 16); }
    else { k.box({-0.08, 0, -0.05}, {0.08, 0.14, 0.05}, dark); k.box({-0.06, 0.14, -0.02}, {-0.03, 0.16, 0.02}, red); k.box({0.03, 0.14, -0.02}, {0.06, 0.16, 0.02}, black); k.box({-0.07, 0.04, 0.05}, {0.07, 0.09, 0.052}, cyan); }
}
// APOC_VAULT: the four bunker-only materials, the Antiviral Serum and the vault strongboxes (two designs each,
// design A ships until Nate picks).
inline void mutagen_gland(Kit& k, int v) {
    using namespace col;
    const C flesh = rgb(176, 92, 120), vein = rgb(110, 30, 70), ooze = rgb(150, 230, 70);
    if (v == 0) {   // A: a specimen canister: steel ends and ribs, green culture fluid behind the glass bands, the gland on the lid
        k.tube({0, 0, 0}, {0, 0.016, 0}, 0.064, 0.064, steel, 18);
        k.tube({0, 0.016, 0}, {0, 0.14, 0}, 0.058, 0.058, ooze, 18);
        for (int i = 0; i < 4; ++i) { double a = i * MeshBuilder::kPi / 2 + 0.3; k.rod({0.06 * std::cos(a), 0.016, 0.06 * std::sin(a)}, {0.06 * std::cos(a), 0.14, 0.06 * std::sin(a)}, 0.007, steel, 8); }
        k.tube({0, 0.14, 0}, {0, 0.158, 0}, 0.064, 0.064, steel, 18);
        k.blob({0, 0.172, 0}, {0.034, 0.018, 0.03}, flesh, 0.3, 21, 10);
        k.box({0.045, 0.05, 0.038}, {0.05, 0.1, 0.044}, yellow);
    } else {        // B: the raw gland on a steel tray: a lumpy organ, veins, a green ooze spot
        k.box({-0.13, 0, -0.09}, {0.13, 0.01, 0.09}, steel);
        k.box({-0.13, 0.01, -0.09}, {0.13, 0.02, -0.082}, steel); k.box({-0.13, 0.01, 0.082}, {0.13, 0.02, 0.09}, steel);
        k.blob({-0.01, 0.045, 0}, {0.085, 0.04, 0.06}, flesh, 0.3, 22, 14);
        k.blob({0.07, 0.035, 0.03}, {0.035, 0.03, 0.03}, shade(flesh, 0.85), 0.3, 23, 10);
        for (int i = 0; i < 3; ++i) k.tube({-0.06 + 0.04 * i, 0.07, -0.03}, {-0.03 + 0.04 * i, 0.06, 0.04}, 0.004, 0.003, vein, 6);
        k.blob({-0.05, 0.08, 0.01}, {0.018, 0.008, 0.018}, ooze, 0, 1, 8);
    }
}
inline void composite_plate(Kit& k, int v) {
    using namespace col;
    const C tan = rgb(178, 160, 120), edge = rgb(70, 66, 58);
    if (v == 0) {   // A: two curved ceramic armour plates in a stack, rubber edging, a webbing strap
        for (int i = 0; i < 2; ++i) {
            double y = 0.012 + 0.026 * i;
            for (int s = -2; s <= 2; ++s) {   // a gentle curve across z
                double z = s * 0.032, lift = 0.006 * (4 - s * s) / 4.0;
                k.obox({0, y + lift, z}, {1, 0, 0}, {0, 1, -0.12 * s}, {0.15, 0.01, 0.017}, i ? tan : shade(tan, 0.9));
            }
            k.box({-0.152, y - 0.01, -0.085}, {0.152, y + 0.012, -0.078}, edge); k.box({-0.152, y - 0.01, 0.078}, {0.152, y + 0.012, 0.085}, edge);
        }
        k.box({-0.02, 0.0, -0.09}, {0.02, 0.064, 0.09}, olive);
    } else {        // B: a flat composite tile with a hex face (ceramic hex strike face on a dark backing)
        k.box({-0.15, 0, -0.1}, {0.15, 0.018, 0.1}, rgb(48, 52, 44));
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 7; ++c) {
                double x = -0.12 + c * 0.04 + (r % 2) * 0.02, z = -0.075 + r * 0.037;
                if (x > 0.135) continue;
                k.tube({x, 0.018, z}, {x, 0.03, z}, 0.019, 0.019, (r + c) % 3 ? tan : shade(tan, 0.88), 6);
            }
    }
}
inline void servo_actuator(Kit& k, int v) {
    using namespace col;
    const C yel = rgb(232, 176, 30);
    if (v == 0) {   // A: a rotary servo: motor can, yellow gearbox, splined output shaft, cable pigtail
        k.tube({-0.13, 0.05, 0}, {0.0, 0.05, 0}, 0.045, 0.045, dark, 18);
        for (int i = 0; i < 5; ++i) k.tube({-0.12 + 0.022 * i, 0.05, 0}, {-0.112 + 0.022 * i, 0.05, 0}, 0.047, 0.047, black, 18);
        k.box({0.0, 0.0, -0.055}, {0.09, 0.1, 0.055}, yel);
        k.box({0.09, 0.02, -0.04}, {0.1, 0.08, 0.04}, shade(yel, 0.8));
        k.tube({0.1, 0.05, 0}, {0.15, 0.05, 0}, 0.014, 0.014, steel, 10);
        k.tube({0.13, 0.05, 0}, {0.15, 0.05, 0}, 0.017, 0.017, steel, 8);
        k.tube({-0.13, 0.03, 0.02}, {-0.18, 0.006, 0.06}, 0.006, 0.006, black, 6);
        k.box({-0.19, 0, 0.05}, {-0.17, 0.014, 0.075}, white);
    } else {        // B: a linear actuator: barrel, chrome rod, clevis ends, side motor
        k.tube({-0.16, 0.035, 0}, {0.05, 0.035, 0}, 0.028, 0.028, rgb(60, 64, 70), 16);
        k.tube({0.05, 0.035, 0}, {0.15, 0.035, 0}, 0.012, 0.012, alu, 12);
        for (double x : {-0.175, 0.165}) { k.box({x - 0.012, 0.02, -0.014}, {x + 0.012, 0.05, 0.014}, steel); k.tube({x, 0.035, -0.018}, {x, 0.035, 0.018}, 0.006, 0.006, black, 8); }
        k.tube({-0.12, 0.035, 0.03}, {-0.12, 0.035, 0.095}, 0.025, 0.025, yel, 16);
        k.box({-0.15, 0.008, 0.02}, {-0.09, 0.062, 0.04}, shade(yel, 0.8));
    }
}
inline void reactor_core(Kit& k, int v) {
    using namespace col;
    const C glow = rgb(90, 240, 255), lead = rgb(80, 84, 92);
    if (v == 0) {   // A: a shielded canister: steel can, three glowing window bands, hazard ring, carry handles
        k.tube({0, 0, 0}, {0, 0.03, 0}, 0.085, 0.085, lead, 20);
        k.tube({0, 0.03, 0}, {0, 0.23, 0}, 0.075, 0.075, steel, 20);
        for (double y : {0.07, 0.12, 0.17}) k.tube({0, y, 0}, {0, y + 0.018, 0}, 0.077, 0.077, glow, 20);
        k.tube({0, 0.205, 0}, {0, 0.222, 0}, 0.078, 0.078, yellow, 20);
        k.tube({0, 0.23, 0}, {0, 0.26, 0}, 0.085, 0.07, lead, 20);
        for (int s = -1; s <= 1; s += 2) { k.rod({s * 0.03, 0.26, 0}, {s * 0.03, 0.29, 0}, 0.007, steel, 8); }
        k.rod({-0.03, 0.29, 0}, {0.03, 0.29, 0}, 0.007, steel, 8);
    } else {        // B: the bare core: a glowing sphere held in a cage of four rods between two lead discs
        k.tube({0, 0, 0}, {0, 0.03, 0}, 0.09, 0.09, lead, 20);
        k.tube({0, 0.2, 0}, {0, 0.23, 0}, 0.09, 0.09, lead, 20);
        k.blob({0, 0.115, 0}, {0.06, 0.06, 0.06}, glow, 0.05, 31, 14);
        for (int i = 0; i < 4; ++i) { double a = i * MeshBuilder::kPi / 2 + 0.4; k.rod({0.075 * std::cos(a), 0.03, 0.075 * std::sin(a)}, {0.075 * std::cos(a), 0.2, 0.075 * std::sin(a)}, 0.008, steel, 8); }
        k.box({-0.091, 0.008, -0.02}, {-0.089, 0.022, 0.02}, yellow);
    }
}
inline void serum(Kit& k, int v) {
    using namespace col;
    const C fluid = rgb(140, 220, 80);
    if (v == 0) {   // A: an autoinjector pen: grey body, fluid window, red safety cap, green tip
        k.tube({-0.08, 0.016, 0}, {0.06, 0.016, 0}, 0.016, 0.016, rgb(200, 202, 206), 14);
        k.tube({-0.02, 0.016, 0}, {0.03, 0.016, 0}, 0.0165, 0.0165, fluid, 14);
        k.tube({0.06, 0.016, 0}, {0.085, 0.016, 0}, 0.0165, 0.0165, rgb(60, 170, 70), 14);
        k.tube({-0.1, 0.016, 0}, {-0.08, 0.016, 0}, 0.012, 0.012, red, 12);
        k.box({-0.07, 0.03, -0.006}, {-0.03, 0.033, 0.006}, yellow);
    } else {        // B: three vials in a little foam tray
        k.box({-0.07, 0, -0.03}, {0.07, 0.03, 0.03}, rgb(50, 52, 56));
        for (int i = 0; i < 3; ++i) {
            double x = -0.042 + 0.042 * i;
            k.tube({x, 0.065, 0}, {x, 0.085, 0}, 0.012, 0.012, glass, 12);
            k.tube({x, 0.02, 0}, {x, 0.065, 0}, 0.012, 0.012, fluid, 12);
            k.tube({x, 0.085, 0}, {x, 0.097, 0}, 0.013, 0.013, i == 1 ? red : white, 12);
        }
    }
}
// The vault strongbox; the stripe colour tells the bunkers apart (0 Quarantine green, 1 Garrison orange, 2 Reactor cyan).
inline void strongbox(Kit& k, int v, int bunker) {
    using namespace col;
    const C tint = bunker == 0 ? rgb(90, 200, 70) : bunker == 1 ? rgb(230, 120, 30) : rgb(60, 200, 230);
    const C body = rgb(70, 74, 78), metal = rgb(140, 146, 152);
    if (v == 0) {   // A: a steel strongbox: ribbed walls, a keycard slot with a red lamp, two handles, coloured band
        k.box({-0.22, 0, -0.14}, {0.22, 0.24, 0.14}, body);
        k.box({-0.225, 0.2, -0.145}, {0.225, 0.25, 0.145}, shade(body, 1.2));
        for (double x : {-0.15, -0.05, 0.05, 0.15}) k.box({x - 0.01, 0.02, -0.146}, {x + 0.01, 0.19, 0.146}, metal);
        k.box({-0.226, 0.12, -0.146}, {0.226, 0.15, 0.146}, tint);
        k.box({-0.05, 0.155, 0.142}, {0.05, 0.195, 0.15}, black);   // keycard reader (front, +z)
        k.box({-0.035, 0.172, 0.15}, {0.035, 0.176, 0.152}, rgb(20, 20, 20));
        k.box({0.03, 0.182, 0.15}, {0.042, 0.19, 0.152}, red);
        for (int s = -1; s <= 1; s += 2) { k.rod({s * 0.235, 0.16, -0.05}, {s * 0.235, 0.16, 0.05}, 0.008, steel, 8); k.rod({s * 0.226, 0.16, -0.05}, {s * 0.235, 0.16, -0.05}, 0.008, steel, 8); k.rod({s * 0.226, 0.16, 0.05}, {s * 0.235, 0.16, 0.05}, 0.008, steel, 8); }
    } else {        // B: a rugged military case: rounded lid, four latches, hazard stripes, stencil plate
        k.box({-0.24, 0, -0.15}, {0.24, 0.17, 0.15}, olive);
        k.box({-0.245, 0.17, -0.155}, {0.245, 0.22, 0.155}, shade(olive, 1.15));
        k.box({-0.235, 0.22, -0.145}, {0.235, 0.235, 0.145}, shade(olive, 1.05));
        for (double x : {-0.17, -0.06, 0.06, 0.17}) k.box({x - 0.02, 0.13, 0.15}, {x + 0.02, 0.2, 0.158}, metal);   // latches (front, +z)
        for (int i = 0; i < 6; ++i) k.obox({-0.2 + 0.05 * i, 0.06, 0.151}, {1, 0, 0}, {0.6, 1, 0}, {0.012, 0.035, 0.002}, i % 2 ? black : tint);
        k.box({0.1, 0.03, 0.15}, {0.2, 0.09, 0.152}, tint);
        k.box({-0.08, 0.235, -0.02}, {0.08, 0.25, 0.02}, black);   // handle
    }
}
inline void blueprint(Kit& k, int v) {
    using namespace col;
    if (v == 0) { k.tube({-0.18, 0.03, 0}, {0.18, 0.03, 0}, 0.03, 0.03, paper, 14); k.tube({-0.04, 0.03, 0}, {-0.02, 0.03, 0}, 0.032, 0.032, red, 14); }
    else { k.box({-0.14, 0, -0.1}, {0.14, 0.006, 0.1}, paper); for (int i = 0; i < 4; ++i) k.box({-0.12, 0.006, -0.08 + 0.05 * i}, {0.1, 0.007, -0.075 + 0.05 * i}, white); k.box({0.04, 0.006, -0.08}, {0.045, 0.007, 0.08}, white); }
}
inline void crop(Kit& k, int v, int which) {
    using namespace col;
    if (which == 0) {   // potato
        if (v == 0) { k.blob({-0.03, 0.03, 0}, {0.05, 0.03, 0.035}, potato, 0.25, 11); k.blob({0.04, 0.028, 0.02}, {0.04, 0.028, 0.03}, shade(potato, 0.92), 0.25, 12); }
        else { k.blob({0, 0.04, 0}, {0.07, 0.04, 0.05}, potato, 0.3, 13); k.tube({0.02, 0.07, 0}, {0.04, 0.1, 0.01}, 0.006, 0.003, leaf, 6); }
    } else if (which == 1) {   // corn
        if (v == 0) { k.tube({-0.12, 0.035, 0}, {0.1, 0.035, 0}, 0.035, 0.02, corn, 14); k.obox({0.0, 0.04, 0.02}, {1, 0.1, 0.3}, {0, 1, 0}, {0.13, 0.003, 0.025}, leaf); }
        else { for (int i = 0; i < 2; ++i) k.tube({-0.1, 0.03, -0.035 + 0.07 * i}, {0.1, 0.03, -0.035 + 0.07 * i}, 0.03, 0.02, corn, 12); k.box({-0.13, 0, -0.07}, {-0.1, 0.06, 0.07}, wheat); }
    } else if (which == 2) {   // tomato
        if (v == 0) { k.blob({0, 0.035, 0}, {0.04, 0.035, 0.04}, tomato, 0.06, 14); k.tube({0, 0.068, 0}, {0, 0.08, 0}, 0.006, 0.004, leaf, 6); }
        else { for (int i = 0; i < 3; ++i) k.blob({-0.045 + 0.045 * i, 0.025, 0.01 * (i % 2)}, {0.025, 0.025, 0.025}, tomato, 0.05, 15 + i, 10); k.rod({-0.06, 0.05, 0}, {0.06, 0.05, 0}, 0.004, leaf, 5); }
    } else {   // wheat
        if (v == 0) { for (int i = 0; i < 7; ++i) { double z = -0.03 + 0.01 * i; k.rod({-0.2, 0.02, z}, {0.12, 0.02 + 0.005 * (i % 3), z}, 0.004, wheat, 5); k.tube({0.12, 0.02 + 0.005 * (i % 3), z}, {0.2, 0.025 + 0.005 * (i % 3), z}, 0.008, 0.004, shade(wheat, 1.1), 6); } k.tube({-0.06, 0.02, -0.04}, {-0.06, 0.02, 0.04}, 0.02, 0.02, rust, 8); }
        else { k.blob({0, 0.1, 0}, {0.12, 0.1, 0.09}, cloth, 0.1, 16); k.blob({0, 0.2, 0}, {0.07, 0.03, 0.06}, wheat, 0.4, 17); }
    }
}
inline void meal(Kit& k, int v, int which) {
    using namespace col;
    if (which == 0) {   // cooked meat
        if (v == 0) { k.blob({0, 0.02, 0}, {0.08, 0.02, 0.06}, meat, 0.15, 21); k.rod({0.06, 0.02, 0}, {0.13, 0.02, 0}, 0.008, white, 8); }
        else { k.tube({0, 0, 0}, {0, 0.01, 0}, 0.1, 0.1, steel, 18); k.blob({0, 0.025, 0}, {0.07, 0.018, 0.05}, meat, 0.15, 22); }
    } else if (which == 1) {   // stew
        if (v == 0) { k.tube({0, 0, 0}, {0, 0.1, 0}, 0.09, 0.1, dark, 18); k.tube({0, 0.1, 0}, {0, 0.104, 0}, 0.085, 0.085, rgb(130, 70, 40), 18); k.rod({-0.1, 0.09, 0}, {-0.14, 0.09, 0}, 0.008, dark, 6); k.rod({0.1, 0.09, 0}, {0.14, 0.09, 0}, 0.008, dark, 6); }
        else { k.tube({0, 0, 0}, {0, 0.05, 0}, 0.05, 0.08, white, 18); k.tube({0, 0.05, 0}, {0, 0.054, 0}, 0.072, 0.072, rgb(130, 70, 40), 18); k.blob({0.02, 0.056, 0.01}, {0.015, 0.01, 0.015}, col::potato, 0.1, 30, 6); k.blob({-0.025, 0.056, -0.01}, {0.012, 0.008, 0.012}, col::orange, 0.1, 31, 6); }
    } else if (which == 2) {   // bread
        if (v == 0) { k.blob({0, 0.045, 0}, {0.12, 0.045, 0.06}, bread, 0.05, 23); for (int i = 0; i < 3; ++i) k.obox({-0.06 + 0.06 * i, 0.088, 0}, {0.3, 0, 1}, {0, 1, 0}, {0.005, 0.003, 0.04}, shade(bread, 1.2)); }
        else { k.tube({-0.14, 0.03, 0}, {0.14, 0.03, 0}, 0.03, 0.025, bread, 14); for (int i = 0; i < 4; ++i) k.obox({-0.09 + 0.06 * i, 0.058, 0}, {1, 0, 0.6}, {0, 1, 0}, {0.022, 0.003, 0.006}, shade(bread, 1.25)); }
    } else {   // clean water
        if (v == 0) { k.tube({0, 0, 0}, {0, 0.2, 0}, 0.035, 0.035, glass, 14); k.tube({0, 0.2, 0}, {0, 0.24, 0}, 0.035, 0.015, glass, 14); k.tube({0, 0.24, 0}, {0, 0.26, 0}, 0.016, 0.016, blue, 10); k.tube({0, 0.07, 0}, {0, 0.13, 0}, 0.036, 0.036, white, 14); }
        else { k.tube({0, 0, 0}, {0, 0.18, 0}, 0.06, 0.06, steel, 16); k.tube({0, 0.18, 0}, {0, 0.2, 0}, 0.03, 0.03, dark, 10); k.rod({-0.06, 0.15, 0}, {-0.09, 0.15, 0}, 0.006, dark, 6); }
    }
}

// ---------------------------------------------------------------- tools, weapons, guns
// Drawn in profile: handle along x, the working end in the x-y plane, thin along z, like a tool lying on its side.
inline void arc(Kit& k, V3 c, double r, double a0, double a1, double thick, C col, int seg = 6) {
    for (int i = 0; i < seg; ++i) {
        double t0 = a0 + (a1 - a0) * i / seg, t1 = a0 + (a1 - a0) * (i + 1) / seg;
        k.rod(c + V3{r * std::cos(t0), r * std::sin(t0), 0}, c + V3{r * std::cos(t1), r * std::sin(t1), 0}, thick, col, 8);
    }
}
inline void grip_wrap(Kit& k, double x0, double x1, double r, C c, int bands) {
    k.tube({x0, 0, 0}, {x1, 0, 0}, r, r, c, 12);
    for (int i = 0; i < bands; ++i) { double x = x0 + (x1 - x0) * (i + 0.5) / bands; k.tube({x - 0.004, 0, 0}, {x + 0.004, 0, 0}, r * 1.12, r * 1.12, shade(c, 0.75), 12); }
}
inline void tool(Kit& k, const std::string& id, int v) {
    using namespace col;
    const V3 X{1, 0, 0}, Y{0, 1, 0};
    if (id == "apoc_pickaxe") {
        k.tube({-0.36, 0, 0}, {0.3, 0, 0}, 0.017, 0.021, v ? wood : rgb(214, 178, 40), 12);
        grip_wrap(k, -0.36, -0.2, 0.022, black, 4);
        k.tube({0.3, -0.035, 0}, {0.3, 0.035, 0}, 0.032, 0.032, dark, 12);   // eye
        if (v == 0) {   // A: double pick, tips curving back
            k.tube({0.3, 0.03, 0}, {0.27, 0.16, 0}, 0.024, 0.013, steel, 8); k.tube({0.27, 0.16, 0}, {0.22, 0.24, 0}, 0.013, 0.003, steel, 8);
            k.tube({0.3, -0.03, 0}, {0.27, -0.16, 0}, 0.024, 0.013, steel, 8); k.tube({0.27, -0.16, 0}, {0.22, -0.24, 0}, 0.013, 0.003, steel, 8);
        } else {        // B: pick one side, flat mattock blade the other
            k.tube({0.3, 0.03, 0}, {0.26, 0.2, 0}, 0.024, 0.004, dark, 8);
            k.obox({0.28, -0.12, 0}, {-0.15, -1, 0}, {0, 0, 1}, {0.1, 0.035, 0.008}, dark);
            k.obox({0.255, -0.215, 0}, {1, -0.1, 0}, {0, 0, 1}, {0.004, 0.038, 0.004}, steel);   // sharpened edge
        }
    } else if (id == "apoc_sledgehammer") {
        k.tube({-0.42, 0, 0}, {0.32, 0, 0}, 0.019, 0.022, v ? rgb(220, 190, 40) : wood, 12);
        grip_wrap(k, -0.42, -0.24, 0.024, v ? black : rgb(60, 40, 30), v ? 6 : 0);
        if (v == 0) {   // A: square head, chamfered faces, wedge
            k.obox({0.34, 0, 0}, Y, X, {0.075, 0.04, 0.04}, dark);
            for (int s = -1; s <= 1; s += 2) k.obox({0.34, s * 0.083, 0}, Y, X, {0.008, 0.034, 0.034}, steel);
        } else {        // B: round drilling hammer head
            k.tube({0.34, -0.09, 0}, {0.34, 0.09, 0}, 0.045, 0.045, rgb(70, 74, 80), 18);
            for (int s = -1; s <= 1; s += 2) k.tube({0.34, s * 0.09, 0}, {0.34, s * 0.1, 0}, 0.045, 0.038, steel, 18);
        }
    } else if (id == "apoc_chainsaw") {
        C body = v ? rgb(214, 96, 28) : rgb(224, 190, 30), trim = v ? rgb(240, 240, 236) : dark;
        k.blob({-0.08, 0.09, 0}, {0.14, 0.085, 0.065}, body, 0, 1, 14);              // engine body
        k.blob({-0.1, 0.12, 0.0}, {0.07, 0.045, 0.068}, trim, 0, 2, 10);              // top cover
        k.tube({-0.2, 0.06, 0.07}, {-0.2, 0.06, 0.071}, 0.04, 0.04, black, 14);       // starter
        arc(k, {-0.12, 0.17, 0}, 0.07, 0.0, MeshBuilder::kPi, 0.012, black);         // rear handle loop
        arc(k, {0.0, 0.1, 0}, 0.09, -0.3, 1.9, 0.011, black, 8);                     // front wrap handle
        k.obox({0.25, 0.07, 0}, X, Y, {0.2, 0.03, 0.006}, steel);                     // bar
        k.tube({0.45, 0.07, -0.006}, {0.45, 0.07, 0.006}, 0.03, 0.03, steel, 14);
        k.obox({0.25, 0.07, 0}, X, Y, {0.2, 0.033, 0.003}, dark);                      // chain
    } else if (id == "apoc_wrench_set") {
        auto spanner = [&](V3 c, double ang, double len, C col) {
            V3 u{std::cos(ang), std::sin(ang), 0}, n{-u.y, u.x, 0};
            k.obox(c, u, {0, 0, 1}, {len, 0.011, 0.004}, col);
            for (int e = -1; e <= 1; e += 2) {
                V3 h = c + u * (e * (len + 0.018));
                k.tube(h + V3{0, 0, -0.005}, h + V3{0, 0, 0.005}, 0.022, 0.022, col, 14);
                for (int s = -1; s <= 1; s += 2) k.obox(h + u * (e * 0.022) + n * (s * 0.014), u, {0, 0, 1}, {0.014, 0.006, 0.005}, col);
            }
        };
        if (v == 0) {   // A: one big adjustable wrench
            k.obox({-0.06, 0, 0}, X, Y, {0.16, 0.016, 0.006}, steel);
            k.tube({0.13, 0, -0.008}, {0.13, 0, 0.008}, 0.035, 0.035, steel, 16);
            k.obox({0.175, 0.028, 0}, X, Y, {0.03, 0.012, 0.009}, steel);          // fixed jaw
            k.obox({0.17, -0.02, 0}, X, Y, {0.028, 0.01, 0.009}, rgb(130, 134, 140)); // moving jaw
            k.tube({0.12, -0.03, -0.006}, {0.12, -0.03, 0.006}, 0.008, 0.008, dark, 8);  // worm
            k.obox({-0.15, 0, 0}, X, Y, {0.07, 0.019, 0.008}, red);
        } else {        // B: three double open-end spanners, fanned
            spanner({0, 0, 0}, 0.0, 0.14, steel);
            spanner({0, 0, 0.012}, 0.25, 0.12, rgb(190, 194, 198));
            spanner({0, 0, 0.024}, -0.25, 0.1, rgb(150, 154, 160));
        }
    } else if (id == "apoc_angle_grinder") {
        C body = v ? rgb(30, 110, 170) : rgb(210, 60, 40);
        k.tube({-0.22, 0, 0}, {0.06, 0, 0}, 0.038, 0.046, body, 16);
        k.tube({-0.25, 0, 0}, {-0.22, 0, 0}, 0.02, 0.038, black, 12);                  // cable end
        k.obox({0.1, 0.0, 0}, X, Y, {0.05, 0.045, 0.04}, dark);                          // gear head
        k.tube({0.12, -0.1, 0}, {0.12, -0.045, 0}, 0.008, 0.008, dark, 8);             // spindle
        k.tube({0.12, -0.1, 0}, {0.12, -0.094, 0}, 0.07, 0.07, steel, 22);             // disc
        k.tube({0.12, -0.093, 0}, {0.12, -0.04, 0}, 0.075, 0.075, rgb(90, 90, 96), 22, false); // guard
        k.tube({0.1, 0.04, 0}, {0.1, 0.13, 0}, 0.015, 0.013, black, 10);              // side handle
        if (v) k.obox({-0.08, 0.045, 0}, X, Y, {0.04, 0.006, 0.012}, black);           // paddle switch
    } else if (id == "apoc_cutting_torch") {
        k.tube({-0.22, 0, 0}, {0.04, 0, 0}, 0.016, 0.018, steel, 12);
        k.obox({0.06, 0.0, 0}, X, Y, {0.025, 0.02, 0.014}, copper);                    // mixer
        k.tube({0.08, 0, 0}, {0.2, -0.06, 0}, 0.009, 0.005, copper, 8);                // angled tip
        for (int s = -1; s <= 1; s += 2) k.tube({-0.12, 0.022, s * 0.01}, {-0.12, 0.045, s * 0.01}, 0.009, 0.009, s < 0 ? red : green, 8); // valves
        k.obox({-0.04, -0.026, 0}, {1, 0.3, 0}, {0, 0, 1}, {0.06, 0.006, 0.008}, steel);  // oxygen lever
        if (v == 0) {   // A: with hoses running back to a small bottle
            k.tube({-0.22, 0.0, 0}, {-0.32, -0.04, 0.02}, 0.008, 0.008, red, 6);
            k.tube({-0.32, -0.04, 0.02}, {-0.36, 0.02, 0.05}, 0.008, 0.008, red, 6);
            k.tube({-0.42, -0.12, 0.06}, {-0.42, 0.14, 0.06}, 0.05, 0.05, green, 16);
            k.tube({-0.42, 0.14, 0.06}, {-0.42, 0.18, 0.06}, 0.05, 0.02, green, 16);
            k.tube({-0.42, 0.18, 0.06}, {-0.42, 0.21, 0.06}, 0.015, 0.015, steel, 8);
        } else {        // B: a handheld MAP-gas bottle on the handle
            k.tube({-0.42, 0, 0}, {-0.22, 0, 0}, 0.034, 0.034, yellow, 16);
            k.tube({-0.22, 0, 0}, {-0.2, 0, 0}, 0.034, 0.018, black, 16);
        }
    } else if (id == "apoc_pry_bar") {
        C c = v ? rgb(40, 70, 150) : red;
        if (v == 0) {   // A: crowbar, gooseneck claw one end, chisel the other
            k.tube({-0.36, 0, 0}, {0.26, 0, 0}, 0.013, 0.013, c, 6);
            arc(k, {0.26, 0.05, 0}, 0.05, -MeshBuilder::kPi / 2, MeshBuilder::kPi * 0.55, 0.013, c, 8);
            k.tube({0.25, 0.1, 0}, {0.2, 0.085, 0}, 0.013, 0.004, c, 6);
            k.tube({-0.36, 0, 0}, {-0.42, 0.02, 0}, 0.013, 0.004, c, 6);
        } else {        // B: flat wonder bar
            k.obox({0, 0, 0}, X, Y, {0.17, 0.016, 0.004}, c);
            k.obox({0.19, 0.03, 0}, {0.5, 1, 0}, {0, 0, 1}, {0.04, 0.016, 0.004}, c);
            k.obox({-0.19, -0.01, 0}, {1, 0.3, 0}, {0, 0, 1}, {0.03, 0.018, 0.003}, steel);
            k.tube({-0.05, 0, -0.005}, {-0.05, 0, 0.005}, 0.008, 0.008, dark, 8);
        }
    } else if (id == "apoc_pipe_club") {
        C p = v ? rust : rgb(150, 156, 160);
        k.tube({-0.35, 0, 0}, {0.3, 0, 0}, 0.017, 0.017, p, 12);
        grip_wrap(k, -0.36, -0.18, 0.021, v ? cloth : black, 5);
        if (v == 0) {   // A: tee fitting on the end
            k.tube({0.29, 0, 0}, {0.34, 0, 0}, 0.025, 0.025, dark, 12);
            k.tube({0.34, -0.05, 0}, {0.34, 0.05, 0}, 0.025, 0.025, dark, 12);
        } else {        // B: bolts poked through the end
            k.tube({0.18, 0, 0}, {0.3, 0, 0}, 0.024, 0.024, shade(rust, 0.8), 12);
            for (int i = 0; i < 5; ++i) { double x = 0.19 + 0.025 * i, a = i * 1.2; k.rod({x, -0.045 * std::cos(a), -0.045 * std::sin(a)}, {x, 0.045 * std::cos(a), 0.045 * std::sin(a)}, 0.005, steel, 6); }
        }
    } else if (id == "apoc_spear") {
        k.tube({-0.7, 0, 0}, {0.5, 0, 0}, 0.016, 0.014, v ? rgb(120, 70, 40) : wood, 10);
        if (v == 0) {   // A: kitchen knife lashed to a pole
            k.obox({0.62, 0.005, 0}, {1, 0.02, 0}, {0, 0, 1}, {0.12, 0.016, 0.0025}, steel);
            k.obox({0.75, 0.003, 0}, {1, -0.25, 0}, {0, 0, 1}, {0.016, 0.01, 0.0025}, steel);
            for (int i = 0; i < 6; ++i) k.tube({0.42 + 0.017 * i, 0, 0}, {0.43 + 0.017 * i, 0, 0}, 0.019, 0.019, cloth, 8);
        } else {        // B: sharpened rebar spike set in the shaft
            k.tube({0.45, 0, 0}, {0.68, 0, 0}, 0.009, 0.009, rust, 8);
            k.tube({0.68, 0, 0}, {0.78, 0, 0}, 0.009, 0.001, rust, 8);
            k.tube({0.44, 0, 0}, {0.52, 0, 0}, 0.02, 0.02, dark, 10);
            grip_wrap(k, -0.2, 0.0, 0.019, red, 4);
        }
    } else if (id == "apoc_cleaver") {
        if (v == 0) {   // A: butcher's cleaver, wood handle, rivets
            k.obox({-0.17, 0, 0}, X, Y, {0.08, 0.016, 0.012}, wood);
            for (int i = 0; i < 3; ++i) k.tube({-0.22 + 0.05 * i, 0, -0.013}, {-0.22 + 0.05 * i, 0, 0.013}, 0.005, 0.005, steel, 8);
            k.obox({0.06, -0.035, 0}, X, Y, {0.15, 0.055, 0.003}, rgb(150, 150, 152));
            k.obox({0.06, -0.088, 0}, X, Y, {0.15, 0.003, 0.0015}, white);
            k.tube({0.17, -0.0, -0.004}, {0.17, -0.0, 0.004}, 0.008, 0.008, dark, 8);
        } else {        // B: machete-style, curved belly, rubber handle
            k.obox({-0.18, 0, 0}, X, Y, {0.09, 0.016, 0.012}, black);
            k.obox({0.08, -0.012, 0}, {1, 0.05, 0}, {0, 0, 1}, {0.18, 0.025, 0.0025}, steel);
            k.obox({0.24, -0.02, 0}, {1, -0.35, 0}, {0, 0, 1}, {0.05, 0.03, 0.0025}, steel);
            k.obox({0.08, -0.04, 0}, {1, 0.05, 0}, {0, 0, 1}, {0.18, 0.003, 0.0012}, white);
        }
    } else if (id == "apoc_pipe_shotgun") {
        const C wd = v ? rgb(96, 64, 40) : wood, metal = v ? rgb(112, 108, 104) : steel;
        if (v == 0) {   // A: single pipe with a slam-fire cap
            k.slab({{-0.10, 0.04}, {-0.10, -0.02}, {-0.18, -0.045}, {-0.46, -0.10}, {-0.47, -0.03}, {-0.46, 0.035}}, 0.02, wd);
            k.tube({-0.07, 0.03, 0}, {0.5, 0.03, 0}, 0.018, 0.018, metal, 14);
            k.tube({-0.07, 0.03, 0}, {0.02, 0.03, 0}, 0.024, 0.024, dark, 14);
        } else {        // B: side-by-side pipes on a cut-down wood stock, hose-clamped, taped wrist
            // stock: wrist + butt, rubber pad, tape round the wrist
            k.slab({{-0.09, 0.035}, {-0.09, -0.015}, {-0.2, -0.05}, {-0.46, -0.1}, {-0.475, -0.03}, {-0.465, 0.03}, {-0.3, 0.036}}, 0.019, wd);
            k.slab({{-0.475, -0.1}, {-0.475, 0.032}, {-0.495, 0.032}, {-0.495, -0.1}}, 0.021, black);
            for (int i = 0; i < 4; ++i) { double x = -0.2 + 0.022 * i; k.slab({{x, 0.04 - 0.004 * i}, {x, -0.054 + 0.003 * i}, {x - 0.014, -0.058 + 0.003 * i}, {x - 0.014, 0.039 - 0.004 * i}}, 0.021, rgb(40, 40, 44)); }
            // steel action plate with bolts, hinge pin, top lever
            k.slab({{-0.1, 0.055}, {-0.1, -0.022}, {-0.02, -0.022}, {-0.02, 0.055}}, 0.024, metal);
            for (double x : {-0.08, -0.04}) for (double y : {0.0, 0.035}) k.tube({x, y, -0.027}, {x, y, 0.027}, 0.005, 0.005, dark, 8);
            k.tube({-0.02, -0.012, -0.03}, {-0.02, -0.012, 0.03}, 0.008, 0.008, dark, 10);
            k.slab({{-0.13, 0.062}, {-0.09, 0.062}, {-0.09, 0.054}, {-0.13, 0.057}}, 0.006, dark);
            // barrels: pipe with couplers at breech and muzzle
            for (int s = -1; s <= 1; s += 2) {
                double z = s * 0.0175;
                k.tube({-0.02, 0.03, z}, {0.52, 0.03, z}, 0.016, 0.016, rgb(126, 84, 58), 14);
                k.tube({-0.02, 0.03, z}, {0.03, 0.03, z}, 0.02, 0.02, dark, 14);
                k.tube({0.5, 0.03, z}, {0.535, 0.03, z}, 0.02, 0.02, dark, 14);
                k.tube({0.535, 0.03, z}, {0.537, 0.03, z}, 0.011, 0.011, black, 10);
            }
            k.slab({{0.04, 0.012}, {0.3, 0.012}, {0.29, -0.012}, {0.06, -0.016}}, 0.03, wd);   // fore-end
            for (double x : {0.12, 0.34, 0.46}) { k.tube({x, 0.03, 0}, {x + 0.014, 0.03, 0}, 0.038, 0.038, steel, 16, true); }
            k.tube({0.52, 0.052, 0}, {0.53, 0.058, 0}, 0.004, 0.003, gold, 6);   // bead sight
            // trigger, guard, sling ring
            arc(k, {-0.055, -0.028, 0}, 0.024, MeshBuilder::kPi, 2 * MeshBuilder::kPi, 0.003, dark, 6);
            k.tube({-0.055, -0.016, 0}, {-0.06, -0.04, 0}, 0.003, 0.002, steel, 6);
            arc(k, {-0.4, -0.098, 0}, 0.01, MeshBuilder::kPi, 2 * MeshBuilder::kPi, 0.002, steel, 5);
        }
    } else if (id == "apoc_zip_pistol") {
        if (v == 0) {   // A: plumbing-pipe zip gun, flat-bar frame, taped wood grip, rubber-band striker
            const C bar = rgb(120, 116, 112);
            k.tube({0.0, 0.05, 0}, {0.17, 0.05, 0}, 0.0105, 0.0105, rgb(150, 150, 154), 14);       // barrel
            k.tube({0.165, 0.05, 0}, {0.185, 0.05, 0}, 0.014, 0.014, dark, 14);                  // muzzle coupler
            k.tube({0.185, 0.05, 0}, {0.186, 0.05, 0}, 0.007, 0.007, black, 10);
            k.tube({-0.05, 0.05, 0}, {0.01, 0.05, 0}, 0.017, 0.017, rgb(176, 140, 60), 14);       // brass breech coupler
            k.tube({-0.062, 0.05, 0}, {-0.05, 0.05, 0}, 0.017, 0.013, rgb(150, 116, 50), 14);     // end cap
            k.tube({0.08, 0.05, 0}, {0.092, 0.05, 0}, 0.0145, 0.0145, steel, 14);                // hose clamp
            k.slab({{0.1, 0.038}, {0.1, 0.03}, {-0.05, 0.03}, {-0.09, -0.07}, {-0.08, -0.074}, {-0.042, 0.038}}, 0.004, bar); // frame strap
            k.slab({{-0.035, 0.032}, {-0.1, -0.075}, {-0.07, -0.088}, {0.0, 0.024}}, 0.015, wood);   // grip
            for (int i = 0; i < 3; ++i) { double t = 0.25 + 0.22 * i; V3 a{-0.035 + (-0.1 + 0.035) * t, 0.032 + (-0.075 - 0.032) * t, 0}; k.obox(a + V3{0.017, -0.006, 0}, {0.85, -0.52, 0}, {0, 0, 1}, {0.023, 0.004, 0.0162}, black); }
            k.rod({-0.1, 0.05, 0}, {-0.062, 0.05, 0}, 0.003, steel, 6);                          // nail striker
            k.rod({-0.1, 0.05, -0.006}, {-0.1, 0.05, 0.006}, 0.005, steel, 6);
            k.rod({-0.1, 0.05, 0.004}, {0.02, 0.036, 0.018}, 0.0025, red, 5);                     // rubber band
            k.rod({-0.1, 0.05, -0.004}, {0.02, 0.036, -0.018}, 0.0025, red, 5);
            arc(k, {-0.012, 0.01, 0}, 0.018, MeshBuilder::kPi * 1.05, MeshBuilder::kPi * 2, 0.0025, dark, 6);   // wire guard
            k.tube({-0.022, 0.028, 0}, {-0.026, 0.005, 0}, 0.003, 0.002, steel, 6);              // trigger
        } else {
            k.tube({-0.02, 0.05, 0}, {0.16, 0.05, 0}, 0.011, 0.011, steel, 12);
            k.obox({-0.04, 0.045, 0}, X, Y, {0.045, 0.02, 0.014}, rgb(90, 90, 96));
            k.obox({-0.065, -0.01, 0}, {0.25, -1, 0}, {0, 0, 1}, {0.045, 0.014, 0.015}, black);
            arc(k, {-0.02, 0.012, 0}, 0.016, MeshBuilder::kPi, 2 * MeshBuilder::kPi, 0.0025, dark, 5);
            k.tube({-0.08, 0.07, 0}, {-0.06, 0.07, 0}, 0.006, 0.006, dark, 6);
        }
    } else if (id == "apoc_scrap_rifle") {
        if (v == 0) {
            k.slab({{-0.24, 0.04}, {-0.24, -0.01}, {-0.52, -0.06}, {-0.53, 0.035}}, 0.02, wood);
            k.obox({-0.08, 0.02, 0}, X, Y, {0.16, 0.025, 0.022}, dark);
            k.obox({0.04, -0.04, 0}, {0.15, -1, 0}, {0, 0, 1}, {0.05, 0.016, 0.01}, dark);
            k.tube({0.08, 0.025, 0}, {0.6, 0.025, 0}, 0.012, 0.011, steel, 12);
            k.obox({0.25, 0.01, 0}, X, Y, {0.16, 0.018, 0.022}, wood);
            k.obox({0.58, 0.045, 0}, X, Y, {0.006, 0.01, 0.003}, dark);
        } else {        // B: pipe-receiver bolt rifle, olive paint, hose-clamped scope, muzzle brake
            const C wd = rgb(96, 64, 40), od = olive;
            k.slab({{-0.2, 0.04}, {-0.2, -0.005}, {-0.27, -0.03}, {-0.54, -0.075}, {-0.555, 0.0}, {-0.545, 0.045}, {-0.36, 0.04}}, 0.02, wd);   // stock
            k.slab({{-0.555, -0.077}, {-0.555, 0.047}, {-0.575, 0.047}, {-0.575, -0.077}}, 0.022, black);   // butt pad
            k.slab({{-0.44, 0.058}, {-0.3, 0.058}, {-0.3, 0.04}, {-0.44, 0.045}}, 0.017, rgb(60, 60, 60));    // taped cheek riser
            k.tube({-0.2, 0.03, 0}, {0.08, 0.03, 0}, 0.023, 0.023, od, 16);                                   // pipe receiver
            k.tube({-0.215, 0.03, 0}, {-0.2, 0.03, 0}, 0.023, 0.018, shade(od, 0.8), 16);
            k.slab({{-0.08, 0.05}, {0.01, 0.05}, {0.01, 0.04}, {-0.08, 0.04}}, 0.0235, black);                  // ejection port
            k.rod({-0.1, 0.035, 0.02}, {-0.1, 0.02, 0.055}, 0.004, steel, 6);                                  // bolt handle
            k.blob({-0.1, 0.02, 0.058}, {0.008, 0.008, 0.008}, black, 0, 1, 8);
            k.slab({{-0.13, 0.01}, {-0.08, 0.01}, {-0.11, -0.075}, {-0.155, -0.07}}, 0.017, wd);                 // pistol grip
            arc(k, {-0.055, -0.01, 0}, 0.024, MeshBuilder::kPi, 2 * MeshBuilder::kPi, 0.003, dark, 6);
            k.tube({-0.055, 0.005, 0}, {-0.06, -0.02, 0}, 0.003, 0.002, steel, 6);
            k.slab({{-0.01, 0.01}, {0.04, 0.01}, {0.06, -0.09}, {0.02, -0.095}}, 0.011, dark);                  // curved magazine
            k.slab({{0.02, -0.095}, {0.06, -0.09}, {0.08, -0.13}, {0.045, -0.138}}, 0.011, dark);
            k.tube({0.08, 0.03, 0}, {0.64, 0.03, 0}, 0.012, 0.0105, rgb(90, 92, 96), 14);                      // barrel
            k.slab({{0.09, 0.03}, {0.38, 0.03}, {0.37, -0.012}, {0.11, -0.016}}, 0.022, wd);                    // fore-end
            for (int i = 0; i < 3; ++i) k.tube({0.17 + 0.07 * i, 0.012, -0.0225}, {0.17 + 0.07 * i, 0.012, 0.0225}, 0.004, 0.004, black, 8);
            k.tube({0.6, 0.03, 0}, {0.665, 0.03, 0}, 0.017, 0.017, dark, 14);                                   // muzzle brake
            for (int i = 0; i < 3; ++i) k.tube({0.61 + 0.018 * i, 0.03, -0.0175}, {0.61 + 0.018 * i, 0.03, 0.0175}, 0.0045, 0.0045, black, 8);
            k.tube({-0.12, 0.08, 0}, {0.08, 0.08, 0}, 0.012, 0.012, black, 14);                                 // scope
            k.tube({0.08, 0.08, 0}, {0.12, 0.08, 0}, 0.012, 0.02, black, 14);
            k.tube({-0.16, 0.08, 0}, {-0.12, 0.08, 0}, 0.017, 0.012, black, 14);
            k.tube({0.12, 0.08, 0}, {0.121, 0.08, 0}, 0.017, 0.017, glass, 14);
            k.tube({-0.161, 0.08, 0}, {-0.16, 0.08, 0}, 0.015, 0.015, glass, 14);
            for (double x : {-0.08, 0.04}) { k.tube({x, 0.08, 0}, {x + 0.012, 0.08, 0}, 0.015, 0.015, steel, 14); k.slab({{x, 0.068}, {x + 0.012, 0.068}, {x + 0.012, 0.05}, {x, 0.05}}, 0.008, steel); }
            k.tube({-0.02, 0.092, 0}, {-0.02, 0.1, 0}, 0.005, 0.005, black, 8);                                 // turret
        }
    }
}

// Second-pass shapes so no two items share a model.
inline void ibeam(Kit& k, C c) {
    k.box({-0.2, 0, -0.06}, {0.2, 0.012, 0.06}, c); k.box({-0.2, 0.108, -0.06}, {0.2, 0.12, 0.06}, c);
    k.box({-0.2, 0.012, -0.007}, {0.2, 0.108, 0.007}, shade(c, 0.9));
}
inline void crushed_cans(Kit& k) {
    using namespace col;
    const V3 at[5] = {{-0.06, 0.02, 0}, {0.05, 0.02, 0.03}, {0.0, 0.02, -0.06}, {-0.01, 0.06, 0.0}, {0.08, 0.02, -0.04}};
    for (int i = 0; i < 5; ++i) { V3 a = at[i]; double t = 0.7 * i; V3 d{0.035 * std::cos(t), 0, 0.035 * std::sin(t)};
        k.tube(a - d, a + d, 0.033, 0.026, i % 2 ? alu : rgb(190, 60, 50), 10); k.tube(a + d, a + d * 1.15, 0.026, 0.02, alu, 10); }
}
inline void cable_bundle(Kit& k, C c) {
    using namespace col;
    for (int i = 0; i < 3; ++i) k.tube({-0.16, 0.012 + 0.0, -0.016 + 0.016 * i}, {0.16, 0.012, -0.016 + 0.016 * i}, 0.008, 0.008, i == 1 ? black : (i ? c : yellow), 8);
    for (double x : {-0.08, 0.08}) k.tube({x, 0.012, 0}, {x + 0.012, 0.012, 0}, 0.03, 0.03, black, 10);
    k.box({0.16, 0.0, -0.02}, {0.2, 0.03, 0.02}, white); for (int i = 0; i < 3; ++i) k.box({0.2, 0.01, -0.012 + 0.012 * i - 0.002}, {0.215, 0.016, -0.012 + 0.012 * i + 0.002}, gold);
}
inline void cinder_block(Kit& k) {
    using namespace col;
    k.box({-0.2, 0, -0.1}, {0.2, 0.19, 0.1}, concrete);
    for (double x : {-0.1, 0.1}) k.box({x - 0.07, 0.19, -0.065}, {x + 0.07, 0.1905, 0.065}, shade(concrete, 0.45));
}
inline void bottles(Kit& k) {
    using namespace col;
    for (int i = 0; i < 4; ++i) { double z = -0.06 + 0.04 * i, x = 0.02 * (i % 2); C c = i % 2 ? rgb(90, 160, 220) : rgb(230, 230, 236);
        k.tube({x - 0.1, 0.03, z}, {x + 0.06, 0.03, z}, 0.03, 0.03, c, 12); k.tube({x + 0.06, 0.03, z}, {x + 0.1, 0.03, z}, 0.03, 0.012, c, 12); k.tube({x + 0.1, 0.03, z}, {x + 0.115, 0.03, z}, 0.013, 0.013, i % 2 ? white : blue, 8); }
}
inline void quart_bottle(Kit& k, C c) {
    using namespace col;
    k.box({-0.05, 0, -0.03}, {0.05, 0.2, 0.03}, c);
    k.tube({0.02, 0.2, 0}, {0.02, 0.235, 0}, 0.018, 0.018, c, 10); k.tube({0.02, 0.235, 0}, {0.02, 0.255, 0}, 0.02, 0.02, black, 10);
    k.box({-0.051, 0.05, -0.031}, {0.051, 0.13, 0.031}, yellow);
}
inline void oiler(Kit& k) {
    using namespace col;
    k.tube({0, 0, 0}, {0, 0.03, 0}, 0.07, 0.07, steel, 18); k.tube({0, 0.03, 0}, {0, 0.07, 0}, 0.07, 0.02, rgb(190, 50, 40), 18);
    k.tube({0, 0.07, 0}, {0.09, 0.25, 0}, 0.012, 0.003, rgb(180, 160, 70), 8);
}
inline void jar(Kit& k, C fill) {
    using namespace col;
    k.tube({0, 0, 0}, {0, 0.12, 0}, 0.065, 0.065, fill, 16); k.tube({0, 0.12, 0}, {0, 0.17, 0}, 0.065, 0.065, glass, 16);
    k.tube({0, 0.17, 0}, {0, 0.19, 0}, 0.05, 0.05, gold, 16);
}
inline void tap_cup(Kit& k) {
    using namespace col;
    k.tube({0, 0, 0}, {0, 0.1, 0}, 0.07, 0.09, rgb(120, 90, 60), 16); k.tube({0, 0.1, 0}, {0, 0.103, 0}, 0.088, 0.088, white, 16);
    k.box({-0.1, 0.09, -0.01}, {-0.02, 0.1, 0.01}, steel);
    k.tube({-0.06, 0.1, 0}, {-0.06, 0.07, 0}, 0.005, 0.009, white, 8);
}

// APOC_GUN intermediate parts and cartridge metals (Nate: 2 looks each, sheet looks/gunparts.png).
inline void gun_part(Kit& k, const std::string& id, int v) {
    using namespace col;
    const C blued = rgb(52, 56, 62), parked = rgb(84, 88, 80), brass_c = rgb(204, 164, 72), lead_c = rgb(120, 124, 132), walnut = rgb(110, 70, 40);
    const double pi = MeshBuilder::kPi;
    if (id == "apoc_gun_barrel") {
        if (v == 0) {   // A: a blued rifle barrel blank, crowned muzzle, threaded shank, chamber step
            k.tube({-0.3, 0.025, 0}, {0.26, 0.025, 0}, 0.016, 0.011, blued, 16);
            k.rod({-0.36, 0.025, 0}, {-0.3, 0.025, 0}, 0.02, blued, 16);
            for (int i = 0; i < 6; ++i) k.rod({-0.4 + i * 0.007, 0.025, 0}, {-0.396 + i * 0.007, 0.025, 0}, 0.017, steel, 12);   // threads
            k.rod({0.26, 0.025, 0}, {0.27, 0.025, 0}, 0.012, steel, 14);
            k.rod({0.268, 0.025, 0}, {0.271, 0.025, 0}, 0.004, black, 8);   // bore
        } else {        // B: two short pistol / SMG barrels tied with wire, in the white (bare machined steel)
            for (int i = 0; i < 2; ++i) {
                double z = -0.022 + i * 0.044;
                k.rod({-0.12, 0.018, z}, {0.12, 0.018, z}, 0.013, steel, 14);
                k.box({-0.14, 0.004, z - 0.016}, {-0.11, 0.034, z + 0.016}, shade(steel, 0.85));   // chamber block
                k.rod({0.12, 0.018, z}, {0.123, 0.018, z}, 0.004, black, 8);
            }
            for (double x : {-0.05, 0.06}) k.rod({x, 0.04, -0.03}, {x, 0.04, 0.03}, 0.003, copper, 6);
        }
    } else if (id == "apoc_gun_receiver") {
        if (v == 0) {   // A: a milled rifle receiver: body, ejection port, rail on top, magazine well under
            k.box({-0.12, 0.02, -0.022}, {0.12, 0.07, 0.022}, parked);
            k.box({-0.02, 0.05, 0.0215}, {0.06, 0.066, 0.0235}, black);          // ejection port
            k.box({-0.11, 0.07, -0.011}, {0.11, 0.08, 0.011}, blued);              // rail
            for (int i = 0; i < 11; ++i) k.box({-0.105 + i * 0.02, 0.08, -0.011}, {-0.097 + i * 0.02, 0.085, 0.011}, blued);
            k.box({-0.01, 0.0, -0.016}, {0.05, 0.02, 0.016}, parked);             // mag well
            k.rod({-0.12, 0.045, 0}, {-0.14, 0.045, 0}, 0.014, steel, 12);       // buffer tube stub
        } else {        // B: a pistol frame and slide set side by side
            k.box({-0.1, 0.0, -0.05}, {0.08, 0.03, -0.02}, blued);                // slide
            for (int i = 0; i < 6; ++i) k.box({-0.095 + i * 0.008, 0.03, -0.048}, {-0.092 + i * 0.008, 0.032, -0.022}, black);   // serrations
            k.slab({{-0.09, 0.0}, {0.07, 0.0}, {0.07, 0.022}, {-0.03, 0.022}, {-0.06, 0.09}, {-0.09, 0.09}}, 0.012, rgb(40, 40, 38));   // frame with grip
            for (auto& q : k.b.verts) if (q.pos[2] > -0.013 && q.pos[2] < 0.013 && q.pos[1] <= 0.091) q.pos[2] += 0.03f;   // the frame beside the slide
            k.rod({-0.035, 0.03, 0.03}, {0.01, 0.03, 0.03}, 0.004, steel, 6);    // trigger pin
        }
    } else if (id == "apoc_gun_stock") {
        if (v == 0) {   // A: a walnut rifle stock with a butt plate and a pistol grip
            k.slab({{-0.2, 0.0}, {0.12, 0.05}, {0.16, 0.06}, {0.16, 0.085}, {-0.2, 0.11}}, 0.018, walnut);
            k.box({-0.212, 0.0, -0.019}, {-0.2, 0.11, 0.019}, black);            // butt pad
            k.slab({{0.1, 0.05}, {0.14, 0.05}, {0.13, -0.0}, {0.1, -0.0}}, 0.015, shade(walnut, 0.85));   // grip
        } else {        // B: a black polymer adjustable stock: tube, sliding butt, cheek riser
            k.rod({-0.05, 0.05, 0}, {0.15, 0.05, 0}, 0.014, rgb(30, 30, 32), 14);
            k.slab({{-0.18, 0.0}, {-0.04, 0.03}, {-0.04, 0.075}, {-0.18, 0.11}}, 0.02, rgb(36, 36, 38));
            k.box({-0.15, 0.075, -0.012}, {-0.06, 0.09, 0.012}, rgb(50, 50, 52));
            k.box({-0.19, 0.0, -0.021}, {-0.18, 0.11, 0.021}, rgb(70, 70, 72));
        }
    } else if (id == "apoc_gun_spring") {
        auto coil = [&](V3 at, double len, double r, double wire, int turns, C col) {
            int seg = 10;
            for (int i = 0; i < turns * seg; ++i) {
                double a0 = 2 * pi * i / seg, a1 = 2 * pi * (i + 1) / seg;
                double x0 = at.x + len * i / (turns * seg), x1 = at.x + len * (i + 1) / (turns * seg);
                k.rod({x0, at.y + r * std::cos(a0), at.z + r * std::sin(a0)}, {x1, at.y + r * std::cos(a1), at.z + r * std::sin(a1)}, wire, col, 5);
            }
        };
        if (v == 0) { coil({-0.09, 0.012, -0.02}, 0.18, 0.009, 0.0018, 14, steel); coil({-0.06, 0.008, 0.02}, 0.11, 0.006, 0.0014, 12, rgb(90, 90, 96)); coil({-0.03, 0.006, 0.045}, 0.05, 0.005, 0.0012, 7, steel); }
        else {   // B: a paper packet of springs with one lying on top
            k.box({-0.07, 0.0, -0.045}, {0.07, 0.012, 0.045}, rgb(196, 176, 130));
            k.box({-0.05, 0.012, -0.03}, {0.02, 0.0125, 0.03}, red);
            coil({-0.05, 0.02, 0.0}, 0.1, 0.007, 0.0015, 11, steel);
        }
    } else if (id == "apoc_brass") {
        if (v == 0) {   // A: a tray of empty cartridge cases
            k.box({-0.07, 0.0, -0.05}, {0.07, 0.008, 0.05}, rgb(60, 60, 60));
            for (int i = 0; i < 5; ++i) for (int j = 0; j < 4; ++j) { double x = -0.05 + i * 0.025, z = -0.035 + j * 0.023; k.rod({x, 0.008, z}, {x, 0.05, z}, 0.0055, brass_c, 10); k.rod({x, 0.05, z}, {x, 0.051, z}, 0.003, black, 6); }
        } else {        // B: brass bar stock and a few cast slugs
            for (int i = 0; i < 3; ++i) k.box({-0.1, i * 0.022, -0.035 + 0.023 * i}, {0.1, 0.02 + i * 0.022, -0.015 + 0.023 * i}, shade(brass_c, 1.0 - 0.06 * i));
            for (int i = 0; i < 3; ++i) k.rod({0.12, 0.0, -0.03 + 0.03 * i}, {0.12, 0.025, -0.03 + 0.03 * i}, 0.012, brass_c, 12);
        }
    } else if (id == "apoc_lead") {
        if (v == 0) {   // A: lead ingots, the dull grey kind with a stamped top
            for (int i = 0; i < 2; ++i) { k.box({-0.09, i * 0.03, -0.035}, {0.09, 0.03 + i * 0.03, 0.035}, shade(lead_c, 1.0 - 0.08 * i)); k.box({-0.04, 0.03 + i * 0.03, -0.012}, {0.04, 0.032 + i * 0.03, 0.012}, shade(lead_c, 0.8)); }
        } else {        // B: a cloth bag of lead shot, spilling
            k.blob({0, 0.05, 0}, {0.07, 0.05, 0.06}, cloth, 0.15, 90, 12);
            for (int i = 0; i < 14; ++i) k.blob({0.08 + 0.012 * (i % 5), 0.004, -0.03 + 0.013 * (i / 5)}, {0.004, 0.004, 0.004}, lead_c, 0, 91 + i, 6);
        }
    }
}

// Builds one design. Returns false for an id with no design (it keeps its stock look).
inline bool build(MeshBuilder& mb, const std::string& id, int v) {
    Kit k{mb};
    using namespace col;
    v = v ? 1 : 0;
    if (id == "apoc_log") logs(k, v);
    else if (id == "apoc_stone") rocks(k, v, stone, stone, false, 1);
    else if (id == "apoc_iron_ore") rocks(k, v, rgb(110, 96, 88), iron, true, 2);
    else if (id == "apoc_copper_ore") rocks(k, v, rgb(108, 104, 96), copper_ore, true, 3);
    else if (id == "apoc_coal") rocks(k, v, coal, rgb(60, 60, 66), v == 1, 4);
    else if (id == "apoc_sand") sack(k, v, cloth, rgb(110, 90, 60), sand);
    else if (id == "apoc_crude_oil") can(k, v, black, rgb(90, 90, 90), true);
    else if (id == "apoc_scrap_metal") scrap(k, v);
    else if (id == "apoc_latex") { if (v == 0) { k.blob({-0.03, 0.06, 0}, {0.08, 0.06, 0.07}, rgb(236, 228, 200), 0.2, 40, 12); k.blob({0.07, 0.04, 0.03}, {0.045, 0.04, 0.04}, rgb(222, 212, 180), 0.2, 41, 10); } else tap_cup(k); }
    else if (id == "apoc_cloth") fabric(k, v);
    else if (id == "apoc_planks") planks(k, v);
    else if (id == "apoc_charcoal") { if (v == 0) { for (int i = 0; i < 5; ++i) k.rod({-0.12, 0.02 + 0.03 * (i / 3), -0.04 + 0.03 * (i % 3)}, {0.12, 0.02 + 0.03 * (i / 3), -0.035 + 0.03 * (i % 3)}, 0.015, rgb(30, 28, 28), 6); } else sack(k, 0, rgb(40, 40, 40), rgb(160, 50, 30), coal); }
    else if (id == "apoc_steel") { if (v == 0) ibeam(k, steel); else ingots(k, 1, steel); }
    else if (id == "apoc_copper") { if (v == 0) ingots(k, 0, copper); else spool(k, 1, copper); }
    else if (id == "apoc_aluminium") { if (v == 0) crushed_cans(k); else sheets(k, 0, alu, dark); }
    else if (id == "apoc_glass") { if (v == 0) sheets(k, 0, glass, wood); else { for (int i = 0; i < 3; ++i) { k.tube({-0.07 + 0.07 * i, 0, 0}, {-0.07 + 0.07 * i, 0.14, 0}, 0.03, 0.03, glass, 12); k.tube({-0.07 + 0.07 * i, 0.14, 0}, {-0.07 + 0.07 * i, 0.19, 0}, 0.03, 0.01, glass, 12); } } }
    else if (id == "apoc_rubber") { if (v == 0) sheets(k, 1, rubber, dark); else { k.tube({0, 0, 0}, {0, 0.08, 0}, 0.16, 0.16, rubber, 22); k.tube({0, -0.001, 0}, {0, 0.081, 0}, 0.1, 0.1, dark, 22); } }
    else if (id == "apoc_plastic") { if (v == 0) sheets(k, 1, rgb(230, 230, 236), blue); else bottles(k); }
    else if (id == "apoc_wiring") { if (v == 0) spool(k, 0, red); else cable_bundle(k, red); }
    else if (id == "apoc_electronics") electronics(k, v);
    else if (id == "apoc_gunpowder") gunpowder(k, v);
    else if (id == "apoc_lubricant") { if (v == 0) quart_bottle(k, rgb(30, 80, 160)); else oiler(k); }
    else if (id == "apoc_petrol") can(k, v, red, yellow, false);
    else if (id == "apoc_diesel") can(k, v, rgb(222, 184, 30), dark, false);
    else if (id == "apoc_biofuel") { if (v == 0) jar(k, rgb(150, 190, 60)); else can(k, 1, rgb(130, 170, 60), white, true); }
    else if (id == "apoc_concrete") { if (v == 0) cinder_block(k); else { k.box({-0.15, 0, -0.07}, {0.15, 0.14, 0.07}, concrete); k.box({-0.15, 0.14, -0.07}, {0.0, 0.28, 0.07}, shade(concrete, 0.93)); } }
    else if (id == "apoc_military_alloy") military_alloy(k, v);
    else if (id == "apoc_circuit_core") circuit_core(k, v);
    else if (id == "apoc_power_cell") power_cell(k, v);
    else if (id == "apoc_blueprint") blueprint(k, v);
    else if (id == "apoc_mutagen_gland") mutagen_gland(k, v);
    else if (id == "apoc_composite_plate") composite_plate(k, v);
    else if (id == "apoc_servo_actuator") servo_actuator(k, v);
    else if (id == "apoc_reactor_core") reactor_core(k, v);
    else if (id == "apoc_antiviral_serum") serum(k, v);
    else if (id.rfind("apoc_vault_case_", 0) == 0 && id.size() == 17 && id[16] >= '0' && id[16] <= '2') strongbox(k, v, id[16] - '0');
    else if (id == "apoc_potato") crop(k, v, 0);
    else if (id == "apoc_corn") crop(k, v, 1);
    else if (id == "apoc_tomato") crop(k, v, 2);
    else if (id == "apoc_wheat") crop(k, v, 3);
    else if (id == "apoc_cooked_meat") meal(k, v, 0);
    else if (id == "apoc_stew") meal(k, v, 1);
    else if (id == "apoc_bread") meal(k, v, 2);
    else if (id == "apoc_clean_water") meal(k, v, 3);
    else if (id == "apoc_brass" || id == "apoc_lead" || id.rfind("apoc_gun_", 0) == 0) gun_part(k, id, v);
    else { size_t before = mb.verts.size(); tool(k, id, v); return mb.verts.size() != before; }
    return !mb.verts.empty();
}
// Nate's picks (2026-12-09), 0 = A, 1 = B. Only these ship; the other design stays for the preview sheets.
inline int picked(const std::string& id) {
    static const char* const b_ids[] = {"apoc_sand", "apoc_copper", "apoc_aluminium", "apoc_gunpowder", "apoc_biofuel", "apoc_military_alloy",
                                        "apoc_tomato", "apoc_cooked_meat", "apoc_stew", "apoc_sledgehammer", "apoc_angle_grinder",
                                        "apoc_cutting_torch", "apoc_spear", "apoc_pipe_shotgun", "apoc_scrap_rifle",
                                        "apoc_composite_plate", "apoc_servo_actuator", "apoc_antiviral_serum", "apoc_gun_stock"};   // + Nate 2026-12-09 bunker/gun picks
    for (const char* b : b_ids) if (id == b) return 1;
    return 0;
}
// How a look sits in the game's frame. Stock item meshes run along z and lie flat: melee blades and heads are in the
// x-z plane (thin in y), guns point their muzzle along +z with the grip down (-y). Our designs are drawn along x in
// profile, so tools and guns are turned into that frame and lined up with the template's own mesh (its bounds, read
// at start-up), so the template's hand poses grip ours (Nate 2026-12-09: pickaxe and sledge rotated, all held wrong).
enum class Fit { None, HeadFirst, HandleFirst, Gun, Centre };   // Centre: materials, centred like the stock ammo boxes
inline void fit_to_stock(MeshBuilder& mb, Fit f, const double slo[3], const double shi[3]) {
    if (f == Fit::None || mb.verts.empty()) return;
    if (f == Fit::Centre) {
        double ylo = 1e9, yhi = -1e9;
        for (const auto& q : mb.verts) { ylo = std::min(ylo, double(q.pos[1])); yhi = std::max(yhi, double(q.pos[1])); }
        double mid = (ylo + yhi) / 2 - (slo[1] + shi[1]) / 2;
        for (auto& q : mb.verts) q.pos[1] = float(q.pos[1] - mid);
        return;
    }
    for (auto& q : mb.verts) {
        float* a[2] = {q.pos, q.normal};
        for (float* p : a) {
            float x = p[0], y = p[1], z = p[2];
            if (f == Fit::Gun) { p[0] = -z; p[1] = y; p[2] = x; }   // muzzle +x -> +z (a rotation)
            else { p[0] = -y; p[1] = z; p[2] = -x; }                // head +x -> -z, profile into x-z
        }
    }
    double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
    for (const auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], double(q.pos[j])); hi[j] = std::max(hi[j], double(q.pos[j])); }
    double scale = 1, dz = 0, dy = 0;
    if (f == Fit::Gun) {   // same length as the stock gun, rear and top lined up
        if (hi[2] - lo[2] > 1e-6 && shi[2] - slo[2] > 1e-6) scale = (shi[2] - slo[2]) / (hi[2] - lo[2]);
        if (scale < 0.7 || scale > 1.3) scale = 1;   // the stock mesh is only part of the gun (a break-action barrel is a moving part)
        dz = slo[2] - lo[2] * scale; dy = shi[1] - hi[1] * scale;
    } else if (f == Fit::HeadFirst) dz = slo[2] - lo[2];   // axe-like: heads line up, hands on the handle
    else dz = shi[2] - hi[2];                                 // one-hand: handle ends line up (the hand is there)
    for (auto& q : mb.verts) { q.pos[0] = float(q.pos[0] * scale); q.pos[1] = float(q.pos[1] * scale + dy); q.pos[2] = float(q.pos[2] * scale + dz); }
}

// The shipped look: the picked design, plus its bounds (for the item's floor physics box).
inline bool build_picked(MeshBuilder& mb, const std::string& id, double lo[3], double hi[3], Fit fit = Fit::None,
                         const double* stock_lo = nullptr, const double* stock_hi = nullptr) {
    if (!build(mb, id, picked(id))) return false;
    if (fit != Fit::None && stock_lo && stock_hi) fit_to_stock(mb, fit, stock_lo, stock_hi);
    for (int j = 0; j < 3; ++j) { lo[j] = 1e9; hi[j] = -1e9; }
    for (const auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], double(q.pos[j])); hi[j] = std::max(hi[j], double(q.pos[j])); }
    return true;
}
}  // namespace anyapocalypse::looks
