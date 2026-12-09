#pragma once
// AnyApocalypse steam looks (anyapocalypse_steam.h): two designs per part (variant 0 = A, 1 = B) after real machines,
// for Nate to pick; A until he does. Built from the item modelling kit like the benches: metres from the part box's
// corner (0, 0, 0), x the width, y up, z the depth, the front at z = 0. The pipe joins (steam.h kFirebox*, kEngine*)
// sit where the looks put their flanges, collars and shafts.
//   Firebox  A: a cast-iron box stove: ribbed sides, fire door and ash-pit door with a spinner damper, grate, collar.
//            B: a round cast-iron pot-belly: bulging body, round fire door, grate and ash door, collar and cap.
//   Boiler   A: a riveted horizontal drum on cast saddles: steam dome, lever safety valve, gauge, water glass, manhole.
//            B: a Lancashire boiler in its brick setting: twin flue doors, dome, safety valve, gauges.
//   Engine   A: a single-cylinder horizontal mill engine: lagged cylinder, crosshead in its guides, connecting rod,
//               crank, spoked flywheel, fly-ball governor.
//            B: the twin-cylinder version: two cylinders side by side on one bed, two cranks, flywheel, governor.
#include "anyapocalypse_bench_mesh.h"
#include "anyapocalypse_steam.h"

