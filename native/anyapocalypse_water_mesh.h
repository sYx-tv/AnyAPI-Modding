#pragma once
// AnyApocalypse water looks (anyapocalypse_water.h): two designs per part (variant 0 = A, 1 = B) after real products,
// for Nate to pick; A until he does. Built from the item modelling kit like the benches and the steam parts: metres
// from the part box's corner (0, 0, 0), x the width, y up, z the depth, the front at z = 0. The tap, spout and shaft
// stub sit on the cells water.h names (kCatcherTap, kWellSpout, kWellTorque), where the game's ports and shafts join.
//   Rain Catcher  A: a blue plastic 200 L rain barrel on two cinder blocks: ribbed drum, funnel lid with a leaf
//                    screen, overflow elbow, brass tap.
//                 B: a galvanised corrugated round tank with a cone roof, under a lean-to gutter frame: corrugated
//                    catch sheet on four posts, front gutter, downpipe into the roof inlet, tap.
//   Well          A: a stone ring well: coursed stone wall, dark water, half plank cover, a cast-iron pitcher pump
//                    on a timber cross beam, the drive box and shaft stub on the side.
//                 B: a cast-iron farm hand pump on a concrete pad: fluted standard, long lever, spout, cap and
//                    finial, iron well cover, a pump jack with the shaft stub beside it.
#include "anyapocalypse_bench_mesh.h"
#include "anyapocalypse_water.h"

