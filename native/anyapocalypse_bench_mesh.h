#pragma once
// AnyApocalypse bench, generator and base-utility looks: two designs each (variant 0 = A, 1 = B) for Nate to pick
// (2026-12-09: "all of the workbenches need textures of their own, gen them too for me to choose from"). Built from
// the item modelling kit. Each model fills its part's cell box: x along the width, y up, z the depth, in metres from
// the box's corner (0, 0, 0); the caller shifts it onto the part's grid.
#include "anyapocalypse_item_mesh.h"
#include "anyapocalypse_logic.h"

namespace anyapocalypse::looks {

struct Box3 { double w, h, d; };

// ------------------------------------------------------------------ APOC_PORTS fittings
// Where a face (logic.h Face) lies in a look's metres (the box corner at 0): the face's rectangle on its plane,
// `n` its outward normal, `u` and `v` its in-plane axes, `half` the half sizes along them.
struct FaceRect { V3 centre, n, u, v; double hu, hv; };
inline FaceRect face_rect(const logic::Face& f, double c) {
    int lo[3], hi[3];
    logic::face_cells(f, lo, hi);
    V3 mn{lo[0] * c, lo[1] * c, lo[2] * c}, mx{(hi[0] + 1) * c, (hi[1] + 1) * c, (hi[2] + 1) * c};
    V3 ctr = (mn + mx) * 0.5;
    const V3 n6[6] = {{-1, 0, 0}, {1, 0, 0}, {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}};
    FaceRect r{ctr, n6[f.dir], {}, {}, 0, 0};
    int axis = f.dir / 2;
    double plane = f.dir % 2 ? (axis == 0 ? mx.x : axis == 1 ? mx.y : mx.z) : (axis == 0 ? mn.x : axis == 1 ? mn.y : mn.z);
    if (axis == 0) { r.centre.x = plane; r.u = {0, 0, 1}; r.v = {0, 1, 0}; r.hu = (mx.z - mn.z) / 2; r.hv = (mx.y - mn.y) / 2; }
    else if (axis == 1) { r.centre.y = plane; r.u = {1, 0, 0}; r.v = {0, 0, 1}; r.hu = (mx.x - mn.x) / 2; r.hv = (mx.z - mn.z) / 2; }
    else { r.centre.z = plane; r.u = {1, 0, 0}; r.v = {0, 1, 0}; r.hu = (mx.x - mn.x) / 2; r.hv = (mx.y - mn.y) / 2; }
    return r;
}
// A port fitting flush with the face (a stock port's own pipe starts at the face plane): a bolted plate on a
// stand-off back into the body, and the joint's socket in the middle: an electric supply box with its socket, a data
// plate, a blue liquid flange, a bare steel gas flange, a shaft boss.
inline void port_fitting(Kit& k, const logic::Face& f, double c) {
    using namespace col;
    FaceRect r = face_rect(f, c);
    const V3 n = r.n;
    const double pu = std::max(0.02, r.hu - 0.012), pv = std::max(0.02, r.hv - 0.012), t = 0.012;
    const V3 face_in = r.centre - n * 0.001;   // a hair inside the plane
    C plate = rgb(80, 84, 90), mark = dark;
    switch (f.port) {
        case logic::Port::Electric: plate = rgb(70, 72, 76); mark = rgb(196, 40, 32); break;
        case logic::Port::Data: plate = rgb(40, 42, 46); mark = rgb(60, 190, 90); break;
        case logic::Port::Liquid: plate = rgb(52, 92, 168); mark = rgb(30, 50, 90); break;
        case logic::Port::Gas: plate = rgb(176, 180, 184); mark = rgb(110, 114, 118); break;
        case logic::Port::Torque: plate = rgb(96, 100, 106); mark = rgb(220, 112, 36); break;
    }
    // Axis-aligned (every face is): a box round `ctr` with half sizes along u, v and the normal.
    auto abox = [&](V3 ctr, double hu, double hv, double hn, C col) {
        V3 e{std::fabs(r.u.x) * hu + std::fabs(r.v.x) * hv + std::fabs(n.x) * hn, std::fabs(r.u.y) * hu + std::fabs(r.v.y) * hv + std::fabs(n.y) * hn,
             std::fabs(r.u.z) * hu + std::fabs(r.v.z) * hv + std::fabs(n.z) * hn};
        k.box(ctr - e, ctr + e, col);
    };
    abox(face_in - n * (t + 0.05), pu * 0.7, pv * 0.7, 0.05, shade(plate, 0.8));   // stand-off back into the body
    abox(face_in - n * (t * 0.5), pu, pv, t * 0.5, plate);                          // the plate
    for (int i = 0; i < 4; ++i) {   // bolt heads at the corners
        V3 at = face_in + r.u * ((i % 2 ? 1 : -1) * pu * 0.78) + r.v * ((i / 2 ? 1 : -1) * pv * 0.78);
        k.tube(at - n * 0.004, at, 0.007, 0.007, steel, 6);
    }
    double rad = std::min(pu, pv) * 0.55;
    k.tube(face_in - n * 0.006, face_in, rad, rad, mark, 16);                    // the socket / flange face
    k.tube(face_in - n * 0.007, face_in + n * 0.0002, rad * 0.45, rad * 0.45, black, 12);   // its bore
}
// Whether a look (shifted by `shift` metres on every axis, -cell/2 for the shipped ones) has geometry on the face:
// a vertex within `tol` of its plane and inside its rectangle (grown by tol). For the tests: every face sits on a
// fitting, a flange, a tap or a shaft of the model.
inline bool look_touches_face(const MeshBuilder& mb, const logic::Face& f, double c, double shift, double tol) {
    FaceRect r = face_rect(f, c);
    for (const auto& q : mb.verts) {
        V3 p{q.pos[0] - shift, q.pos[1] - shift, q.pos[2] - shift};
        V3 d = p - r.centre;
        double dn = d.x * r.n.x + d.y * r.n.y + d.z * r.n.z, du = d.x * r.u.x + d.y * r.u.y + d.z * r.u.z, dv = d.x * r.v.x + d.y * r.v.y + d.z * r.v.z;
        if (std::fabs(dn) <= tol && std::fabs(du) <= r.hu + tol && std::fabs(dv) <= r.hv + tol) return true;
    }
    return false;
}
inline void add_port_fittings(MeshBuilder& mb, const std::vector<logic::Face>& faces, double c) {
    Kit k{mb};
    for (const auto& f : faces) if (!f.node && !f.fitted) port_fitting(k, f, c);
}

inline bool build_bench(MeshBuilder& mb, const std::string& id, int v, Box3 s) {
    Kit k{mb};
    using namespace col;
    const double W = s.w, H = s.h, D = s.d;
    auto B = [&](double x0, double y0, double z0, double x1, double y1, double z1, C c) { k.box({x0, y0, z0}, {x1, y1, z1}, c); };
    auto Cy = [&](V3 a, V3 b, double r, C c, int seg = 16) { k.tube(a, b, r, r, c, seg); };
    auto legs = [&](double x0, double z0, double x1, double z1, double h, double t, C c) {
        for (double x : {x0, x1 - t}) for (double z : {z0, z1 - t}) B(x, 0, z, x + t, h, z + t, c);
    };
    auto round_legs = [&](double x0, double z0, double x1, double z1, double h, double r, C c) {
        for (double x : {x0 + r, x1 - r}) for (double z : {z0 + r, z1 - r}) Cy({x, 0, z}, {x, h, z}, r, c, 10);
    };
    const C plank = wood, dark_wood = rgb(120, 84, 52), steel_d = rgb(96, 100, 106), paint_red = rgb(178, 44, 36), paint_grn = rgb(56, 104, 70);
    const C brick = rgb(150, 70, 50), mortar = rgb(170, 160, 146), soot = rgb(36, 34, 34), fire = rgb(255, 150, 40);

    if (id == "apoc_bench_sawmill") {
        if (v == 0) {   // A: a cast-iron table saw on a steel stand, blade, rip fence, motor
            const double top = H * 0.82;
            legs(0.12, 0.08, W - 0.12, D - 0.08, top - 0.04, 0.04, steel_d);
            B(0.1, 0.18, 0.06, W - 0.1, 0.21, D - 0.06, steel_d);   // shelf
            B(0.08, top - 0.04, 0.04, W - 0.08, top, D - 0.04, rgb(150, 154, 158));   // table
            B(W * 0.3, top - 0.18, D * 0.3, W * 0.7, top - 0.04, D * 0.7, rgb(60, 120, 170));   // cabinet under
            Cy({W * 0.5, top + 0.02, D * 0.5 - 0.002}, {W * 0.5, top + 0.02, D * 0.5 + 0.002}, 0.13, steel, 28);   // blade
            for (int i = 0; i < 12; ++i) { double a = i * MeshBuilder::kPi / 6; Cy({W * 0.5 + 0.13 * std::cos(a), top + 0.02 + 0.13 * std::sin(a), D * 0.5 - 0.003}, {W * 0.5 + 0.135 * std::cos(a), top + 0.02 + 0.135 * std::sin(a), D * 0.5 + 0.003}, 0.006, dark, 4); }
            B(0.1, top, D * 0.5 - 0.008, W * 0.42, top + 0.003, D * 0.5 + 0.008, steel);   // throat plate
            B(0.08, top, D * 0.78, W - 0.08, top + 0.06, D * 0.84, rgb(220, 180, 40));   // fence
            Cy({W * 0.55, top - 0.22, D + 0.0}, {W * 0.55, top - 0.22, D + 0.12}, 0.07, rgb(60, 120, 170), 18);   // motor
            Cy({W * 0.3, top - 0.12, -0.03}, {W * 0.3, top - 0.12, 0.04}, 0.04, black, 14);   // height wheel
            B(W * 0.62, top - 0.12, -0.01, W * 0.7, top - 0.06, 0.04, red);   // switch
        } else {        // B: a log saw on a timber frame: rails, carriage, bandsaw head, log on bunks
            const C rail = rgb(170, 120, 40);
            legs(0, 0, W, D, 0.35, 0.08, dark_wood);
            for (double z : {0.08, D - 0.16}) B(0, 0.35, z, W, 0.43, z + 0.08, dark_wood);
            for (double z : {0.1, D - 0.14}) B(0, 0.43, z, W, 0.45, z + 0.04, steel_d);
            for (double x : {0.25, W - 0.35}) B(x, 0.45, 0.06, x + 0.1, 0.5, D - 0.06, dark_wood);   // bunks
            k.tube({0.05, 0.62, D * 0.5}, {W - 0.05, 0.6, D * 0.5}, 0.13, 0.12, bark, 16);   // log
            k.tube({W - 0.05, 0.6, D * 0.5}, {W - 0.04, 0.6, D * 0.5}, 0.11, 0.11, wood_end, 16);
            const double cx = W * 0.6;
            for (double z : {0.04, D - 0.1}) B(cx, 0.45, z, cx + 0.08, H, z + 0.06, rail);   // carriage posts
            B(cx - 0.02, H - 0.1, 0.02, cx + 0.1, H, D - 0.02, rail);
            for (double z : {0.08, D - 0.08}) Cy({cx + 0.04, H - 0.18, z - 0.03}, {cx + 0.04, H - 0.18, z + 0.03}, 0.09, steel, 20);   // band wheels
            B(cx + 0.035, 0.5, 0.06, cx + 0.045, 0.52, D - 0.06, steel);   // blade
            Cy({cx + 0.12, H - 0.06, D * 0.5}, {cx + 0.3, H - 0.06, D * 0.5}, 0.06, paint_red, 14);   // engine
            B(cx + 0.14, H - 0.02, D * 0.5 - 0.05, cx + 0.26, H + 0.0, D * 0.5 + 0.05, black);
        }
    } else if (id == "apoc_bench_workbench") {
        const double top = H * 0.6;
        if (v == 0) {   // A: wooden bench, pegboard back with tools, front vise, shelf
            legs(0.04, 0.04, W - 0.04, D - 0.04, top, 0.07, dark_wood);
            B(0.04, 0.15, 0.04, W - 0.04, 0.18, D - 0.04, dark_wood);
            B(0, top, 0, W, top + 0.05, D, plank);
            for (int i = 0; i < 5; ++i) B(0, top + 0.05, D * i / 5.0 + 0.004, W, top + 0.051, D * (i + 1) / 5.0 - 0.004, shade(plank, 0.96 + 0.03 * (i % 2)));
            B(0.02, top + 0.05, D - 0.04, W - 0.02, H, D - 0.02, rgb(190, 150, 100));   // pegboard
            for (int i = 0; i < 12; ++i) for (int j = 0; j < 4; ++j) B(0.08 + i * (W - 0.16) / 11 - 0.004, top + 0.1 + j * 0.06, D - 0.045, 0.08 + i * (W - 0.16) / 11 + 0.004, top + 0.108 + j * 0.06, D - 0.04, soot);
            B(0.2, top + 0.12, D - 0.06, 0.22, top + 0.3, D - 0.045, rgb(60, 60, 64)); B(0.17, top + 0.28, D - 0.06, 0.25, top + 0.32, D - 0.045, red);   // hammer
            B(0.35, top + 0.1, D - 0.06, 0.37, top + 0.3, D - 0.045, steel); B(0.33, top + 0.1, D - 0.06, 0.39, top + 0.16, D - 0.045, yellow);   // screwdriver
            k.tube({0.55, top + 0.22, D - 0.055}, {0.55, top + 0.22, D - 0.045}, 0.06, 0.06, steel_d, 16);   // saw-blade / coil of rope
            B(W - 0.32, top - 0.06, -0.05, W - 0.12, top + 0.08, 0.06, rgb(50, 90, 150));   // vise
            Cy({W - 0.22, top - 0.02, -0.12}, {W - 0.22, top - 0.02, -0.05}, 0.01, steel, 8);
            Cy({W - 0.3, top - 0.02, -0.12}, {W - 0.14, top - 0.02, -0.12}, 0.008, steel, 8);
        } else {        // B: steel bench, drawer stack, tool wall rails, a lamp
            legs(0.02, 0.02, W - 0.02, D - 0.02, top, 0.05, steel_d);
            B(W - 0.5, 0.04, 0.03, W - 0.03, top - 0.01, D - 0.03, paint_red);   // drawer cabinet
            for (int i = 0; i < 5; ++i) { double y = 0.07 + i * (top - 0.12) / 5; B(W - 0.48, y, -0.003, W - 0.05, y + (top - 0.12) / 5 - 0.012, 0.03, shade(paint_red, 1.1)); B(W - 0.32, y + 0.03, -0.012, W - 0.2, y + 0.045, 0.0, steel); }
            B(0, top, 0, W, top + 0.04, D, rgb(110, 114, 120));
            B(0, top + 0.04, 0, W, top + 0.045, D, rgb(150, 120, 80));   // wood top layer
            B(0.02, top + 0.04, D - 0.03, W - 0.02, H, D - 0.01, rgb(80, 84, 90));   // back wall
            for (double y : {top + 0.15, top + 0.28}) B(0.05, y, D - 0.06, W - 0.05, y + 0.015, D - 0.03, steel);
            for (int i = 0; i < 6; ++i) B(0.1 + 0.08 * i, top + 0.12 - 0.01 * i, D - 0.07, 0.115 + 0.08 * i, top + 0.15, D - 0.06, steel);   // spanners
            k.rod({W - 0.12, top + 0.05, D - 0.08}, {W - 0.12, H - 0.05, D - 0.15}, 0.008, black, 8);
            k.tube({W - 0.12, H - 0.05, D - 0.15}, {W - 0.12, H - 0.12, D - 0.25}, 0.02, 0.06, yellow, 14);
        }
    } else if (id == "apoc_bench_forge") {
        if (v == 0) {   // A: brick forge with fire bed, sheet hood and chimney, anvil on a stump
            const double bw = W * 0.62;
            B(0, 0, 0, bw, H * 0.45, D, brick);
            for (int r = 0; r < 6; ++r) B(-0.003, 0.07 * r + 0.06, -0.003, bw + 0.003, 0.07 * r + 0.066, D + 0.003, mortar);
            B(0.05, H * 0.45, 0.05, bw - 0.05, H * 0.47, D - 0.05, soot);
            for (int i = 0; i < 6; ++i) k.blob({0.12 + 0.07 * i, H * 0.48, D * 0.4 + 0.05 * (i % 3)}, {0.04, 0.02, 0.04}, i % 2 ? fire : rgb(200, 60, 20), 0.3, 60 + i, 6);
            k.tube({bw * 0.5, H * 0.62, D * 0.5}, {bw * 0.5, H * 0.8, D * 0.5}, bw * 0.45, 0.07, rgb(70, 70, 72), 4);   // hood
            Cy({bw * 0.5, H * 0.8, D * 0.5}, {bw * 0.5, H, D * 0.5}, 0.07, rgb(70, 70, 72), 12);
            for (double x : {0.04, bw - 0.04}) B(x - 0.015, H * 0.45, 0.06, x + 0.015, H * 0.66, 0.09, steel_d);
            Cy({bw + 0.18, 0, D * 0.5}, {bw + 0.18, 0.36, D * 0.5}, 0.13, bark, 14);   // stump
            k.obox({bw + 0.18, 0.4, D * 0.5}, {1, 0, 0}, {0, 1, 0}, {0.1, 0.04, 0.05}, dark);   // anvil
            k.tube({bw + 0.28, 0.42, D * 0.5}, {bw + 0.37, 0.43, D * 0.5}, 0.03, 0.004, dark, 8);
            k.obox({bw + 0.18, 0.37, D * 0.5}, {1, 0, 0}, {0, 1, 0}, {0.05, 0.02, 0.035}, dark);
        } else {        // B: a gas forge (insulated drum on legs), burner, propane bottle, anvil
            round_legs(0.1, D * 0.5 - 0.16, W * 0.66, D * 0.5 + 0.16, H * 0.45, 0.02, steel_d);
            Cy({0.03, H * 0.6, D * 0.5}, {W * 0.72, H * 0.6, D * 0.5}, 0.2, rgb(70, 74, 80), 20);
            Cy({0.025, H * 0.6, D * 0.5}, {0.03, H * 0.6, D * 0.5}, 0.11, fire, 16);   // glowing mouth
            Cy({W * 0.35, H * 0.8, D * 0.5}, {W * 0.35, H * 0.95, D * 0.5}, 0.03, steel, 10);   // burner
            k.tube({W * 0.35, H * 0.95, D * 0.5}, {W * 0.8, H * 0.9, D * 0.5}, 0.008, 0.008, black, 6);
            Cy({W * 0.88, 0, D * 0.5}, {W * 0.88, 0.38, D * 0.5}, 0.09, rgb(220, 220, 214), 16);   // bottle
            k.tube({W * 0.88, 0.38, D * 0.5}, {W * 0.88, 0.43, D * 0.5}, 0.09, 0.03, rgb(220, 220, 214), 16);
            Cy({W * 0.88, 0.43, D * 0.5}, {W * 0.88, 0.47, D * 0.5}, 0.02, steel, 8);
            Cy({W * 0.35, 0, D * 0.87}, {W * 0.35, 0.3, D * 0.87}, 0.04, steel_d, 10);   // anvil stand
            k.obox({W * 0.35, 0.33, D * 0.87}, {1, 0, 0}, {0, 1, 0}, {0.08, 0.035, 0.04}, dark);
            k.tube({W * 0.35 + 0.08, 0.34, D * 0.87}, {W * 0.35 + 0.15, 0.35, D * 0.87}, 0.025, 0.004, dark, 8);
        }
    } else if (id == "apoc_bench_machine_shop") {
        const double top = H * 0.55;
        if (v == 0) {   // A: a metal lathe on a cabinet stand
            B(0.02, 0, 0.05, W * 0.3, top, D - 0.05, paint_grn); B(W * 0.7, 0, 0.05, W - 0.02, top, D - 0.05, paint_grn);
            B(0, top, 0.02, W, top + 0.04, D - 0.02, steel_d);   // chip tray
            B(0.1, top + 0.04, D * 0.35, W - 0.1, top + 0.12, D * 0.65, rgb(90, 94, 98));   // bed
            B(0.04, top + 0.04, 0.1, 0.42, top + 0.4, D - 0.1, paint_grn);   // headstock
            Cy({0.42, top + 0.26, D * 0.5}, {0.5, top + 0.26, D * 0.5}, 0.1, steel, 20);   // chuck
            for (int i = 0; i < 3; ++i) { double a = i * 2.094; k.obox({0.5, top + 0.26 + 0.08 * std::sin(a), D * 0.5 + 0.08 * std::cos(a)}, {1, 0, 0}, {0, 1, 0}, {0.02, 0.015, 0.015}, dark); }
            Cy({0.5, top + 0.26, D * 0.5}, {W * 0.6, top + 0.26, D * 0.5}, 0.025, rust, 12);   // work piece
            B(W * 0.55, top + 0.12, D * 0.2, W * 0.68, top + 0.2, D * 0.8, paint_grn);   // carriage
            B(W * 0.58, top + 0.2, D * 0.3, W * 0.64, top + 0.26, D * 0.45, dark);   // tool post
            B(W - 0.3, top + 0.12, D * 0.35, W - 0.12, top + 0.32, D * 0.65, paint_grn);   // tailstock
            Cy({W - 0.3, top + 0.26, D * 0.5}, {W - 0.42, top + 0.26, D * 0.5}, 0.025, steel, 12);
            Cy({W * 0.62, top + 0.15, -0.04}, {W * 0.62, top + 0.15, D * 0.2}, 0.008, steel, 8);
            Cy({W * 0.62, top + 0.15, -0.05}, {W * 0.62, top + 0.15, -0.04}, 0.05, black, 16);   // handwheel
        } else {        // B: a steel bench with a pillar drill and a bench grinder
            legs(0.03, 0.03, W - 0.03, D - 0.03, top, 0.05, steel_d);
            B(0, top, 0, W, top + 0.05, D, rgb(70, 74, 80));
            const double dx = W * 0.3;
            B(dx - 0.15, top + 0.05, D * 0.2, dx + 0.15, top + 0.08, D * 0.8, rgb(50, 90, 150));   // drill base
            Cy({dx, top + 0.08, D * 0.7}, {dx, H - 0.05, D * 0.7}, 0.035, steel, 12);   // column
            B(dx - 0.1, top + 0.25, D * 0.35, dx + 0.1, top + 0.28, D * 0.75, rgb(50, 90, 150));   // table
            B(dx - 0.12, H - 0.25, D * 0.3, dx + 0.12, H - 0.08, D * 0.8, rgb(50, 90, 150));   // head
            Cy({dx, H - 0.08, D * 0.8 - 0.05}, {dx, H, D * 0.8 - 0.05}, 0.07, rgb(50, 90, 150), 14);   // motor
            Cy({dx, H - 0.25, D * 0.45}, {dx, H - 0.38, D * 0.45}, 0.012, steel, 8);   // chuck + bit
            for (int i = 0; i < 3; ++i) { double a = i * 2.094; k.rod({dx + 0.12, H - 0.16, D * 0.5}, {dx + 0.12 + 0.12 * std::cos(a), H - 0.16 + 0.12 * std::sin(a), D * 0.5}, 0.006, steel, 6); }
            const double gx = W * 0.75;
            Cy({gx - 0.1, top + 0.17, D * 0.5}, {gx + 0.1, top + 0.17, D * 0.5}, 0.07, rgb(50, 90, 150), 16);
            for (int sgn = -1; sgn <= 1; sgn += 2) { Cy({gx + sgn * 0.1, top + 0.17, D * 0.5}, {gx + sgn * 0.14, top + 0.17, D * 0.5}, 0.08, rgb(200, 200, 196), 20); Cy({gx + sgn * 0.1, top + 0.17, D * 0.5}, {gx + sgn * 0.16, top + 0.17, D * 0.5}, 0.085, rgb(60, 60, 64), 20); }
            B(gx - 0.06, top + 0.05, D * 0.35, gx + 0.06, top + 0.1, D * 0.65, rgb(50, 90, 150));
        }
    } else if (id == "apoc_bench_electronics") {
        const double top = H * 0.7;
        if (v == 0) {   // A: a desk with an oscilloscope, soldering station, magnifier lamp, parts drawers
            legs(0.02, 0.02, W - 0.02, D - 0.02, top, 0.04, steel_d);
            B(0, top, 0, W, top + 0.03, D, rgb(220, 222, 218));
            B(0.05, top + 0.03, 0.05, W * 0.5, top + 0.031, D * 0.7, rgb(60, 130, 160));   // ESD mat
            B(W * 0.58, top + 0.03, D * 0.4, W * 0.95, top + 0.22, D * 0.95, rgb(200, 200, 196));   // scope
            B(W * 0.6, top + 0.06, D * 0.39, W * 0.78, top + 0.19, D * 0.4, rgb(40, 180, 120));
            for (int i = 0; i < 4; ++i) Cy({W * 0.82 + 0.03 * (i % 2), top + 0.08 + 0.05 * (i / 2), D * 0.39}, {W * 0.82 + 0.03 * (i % 2), top + 0.08 + 0.05 * (i / 2), D * 0.38}, 0.01, black, 8);
            B(0.06, top + 0.03, D * 0.75, 0.25, top + 0.1, D * 0.95, rgb(40, 40, 44));   // soldering station
            B(0.08, top + 0.06, D * 0.749, 0.14, top + 0.09, D * 0.75, red);
            k.rod({0.3, top + 0.04, D * 0.8}, {0.36, top + 0.1, D * 0.8}, 0.006, black, 6);
            k.rod({0.36, top + 0.1, D * 0.8}, {0.38, top + 0.02, D * 0.72}, 0.003, steel, 6);
            k.rod({W * 0.5, top + 0.03, D * 0.9}, {W * 0.45, H - 0.1, D * 0.6}, 0.008, white, 6);   // lamp arm
            k.tube({W * 0.45, H - 0.1, D * 0.6}, {W * 0.4, H - 0.14, D * 0.45}, 0.07, 0.07, white, 18);
            k.tube({W * 0.4, H - 0.141, D * 0.45}, {W * 0.399, H - 0.142, D * 0.449}, 0.06, 0.06, glass, 18);
            B(W * 0.05, 0.05, D * 0.5, W * 0.4, top - 0.05, D - 0.03, rgb(60, 64, 70));   // drawers
            for (int i = 0; i < 5; ++i) for (int j = 0; j < 3; ++j) B(W * 0.06 + j * W * 0.115, 0.07 + i * 0.1, D * 0.5 - 0.005, W * 0.165 + j * W * 0.115, 0.15 + i * 0.1, D * 0.5, i % 2 ? rgb(220, 70, 50) : rgb(60, 130, 200));
        } else {        // B: a 19-inch rack cabinet with blinking panels and a pull-out shelf
            B(0, 0, 0, W, H, D, rgb(30, 32, 36));
            B(0.03, 0.03, -0.003, W - 0.03, H - 0.03, 0, rgb(46, 48, 54));
            for (int i = 0; i < 7; ++i) {
                double y = 0.06 + i * (H - 0.12) / 7, y1 = y + (H - 0.12) / 7 - 0.02;
                B(0.06, y, -0.012, W - 0.06, y1, -0.003, i == 3 ? rgb(200, 200, 196) : rgb(70, 74, 80));
                for (int j = 0; j < 6; ++j) B(0.1 + j * 0.05, y + 0.02, -0.016, 0.115 + j * 0.05, y + 0.035, -0.012, (i + j) % 3 ? rgb(40, 220, 90) : rgb(240, 160, 30));
                B(W - 0.2, y + 0.015, -0.016, W - 0.1, y1 - 0.015, -0.012, rgb(20, 20, 22));
            }
            for (double x : {0.02, W - 0.04}) for (int i = 0; i < 16; ++i) Cy({x + 0.01, 0.08 + i * (H - 0.16) / 15, -0.013}, {x + 0.01, 0.08 + i * (H - 0.16) / 15, -0.01}, 0.005, steel, 6);
            B(0.06, H * 0.52, -0.25, W - 0.06, H * 0.53, 0, steel_d);   // shelf
            B(0.15, H * 0.53, -0.22, 0.45, H * 0.55, -0.05, rgb(60, 60, 64));   // keyboard
        }
    } else if (id == "apoc_bench_refinery") {
        if (v == 0) {   // A: still: tank on a firebox, bubble column, condenser coil, collection drum
            B(0.05, 0, 0.1, W * 0.55, 0.3, D - 0.1, brick);
            B(0.15, 0.06, 0.099, W * 0.45, 0.22, 0.1, soot); k.blob({W * 0.3, 0.12, 0.11}, {0.08, 0.04, 0.01}, fire, 0.3, 70, 8);
            Cy({W * 0.3, 0.3, D * 0.5}, {W * 0.3, 0.7, D * 0.5}, 0.26, copper, 22);   // pot
            k.tube({W * 0.3, 0.7, D * 0.5}, {W * 0.3, 0.85, D * 0.5}, 0.26, 0.08, copper, 22);
            Cy({W * 0.3, 0.85, D * 0.5}, {W * 0.3, H - 0.05, D * 0.5}, 0.07, copper, 14);   // column
            for (double y = 0.95; y < H - 0.1; y += 0.15) Cy({W * 0.3, y, D * 0.5}, {W * 0.3, y + 0.03, D * 0.5}, 0.085, rgb(160, 90, 50), 14);
            k.rod({W * 0.3, H - 0.08, D * 0.5}, {W * 0.75, H - 0.25, D * 0.5}, 0.02, copper, 10);   // lyne arm
            Cy({W * 0.78, 0.2, D * 0.5}, {W * 0.78, H - 0.25, D * 0.5}, 0.14, rgb(90, 140, 170), 18);   // condenser
            for (int i = 0; i < 6; ++i) Cy({W * 0.78, 0.35 + i * (H - 0.7) / 6, D * 0.5}, {W * 0.78, 0.38 + i * (H - 0.7) / 6, D * 0.5}, 0.145, steel_d, 18);
            Cy({W * 0.85, 0, D * 0.2}, {W * 0.85, 0.2, D * 0.2}, 0.1, black, 16);   // drum
            k.rod({W * 0.78, 0.25, D * 0.4}, {W * 0.85, 0.2, D * 0.2}, 0.01, copper, 6);
        } else {        // B: an oil-drum refinery on a steel skid, pipes, valves and a gauge
            B(0, 0, 0, W, 0.08, D, steel_d);
            for (int i = 0; i < 2; ++i) {
                double x = W * (0.28 + 0.44 * i);
                Cy({x, 0.08, D * 0.5}, {x, 0.95, D * 0.5}, 0.28, i ? rgb(40, 90, 150) : rgb(60, 110, 60), 22);
                for (double y : {0.3, 0.65}) Cy({x, y, D * 0.5}, {x, y + 0.02, D * 0.5}, 0.29, shade(i ? rgb(40, 90, 150) : rgb(60, 110, 60), 0.7), 22);
                Cy({x, 0.95, D * 0.5}, {x, 1.05, D * 0.5}, 0.05, steel, 10);
            }
            k.rod({W * 0.28, 1.05, D * 0.5}, {W * 0.28, H - 0.1, D * 0.5}, 0.025, steel, 10);
            k.rod({W * 0.28, H - 0.1, D * 0.5}, {W * 0.72, H - 0.1, D * 0.5}, 0.025, steel, 10);
            k.rod({W * 0.72, H - 0.1, D * 0.5}, {W * 0.72, 1.05, D * 0.5}, 0.025, steel, 10);
            Cy({W * 0.5, H - 0.1, D * 0.5 - 0.03}, {W * 0.5, H - 0.1, D * 0.5 + 0.03}, 0.045, white, 16);   // gauge
            Cy({W * 0.5, H - 0.1, D * 0.5 + 0.03}, {W * 0.5, H - 0.1, D * 0.5 + 0.032}, 0.04, rgb(230, 230, 220), 16);
            for (int i = 0; i < 2; ++i) { double x = W * (0.28 + 0.44 * i); k.rod({x, 0.2, D * 0.5 - 0.28}, {x, 0.2, -0.02}, 0.015, steel, 8); Cy({x, 0.2, -0.04}, {x, 0.2, -0.02}, 0.04, red, 14); }
        }
    } else if (id == "apoc_bench_gunsmith") {
        const double top = H * 0.62;
        if (v == 0) {   // A: wood bench, padded gun vise holding a rifle, cleaning rods, wall rack with rifles
            legs(0.03, 0.03, W - 0.03, D - 0.03, top, 0.06, dark_wood);
            B(0, top, 0, W, top + 0.05, D, plank);
            B(0.02, top + 0.05, D - 0.03, W - 0.02, H, D - 0.01, rgb(60, 80, 60));   // wall
            B(W * 0.3, top + 0.05, D * 0.3, W * 0.7, top + 0.1, D * 0.5, red);   // vise base
            for (double x : {W * 0.33, W * 0.62}) B(x, top + 0.1, D * 0.33, x + 0.05, top + 0.18, D * 0.47, rgb(30, 30, 30));
            k.tube({W * 0.2, top + 0.2, D * 0.4}, {W * 0.85, top + 0.2, D * 0.4}, 0.012, 0.01, steel, 10);   // rifle on vise
            k.obox({W * 0.14, top + 0.18, D * 0.4}, {1, -0.15, 0}, {0, 1, 0}, {0.1, 0.03, 0.015}, wood);
            for (int i = 0; i < 3; ++i) { double y = top + 0.15 + i * 0.07; k.tube({0.1, y, D - 0.05}, {W - 0.1, y, D - 0.05}, 0.01, 0.008, i == 1 ? black : steel_d, 8); k.obox({0.12, y - 0.01, D - 0.05}, {1, 0, 0}, {0, 1, 0}, {0.08, 0.025, 0.012}, wood); }
            for (int i = 0; i < 3; ++i) B(W * 0.75 + 0.05 * i, top + 0.05, D * 0.1, W * 0.75 + 0.05 * i + 0.04, top + 0.1, D * 0.2, olive);   // ammo cans
        } else {        // B: a reloading bench: steel top, a press, powder scale, bins of brass, ammo cans
            legs(0.03, 0.03, W - 0.03, D - 0.03, top, 0.05, steel_d);
            B(0, top, 0, W, top + 0.05, D, rgb(70, 74, 80));
            const double px = W * 0.25;
            B(px - 0.07, top + 0.05, D * 0.3, px + 0.07, top + 0.08, D * 0.6, red);            // press base
            for (double x : {px - 0.05, px + 0.04}) Cy({x + 0.005, top + 0.08, D * 0.45}, {x + 0.005, top + 0.4, D * 0.45}, 0.012, steel, 10);
            B(px - 0.07, top + 0.38, D * 0.35, px + 0.07, top + 0.45, D * 0.55, red);            // press head
            Cy({px, top + 0.2, D * 0.45}, {px, top + 0.3, D * 0.45}, 0.025, steel, 12);            // ram
            k.rod({px + 0.07, top + 0.42, D * 0.45}, {px + 0.3, top + 0.5, D * 0.2}, 0.008, steel, 8);   // handle
            k.blob({px + 0.3, top + 0.5, D * 0.2}, {0.02, 0.02, 0.02}, black, 0, 3, 8);
            B(W * 0.48, top + 0.05, D * 0.5, W * 0.62, top + 0.09, D * 0.75, rgb(40, 40, 44));    // scale
            Cy({W * 0.55, top + 0.09, D * 0.62}, {W * 0.55, top + 0.1, D * 0.62}, 0.04, steel, 16);
            Cy({W * 0.55, top + 0.05, D * 0.85}, {W * 0.55, top + 0.25, D * 0.85}, 0.04, rgb(200, 230, 230), 14);  // powder hopper
            for (int i = 0; i < 2; ++i) {                                                             // bins of brass
                double x = W * 0.7 + i * 0.14;
                B(x, top + 0.05, D * 0.15, x + 0.12, top + 0.12, D * 0.45, rgb(60, 110, 170));
                for (int j = 0; j < 6; ++j) Cy({x + 0.02 + 0.016 * j, top + 0.12, D * 0.2 + 0.03 * (j % 3)}, {x + 0.02 + 0.016 * j, top + 0.14, D * 0.2 + 0.03 * (j % 3)}, 0.006, gold, 8);
            }
            for (int i = 0; i < 3; ++i) B(0.08 + 0.2 * i, 0.04, D * 0.2, 0.25 + 0.2 * i, 0.22, D * 0.8, olive);   // ammo cans below
            for (int i = 0; i < 3; ++i) B(0.12 + 0.2 * i, 0.22, D * 0.45, 0.21 + 0.2 * i, 0.235, D * 0.55, black);
        }
    } else if (id == "apoc_bench_stove") {
        if (v == 0) {   // A: a two-burner camp stove on folding legs, kettle and pan
            for (int sx = 0; sx < 2; ++sx) for (int sz = 0; sz < 2; ++sz) k.rod({0.08 + sx * (W - 0.16), 0, 0.08 + sz * (D - 0.16)}, {0.15 + sx * (W - 0.3), H * 0.6, 0.15 + sz * (D - 0.3)}, 0.01, steel_d, 6);
            B(0.06, H * 0.6, 0.1, W - 0.06, H * 0.72, D - 0.1, paint_grn);
            B(0.06, H * 0.72, D - 0.12, W - 0.06, H * 0.95, D - 0.1, paint_grn);   // wind screen
            for (int i = 0; i < 2; ++i) { double x = W * (0.3 + 0.4 * i); Cy({x, H * 0.72, D * 0.45}, {x, H * 0.74, D * 0.45}, 0.06, dark, 16); }
            Cy({W * 0.3, H * 0.74, D * 0.45}, {W * 0.3, H * 0.86, D * 0.45}, 0.07, steel, 18);   // kettle
            k.tube({W * 0.3, H * 0.86, D * 0.45}, {W * 0.3, H * 0.9, D * 0.45}, 0.07, 0.03, steel, 18);
            k.tube({W * 0.3 + 0.05, H * 0.8, D * 0.45}, {W * 0.3 + 0.12, H * 0.88, D * 0.45}, 0.012, 0.006, steel, 8);
            Cy({W * 0.7, H * 0.74, D * 0.45}, {W * 0.7, H * 0.77, D * 0.45}, 0.09, black, 18);   // pan
            k.rod({W * 0.7 + 0.09, H * 0.76, D * 0.45}, {W - 0.01, H * 0.77, D * 0.2}, 0.008, black, 6);
            Cy({W * 0.1, 0, D * 0.15}, {W * 0.1, H * 0.3, D * 0.15}, 0.045, red, 14);   // fuel bottle
        } else {        // B: a cast-iron wood stove with door, legs, flue pipe
            for (double x : {0.08, W - 0.12}) for (double z : {0.08, D - 0.12}) B(x, 0, z, x + 0.04, 0.12, z + 0.04, dark);
            B(0.05, 0.12, 0.05, W - 0.05, H * 0.62, D - 0.05, rgb(44, 44, 46));
            B(0.03, H * 0.62, 0.03, W - 0.03, H * 0.66, D - 0.03, rgb(56, 56, 58));
            B(0.12, 0.18, 0.045, W - 0.12, H * 0.55, 0.05, rgb(60, 60, 62));   // door
            B(0.16, 0.22, 0.044, W - 0.16, H * 0.5, 0.045, rgb(255, 140, 40));   // glass glow
            k.rod({W - 0.15, 0.36, 0.04}, {W - 0.15, 0.36, 0.0}, 0.008, steel, 6);
            Cy({W * 0.5, H * 0.66, D * 0.6}, {W * 0.5, H, D * 0.6}, 0.06, rgb(56, 56, 58), 14);
            for (int i = 0; i < 4; ++i) B(0.051 + 0.0, 0.2 + 0.05 * i, D * 0.2, 0.052, 0.23 + 0.05 * i, D * 0.8, rgb(60, 60, 62));
        }
    } else if (id == "apoc_bench_fab_lab") {
        if (v == 0) {   // A: an enclosed CNC / printer cell: frame, glass doors, gantry, control pendant
            const C frame = rgb(220, 222, 226);
            for (double x : {0.0, W - 0.05}) for (double z : {0.0, D - 0.05}) B(x, 0, z, x + 0.05, H, z + 0.05, frame);
            B(0, 0, 0, W, 0.3, D, rgb(60, 64, 70));
            B(0, H - 0.08, 0, W, H, D, frame);
            B(0.05, 0.3, 0.004, W - 0.05, H - 0.08, 0.01, glass);
            B(0.05, 0.3, D - 0.01, W - 0.05, H - 0.08, D - 0.004, glass);
            B(0.06, 0.3, 0.05, W - 0.06, 0.34, D - 0.05, dark);   // bed
            B(0.1, H - 0.2, D * 0.3, W - 0.1, H - 0.14, D * 0.4, steel_d);   // gantry
            B(W * 0.45, H - 0.36, D * 0.25, W * 0.55, H - 0.14, D * 0.45, rgb(240, 140, 30));   // head
            Cy({W * 0.5, H - 0.36, D * 0.35}, {W * 0.5, H - 0.42, D * 0.35}, 0.01, steel, 8);
            B(W * 0.35, 0.34, D * 0.3, W * 0.6, 0.42, D * 0.6, rgb(70, 130, 200));   // part on the bed
            B(W + 0.0, H * 0.5, D * 0.3, W + 0.04, H * 0.75, D * 0.7, dark);   // pendant
            B(W + 0.04, H * 0.55, D * 0.35, W + 0.041, H * 0.7, D * 0.65, cyan);
            Cy({W * 0.9, H, D * 0.5}, {W * 0.9, H + 0.05, D * 0.5}, 0.025, rgb(40, 200, 80), 10);   // status light
        } else {        // B: an industrial robot arm on a plinth beside a parts table
            B(0, 0, 0, W, 0.08, D, rgb(70, 74, 80));
            const C yel = rgb(236, 170, 20);
            Cy({W * 0.3, 0.08, D * 0.5}, {W * 0.3, 0.3, D * 0.5}, 0.2, rgb(50, 50, 54), 20);
            Cy({W * 0.3, 0.3, D * 0.5}, {W * 0.3, 0.42, D * 0.5}, 0.16, yel, 20);
            V3 sh{W * 0.3, 0.5, D * 0.5}, el{W * 0.45, H - 0.15, D * 0.5}, wr{W * 0.75, H - 0.3, D * 0.5};
            Cy(sh + V3{0, 0, -0.12}, sh + V3{0, 0, 0.12}, 0.1, yel, 18);
            k.tube(sh, el, 0.08, 0.06, yel, 14);
            Cy(el + V3{0, 0, -0.09}, el + V3{0, 0, 0.09}, 0.07, yel, 16);
            k.tube(el, wr, 0.055, 0.04, yel, 14);
            Cy(wr, wr + V3{0, -0.12, 0}, 0.04, dark, 12);
            for (int sgn = -1; sgn <= 1; sgn += 2) B(wr.x - 0.01, wr.y - 0.2, wr.z + sgn * 0.03 - 0.01, wr.x + 0.01, wr.y - 0.12, wr.z + sgn * 0.03 + 0.01, steel);
            B(W * 0.62, 0.08, 0.1, W - 0.04, 0.5, D - 0.1, steel_d);   // parts table
            for (int i = 0; i < 3; ++i) B(W * 0.65 + 0.1 * i, 0.5, D * 0.4, W * 0.72 + 0.1 * i, 0.56, D * 0.6, i % 2 ? copper : alu);
            B(0.02, 0.08, D - 0.08, 0.06, 0.9, D - 0.04, black);   // light curtain post
            B(0.02, 0.08, 0.04, 0.06, 0.9, 0.08, black);
        }
    } else if (id == "apoc_gen_wood" || id == "apoc_gen_coal" || id == "apoc_gen_diesel") {
        const bool wood_gen = id == "apoc_gen_wood", is_coal = id == "apoc_gen_coal";
        if (wood_gen && v == 0) {   // A: a wood-gas generator: gasifier drum, filter, cyclone, engine and alternator on a skid
            B(0, 0, 0, W, 0.06, D, steel_d);
            Cy({W * 0.22, 0.06, D * 0.5}, {W * 0.22, H * 0.85, D * 0.5}, 0.17, rgb(80, 80, 82), 20);
            k.tube({W * 0.22, H * 0.85, D * 0.5}, {W * 0.22, H * 0.92, D * 0.5}, 0.17, 0.1, rgb(80, 80, 82), 20);
            Cy({W * 0.22, H * 0.92, D * 0.5}, {W * 0.22, H, D * 0.5}, 0.06, rgb(60, 60, 60), 12);   // lid
            B(W * 0.18, 0.15, D * 0.5 - 0.175, W * 0.26, 0.28, D * 0.5 - 0.17, rgb(255, 130, 40));   // ash door glow
            Cy({W * 0.5, 0.3, D * 0.25}, {W * 0.5, H * 0.75, D * 0.25}, 0.07, rust, 14);   // cyclone
            k.tube({W * 0.5, 0.3, D * 0.25}, {W * 0.5, 0.15, D * 0.25}, 0.07, 0.02, rust, 14);
            k.rod({W * 0.22, H * 0.7, D * 0.5}, {W * 0.5, H * 0.7, D * 0.25}, 0.025, steel, 10);
            B(W * 0.55, 0.06, D * 0.45, W * 0.82, 0.38, D * 0.9, paint_red);   // engine
            B(W * 0.58, 0.38, D * 0.5, W * 0.8, 0.44, D * 0.85, rgb(60, 60, 64));
            Cy({W * 0.82, 0.22, D * 0.67}, {W - 0.02, 0.22, D * 0.67}, 0.12, rgb(50, 90, 150), 18);   // alternator
            k.rod({W * 0.5, H * 0.72, D * 0.25}, {W * 0.68, 0.44, D * 0.6}, 0.02, steel, 8);
        } else if (wood_gen) {      // B: a barrel-stove steam generator: drum firebox, boiler, flywheel, chimney
            for (double x : {0.08, W - 0.12}) B(x, 0, 0.08, x + 0.04, 0.18, D - 0.08, dark);
            Cy({0.05, 0.38, D * 0.5}, {W * 0.6, 0.38, D * 0.5}, 0.22, rgb(50, 50, 54), 20);   // drum firebox
            Cy({0.04, 0.38, D * 0.5}, {0.05, 0.38, D * 0.5}, 0.1, rgb(255, 130, 40), 16);
            Cy({W * 0.35, 0.6, D * 0.5}, {W * 0.35, H, D * 0.5}, 0.05, rgb(50, 50, 54), 12);   // chimney
            Cy({W * 0.6, 0.38, D * 0.5}, {W - 0.05, 0.38, D * 0.5}, 0.16, copper, 18);   // boiler
            Cy({W * 0.85, 0.2, 0.02}, {W * 0.85, 0.2, 0.06}, 0.18, dark, 22);   // flywheel
            for (int i = 0; i < 6; ++i) { double a = i * MeshBuilder::kPi / 3; k.rod({W * 0.85, 0.2, 0.04}, {W * 0.85 + 0.16 * std::cos(a), 0.2 + 0.16 * std::sin(a), 0.04}, 0.01, dark, 6); }
            Cy({W * 0.85, 0.2, D * 0.85}, {W * 0.85, 0.2, D - 0.02}, 0.1, rgb(50, 90, 150), 16);   // dynamo
        } else if (is_coal && v == 0) {   // A: an upright coal boiler with hopper, stack and a belt-driven dynamo
            B(0, 0, 0, W, 0.08, D, rgb(60, 60, 60));
            Cy({W * 0.3, 0.08, D * 0.5}, {W * 0.3, H * 0.8, D * 0.5}, 0.25, rgb(40, 40, 44), 22);
            for (double y : {0.25, 0.5, 0.75}) Cy({W * 0.3, y, D * 0.5}, {W * 0.3, y + 0.025, D * 0.5}, 0.26, rgb(150, 120, 60), 22);   // brass bands
            B(W * 0.22, 0.12, D * 0.5 - 0.27, W * 0.38, 0.3, D * 0.5 - 0.24, rgb(255, 120, 30));
            Cy({W * 0.3, H * 0.8, D * 0.5}, {W * 0.3, H, D * 0.5}, 0.07, rgb(30, 30, 30), 14);
            k.tube({W * 0.62, H * 0.6, D * 0.3}, {W * 0.62, H * 0.95, D * 0.3}, 0.06, 0.14, rgb(70, 70, 74), 4);   // hopper
            k.rod({W * 0.62, H * 0.6, D * 0.3}, {W * 0.42, H * 0.45, D * 0.45}, 0.03, rgb(70, 70, 74), 8);
            for (int i = 0; i < 5; ++i) k.blob({W * 0.62 + 0.03 * (i - 2), H * 0.95, D * 0.3 + 0.02 * (i % 2)}, {0.03, 0.02, 0.03}, coal, 0.3, 80 + i, 6);
            Cy({W * 0.8, 0.3, D * 0.75}, {W - 0.02, 0.3, D * 0.75}, 0.14, paint_grn, 18);   // dynamo
            Cy({W * 0.55, 0.3, D * 0.75}, {W * 0.6, 0.3, D * 0.75}, 0.12, dark, 18);   // pulley
        } else if (is_coal) {          // B: a skid-mounted coal genset: firebox, horizontal boiler, enclosed alternator, coal bin
            B(0, 0, 0, W, 0.1, D, rgb(170, 140, 40));
            B(0.05, 0.1, 0.1, W * 0.4, 0.55, D - 0.1, brick);
            for (int r = 0; r < 6; ++r) B(0.047, 0.15 + 0.07 * r, 0.097, W * 0.4 + 0.003, 0.155 + 0.07 * r, D - 0.097, mortar);
            B(W * 0.12, 0.15, 0.095, W * 0.3, 0.32, 0.1, rgb(255, 120, 30));
            Cy({0.05, 0.75, D * 0.5}, {W * 0.75, 0.75, D * 0.5}, 0.2, rgb(60, 64, 70), 20);
            Cy({W * 0.6, 0.95, D * 0.5}, {W * 0.6, H, D * 0.5}, 0.05, rgb(30, 30, 30), 12);
            B(W * 0.5, 0.1, D * 0.2, W - 0.04, 0.5, D - 0.2, rgb(170, 140, 40));   // alternator housing
            for (int i = 0; i < 6; ++i) B(W * 0.52 + 0.06 * i, 0.2, D * 0.2 - 0.004, W * 0.55 + 0.06 * i, 0.42, D * 0.2, dark);   // louvres
            B(W * 0.78, 0.5, 0.0, W, 0.62, D * 0.3, rgb(60, 60, 60));   // coal bin
            for (int i = 0; i < 4; ++i) k.blob({W * 0.82 + 0.04 * i, 0.62, D * 0.15}, {0.03, 0.02, 0.03}, coal, 0.3, 90 + i, 6);
        } else if (v == 0) {        // diesel A: an open-frame genset: tube frame, engine, alternator, tank, panel
            const C yel = rgb(236, 180, 30);
            for (double z : {0.03, D - 0.06}) { B(0, 0, z, W, 0.04, z + 0.03, yel); B(0, H - 0.04, z, W, H, z + 0.03, yel); for (double x : {0.0, W - 0.03}) B(x, 0, z, x + 0.03, H, z + 0.03, yel); }
            B(0, H - 0.04, 0.03, 0.03, H, D - 0.03, yel); B(W - 0.03, H - 0.04, 0.03, W, H, D - 0.03, yel);
            B(W * 0.08, 0.04, D * 0.2, W * 0.5, H * 0.65, D * 0.8, rgb(60, 64, 70));   // engine
            B(W * 0.1, H * 0.65, D * 0.25, W * 0.48, H * 0.75, D * 0.75, red);   // rocker cover
            Cy({W * 0.5, H * 0.35, D * 0.5}, {W * 0.82, H * 0.35, D * 0.5}, 0.17, rgb(200, 200, 196), 20);   // alternator
            for (int i = 0; i < 5; ++i) Cy({W * 0.55 + 0.05 * i, H * 0.35, D * 0.5}, {W * 0.57 + 0.05 * i, H * 0.35, D * 0.5}, 0.175, dark, 20);
            B(W * 0.84, H * 0.3, D * 0.3, W - 0.03, H * 0.7, D * 0.7, dark);   // panel
            for (int i = 0; i < 3; ++i) Cy({W - 0.03, H * 0.4 + 0.06 * i, D * 0.4}, {W - 0.02, H * 0.4 + 0.06 * i, D * 0.4}, 0.015, i ? rgb(40, 220, 80) : red, 10);
            Cy({W * 0.3, H * 0.75, D * 0.15}, {W * 0.3, H - 0.04, D * 0.15}, 0.03, steel, 10);   // exhaust
            B(W * 0.05, 0.04, D * 0.82, W * 0.95, 0.16, D - 0.06, black);   // belly tank
        } else {                    // diesel B: an enclosed silent genset: sound box, louvres, doors, lift eye, exhaust
            const C box = rgb(40, 110, 70);
            B(0, 0, 0, W, 0.08, D, black);
            B(0.02, 0.08, 0.02, W - 0.02, H - 0.04, D - 0.02, box);
            B(0, H - 0.04, 0, W, H, D, shade(box, 0.85));
            for (int i = 0; i < 8; ++i) B(0.06 + i * (W * 0.45) / 8, 0.2, 0.015, 0.06 + i * (W * 0.45) / 8 + 0.025, H * 0.75, 0.02, shade(box, 0.6));
            B(W * 0.55, 0.12, 0.015, W - 0.06, H - 0.1, 0.02, shade(box, 1.1));   // door
            k.rod({W - 0.1, H * 0.5, 0.015}, {W - 0.1, H * 0.5, 0.0}, 0.01, steel, 6);
            B(W * 0.6, H * 0.6, 0.012, W * 0.8, H * 0.8, 0.015, dark);   // panel window
            B(W * 0.62, H * 0.62, 0.011, W * 0.78, H * 0.78, 0.012, cyan);
            k.rod({W * 0.5, H, D * 0.5}, {W * 0.5, H + 0.05, D * 0.5}, 0.02, steel, 8);   // lift eye
            Cy({W * 0.15, H, D * 0.3}, {W * 0.15, H + 0.08, D * 0.3}, 0.03, rgb(60, 60, 60), 10);
        }
    } else if (id == "apoc_gen_reactor") {   // APOC_VAULT: the Compact Reactor (a bunker Reactor Core in a shielded cask)
        const C glow = rgb(90, 240, 255), lead = rgb(78, 82, 90), haz = rgb(236, 190, 30);
        B(0, 0, 0, W, 0.08, D, rgb(56, 58, 62));                                          // skid
        B(W - 0.14, 0.12, D * 0.38, W, 0.38, D * 0.62, rgb(60, 64, 70));                  // terminal box (the electric port is on its +x face)
        B(W - 0.141, 0.3, D * 0.42, W - 0.139, 0.34, D * 0.58, haz);
        if (v == 0) {   // A: an upright shielded cask: lead base ring, steel drum with glowing window bands, domed lid, cooling fins
            const double cx = W * 0.45, cz = D * 0.5, r = std::min(W, D) * 0.34;
            Cy({cx, 0.08, cz}, {cx, 0.2, cz}, r + 0.04, lead, 24);
            Cy({cx, 0.2, cz}, {cx, H * 0.8, cz}, r, rgb(170, 176, 182), 24);
            for (double y : {0.35, 0.55, 0.75}) Cy({cx, H * y, cz}, {cx, H * y + 0.04, cz}, r + 0.004, glow, 24);
            Cy({cx, H * 0.8 - 0.06, cz}, {cx, H * 0.8, cz}, r + 0.008, haz, 24);
            k.tube({cx, H * 0.8, cz}, {cx, H * 0.95, cz}, r, r * 0.45, lead, 24);
            Cy({cx, H * 0.95, cz}, {cx, H, cz}, r * 0.3, rgb(60, 60, 64), 16);
            for (int i = 0; i < 8; ++i) {   // fins
                double a = i * MeshBuilder::kPi / 4;
                k.obox({cx + (r + 0.03) * std::cos(a), H * 0.5, cz + (r + 0.03) * std::sin(a)}, {std::cos(a), 0, std::sin(a)}, {0, 1, 0}, {0.03, H * 0.2, 0.006}, rgb(120, 126, 132));
            }
            k.rod({cx + r * 0.7, 0.3, cz}, {W - 0.14, 0.3, cz}, 0.025, rgb(40, 40, 44), 10);   // conduit to the terminal box
        } else {        // B: a containment block: lead-grey cube, radiator banks both sides, a glowing view port, top hatch wheel
            B(0.08, 0.08, 0.1, W - 0.2, H * 0.82, D - 0.1, lead);
            B(0.06, H * 0.82, 0.08, W - 0.18, H * 0.86, D - 0.08, shade(lead, 1.2));
            for (int i = 0; i < 7; ++i) {   // radiator fins on the front and back
                double x = 0.14 + i * (W - 0.4) / 6;
                B(x, 0.15, 0.04, x + 0.02, H * 0.75, 0.1, rgb(130, 136, 142));
                B(x, 0.15, D - 0.1, x + 0.02, H * 0.75, D - 0.04, rgb(130, 136, 142));
            }
            B(0.079, H * 0.35, D * 0.35, 0.081, H * 0.6, D * 0.65, glow);   // view port on the -x side
            B(0.075, H * 0.33, D * 0.33, 0.08, H * 0.62, D * 0.35, haz); B(0.075, H * 0.33, D * 0.65, 0.08, H * 0.62, D * 0.67, haz);
            const double hx = W * 0.4, hz = D * 0.5;
            Cy({hx, H * 0.86, hz}, {hx, H * 0.9, hz}, 0.16, rgb(60, 60, 64), 20);
            Cy({hx, H * 0.95, hz}, {hx, H * 0.97, hz}, 0.12, red, 20);
            k.rod({hx, H * 0.9, hz}, {hx, H * 0.96, hz}, 0.015, steel, 8);
            for (int i = 0; i < 4; ++i) { double a = i * MeshBuilder::kPi / 2; k.rod({hx, H * 0.96, hz}, {hx + 0.11 * std::cos(a), H * 0.96, hz + 0.11 * std::sin(a)}, 0.008, red, 6); }
            for (int i = 0; i < 5; ++i) k.obox({0.2 + 0.12 * i, H * 0.84, 0.079}, {1, 0, 0}, {0.6, 1, 0}, {0.025, 0.03, 0.002}, i % 2 ? black : haz);
        }
    } else if (id == "apoc_planter") {
        if (v == 0) {   // A: a timber raised bed with soil and sprouts
            B(0, 0, 0, W, H, 0.04, plank); B(0, 0, D - 0.04, W, H, D, plank); B(0, 0, 0, 0.04, H, D, plank); B(W - 0.04, 0, 0, W, H, D, plank);
            for (double x : {0.0, W - 0.06}) for (double z : {0.0, D - 0.06}) B(x, 0, z, x + 0.06, H + 0.03, z + 0.06, dark_wood);
            B(0.04, 0, 0.04, W - 0.04, H - 0.04, D - 0.04, rgb(70, 50, 34));
            for (int i = 0; i < 8; ++i) for (int j = 0; j < 3; ++j) { V3 p{0.15 + i * (W - 0.3) / 7, H - 0.04, 0.2 + j * (D - 0.4) / 2}; k.tube(p, p + V3{0.0, 0.08, 0.01}, 0.005, 0.002, leaf, 5); k.blob(p + V3{0.015, 0.08, 0}, {0.02, 0.004, 0.012}, leaf, 0, 1, 5); }
        } else {        // B: a galvanised trough on legs with a drip line
            for (double x : {0.1, W - 0.14}) for (double z : {0.08, D - 0.12}) B(x, 0, z, x + 0.04, H * 0.4, z + 0.04, steel_d);
            const C galv = rgb(170, 176, 178);
            B(0.02, H * 0.4, 0.04, W - 0.02, H * 0.45, D - 0.04, galv);
            B(0.02, H * 0.45, 0.04, W - 0.02, H, 0.06, galv); B(0.02, H * 0.45, D - 0.06, W - 0.02, H, D - 0.04, galv);
            B(0.02, H * 0.45, 0.04, 0.04, H, D - 0.04, galv); B(W - 0.04, H * 0.45, 0.04, W - 0.02, H, D - 0.04, galv);
            for (double z : {0.04, D - 0.06}) B(0.0, H - 0.01, z - 0.005, W, H + 0.005, z + 0.025, shade(galv, 1.1));   // rolled rims
            B(0.04, H * 0.45, 0.06, W - 0.04, H * 0.88, D - 0.06, rgb(70, 50, 34));
            k.rod({0.0, H * 0.95, D * 0.5}, {W, H * 0.95, D * 0.5}, 0.006, black, 6);
            for (int i = 0; i < 10; ++i) k.blob({0.12 + i * (W - 0.24) / 9, H * 0.92, D * 0.5 + 0.1 * ((i % 2) ? 1 : -1)}, {0.03, 0.02, 0.03}, leaf, 0.3, 100 + i, 6);
        }
    } else if (id == "apoc_fridge") {
        if (v == 0) {   // A: a tall modern fridge-freezer, two doors with bar handles
            B(0.02, 0.03, 0.02, W - 0.02, H, D - 0.02, rgb(232, 232, 230));
            B(0.03, 0, 0.03, W - 0.03, 0.03, D - 0.03, dark);
            B(0.025, H * 0.62, -0.002, W - 0.025, H * 0.625, 0.02, rgb(150, 150, 150));   // door split
            for (double y0 : {0.1, H * 0.66}) k.rod({W - 0.08, y0, -0.02}, {W - 0.08, y0 + (y0 < 0.5 ? H * 0.45 : H * 0.28), -0.02}, 0.012, steel, 8);
            B(0.1, H * 0.75, -0.003, 0.3, H * 0.8, 0.02, rgb(40, 140, 220));   // display
        } else {        // B: a rounded 1950s fridge with a chrome lever handle
            const C cream = rgb(236, 224, 196);
            B(0.04, 0.06, 0.04, W - 0.04, H - 0.12, D - 0.04, cream);
            k.blob({W * 0.5, H - 0.12, D * 0.5}, {W * 0.46, 0.11, D * 0.46}, cream, 0, 1, 16);   // rounded top
            for (double x : {0.04, W - 0.04}) for (double z : {0.04, D - 0.04}) k.blob({x, 0.06, z}, {0.04, 0.04, 0.04}, cream, 0, 1, 8);
            B(0.06, 0, 0.06, W - 0.06, 0.06, D - 0.06, steel);
            B(W - 0.18, H * 0.55, -0.02, W - 0.08, H * 0.6, 0.04, steel);   // lever handle
            B(0.15, H * 0.15, 0.035, W - 0.15, H * 0.16, 0.04, steel);   // chrome strip
        }
    } else if (id == "apoc_material_rack") {
        if (v == 0) {   // A: a steel boltless shelf unit stacked with crates and stock
            for (double x : {0.0, W - 0.04}) for (double z : {0.0, D - 0.04}) B(x, 0, z, x + 0.04, H, z + 0.04, rgb(60, 90, 150));
            for (int i = 0; i < 4; ++i) { double y = 0.08 + i * (H - 0.12) / 3; B(0, y, 0, W, y + 0.03, D, rgb(190, 170, 130)); B(0, y - 0.03, -0.002, W, y, 0.02, rgb(240, 120, 30)); }
            B(0.1, 0.11, 0.05, 0.5, 0.35, D - 0.05, olive); B(0.6, 0.11, 0.05, 0.9, 0.3, D - 0.05, rgb(140, 100, 60));
            for (int i = 0; i < 6; ++i) Cy({0.1, 0.13 + (H - 0.12) / 3 + 0.03 * (i % 3), 0.1 + 0.05 * (i / 3)}, {W - 0.1, 0.13 + (H - 0.12) / 3 + 0.03 * (i % 3), 0.1 + 0.05 * (i / 3)}, 0.014, steel, 8);
            B(0.2, 0.11 + 2 * (H - 0.12) / 3, 0.05, 0.7, 0.3 + 2 * (H - 0.12) / 3, D - 0.05, rgb(60, 60, 64));
        } else {        // B: a timber pallet rack: posts, pallets, a sack and planks
            for (double x : {0.0, W - 0.08}) for (double z : {0.0, D - 0.08}) B(x, 0, z, x + 0.08, H, z + 0.08, dark_wood);
            for (int i = 0; i < 3; ++i) {
                double y = 0.05 + i * (H - 0.1) / 2.2;
                for (int j = 0; j < 5; ++j) B(0.08, y + 0.08, 0.02 + j * (D - 0.04) / 5, W - 0.08, y + 0.1, 0.02 + (j + 0.7) * (D - 0.04) / 5, plank);
                for (double x : {0.1, W * 0.5, W - 0.18}) B(x, y, 0.02, x + 0.08, y + 0.08, D - 0.02, shade(plank, 0.85));
            }
            k.blob({W * 0.3, 0.3, D * 0.5}, {0.18, 0.13, 0.15}, cloth, 0.15, 7, 10);
            for (int i = 0; i < 4; ++i) B(0.12, 0.15 + (H - 0.1) / 2.2 + 0.025 * i, 0.08, W - 0.12, 0.17 + (H - 0.1) / 2.2 + 0.025 * i, D - 0.08, wood);
        }
    } else if (id == "apoc_base_beacon") {
        if (v == 0) {   // A: a pole with a rotating amber beacon, flag and a battery box
            B(0.08, 0, 0.08, W - 0.08, 0.06, D - 0.08, dark);
            B(0.1, 0.06, 0.1, W * 0.45, 0.22, D * 0.45, olive);
            Cy({W * 0.5, 0.06, D * 0.5}, {W * 0.5, H - 0.12, D * 0.5}, 0.025, steel, 12);
            Cy({W * 0.5, H - 0.12, D * 0.5}, {W * 0.5, H - 0.1, D * 0.5}, 0.06, dark, 16);
            Cy({W * 0.5, H - 0.1, D * 0.5}, {W * 0.5, H - 0.02, D * 0.5}, 0.05, rgb(250, 170, 30), 16);
            k.blob({W * 0.5, H - 0.02, D * 0.5}, {0.05, 0.02, 0.05}, rgb(250, 170, 30), 0, 1, 10);
            k.obox({W * 0.5 + 0.13, H * 0.7, D * 0.5}, {1, 0, 0}, {0, 1, 0}, {0.12, 0.08, 0.003}, red);
        } else {        // B: a short lattice radio mast with a red light, aerial and solar panel
            for (int i = 0; i < 3; ++i) { double a = i * 2.094; Cy({W * 0.5 + 0.15 * std::cos(a), 0, D * 0.5 + 0.15 * std::sin(a)}, {W * 0.5 + 0.06 * std::cos(a), H - 0.2, D * 0.5 + 0.06 * std::sin(a)}, 0.01, white, 6); }
            for (int r = 0; r < 7; ++r) {   // rungs between the legs
                double t0 = (0.1 + r * (H - 0.4) / 7) / (H - 0.2), t1 = (0.1 + (r + 0.5) * (H - 0.4) / 7) / (H - 0.2);
                for (int i = 0; i < 3; ++i) {
                    double a = i * 2.094, b = (i + 1) * 2.094;
                    auto leg = [&](double ang, double t) { double rr = 0.15 + (0.06 - 0.15) * t; return V3{W * 0.5 + rr * std::cos(ang), t * (H - 0.2), D * 0.5 + rr * std::sin(ang)}; };
                    k.rod(leg(a, t0), leg(b, t1), 0.005, r % 2 ? red : white, 5);
                }
            }
            Cy({W * 0.5, H - 0.2, D * 0.5}, {W * 0.5, H - 0.03, D * 0.5}, 0.006, steel, 6);
            k.blob({W * 0.5, H - 0.03, D * 0.5}, {0.025, 0.025, 0.025}, red, 0, 1, 8);
            k.obox({W * 0.5, H * 0.45, D * 0.5 + 0.12}, {1, 0, 0}, {0, 0.6, -0.4}, {0.12, 0.004, 0.08}, rgb(30, 40, 90));
        }
    }
    return !mb.verts.empty();
}
// Nate's bench picks: until he picks, design A. Returns false for parts with no design (base pieces).
inline int picked_bench(const std::string& id) {   // Nate's picks 2026-12-09
    static const char* b[] = {"apoc_bench_sawmill", "apoc_bench_gunsmith", "apoc_bench_stove", "apoc_bench_fab_lab",
                              "apoc_gen_wood", "apoc_gen_coal", "apoc_gen_diesel", "apoc_material_rack", "apoc_base_beacon"};
    for (const char* x : b) if (id == x) return 1;
    return 0;
}
// The shipped bench look on the part grid: the box corner at (-cell/2, -cell/2, -cell/2), as the parts' meshes are.
inline bool build_bench_picked(MeshBuilder& mb, const std::string& id, const int cells[3], double cell) {
    if (!build_bench(mb, id, picked_bench(id), {cells[0] * cell, cells[1] * cell, cells[2] * cell})) return false;
    if (const logic::PartDef* p = logic::part_def(id)) add_port_fittings(mb, logic::compass_faces(*p), cell);
    for (auto& q : mb.verts) for (int j = 0; j < 3; ++j) q.pos[j] = float(q.pos[j] - cell / 2);
    return true;
}
}  // namespace anyapocalypse::looks