namespace anyapocalypse::looks {

inline bool build_steam(MeshBuilder& mb, const std::string& id, int v, Box3 s) {
    Kit k{mb};
    using namespace col;
    namespace S = anyapocalypse::steam;
    const double W = s.w, H = s.h, D = s.d, c = 1.0 / 12;
    const double pi = MeshBuilder::kPi;
    const C iron = rgb(58, 56, 54), iron_hi = rgb(84, 82, 80), soot = rgb(30, 28, 28), fire = rgb(255, 140, 40), ember = rgb(210, 70, 20);
    const C brass = rgb(200, 160, 70), boiler_paint = rgb(46, 74, 58), lag = rgb(130, 96, 60), red_paint = rgb(150, 36, 30), brick = rgb(150, 70, 50), mortar = rgb(176, 166, 150);
    const C gauge_face = rgb(236, 232, 220);
    auto B = [&](double x0, double y0, double z0, double x1, double y1, double z1, C col) { k.box({x0, y0, z0}, {x1, y1, z1}, col); };
    auto Cy = [&](V3 a, V3 b, double r, C col, int seg = 16) { k.tube(a, b, r, r, col, seg); };
    // A ring (rim, band, flange) round `axis` through `centre`: radius R, section r.
    auto ring = [&](V3 centre, V3 axis, double R, double r, C col, int segs = 28) {
        axis = norm(axis);
        V3 ref = std::fabs(axis.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
        V3 e1 = norm(cross(axis, ref)), e2 = cross(axis, e1);
        for (int i = 0; i < segs; ++i) {
            double a0 = 2 * pi * i / segs, a1 = 2 * pi * (i + 1) / segs;
            k.tube(centre + (e1 * std::cos(a0) + e2 * std::sin(a0)) * R, centre + (e1 * std::cos(a1) + e2 * std::sin(a1)) * R, r, r, col, 6);
        }
    };
    // Rivet heads in a circle round `axis` (a seam) or along a line.
    auto rivet_ring = [&](V3 centre, V3 axis, double R, int n, C col) {
        axis = norm(axis);
        V3 ref = std::fabs(axis.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
        V3 e1 = norm(cross(axis, ref)), e2 = cross(axis, e1);
        for (int i = 0; i < n; ++i) {
            V3 d = e1 * std::cos(2 * pi * i / n) + e2 * std::sin(2 * pi * i / n);
            k.blob(centre + d * R, {0.011, 0.011, 0.011}, col, 0, 1, 4);
        }
    };
    auto rivet_line = [&](V3 a, V3 b, int n, C col) { for (int i = 0; i <= n; ++i) k.blob(a + (b - a) * (double(i) / n), {0.01, 0.01, 0.01}, col, 0, 1, 4); };
    // A pressure gauge: dial facing `normal` at `at`.
    auto gauge = [&](V3 at, V3 normal, double r) {
        normal = norm(normal);
        Cy(at - normal * 0.012, at, r * 1.12, brass, 18);
        Cy(at, at + normal * 0.004, r, gauge_face, 18);
        V3 ref = std::fabs(normal.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
        V3 up = norm(cross(cross(normal, ref), normal));
        k.rod(at + normal * 0.006, at + normal * 0.006 + norm(up + cross(normal, up) * 0.8) * (r * 0.8), 0.003, black, 4);   // needle
        for (int i = 0; i < 9; ++i) {   // scale ticks
            double a = -2.2 + 4.4 * i / 8; V3 side = cross(normal, up);
            V3 d = up * std::cos(a) + side * std::sin(a);
            k.rod(at + normal * 0.005 + d * (r * 0.78), at + normal * 0.005 + d * (r * 0.92), 0.0025, i > 6 ? red : black, 4);
        }
    };
    // A handwheel facing `axis`.
    auto handwheel = [&](V3 at, V3 axis, double r, C col) {
        ring(at, axis, r, r * 0.12, col, 16);
        axis = norm(axis);
        V3 ref = std::fabs(axis.y) < 0.9 ? V3{0, 1, 0} : V3{1, 0, 0};
        V3 e1 = norm(cross(axis, ref)), e2 = cross(axis, e1);
        for (int i = 0; i < 3; ++i) { double a = i * 2 * pi / 3; k.rod(at, at + (e1 * std::cos(a) + e2 * std::sin(a)) * r, r * 0.08, col, 5); }
        Cy(at - axis * 0.01, at + axis * 0.01, r * 0.2, col, 10);
    };
    // A spoked flywheel on `axis` (unit z here) at `at`.
    auto flywheel = [&](V3 at, double R, double width, int spokes, C col) {
        V3 ax{0, 0, 1};
        for (double dz : {-width * 0.5, -width * 0.17, width * 0.17, width * 0.5}) ring(at + ax * dz, ax, R - 0.035, 0.04, col, 36);   // rim
        Cy(at - ax * (width * 0.5), at + ax * (width * 0.5), 0.07, col, 16);   // hub
        for (int i = 0; i < spokes; ++i) {
            double a = 2 * pi * i / spokes;
            V3 d{std::cos(a), std::sin(a), 0};
            k.tube(at + d * 0.06, at + d * (R - 0.07), 0.028, 0.018, col, 8);
        }
    };
    auto pipe_stub = [&](V3 at, V3 out, double r) {   // a flanged pipe end where the game's pipe joins
        out = norm(out);
        Cy(at - out * 0.05, at, r, iron_hi, 12);
        Cy(at - out * 0.012, at, r * 1.6, iron_hi, 14);
        rivet_ring(at, out, r * 1.3, 4, steel);
    };
    auto node_at = [&](S::Node n) { return V3{(n.x + 0.5) * c, (n.y + 0.5) * c, (n.z + 0.5) * c}; };
    auto on_face = [&](S::Node n) {   // the node's cell face it opens on
        V3 p = node_at(n);
        double h = c * 0.5;
        switch (n.dir) { case 0: p.x -= h; break; case 1: p.x += h; break; case 2: p.y -= h; break; case 3: p.y += h; break; case 4: p.z -= h; break; default: p.z += h; }
        return p;
    };
    auto dir_of = [&](int d) { V3 o[6] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}}; return o[d]; };

    if (id == "apoc_steam_firebox") {
        const V3 air = on_face(S::kFireboxAir), flue = on_face(S::kFireboxFlue), shaft = on_face(S::kFireboxTorque);
        if (v == 0) {   // A: cast-iron box stove
            for (double x : {0.08, W - 0.08}) for (double z : {0.08, D - 0.08}) { k.tube({x, 0, z}, {x, 0.11, z}, 0.035, 0.05, iron, 10); k.blob({x, 0.0, z}, {0.05, 0.015, 0.05}, iron, 0, 1, 8); }
            B(0.04, 0.1, 0.04, W - 0.04, 0.21, D - 0.04, iron);                        // ash pit
            B(0.05, 0.21, 0.05, W - 0.05, H - 0.1, D - 0.05, iron);                    // fire box
            B(0.02, H - 0.1, 0.02, W - 0.02, H - 0.07, D - 0.02, iron_hi);             // top plate, lipped
            B(0.05, H - 0.07, 0.05, W - 0.05, H - 0.06, D - 0.05, iron);
            for (int i = 0; i < 6; ++i) {                                              // ribbed sides and back
                double y = 0.26 + i * (H - 0.4) / 5;
                B(0.03, y, 0.08, 0.05, y + 0.025, D - 0.08, iron_hi);
                B(W - 0.05, y, 0.08, W - 0.03, y + 0.025, D - 0.08, iron_hi);
                B(0.08, y, D - 0.05, W - 0.08, y + 0.025, D - 0.03, iron_hi);
            }
            for (double x : {0.05, W - 0.05}) for (double z : {0.05, D - 0.05}) B(x - 0.02, 0.1, z - 0.02, x + 0.02, H - 0.07, z + 0.02, iron_hi);   // corner posts
            // Fire door, hinged on the left, with its latch; the frame shows the glowing grate below it.
            const double dy0 = 0.34, dy1 = H - 0.17, dx0 = 0.16, dx1 = W - 0.16;
            B(dx0 - 0.03, dy0 - 0.03, 0.03, dx1 + 0.03, dy1 + 0.03, 0.05, iron_hi);      // door frame
            B(dx0, dy0, 0.015, dx1, dy1, 0.035, iron);                                  // door
            B(dx0 + 0.03, dy0 + 0.03, 0.008, dx1 - 0.03, dy1 - 0.03, 0.015, iron_hi);   // panel
            for (int i = 0; i < 3; ++i) B(dx0 + 0.05 + i * (dx1 - dx0 - 0.1) / 3, dy1 - 0.08, 0.004, dx0 + 0.09 + i * (dx1 - dx0 - 0.1) / 3, dy1 - 0.05, 0.008, fire);   // draught slots glowing
            for (double y : {dy0 + 0.05, dy1 - 0.05}) Cy({dx0 - 0.02, y, 0.02}, {dx0 - 0.02, y + 0.05, 0.02}, 0.013, steel, 8);   // hinges
            k.rod({dx1 - 0.04, (dy0 + dy1) / 2, 0.01}, {dx1 - 0.04, (dy0 + dy1) / 2, -0.04}, 0.008, steel, 8);   // latch
            k.rod({dx1 - 0.1, (dy0 + dy1) / 2, -0.04}, {dx1 - 0.0, (dy0 + dy1) / 2, -0.04}, 0.012, black, 8);
            // Grate: bars across the ash-pit mouth, embers on them, the ash door below with the spinner damper.
            B(0.1, 0.22, 0.03, W - 0.1, 0.32, 0.05, soot);
            for (int i = 0; i < 7; ++i) B(0.12 + i * (W - 0.26) / 6, 0.23, 0.02, 0.135 + i * (W - 0.26) / 6, 0.31, 0.035, iron_hi);
            for (int i = 0; i < 5; ++i) k.blob({0.18 + 0.09 * i, 0.3, 0.07}, {0.035, 0.018, 0.03}, i % 2 ? fire : ember, 0.3, 40 + i, 6);
            B(0.12, 0.11, 0.02, W - 0.12, 0.2, 0.04, iron_hi);                           // ash door
            Cy({air.x, air.y, 0.0}, {air.x, air.y, 0.02}, 0.055, iron, 18);              // spinner damper round the intake
            for (int i = 0; i < 6; ++i) { double a = i * pi / 3; k.rod({air.x + 0.035 * std::cos(a), air.y + 0.035 * std::sin(a), -0.002}, {air.x + 0.035 * std::cos(a), air.y + 0.035 * std::sin(a), 0.0}, 0.01, soot, 6); }
            pipe_stub(air, {0, 0, -1}, 0.028);
            // Flue collar, and the class's shaft stub under the ash pit (its torque face, out of reach under the base).
            k.tube({flue.x, H - 0.06, flue.z}, {flue.x, flue.y, flue.z}, 0.09, 0.06, iron, 16);
            ring({flue.x, H - 0.05, flue.z}, {0, 1, 0}, 0.09, 0.012, iron_hi, 20);
            pipe_stub(flue, {0, 1, 0}, 0.03);
            Cy({shaft.x, 0.1, shaft.z}, {shaft.x, shaft.y, shaft.z}, 0.03, iron_hi, 10);
            for (double x : {0.06, W - 0.06}) rivet_line({x, 0.24, 0.04}, {x, H - 0.12, 0.04}, 6, iron_hi);   // bolt heads up the front
        } else {        // B: round cast-iron pot-belly
            const double cx = W / 2, cz = D / 2, R = std::min(W, D) * 0.42;
            for (int i = 0; i < 3; ++i) { double a = pi / 2 + i * 2 * pi / 3; V3 f{cx + R * 0.8 * std::cos(a), 0, cz + R * 0.8 * std::sin(a)}; k.tube(f, f + V3{0, 0.13, 0} + V3{-std::cos(a), 0, -std::sin(a)} * 0.05, 0.045, 0.03, iron, 10); }
            k.tube({cx, 0.1, cz}, {cx, 0.2, cz}, R * 0.75, R * 0.8, iron, 24);          // ash base
            ring({cx, 0.2, cz}, {0, 1, 0}, R * 0.8, 0.015, iron_hi, 28);
            k.tube({cx, 0.2, cz}, {cx, 0.36, cz}, R * 0.8, R, iron, 24);                 // the belly
            k.tube({cx, 0.36, cz}, {cx, 0.52, cz}, R, R * 0.92, iron, 24);
            k.tube({cx, 0.52, cz}, {cx, H - 0.14, cz}, R * 0.92, R * 0.7, iron, 24);
            ring({cx, 0.36, cz}, {0, 1, 0}, R, 0.018, iron_hi, 32);                       // belly band
            ring({cx, H - 0.14, cz}, {0, 1, 0}, R * 0.72, 0.018, iron_hi, 24);
            k.tube({cx, H - 0.14, cz}, {cx, H - 0.08, cz}, R * 0.72, R * 0.45, iron_hi, 24);   // top cap
            k.blob({cx, H - 0.08, cz}, {R * 0.45, 0.03, R * 0.45}, iron, 0, 1, 14);
            // Round fire door with mica glow, ash door with the intake and its damper below.
            const double dy = 0.44;
            Cy({cx, dy, cz - R - 0.012}, {cx, dy, cz - R + 0.04}, 0.13, iron_hi, 22);
            Cy({cx, dy, cz - R - 0.02}, {cx, dy, cz - R - 0.012}, 0.11, iron, 22);
            Cy({cx, dy, cz - R - 0.024}, {cx, dy, cz - R - 0.02}, 0.065, fire, 18);
            for (int i = -2; i <= 2; ++i) B(cx - 0.065, dy + i * 0.024 - 0.004, cz - R - 0.03, cx + 0.065, dy + i * 0.024 + 0.004, cz - R - 0.024, iron);   // grille
            k.rod({cx + 0.1, dy, cz - R - 0.02}, {cx + 0.1, dy, cz - R - 0.06}, 0.007, steel, 6);
            k.rod({cx + 0.07, dy, cz - R - 0.06}, {cx + 0.15, dy, cz - R - 0.06}, 0.011, black, 8);
            for (double a : {0.6, -0.6}) Cy({cx - 0.13 * std::cos(a), dy + 0.13 * std::sin(a), cz - R - 0.015}, {cx - 0.13 * std::cos(a), dy + 0.13 * std::sin(a) + 0.03, cz - R - 0.015}, 0.012, steel, 8);   // hinges
            B(cx - 0.1, 0.11, cz - R * 0.78 - 0.02, cx + 0.1, 0.19, cz - R * 0.78, iron_hi);   // ash door
            for (int i = 0; i < 6; ++i) B(cx - 0.09 + i * 0.035, 0.205, cz - R * 0.8 - 0.02, cx - 0.08 + i * 0.035, 0.235, cz - R * 0.8, iron);   // grate bars showing
            for (int i = 0; i < 3; ++i) k.blob({cx - 0.05 + 0.05 * i, 0.235, cz - R * 0.8 + 0.01}, {0.03, 0.015, 0.02}, i % 2 ? fire : ember, 0.3, 50 + i, 6);
            k.tube({air.x, air.y, cz - R * 0.78}, {air.x, air.y, air.z}, 0.03, 0.03, iron, 12);
            Cy({air.x, air.y, air.z + 0.02}, {air.x, air.y, air.z + 0.035}, 0.05, iron_hi, 16);   // damper disc
            pipe_stub(air, {0, 0, -1}, 0.028);
            k.tube({flue.x, H - 0.1, flue.z}, {flue.x, flue.y, flue.z}, 0.075, 0.06, iron, 16);
            pipe_stub(flue, {0, 1, 0}, 0.03);
            Cy({shaft.x, 0.1, shaft.z}, {shaft.x, shaft.y, shaft.z}, 0.03, iron_hi, 10);   // shaft stub under the ash base
            for (int i = 0; i < 12; ++i) { double a = 2 * pi * i / 12; k.rod({cx + R * 0.93 * std::cos(a), 0.4, cz + R * 0.93 * std::sin(a)}, {cx + R * 0.82 * std::cos(a), H - 0.2, cz + R * 0.82 * std::sin(a)}, 0.008, iron_hi, 5); }   // cast ribs
        }
    } else if (id == "apoc_steam_boiler") {
        const double R = std::min(H * 0.38, D * 0.42), yc = H - 0.12 - R - 0.06, zc = D / 2, x0 = 0.12, x1 = W - 0.12;
        const V3 top_port{(8 + 16) * 0.5 * c, H, (5 + 7) * 0.5 * c};   // the steam ports' strip (steam.h boiler_entry)
        auto drum = [&](C shell, bool rivets) {
            Cy({x0, yc, zc}, {x1, yc, zc}, R, shell, 32);
            for (double x : {x0, x1}) k.blob({x, yc, zc}, {0.06, R * 0.98, R * 0.98}, shade(shell, 0.92), 0, 1, 18);   // dished ends
            if (!rivets) return;
            for (int i = 0; i <= 4; ++i) { double x = x0 + 0.03 + i * (x1 - x0 - 0.06) / 4; ring({x, yc, zc}, {1, 0, 0}, R + 0.004, 0.006, shade(shell, 0.8), 36); rivet_ring({x, yc, zc}, {1, 0, 0}, R + 0.008, 40, shade(shell, 1.25)); }
            rivet_line({x0 + 0.05, yc + R + 0.006, zc - 0.05}, {x1 - 0.05, yc + R + 0.006, zc - 0.05}, 40, shade(shell, 1.25));   // the long seam
        };
        auto dome_and_valve = [&](C shell) {
            const double dx = top_port.x, dz = top_port.z;
            k.tube({dx, yc + R * 0.8, dz}, {dx, H - 0.08, dz}, 0.17, 0.15, shell, 24);
            k.blob({dx, H - 0.08, dz}, {0.15, 0.06, 0.15}, shade(shell, 1.05), 0, 1, 16);
            rivet_ring({dx, yc + R * 0.95, dz}, {0, 1, 0}, 0.172, 22, shade(shell, 1.25));
            Cy({dx, H - 0.04, dz}, {dx, H, dz}, 0.05, iron_hi, 14);                 // steam outlet flange (the gas ports' strip)
            handwheel({dx + 0.12, H - 0.04, dz}, {0, 1, 0}, 0.045, red_paint);       // stop valve
            Cy({dx + 0.12, yc + R + 0.1, dz}, {dx + 0.12, H - 0.04, dz}, 0.012, steel, 8);
            // Lever safety valve: column, lever, the ball weight hung off the end.
            const double sx = W * 0.76;
            Cy({sx, yc + R - 0.01, zc}, {sx, yc + R + 0.12, zc}, 0.045, brass, 14);
            Cy({sx, yc + R + 0.12, zc}, {sx, yc + R + 0.15, zc}, 0.06, brass, 14);
            k.rod({sx - 0.05, yc + R + 0.17, zc}, {sx + 0.32, yc + R + 0.19, zc}, 0.01, steel, 8);
            B(sx - 0.07, yc + R + 0.12, zc - 0.02, sx - 0.05, yc + R + 0.2, zc + 0.02, steel);
            k.rod({sx + 0.29, yc + R + 0.19, zc}, {sx + 0.29, yc + R + 0.1, zc}, 0.005, steel, 6);
            k.blob({sx + 0.29, yc + R + 0.07, zc}, {0.04, 0.04, 0.04}, iron, 0, 1, 12);
        };
        auto fittings_front = [&]() {   // on the -x end plate: gauge on its siphon, water glass with cocks, blow-down
            const double ex = x0 - 0.055;
            gauge({ex - 0.02, yc + R * 0.55, zc + 0.18}, {-1, 0, 0}, 0.07);
            k.tube({ex + 0.03, yc + R * 0.2, zc + 0.18}, {ex - 0.01, yc + R * 0.4, zc + 0.18}, 0.008, 0.008, brass, 6);
            ring({ex - 0.01, yc + R * 0.42, zc + 0.18}, {0, 0, 1}, 0.025, 0.005, brass, 12);   // the siphon's pigtail
            for (double y : {yc - R * 0.35, yc + R * 0.35}) B(ex - 0.03, y - 0.025, zc - 0.22, ex + 0.03, y + 0.025, zc - 0.16, brass);   // gauge glass cocks
            Cy({ex - 0.0, yc - R * 0.35 + 0.025, zc - 0.19}, {ex - 0.0, yc + R * 0.35 - 0.025, zc - 0.19}, 0.016, glass, 10);
            Cy({ex - 0.0, yc - R * 0.35 + 0.025, zc - 0.19}, {ex - 0.0, yc + 0.02, zc - 0.19}, 0.012, rgb(90, 150, 200), 10);   // water in it
            for (double z : {zc - 0.2, zc - 0.18}) k.rod({ex - 0.035, yc + R * 0.35 + 0.02, z}, {ex - 0.06, yc + R * 0.35 + 0.02, z}, 0.004, red_paint, 4);
            Cy({x0 + 0.1, yc - R - 0.02, zc}, {x0 + 0.1, yc - R - 0.12, zc}, 0.018, iron_hi, 8);   // blow-down
            handwheel({x0 + 0.1, yc - R - 0.08, zc - 0.05}, {0, 0, 1}, 0.03, red_paint);
        };
        if (v == 0) {   // A: riveted drum on cast saddles
            drum(boiler_paint, true);
            for (double x : {0.42, W - 0.42}) {   // saddles: a cradle under the drum on a foot
                B(x - 0.09, 0, zc - R * 0.85, x + 0.09, 0.06, zc + R * 0.85, iron);
                B(x - 0.06, 0.06, zc - R * 0.7, x + 0.06, yc - R * 0.6, zc + R * 0.7, iron);
                for (int i = 0; i < 9; ++i) { double a = pi * (1.2 + 0.6 * i / 8); B(x - 0.06, yc + R * std::sin(a) - 0.03, zc + R * std::cos(a) - 0.04, x + 0.06, yc + R * std::sin(a) + 0.01, zc + R * std::cos(a) + 0.04, iron); }
            }
            for (double z : {zc - R * 0.7, zc + R * 0.7}) B(0.05, 0, z - 0.04, W - 0.05, 0.06, z + 0.04, iron_hi);   // skid rails
            dome_and_valve(boiler_paint);
            fittings_front();
            // Manhole on the near side and the feed check valve on the far end.
            k.obox({W * 0.5, yc, zc - R - 0.012}, {1, 0, 0}, {0, 1, 0}, {0.11, 0.075, 0.018}, shade(boiler_paint, 1.15));
            rivet_ring({W * 0.5, yc, zc - R - 0.03}, {0, 0, 1}, 0.09, 14, steel);
            Cy({x1 + 0.03, yc - R * 0.3, zc}, {x1 + 0.08, yc - R * 0.3, zc}, 0.035, brass, 12);
            handwheel({x1 + 0.08, yc - R * 0.3 + 0.07, zc}, {0, 1, 0}, 0.03, red_paint);
            for (double y : {yc - R * 0.3, yc + R * 0.45}) pipe_stub({W, y, zc}, {1, 0, 0}, 0.025);   // the ends' ports
            for (double y : {yc - R * 0.3}) pipe_stub({0, y, zc}, {-1, 0, 0}, 0.025);
        } else {        // B: Lancashire boiler in its brick setting
            drum(rgb(60, 60, 64), true);
            const double top = yc + R * 0.15;
            B(0.0, 0, 0.0, W, top, 0.08, brick); B(0.0, 0, D - 0.08, W, top, D, brick);          // side walls
            B(0.0, 0, 0.0, 0.12, top, D, brick); B(W - 0.12, 0, 0.0, W, top, D, brick);          // end walls
            B(0.08, 0, 0.08, W - 0.08, yc - R + 0.02, D - 0.08, brick);                          // bed
            for (int r = 1; r * 0.075 < top; ++r) {                                              // mortar courses
                double y = r * 0.075;
                B(-0.003, y, -0.003, W + 0.003, y + 0.006, 0.0, mortar); B(-0.003, y, D, W + 0.003, y + 0.006, D + 0.003, mortar);
                B(-0.003, y, 0, 0.0, y + 0.006, D, mortar); B(W, y, 0, W + 0.003, y + 0.006, D, mortar);
                for (int i = 0; i < 12; ++i) { double x = (i + (r % 2) * 0.5) * W / 12; if (x > 0.02 && x < W - 0.02) { B(x, y - 0.075 + 0.006, -0.003, x + 0.006, y, 0.0, mortar); B(x, y - 0.075 + 0.006, D, x + 0.006, y, D + 0.003, mortar); } }
            }
            B(-0.01, top, -0.01, W + 0.01, top + 0.03, D + 0.01, rgb(120, 118, 112));           // coping stones
            // The front plate: two round flue doors with their dampers below the drum.
            B(-0.015, 0.06, zc - R, 0.0, yc, zc + R, iron);
            for (double z : {zc - R * 0.45, zc + R * 0.45}) {
                Cy({-0.03, yc - R * 0.35, z}, {-0.015, yc - R * 0.35, z}, R * 0.3, iron_hi, 22);
                Cy({-0.035, yc - R * 0.35, z}, {-0.03, yc - R * 0.35, z}, R * 0.12, fire, 14);
                k.rod({-0.04, yc - R * 0.35, z + R * 0.2}, {-0.04, yc - R * 0.35, z - R * 0.2}, 0.008, steel, 6);
            }
            dome_and_valve(rgb(60, 60, 64));
            fittings_front();
            for (double y : {yc - R * 0.3, yc + R * 0.45}) pipe_stub({W, y, zc}, {1, 0, 0}, 0.025);
        }
    } else if (id == "apoc_steam_engine") {
        const V3 steam_in = on_face(S::kEngineSteam), exhaust = on_face(S::kEngineExhaust), shaft = on_face(S::kEngineShaft);
        const double ys = shaft.y, xs = shaft.x;          // crankshaft line (along z)
        const double crank = 0.12;                         // crank throw
        const double R = 0.4;                              // flywheel
        const C bed = rgb(66, 72, 70), machined = rgb(186, 190, 194), green_paint = rgb(52, 88, 64);
        auto bed_plate = [&]() {
            B(0.04, 0, 0.18, W - 0.04, 0.05, D - 0.06, bed);
            B(0.06, 0.05, 0.22, xs + 0.12, 0.16, 0.34, bed); B(0.06, 0.05, D * 0.56, xs + 0.12, 0.16, D * 0.68, bed);   // girders
            for (int i = 0; i < 8; ++i) { double x = 0.12 + i * (xs - 0.05) / 7; rivet_line({x, 0.165, 0.24}, {x, 0.165, 0.32}, 2, iron_hi); }
            for (double z : {0.2, D * 0.62}) B(xs - 0.1, 0.05, z - 0.04, xs + 0.1, ys - 0.03, z + 0.08, bed);   // main bearing pedestals
            for (double z : {0.2, D * 0.62}) B(xs - 0.07, ys - 0.03, z - 0.03, xs + 0.07, ys + 0.05, z + 0.07, brass);   // brasses and caps
        };
        auto cylinder = [&](double zc, double r, double yc) {   // one cylinder, its steam chest, rod, crosshead, conrod, crank
            const double cx0 = 0.12, cx1 = 0.78;
            B(cx0 + 0.04, 0.05, zc - r * 0.8, cx1 - 0.04, yc - r * 0.6, zc + r * 0.8, bed);               // pedestal
            Cy({cx0, yc, zc}, {cx1, yc, zc}, r, lag, 24);                                                     // lagging
            for (int i = 0; i < 3; ++i) ring({cx0 + 0.12 + i * (cx1 - cx0 - 0.24) / 2, yc, zc}, {1, 0, 0}, r + 0.003, 0.008, brass, 28);
            for (double x : {cx0, cx1}) { Cy({x - 0.03, yc, zc}, {x + 0.03, yc, zc}, r * 1.12, machined, 24); rivet_ring({x - 0.032, yc, zc}, {1, 0, 0}, r * 1.02, 10, iron_hi); }
            Cy({cx0 - 0.07, yc, zc}, {cx0 - 0.03, yc, zc}, r * 0.6, machined, 20);                            // back cover boss
            B(0.25, yc + r * 0.7, zc - r * 0.55, 0.68, yc + r * 1.25, zc + r * 0.55, green_paint);             // steam chest
            B(0.24, yc + r * 1.25, zc - r * 0.6, 0.69, yc + r * 1.3, zc + r * 0.6, machined);                 // its cover
            k.blob({0.6, yc + r * 1.33, zc}, {0.025, 0.04, 0.025}, brass, 0, 1, 10);                          // lubricator
            for (double x : {0.2, 0.7}) k.rod({x, yc - r, zc}, {x, yc - r - 0.05, zc}, 0.008, brass, 6);       // drain cocks
            // Piston rod to the crosshead in its guides; the crank turned to show the stroke.
            const double ang = 0.9, cpx = xs - crank * std::cos(ang), cpy = ys + crank * std::sin(ang);
            const double xh = cpx - 0.42;                                                                        // crosshead (conrod 0.42 m)
            k.rod({cx1 + 0.03, yc, zc}, {xh, yc, zc}, 0.018, machined, 10);
            for (double dy : {-0.06, 0.06}) B(cx1 + 0.04, yc + dy - 0.012, zc - 0.05, xh + 0.16, yc + dy + 0.012, zc + 0.05, machined);   // guide bars
            B(xh + 0.14, 0.12, zc - 0.06, xh + 0.18, yc + 0.08, zc + 0.06, bed);                                // guide end bracket
            B(xh - 0.05, yc - 0.048, zc - 0.045, xh + 0.05, yc + 0.048, zc + 0.045, steel);                    // crosshead
            k.tube({xh, yc, zc}, {cpx, cpy, zc}, 0.024, 0.03, machined, 10);                                   // connecting rod
            Cy({cpx, cpy, zc - 0.05}, {cpx, cpy, zc + 0.05}, 0.035, steel, 12);                                 // big end
            k.obox({(xs + cpx) / 2, (ys + cpy) / 2, zc + 0.065}, {cpx - xs, cpy - ys, 0}, {0, 0, 1}, {crank * 0.75, 0.05, 0.015}, steel);   // crank web
        };
        auto shaft_and_wheel = [&]() {
            Cy({xs, ys, 0.14}, {xs, ys, shaft.z}, 0.04, machined, 14);                      // crankshaft out to the torque face
            flywheel({xs, ys, D - 0.11}, R, 0.1, 6, iron);
            Cy({xs, ys, shaft.z - 0.015}, {xs, ys, shaft.z}, 0.055, iron_hi, 14);            // coupling flange (the torque face)
        };
        auto governor = [&](double gx, double gz) {   // fly-ball governor on a column, belt pulley off the shaft
            Cy({gx, 0.16, gz}, {gx, 0.72, gz}, 0.016, brass, 10);
            Cy({gx, 0.6, gz}, {gx, 0.64, gz}, 0.035, brass, 12);
            for (int sgn = -1; sgn <= 1; sgn += 2) {
                k.rod({gx, 0.7, gz}, {gx + sgn * 0.08, 0.6, gz}, 0.005, steel, 6);
                k.blob({gx + sgn * 0.085, 0.59, gz}, {0.03, 0.03, 0.03}, brass, 0, 1, 12);
            }
            k.blob({gx, 0.73, gz}, {0.02, 0.02, 0.02}, brass, 0, 1, 8);
            k.rod({gx, 0.24, gz}, {xs - 0.05, ys, gz}, 0.006, black, 5);                     // its drive belt
            k.rod({gx, 0.62, gz}, {0.5, 0.75, gz}, 0.005, steel, 5);                         // linkage to the throttle valve
        };
        if (v == 0) {   // A: single-cylinder horizontal mill engine
            bed_plate();
            cylinder(D * 0.45, 0.2, 0.58);
            shaft_and_wheel();
            governor(1.3, 0.24);
            handwheel({0.45, 0.94, D * 0.45 - 0.18}, {0, 0, 1}, 0.04, red_paint);   // stop valve on the chest
            Cy({0.45, 0.94, D * 0.45 - 0.18}, {0.45, 0.94, D * 0.45 - 0.05}, 0.012, steel, 6);
        } else {        // B: twin-cylinder engine on one bed
            bed_plate();
            cylinder(0.32, 0.14, 0.5);
            cylinder(D * 0.66, 0.14, 0.5);
            Cy({0.25, 0.78, 0.32}, {0.25, 0.78, D * 0.66}, 0.03, green_paint, 12);    // the cross pipe joining the chests
            shaft_and_wheel();
            governor(1.25, 0.12);
        }
        // Where the game's pipes join: steam in on top of the chest, exhaust out of the near side.
        Cy({steam_in.x, 0.75, steam_in.z}, {steam_in.x, steam_in.y - 0.04, steam_in.z}, 0.03, green_paint, 12);
        pipe_stub(steam_in, {0, 1, 0}, 0.03);
        k.tube({exhaust.x, exhaust.y, D * 0.45 - 0.12}, {exhaust.x, exhaust.y, exhaust.z + 0.04}, 0.032, 0.03, iron, 12);
        pipe_stub(exhaust, {0, 0, -1}, 0.03);
        (void)dir_of;
    }
    return !mb.verts.empty();
}
// Nate's steam picks: design A until he picks.
inline int picked_steam(const std::string& id) { (void)id; return 0; }
// The shipped look on the part grid (box corner at -cell/2, as the other parts' meshes).
inline bool build_steam_picked(MeshBuilder& mb, const std::string& id, const int cells[3], double cell) {
    if (!build_steam(mb, id, picked_steam(id), {cells[0] * cell, cells[1] * cell, cells[2] * cell})) return false;
    if (const logic::PartDef* p = logic::part_def(id)) add_port_fittings(mb, anyapocalypse::steam::steam_faces(*p), cell);   // APOC_PORTS
    for (auto& q : mb.verts) for (int j = 0; j < 3; ++j) q.pos[j] = float(q.pos[j] - cell / 2);
    return true;
}
}  // namespace anyapocalypse::looks
