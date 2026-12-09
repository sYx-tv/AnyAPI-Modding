#pragma once
// AnyApocalypse vehicle mining looks (anyapocalypse_drills.h): two designs per part (variant 0 = A, 1 = B) for Nate
// to pick; A ships until he does. Same kit and frame as the benches and the water parts: metres from the part box's
// corner, x the width, y up, z the depth. The shaft stub and the data plate sit on the cells drills.h names
// (kDrillTorque, kDrillData), where the game's torque face and data port join.
//   Drill Head  A: an auger core drill: a yellow cast gear head with cooling ribs and a top mounting plate, the
//                  spindle and chuck, a spiral auger flight down to a carbide pilot tip, twin guide rails and a
//                  depth collar.
//               B: a rotary rock-cutter: a grey gear head, a boom of two side arms down to a horizontal cutter drum
//                  studded with conical picks, a spray bar and a chain guard over the drive.
//   Ore Bin     A: a painted steel ore hopper: sloped sides, a top rim, ribs and lifting lugs, a discharge chute
//                  plate at the front.
//               B: a timber crate bin: plank sides between corner posts, steel corner bands, a half-open lid.
#include "anyapocalypse_bench_mesh.h"
#include "anyapocalypse_drills.h"

namespace anyapocalypse::looks {

inline bool build_drill(MeshBuilder& mb, const std::string& id, int v, Box3 s) {
    Kit k{mb};
    using namespace col;
    namespace D = anyapocalypse::drill;
    const double Wd = s.w, H = s.h, Dp = s.d, c = 1.0 / 12;
    const double pi = MeshBuilder::kPi;
    const C cat = rgb(222, 170, 36), cat_dk = rgb(170, 126, 24), iron = rgb(70, 72, 74), iron_hi = rgb(112, 116, 120), carbide = rgb(40, 40, 44);
    const C grey = rgb(120, 126, 130), grey_dk = rgb(84, 88, 92), hazard = rgb(30, 30, 30), wood_c = rgb(150, 110, 66), wood_d = rgb(118, 84, 50);
    auto B = [&](double x0, double y0, double z0, double x1, double y1, double z1, C col) { k.box({x0, y0, z0}, {x1, y1, z1}, col); };
    auto Cy = [&](V3 a, V3 b, double r, C col, int seg = 16) { k.tube(a, b, r, r, col, seg); };
    auto face_at = [&](anyapocalypse::water::Cell n) {
        V3 p{(n.x + 0.5) * c, (n.y + 0.5) * c, (n.z + 0.5) * c};
        double h = c * 0.5;
        switch (n.dir) { case 0: p.x -= h; break; case 1: p.x += h; break; case 2: p.y -= h; break; case 3: p.y += h; break; case 4: p.z -= h; break; default: p.z += h; }
        return p;
    };
    // The shaft stub on the +x face (the torque face) and the data plate on the -x face.
    auto shaft_stub = [&](C body) {
        V3 at = face_at(D::kDrillTorque);
        Cy({at.x - 0.10, at.y, at.z}, {at.x - 0.012, at.y, at.z}, 0.055, body, 18);     // bearing boss
        Cy({at.x - 0.012, at.y, at.z}, {at.x, at.y, at.z}, 0.034, steel, 14);           // shaft end, flush with the face
        B(at.x - 0.004, at.y + 0.026, at.z - 0.006, at.x, at.y + 0.034, at.z + 0.006, dark);   // key
        for (int i = 0; i < 6; ++i) { double a = i * pi / 3; Cy({at.x - 0.03, at.y + 0.045 * std::sin(a), at.z + 0.045 * std::cos(a)}, {at.x - 0.009, at.y + 0.045 * std::sin(a), at.z + 0.045 * std::cos(a)}, 0.006, iron_hi, 6); }
    };
    auto data_plate = [&]() {
        V3 at = face_at(D::kDrillData);
        B(at.x, at.y - 0.035, at.z - 0.045, at.x + 0.012, at.y + 0.035, at.z + 0.045, rgb(40, 60, 90));
        B(at.x - 0.001, at.y - 0.025, at.z - 0.035, at.x + 0.002, at.y + 0.025, at.z + 0.035, rgb(200, 200, 190));
    };
    const double head0 = H * D::kDrillHeadFrom, cx = Wd / 2, cz = Dp / 2;

    if (id == "apoc_drill_head") {
        if (v == 0) {   // A: auger core drill
            B(0, H - 0.04, 0, Wd, H, Dp, iron);                                        // top mounting plate
            for (double x : {0.06, Wd - 0.06}) for (double z : {0.06, Dp - 0.06}) Cy({x, H, z}, {x, H - 0.06, z}, 0.016, steel, 8);   // bolts
            B(0.08, head0 + 0.06, 0.08, Wd - 0.08, H - 0.04, Dp - 0.08, cat);          // gear head housing
            B(0.10, head0 + 0.02, 0.10, Wd - 0.10, head0 + 0.06, Dp - 0.10, cat_dk);   // sump
            for (int i = 0; i < 6; ++i) { double y = head0 + 0.12 + i * 0.07; B(0.06, y, 0.12, 0.08, y + 0.025, Dp - 0.12, cat_dk); B(Wd - 0.08, y, 0.12, Wd - 0.06, y + 0.025, Dp - 0.12, cat_dk); }   // ribs
            B(0.2, H - 0.12, 0.07, Wd - 0.2, H - 0.06, 0.08, hazard);                  // name band
            for (int i = 0; i < 5; ++i) B(0.22 + i * 0.12, H - 0.12, 0.068, 0.28 + i * 0.12, H - 0.06, 0.071, cat);   // hazard stripes
            shaft_stub(cat_dk); data_plate();
            Cy({cx, head0 + 0.02, cz}, {cx, head0 - 0.10, cz}, 0.07, iron, 18);         // spindle housing
            Cy({cx, head0 - 0.10, cz}, {cx, head0 - 0.22, cz}, 0.09, iron_hi, 20);      // chuck
            for (int i = 0; i < 3; ++i) { double a = i * 2 * pi / 3; B(cx + 0.08 * std::cos(a) - 0.015, head0 - 0.22, cz + 0.08 * std::sin(a) - 0.015, cx + 0.08 * std::cos(a) + 0.015, head0 - 0.12, cz + 0.08 * std::sin(a) + 0.015, dark); }
            const double top = head0 - 0.22, tip = 0.10;
            Cy({cx, top, cz}, {cx, tip, cz}, 0.035, steel, 14);                           // auger stem
            int turns = 7, seg = 18;
            for (int i = 0; i < turns * seg; ++i) {                                       // the flight
                double t0 = double(i) / (turns * seg), t1 = double(i + 1) / (turns * seg);
                double a0 = t0 * turns * 2 * pi, a1 = t1 * turns * 2 * pi;
                double y0 = top - 0.03 - t0 * (top - tip - 0.06), y1 = top - 0.03 - t1 * (top - tip - 0.06);
                double r = 0.15;
                V3 p0{cx + r * std::cos(a0), y0, cz + r * std::sin(a0)}, p1{cx + r * std::cos(a1), y1, cz + r * std::sin(a1)};
                V3 m{(p0.x + p1.x) / 2, (p0.y + p1.y) / 2, (p0.z + p1.z) / 2};
                V3 in = norm(V3{cx - m.x, 0, cz - m.z});
                k.obox(m + in * 0.055, p1 - p0, {0, 1, 0}, {std::sqrt(dot(p1 - p0, p1 - p0)) / 2 + 0.004, 0.006, 0.06}, i % 2 ? steel : iron_hi);
            }
            k.tube({cx, tip, cz}, {cx, 0.0, cz}, 0.05, 0.004, carbide, 14);              // pilot tip
            for (int i = 0; i < 2; ++i) { double a = i * pi; k.obox({cx + 0.09 * std::cos(a), tip + 0.02, cz + 0.09 * std::sin(a)}, {std::cos(a), -0.6, std::sin(a)}, {0, 1, 0}, {0.05, 0.01, 0.02}, carbide); }   // cutting teeth
            for (double x : {0.12, Wd - 0.12}) { B(x - 0.025, 0.22, cz - 0.025, x + 0.025, head0 + 0.02, cz + 0.025, grey_dk); }   // guide rails
            B(0.10, 0.20, cz - 0.04, Wd - 0.10, 0.25, cz + 0.04, grey);                  // depth collar bar
            Cy({cx, 0.20, cz}, {cx, 0.25, cz}, 0.19, grey, 24);                         // collar ring round the auger
            return true;
        }
        // B: rotary rock-cutter drum on a boom
        B(0, H - 0.04, 0, Wd, H, Dp, iron);
        for (double x : {0.06, Wd - 0.06}) for (double z : {0.06, Dp - 0.06}) Cy({x, H, z}, {x, H - 0.06, z}, 0.016, steel, 8);
        B(0.10, head0 + 0.04, 0.10, Wd - 0.10, H - 0.04, Dp - 0.10, grey);            // gear head
        for (int i = 0; i < 4; ++i) { double z = 0.18 + i * 0.2; B(0.08, head0 + 0.1, z, Wd - 0.08, H - 0.1, z + 0.03, grey_dk); }   // ribs over the top
        shaft_stub(grey_dk); data_plate();
        const double dy = 0.26, dr = 0.22;                                             // drum axis height, radius
        for (double x : {0.08, Wd - 0.16}) {                                           // boom arms
            k.obox({x + 0.04, (head0 + dy) / 2, cz}, {0, 1, 0}, {0, 0, 1}, {(head0 - dy) / 2 + 0.04, 0.04, 0.07}, grey);
            Cy({x, dy, cz}, {x + 0.08, dy, cz}, 0.09, grey_dk, 18);                     // hub bearing
        }
        B(0.16, head0 - 0.02, cz - 0.09, Wd - 0.16, head0 + 0.04, cz + 0.09, grey_dk); // drive case
        k.obox({Wd - 0.12, (head0 + dy) / 2 + 0.05, cz - 0.12}, {0, 1, 0}, {0, 0, 1}, {(head0 - dy) / 2, 0.05, 0.015}, cat);   // chain guard
        Cy({0.16, dy, cz}, {Wd - 0.16, dy, cz}, dr, iron, 28);                          // the drum
        for (int ring = 0; ring < 6; ++ring) {                                         // picks, in a helix
            double x = 0.2 + ring * (Wd - 0.4) / 5;
            for (int i = 0; i < 8; ++i) {
                double a = i * pi / 4 + ring * 0.4;
                V3 base{x, dy + dr * std::sin(a), cz + dr * std::cos(a)}, dir{0, std::sin(a + 0.5), std::cos(a + 0.5)};
                Cy(base, base + dir * 0.03, 0.022, iron_hi, 8);                         // pick holder
                k.tube(base + dir * 0.03, base + dir * 0.075, 0.014, 0.002, carbide, 8); // conical pick
            }
        }
        B(0.14, dy + dr + 0.08, cz - 0.03, Wd - 0.14, dy + dr + 0.11, cz + 0.03, steel); // spray bar
        for (int i = 0; i < 5; ++i) Cy({0.24 + i * 0.13, dy + dr + 0.08, cz}, {0.24 + i * 0.13, dy + dr + 0.05, cz}, 0.008, dark, 6);
        return true;
    }
    if (id == "apoc_ore_bin") {
        const double h = s.h;
        if (v == 0) {   // A: steel ore hopper
            const C paint = rgb(196, 104, 30), paint_dk = rgb(150, 76, 22), rim = rgb(80, 84, 88);
            B(0.10, 0, 0.10, Wd - 0.10, 0.06, Dp - 0.10, rim);                        // skid base
            B(0.14, 0.06, 0.14, Wd - 0.14, 0.12, Dp - 0.14, paint_dk);               // floor
            const double t = 0.02;
            auto wall = [&](V3 bot, V3 top, V3 across, double half) {                // a sloped side plate
                V3 m{(bot.x + top.x) / 2, (bot.y + top.y) / 2, (bot.z + top.z) / 2};
                double len = std::sqrt(dot(top - bot, top - bot)) / 2;
                k.obox(m, top - bot, across, {len, half, t}, paint);
            };
            wall({cx, 0.12, 0.14}, {cx, h - 0.04, 0.02}, {1, 0, 0}, Wd / 2 - 0.08);
            wall({cx, 0.12, Dp - 0.14}, {cx, h - 0.04, Dp - 0.02}, {1, 0, 0}, Wd / 2 - 0.08);
            wall({0.14, 0.12, cz}, {0.02, h - 0.04, cz}, {0, 0, 0.5}, Dp / 2 - 0.08);   // (a short `up`: obox's flat-plate swap stays off)
            wall({Wd - 0.14, 0.12, cz}, {Wd - 0.02, h - 0.04, cz}, {0, 0, 0.5}, Dp / 2 - 0.08);
            B(0, h - 0.05, 0, Wd, h, 0.04, rim); B(0, h - 0.05, Dp - 0.04, Wd, h, Dp, rim);   // top rim
            B(0, h - 0.05, 0, 0.04, h, Dp, rim); B(Wd - 0.04, h - 0.05, 0, Wd, h, Dp, rim);
            for (double x : {0.3, Wd - 0.3}) k.obox({x, h / 2, 0.075}, {0, 1, -0.12}, {1, 0, 0}, {h / 2 - 0.06, 0.02, 0.012}, paint_dk);   // ribs
            for (double x : {0.04, Wd - 0.04}) { Cy({x, h - 0.02, 0.2}, {x, h - 0.02, 0.3}, 0.03, rim, 10); }   // lifting lugs
            B(cx - 0.18, 0.14, -0.0, cx + 0.18, 0.4, 0.02, rim);                         // discharge gate plate
            B(cx - 0.2, 0.40, -0.0, cx + 0.2, 0.43, 0.03, steel);
            for (int i = 0; i < 8; ++i) k.blob({0.25 + 0.07 * i, h - 0.18 + 0.03 * std::sin(i * 1.7), 0.3 + 0.05 * (i % 3)}, {0.06, 0.04, 0.05}, rgb(110, 96, 88), 0.3, 70 + i, 8);   // ore heap
            return true;
        }
        // B: timber crate bin
        for (double x : {0.0, Wd - 0.07}) for (double z : {0.0, Dp - 0.07}) B(x, 0, z, x + 0.07, h, z + 0.07, wood_d);   // corner posts
        int planks = 6;
        for (int i = 0; i < planks; ++i) {
            double y0 = 0.04 + i * (h - 0.08) / planks, y1 = y0 + (h - 0.08) / planks - 0.012;
            C pc = i % 2 ? wood_c : shade(wood_c, 0.92);
            B(0.07, y0, 0.01, Wd - 0.07, y1, 0.035, pc); B(0.07, y0, Dp - 0.035, Wd - 0.07, y1, Dp - 0.01, pc);
            B(0.01, y0, 0.07, 0.035, y1, Dp - 0.07, pc); B(Wd - 0.035, y0, 0.07, Wd - 0.01, y1, Dp - 0.07, pc);
        }
        B(0.035, 0.02, 0.035, Wd - 0.035, 0.06, Dp - 0.035, wood_d);                 // floor
        for (double x : {0.0, Wd - 0.09}) for (double z : {0.0, Dp - 0.09}) for (double y : {0.06, h - 0.12}) B(x - 0.004, y, z - 0.004, x + 0.094, y + 0.05, z + 0.094, iron);   // corner bands
        k.obox({cx, h + 0.02, Dp * 0.25}, {1, 0, 0}, {0, 1, 0}, {Wd / 2 - 0.02, 0.02, Dp * 0.25}, wood_c);   // lid half
        k.obox({cx, h + 0.12, Dp * 0.75 + 0.02}, {1, 0, 0}, {0, 0.5, -1}, {Wd / 2 - 0.02, Dp * 0.25, 0.02}, shade(wood_c, 0.9));   // the open half, leaning back
        for (double x : {0.2, Wd - 0.2}) Cy({x, h, Dp / 2 - 0.02}, {x, h, Dp / 2 + 0.02}, 0.02, iron, 8);   // hinges
        B(cx - 0.12, h * 0.55, -0.005, cx + 0.12, h * 0.55 + 0.06, 0.012, rgb(40, 40, 40));   // stencil plate
        return true;
    }
    return false;
}
inline int picked_drill(const std::string& id) { return id == "apoc_ore_bin" ? 1 : 0; }   // Nate 2026-12-09: drill head A, ore bin B
inline bool build_drill_picked(MeshBuilder& mb, const std::string& id, const int cells[3], double cell) {
    if (!build_drill(mb, id, picked_drill(id), {cells[0] * cell, cells[1] * cell, cells[2] * cell})) return false;
    if (const logic::PartDef* p = logic::part_def(id)) add_port_fittings(mb, anyapocalypse::drill::drill_faces(*p), cell);   // APOC_PORTS: the data port's fitting
    for (auto& q : mb.verts) for (int j = 0; j < 3; ++j) q.pos[j] = float(q.pos[j] - cell / 2);
    return true;
}
}  // namespace anyapocalypse::looks