namespace anyapocalypse::looks {

inline bool build_water(MeshBuilder& mb, const std::string& id, int v, Box3 s) {
    Kit k{mb};
    using namespace col;
    namespace W = anyapocalypse::water;
    const double Wd = s.w, H = s.h, D = s.d, c = 1.0 / 12;
    const double pi = MeshBuilder::kPi;
    const C plastic = rgb(40, 92, 172), plastic_hi = rgb(64, 120, 200), plastic_dk = rgb(28, 64, 124);
    const C galv = rgb(176, 182, 186), galv_dk = rgb(138, 144, 150), galv_hi = rgb(204, 210, 214);
    const C brass = rgb(200, 160, 70), cinder = rgb(140, 138, 132), water_dk = rgb(28, 46, 58), screen = rgb(40, 44, 40);
    const C cast = rgb(44, 48, 46), cast_hi = rgb(70, 76, 72), farm_red = rgb(150, 38, 30), timber = rgb(120, 86, 52), timber_dk = rgb(92, 64, 40);
    const C stone_a = rgb(132, 128, 118), stone_b = rgb(112, 108, 100), stone_c = rgb(150, 144, 132), mortar = rgb(170, 164, 150);
    auto B = [&](double x0, double y0, double z0, double x1, double y1, double z1, C col) { k.box({x0, y0, z0}, {x1, y1, z1}, col); };
    auto Cy = [&](V3 a, V3 b, double r, C col, int seg = 16) { k.tube(a, b, r, r, col, seg); };
    auto ring = [&](V3 centre, V3 axis, double R, double r, C col, int segs = 28) {
        axis = norm(axis);
        V3 ref = std::fabs(axis.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
        V3 e1 = norm(cross(axis, ref)), e2 = cross(axis, e1);
        for (int i = 0; i < segs; ++i) {
            double a0 = 2 * pi * i / segs, a1 = 2 * pi * (i + 1) / segs;
            k.tube(centre + (e1 * std::cos(a0) + e2 * std::sin(a0)) * R, centre + (e1 * std::cos(a1) + e2 * std::sin(a1)) * R, r, r, col, 6);
        }
    };
    auto cell_face = [&](W::Cell n) {   // the cell face the port or shaft opens on
        V3 p{(n.x + 0.5) * c, (n.y + 0.5) * c, (n.z + 0.5) * c};
        double h = c * 0.5;
        switch (n.dir) { case 0: p.x -= h; break; case 1: p.x += h; break; case 2: p.y -= h; break; case 3: p.y += h; break; case 4: p.z -= h; break; default: p.z += h; }
        return p;
    };
    // A brass bib tap facing -z at `at` (its spout end on the part's front face).
    auto tap = [&](V3 at) {
        Cy({at.x, at.y, at.z + 0.07}, {at.x, at.y, at.z + 0.01}, 0.018, brass, 12);         // body into the wall
        Cy({at.x, at.y, at.z + 0.012}, {at.x, at.y, at.z}, 0.026, brass, 14);                // flange: the port joins here
        Cy({at.x, at.y, at.z + 0.04}, {at.x, at.y + 0.05, at.z + 0.04}, 0.008, brass, 8);    // spindle
        k.rod({at.x - 0.03, at.y + 0.055, at.z + 0.04}, {at.x + 0.03, at.y + 0.055, at.z + 0.04}, 0.007, red, 6);   // tee handle
        k.tube({at.x, at.y - 0.005, at.z + 0.03}, {at.x, at.y - 0.04, at.z + 0.02}, 0.011, 0.009, brass, 10);       // nose
    };
    // A shaft stub with a flange and keyway on the +x face at `at`.
    auto shaft_stub = [&](V3 at, C body) {
        Cy({at.x - 0.08, at.y, at.z}, {at.x - 0.01, at.y, at.z}, 0.05, body, 16);          // bearing boss
        Cy({at.x - 0.012, at.y, at.z}, {at.x, at.y, at.z}, 0.034, steel, 14);              // the shaft end
        B(at.x - 0.004, at.y + 0.026, at.z - 0.006, at.x, at.y + 0.034, at.z + 0.006, dark);   // key
        ring({at.x - 0.04, at.y, at.z}, {1, 0, 0}, 0.05, 0.006, shade(body, 1.3), 16);
    };

    if (id == "apoc_rain_catcher") {
        const V3 tp = cell_face(W::kCatcherTap);
        const double cx = Wd / 2, cz = D / 2;
        if (v == 0) {   // A: blue plastic rain barrel with a funnel lid
            for (double x0 : {0.04, cx + 0.01}) {                                   // two cinder blocks, hollow cores showing
                B(x0, 0, 0.06, x0 + cx - 0.05, 0.1, D - 0.06, cinder);
                for (double z : {0.18, D - 0.3}) B(x0 + 0.04, 0.1, z, x0 + cx - 0.09, 0.101, z + 0.12, shade(cinder, 0.6));
            }
            const double y0 = 0.1, y1 = H - 0.1, R = 0.33;
            k.tube({cx, y0, cz}, {cx, y0 + 0.04, cz}, R - 0.02, R, plastic_dk, 32);            // chamfered foot
            k.tube({cx, y0 + 0.04, cz}, {cx, y1 - 0.04, cz}, R, R + 0.012, plastic, 32, false);        // drum (a slight taper)
            for (double f : {0.2, 0.42, 0.64, 0.86}) ring({cx, y0 + (y1 - y0) * f, cz}, {0, 1, 0}, R + 0.004 + 0.012 * f, 0.012, plastic_hi, 32);   // rolling hoops
            k.tube({cx, y1 - 0.04, cz}, {cx, y1, cz}, R + 0.012, R + 0.03, plastic_dk, 32, false);    // top chime
            // Funnel lid: a wide shallow cone down to the leaf screen, its rim proud of the drum.
            k.tube({cx, y1, cz}, {cx, y1 + 0.03, cz}, R + 0.035, R + 0.045, plastic_dk, 32, false);
            ring({cx, y1 + 0.03, cz}, {0, 1, 0}, R + 0.04, 0.012, plastic_hi, 32);
            k.tube({cx, y1 + 0.028, cz}, {cx, y1 - 0.05, cz}, R + 0.02, 0.07, plastic_hi, 32, false);
            for (int i = 0; i < 12; ++i) { double a = 2 * pi * i / 12; k.rod({cx + std::cos(a) * 0.09, y1 - 0.035, cz + std::sin(a) * 0.09}, {cx + std::cos(a) * (R + 0.01), y1 + 0.022, cz + std::sin(a) * (R + 0.01)}, 0.006, plastic, 4); }   // moulded ribs down the funnel
            k.tube({cx, y1 - 0.05, cz}, {cx, y1 - 0.052, cz}, 0.07, 0.07, screen, 20);          // leaf screen
            for (int i = -2; i <= 2; ++i) { k.rod({cx - 0.065, y1 - 0.048, cz + i * 0.025}, {cx + 0.065, y1 - 0.048, cz + i * 0.025}, 0.003, dark, 4); k.rod({cx + i * 0.025, y1 - 0.047, cz - 0.065}, {cx + i * 0.025, y1 - 0.047, cz + 0.065}, 0.003, dark, 4); }
            // Overflow elbow out of the side near the top, turned down.
            V3 o{cx + R * 0.72, y1 - 0.09, cz - R * 0.66};
            Cy(o + V3{0.02, 0, 0.02}, o - V3{0.04, 0, 0.04}, 0.022, plastic_dk, 12);
            Cy(o - V3{0.04, 0, 0.04}, o - V3{0.04, 0.12, 0.04}, 0.022, plastic_dk, 12);
            k.blob(o - V3{0.04, 0, 0.04}, {0.026, 0.026, 0.026}, plastic_dk, 0, 1, 8);
            // Moulded label recess and handles.
            B(cx - 0.12, y0 + 0.36, cz - R - 0.012, cx + 0.12, y0 + 0.5, cz - R + 0.01, plastic_hi);
            for (double sx : {-1.0, 1.0}) B(cx + sx * (R + 0.002) - 0.015, y1 - 0.16, cz - 0.07, cx + sx * (R + 0.002) + 0.015, y1 - 0.12, cz + 0.07, plastic_dk);
            // The tap on its boss at the front, low down.
            Cy({tp.x, tp.y, cz - R + 0.03}, {tp.x, tp.y, tp.z + 0.06}, 0.03, plastic_dk, 14);
            tap(tp);
        } else {        // B: galvanised corrugated tank under a gutter frame
            const double R = 0.31, y0 = 0.02, y1 = 0.7;
            k.tube({cx, 0, cz}, {cx, y0, cz}, R + 0.03, R + 0.03, concrete, 28);               // pad
            for (int i = 0; i < 22; ++i) {                                                    // corrugations
                double a = y0 + (y1 - y0) * i / 22, b = y0 + (y1 - y0) * (i + 1) / 22;
                k.tube({cx, a, cz}, {cx, b, cz}, i % 2 ? R : R + 0.012, i % 2 ? R + 0.012 : R, i % 2 ? galv_dk : galv, 32, false);
            }
            k.tube({cx, y0, cz}, {cx, y0 + 0.001, cz}, R, R, galv_dk, 32);
            ring({cx, y1, cz}, {0, 1, 0}, R + 0.01, 0.012, galv_hi, 32);                       // rolled rim
            k.tube({cx, y1, cz}, {cx, y1 + 0.12, cz}, R + 0.03, 0.07, galv, 32);                // cone roof
            k.tube({cx, y1 + 0.12, cz}, {cx, y1 + 0.16, cz}, 0.07, 0.07, galv_hi, 18);          // inlet collar
            for (double f : {0.3, 0.6}) ring({cx, y0 + (y1 - y0) * f, cz}, {0, 1, 0}, R + 0.016, 0.006, galv_hi, 32);   // seams
            // Lean-to frame: four posts, rails, the sloped catch sheet, the gutter along its low front edge.
            const double top_back = H - 0.02, top_front = H - 0.1;
            for (double x : {0.03, Wd - 0.03}) {
                B(x - 0.02, 0, D - 0.05, x + 0.02, top_back, D - 0.01, timber);
                B(x - 0.02, 0, 0.05, x + 0.02, top_front, 0.09, timber);
                B(x - 0.015, top_front - 0.04, 0.07, x + 0.015, top_back - 0.04, D - 0.03, timber_dk);   // side rail (stepped)
            }
            for (int i = 0; i < 10; ++i) {                                                   // corrugated catch sheet, falling to the front
                double x0 = 0.0 + i * Wd / 10, x1 = x0 + Wd / 10;
                double lift = i % 2 ? 0.012 : 0;
                k.quad({x0, top_front + lift, 0.05}, {x1, top_front + lift, 0.05}, {x1, top_back + lift, D - 0.01}, {x0, top_back + lift, D - 0.01}, norm(V3{0, D - 0.06, -(top_back - top_front)}), i % 2 ? galv_hi : galv);
                k.quad({x0, top_front + lift - 0.004, 0.05}, {x0, top_back + lift - 0.004, D - 0.01}, {x1, top_back + lift - 0.004, D - 0.01}, {x1, top_front + lift - 0.004, 0.05}, norm(V3{0, -(D - 0.06), top_back - top_front}), galv_dk);
            }
            // Half-round gutter along the front, sloping to the downpipe at the middle, and the downpipe into the inlet.
            for (int i = 0; i < 12; ++i) {
                double a = pi * i / 12, b = pi * (i + 1) / 12;
                V3 pa{0, top_front - 0.03 - 0.03 * std::sin(a), 0.05 - 0.03 * std::cos(a)}, pb{0, top_front - 0.03 - 0.03 * std::sin(b), 0.05 - 0.03 * std::cos(b)};
                k.quad(pa, pa + V3{Wd, 0, 0}, pb + V3{Wd, 0, 0}, pb, norm(V3{0, std::sin(a), std::cos(a)}), galv_hi);
            }
            for (double x : {0.0, Wd}) B(x - 0.003, top_front - 0.065, 0.015, x + 0.003, top_front - 0.025, 0.085, galv_dk);   // stop ends
            Cy({cx, top_front - 0.05, 0.05}, {cx, top_front - 0.11, 0.08}, 0.022, galv, 12);
            Cy({cx, top_front - 0.11, 0.08}, {cx, y1 + 0.2, cz}, 0.022, galv, 12);
            Cy({cx, y1 + 0.2, cz}, {cx, y1 + 0.14, cz}, 0.022, galv, 12);
            ring({cx, y1 + 0.3, 0.2}, norm(V3{0, cz - 0.08, -(y1 + 0.2 - top_front + 0.11)}), 0.025, 0.005, galv_dk, 12);   // pipe clip
            // Gauge float rod on top and the tap at the front.
            Cy({cx + 0.16, y1 + 0.06, cz}, {cx + 0.16, y1 + 0.2, cz}, 0.006, steel, 6);
            k.blob({cx + 0.16, y1 + 0.2, cz}, {0.014, 0.014, 0.014}, red, 0, 1, 8);
            Cy({tp.x, tp.y, cz - R + 0.02}, {tp.x, tp.y, tp.z + 0.06}, 0.025, galv_dk, 14);
            tap(tp);
        }
        return !mb.verts.empty();
    }
    if (id == "apoc_well") {
        const V3 sp = cell_face(W::kWellSpout), sh = cell_face(W::kWellTorque);
        const double cx = Wd / 2, cz = D / 2;
        // The pump: column from `base` up to `top`, spout out to the front face at sp, handle back over the top.
        auto pitcher_pump = [&](V3 base, double top, C body, C hi, bool farm) {
            const double r = farm ? 0.055 : 0.07;
            k.tube(base, base + V3{0, 0.05, 0}, r * 1.6, r * 1.3, body, 18);                         // base flange
            for (int i = 0; i < 4; ++i) { double a = pi / 4 + i * pi / 2; k.blob(base + V3{std::cos(a) * r * 1.4, 0.05, std::sin(a) * r * 1.4}, {0.01, 0.008, 0.01}, hi, 0, 1, 4); }
            if (farm) {
                for (int i = 0; i < 8; ++i) { double a = i * pi / 4; Cy(base + V3{std::cos(a) * r, 0.05, std::sin(a) * r}, V3{base.x + std::cos(a) * r, top - 0.1, base.z + std::sin(a) * r}, 0.012, hi, 6); }   // fluting
                Cy(base + V3{0, 0.05, 0}, {base.x, top - 0.1, base.z}, r * 0.95, body, 18);
            } else {
                k.tube(base + V3{0, 0.05, 0}, {base.x, top - 0.12, base.z}, r * 1.05, r, body, 18);    // barrel
                ring({base.x, base.y + 0.12, base.z}, {0, 1, 0}, r * 1.05, 0.008, hi, 18);
            }
            k.tube({base.x, top - 0.12, base.z}, {base.x, top - 0.02, base.z}, r * 1.1, r * 1.2, body, 18);   // cylinder head
            k.tube({base.x, top - 0.02, base.z}, {base.x, top, base.z}, r * 1.2, r * 0.9, hi, 18);           // cap
            if (farm) { Cy({base.x, top, base.z}, {base.x, top + 0.04, base.z}, 0.012, body, 8); k.blob({base.x, top + 0.05, base.z}, {0.022, 0.03, 0.022}, body, 0, 1, 10); }   // finial
            // Spout: a tapered nose from the column to the front face, lipped, the port flange at its end.
            k.tube({base.x, sp.y + 0.02, base.z}, {sp.x, sp.y, sp.z + 0.02}, 0.035, 0.026, body, 14);
            k.tube({sp.x, sp.y, sp.z + 0.02}, {sp.x, sp.y - 0.02, sp.z + 0.005}, 0.026, 0.024, body, 14);
            Cy({sp.x, sp.y - 0.01, sp.z + 0.012}, {sp.x, sp.y - 0.01, sp.z}, 0.03, hi, 14);
            // Handle: pivot lugs on the cap, the lever up and back, a turned grip.
            const double hy = top - 0.04;
            for (double dx : {-0.025, 0.025}) B(base.x + dx - 0.008, hy - 0.02, base.z + r * 0.6, base.x + dx + 0.008, hy + 0.05, base.z + r * 1.6, body);
            k.rod({base.x - 0.03, hy + 0.03, base.z + r * 1.4}, {base.x + 0.03, hy + 0.03, base.z + r * 1.4}, 0.008, steel, 8);   // pin
            V3 h0{base.x, hy + 0.03, base.z + r * 1.4}, h1{base.x, hy + (farm ? 0.24 : 0.16), base.z + (farm ? 0.48 : 0.36)};
            k.tube(h0, h1, 0.016, 0.012, body, 10);
            k.tube(h1, h1 + norm(h1 - h0) * 0.08, 0.02, 0.018, farm ? timber : hi, 10);
            k.rod({base.x, hy + 0.03, base.z + r * 1.4}, {base.x, hy - 0.05, base.z}, 0.007, steel, 6);   // pump rod link
        };
        if (v == 0) {   // A: stone ring well with a cast-iron pitcher pump
            const double Ro = 0.47, Ri = 0.35, top = 0.62;
            const int courses = 6, per = 14;
            for (int row = 0; row < courses; ++row) {                                    // coursed stones, staggered
                double y = row * top / courses, hgt = top / courses;
                for (int i = 0; i < per; ++i) {
                    double a = 2 * pi * (i + (row % 2) * 0.5) / per, rm = (Ro + Ri) / 2;
                    C col = (i * 7 + row * 3) % 3 == 0 ? stone_a : (i + row) % 3 == 1 ? stone_b : stone_c;
                    k.obox({cx + std::cos(a) * rm, y + hgt / 2, cz + std::sin(a) * rm}, {-std::sin(a), 0, std::cos(a)}, {0, 1, 0}, {0.1, hgt * 0.46, (Ro - Ri) * 0.48}, col);
                }
            }
            k.tube({cx, 0, cz}, {cx, top - 0.01, cz}, Ro - 0.025, Ro - 0.025, mortar, 28, false);   // mortar behind the stones
            k.tube({cx, top - 0.01, cz}, {cx, top + 0.03, cz}, Ro + 0.005, Ro - 0.01, stone_c, 28);  // cope stones
            k.tube({cx, 0.42, cz}, {cx, 0.421, cz}, Ri - 0.005, Ri - 0.005, water_dk, 24);          // the water down the shaft
            k.tube({cx, 0.421, cz}, {cx, top, cz}, Ri, Ri, shade(stone_b, 0.55), 24, false);          // the shaft wall inside
            // Half plank cover on the back and a timber cross beam carrying the pump at the front.
            for (int i = 0; i < 5; ++i) { double z0 = cz + 0.02 + i * 0.085; B(cx - std::sqrt(std::max(0.0, Ro * Ro - (z0 - cz + 0.04) * (z0 - cz + 0.04))) + 0.02, top + 0.03, z0, cx + std::sqrt(std::max(0.0, Ro * Ro - (z0 - cz + 0.04) * (z0 - cz + 0.04))) - 0.02, top + 0.055, z0 + 0.078, i % 2 ? timber : timber_dk); }
            B(0.04, top + 0.03, 0.16, Wd - 0.04, top + 0.11, 0.3, timber);
            for (double x : {0.08, Wd - 0.08}) B(x - 0.02, top + 0.11, 0.2, x + 0.02, top + 0.115, 0.26, steel);   // straps
            pitcher_pump({sp.x, top + 0.11, 0.23}, H - 0.14, cast, cast_hi, false);
            // The drive box on the +x side: a gear case on the wall, the shaft stub at the torque face, a rod up to the pump.
            B(Wd - 0.15, sh.y - 0.1, sh.z - 0.11, Wd - 0.05, sh.y + 0.12, sh.z + 0.11, cast);
            B(Wd - 0.155, sh.y + 0.12, sh.z - 0.1, Wd - 0.045, sh.y + 0.14, sh.z + 0.1, cast_hi);
            shaft_stub(sh, cast);
            k.rod({Wd - 0.1, sh.y + 0.14, sh.z}, {Wd - 0.1, top + 0.08, 0.3}, 0.012, steel, 8);
            k.rod({Wd - 0.1, top + 0.08, 0.3}, {sp.x + 0.05, top + 0.2, 0.23}, 0.01, steel, 8);
            // A tin cup on a chain hook at the front of the beam.
            k.tube({0.2, top + 0.04, 0.12}, {0.2, top + 0.11, 0.12}, 0.03, 0.035, galv, 14);
            k.rod({0.2, top + 0.11, 0.12}, {0.2, top + 0.13, 0.15}, 0.003, steel, 4);
        } else {        // B: cast-iron farm hand pump on a concrete pad
            const double pad = 0.14;
            B(0.02, 0, 0.02, Wd - 0.02, pad, D - 0.02, concrete);                         // pad, with a drip channel
            B(0.06, pad, 0.02, Wd - 0.06, pad + 0.004, 0.08, shade(concrete, 0.8));
            k.tube({cx, pad, cz + 0.05}, {cx, pad + 0.03, cz + 0.05}, 0.22, 0.2, cast, 24);  // iron well cover
            for (int i = 0; i < 8; ++i) { double a = i * pi / 4; k.blob({cx + std::cos(a) * 0.19, pad + 0.03, cz + 0.05 + std::sin(a) * 0.19}, {0.012, 0.008, 0.012}, cast_hi, 0, 1, 4); }
            for (int i = -3; i <= 3; ++i) k.rod({cx - 0.15, pad + 0.031, cz + 0.05 + i * 0.04}, {cx + 0.15, pad + 0.031, cz + 0.05 + i * 0.04}, 0.004, cast_hi, 4);
            pitcher_pump({sp.x, pad + 0.03, 0.3}, H - 0.32, farm_red, shade(farm_red, 1.3), true);
            // Pump jack on the pad: an A-frame with a walking beam, the shaft stub at the torque face.
            for (double z : {sh.z - 0.08, sh.z + 0.08}) {
                k.tube({Wd - 0.12, pad, z}, {Wd - 0.08, sh.y + 0.22, z}, 0.016, 0.014, cast, 8);
                k.tube({Wd - 0.04, pad, z}, {Wd - 0.08, sh.y + 0.22, z}, 0.016, 0.014, cast, 8);
            }
            B(Wd - 0.16, sh.y - 0.08, sh.z - 0.1, Wd - 0.05, sh.y + 0.08, sh.z + 0.1, cast);   // gear case
            k.tube({Wd - 0.105, sh.y - 0.08, sh.z}, {Wd - 0.105, pad, sh.z}, 0.04, 0.06, cast, 12);
            shaft_stub(sh, cast);
            Cy({Wd - 0.08, sh.y + 0.22, sh.z - 0.1}, {Wd - 0.08, sh.y + 0.22, sh.z + 0.1}, 0.014, steel, 8);   // beam pivot
            k.obox({Wd - 0.2, sh.y + 0.24, sh.z}, norm(V3{-1, 0.15, 0}), {0, 1, 0}, {0.16, 0.02, 0.02}, cast_hi);   // walking beam
            k.rod({Wd - 0.33, sh.y + 0.26, sh.z}, {sp.x + 0.03, H - 0.34, 0.36}, 0.008, steel, 6);
            // A galvanised bucket on the pad under the spout.
            k.tube({sp.x, pad, 0.11}, {sp.x, pad + 0.2, 0.11}, 0.08, 0.1, galv, 18, false);
            k.tube({sp.x, pad, 0.11}, {sp.x, pad + 0.002, 0.11}, 0.08, 0.08, galv_dk, 18);
            ring({sp.x, pad + 0.2, 0.11}, {0, 1, 0}, 0.1, 0.006, galv_hi, 18);
            k.tube({sp.x, pad + 0.15, 0.11}, {sp.x, pad + 0.151, 0.11}, 0.092, 0.092, rgb(70, 110, 130), 18);   // water in it
        }
        return !mb.verts.empty();
    }
    return false;
}
// Nate's water picks: design A until he picks.
inline int picked_water(const std::string& id) { return id == "apoc_rain_catcher" ? 1 : 0; }   // Nate 2026-12-09: 1B catcher, 2A well
// The shipped look on the part grid (box corner at -cell/2, as the other parts' meshes).
inline bool build_water_picked(MeshBuilder& mb, const std::string& id, const int cells[3], double cell) {
    if (!build_water(mb, id, picked_water(id), {cells[0] * cell, cells[1] * cell, cells[2] * cell})) return false;
    if (const logic::PartDef* p = logic::part_def(id)) add_port_fittings(mb, anyapocalypse::water::water_faces(*p), cell);   // APOC_PORTS
    for (auto& q : mb.verts) for (int j = 0; j < 3; ++j) q.pos[j] = float(q.pos[j] - cell / 2);
    return true;
}
}  // namespace anyapocalypse::looks
