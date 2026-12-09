// Tests for the AnyApocalypse steam model (anyapocalypse_steam.h): fire, boiler, engine, settings, saves, definitions.
#include "../anyapocalypse_steam.h"
#include "../anyapocalypse_steam_mesh.h"
#include <cstdio>

using namespace anyapocalypse;
namespace S = anyapocalypse::steam;
namespace L = anyapocalypse::logic;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

int main() {
    const double dt = 1.0 / 60;
    // ---- fuel: modular outlasts the prefab generators at full fire
    for (const char* id : {"apoc_log", "apoc_planks", "apoc_charcoal", "apoc_coal"}) {
        double full_s = S::fuel_mj(id) * 1e6 / S::kFireboxW;
        double prefab = L::fuel_seconds(id, std::string(id) == "apoc_coal" ? L::Fuel::Coal : L::Fuel::Wood);
        CHECK(full_s > prefab * 1.2);
    }
    CHECK(S::fuel_mj("apoc_stone") == 0);

    // ---- firebox: catches, burns at the damper's rate, needs air and a flue
    {
        S::FireIn in; in.fuel_mj = 30; in.damper = 1;
        double used = 0, heat = 0;
        for (int i = 0; i < 60 * 60; ++i) { auto o = S::fire_step(in); in.fire = o.fire; in.fuel_mj -= o.fuel_used_mj; used += o.fuel_used_mj; heat = o.heat_w; }
        CHECK(in.fire > 0.99 && std::fabs(heat - S::kFireboxW) < 1);
        CHECK(std::fabs(used + in.fuel_mj - 30) < 1e-9);
        CHECK(used > 2.2 && used < 2.6);                       // a minute: a 25 s catch, then full
        auto half = in; half.damper = 0.5;
        for (int i = 0; i < 60 * 20; ++i) { auto o = S::fire_step(half); half.fire = o.fire; }
        CHECK(std::fabs(half.fire - 0.5) < 1e-6);
        auto starved = in; starved.air_p = 0.2;
        for (int i = 0; i < 60 * 15; ++i) { auto o = S::fire_step(starved); starved.fire = o.fire; }
        CHECK(starved.fire == 0);
        auto choked = in; choked.flue_p = 2.6;
        for (int i = 0; i < 60 * 15; ++i) { auto o = S::fire_step(choked); choked.fire = o.fire; }
        CHECK(choked.fire == 0);
        auto o = S::fire_step(in);
        CHECK(std::fabs(o.air_l - o.fuel_used_mj * S::kAirLitresPerMJ) < 1e-12 && o.exhaust_l > o.air_l);
        auto empty = in; empty.fuel_mj = 0;
        CHECK(S::fire_step(empty).fire == 0 && S::fire_step(empty).heat_w == 0);
        auto last = in; last.fuel_mj = 1e-6;                    // the last crumb burns, not more
        CHECK(S::fire_step(last).fuel_used_mj <= 1e-6 + 1e-15);
        CHECK(S::air_factor(1.0) == 1 && S::air_factor(0.5) == 0.5 && S::draught_factor(1.0) == 1);
    }

    // ---- boiler: comes to the boil, makes steam, uses water; dry firing burns it; the safety valve lifts
    {
        S::BoilerIn b; b.heat_w = S::kFireboxW * S::kTransfer; b.water_l = 100; b.water_cap_l = 110; b.steam_cap_l = 60;
        double t = 0, first_steam = -1, water = 100;
        for (int i = 0; i < 60 * 600 && first_steam < 0; ++i) {
            auto o = S::boiler_step(b);
            b.water_c = o.water_c; b.metal_c = o.metal_c; t += dt;
            if (o.steam_l > 0) first_steam = t;
        }
        CHECK(first_steam > 150 && first_steam < 400);          // a few minutes to raise steam from cold
        auto o = S::boiler_step(b);
        double kg_s = o.water_used_l / dt;
        CHECK(std::fabs(kg_s - (b.heat_w - S::kLossWPerK * (o.water_c - 20)) / S::kLatentJPerKg) < 1e-6);
        CHECK(std::fabs(o.steam_l - o.water_used_l * S::kSteamLitresPerKg) < 1e-9);
        CHECK(std::fabs(o.water_c - S::boiling_c(1)) < 1e-9 && !o.dry && !o.burnt);
        (void)water;
        // more pressure, hotter water: steam stops until it catches up
        auto hi = b; hi.steam_p = S::kDesignP;
        CHECK(S::boiler_step(hi).steam_l == 0 && S::boiling_c(S::kDesignP) > 120);
        // pressure falls on hot water: it flashes
        auto flash = b; flash.water_c = 130; flash.heat_w = 0;
        auto fo = S::boiler_step(flash);
        CHECK(fo.steam_l > 0 && std::fabs(fo.water_c - 100) < 1e-9);
        // safety valve
        auto full = b; full.steam_p = S::kSafetyP + 0.5;
        auto so = S::boiler_step(full);
        CHECK(so.venting && so.vent_l > 0);
        // dry: the plate heats, glows, then burns out; a burnt boiler makes next to no steam
        auto dry = b; dry.water_l = 2; dry.water_c = 100;
        bool glowed = false; double burnt_at = -1;
        for (int i = 0; i < 60 * 600 && burnt_at < 0; ++i) {
            auto d = S::boiler_step(dry);
            dry.metal_c = d.metal_c; dry.water_c = d.water_c;
            CHECK(d.dry);
            glowed = glowed || d.glowing;
            if (d.burnt) burnt_at = i * dt;
        }
        CHECK(glowed && burnt_at > 60 && burnt_at < 300);       // minutes of warning, not instant
        auto burnt = b; burnt.burnt = true; burnt.water_c = 100;
        CHECK(S::boiler_step(burnt).steam_l < S::boiler_step(b).steam_l * 0.15 + 1e-12);
        // kept fed, the plate stays at water temperature
        CHECK(std::fabs(S::boiler_step(b).metal_c - b.metal_c) < 30);
        // no water at all: nothing to boil
        auto none = b; none.water_l = 0;
        CHECK(S::boiler_step(none).steam_l == 0);
    }

    // ---- engine: rated power at working pressure, self-starting, no runaway, governor, needs a vented exhaust
    {
        S::EngineIn e; e.p_in = S::kDesignP; e.p_out = 1; e.rps = S::kRatedRps; e.throttle = 1;
        auto o = S::engine_step(e);
        CHECK(std::fabs(o.power_w - S::kEngineW) < 1e-6);
        CHECK(o.steam_l > 0 && std::fabs(o.joules - o.power_w * dt) < 1e-9);
        double steam_per_s = o.steam_l / dt;
        double boiler_per_s = S::kFireboxW * S::kTransfer / S::kLatentJPerKg * S::kSteamLitresPerKg;
        CHECK(steam_per_s < boiler_per_s);                      // one firebox keeps one engine at full
        auto stand = e; stand.rps = 0;
        CHECK(std::fabs(S::engine_step(stand).power_w - S::kEngineW * S::kStallShare) < 1e-6);
        auto fast = e; fast.rps = S::kMaxRps;
        CHECK(S::engine_step(fast).power_w == 0);
        auto gov = e; gov.governor = 10; gov.rps = 11;
        CHECK(S::engine_step(gov).power_w == 0);
        gov.rps = 9;
        CHECK(S::engine_step(gov).power_w > 0);
        auto blocked = e; blocked.p_out = S::kDesignP;
        CHECK(S::engine_step(blocked).power_w == 0);
        auto low = e; low.p_in = 3;
        CHECK(S::engine_step(low).power_w > 0 && S::engine_step(low).power_w < o.power_w * 0.6);
        auto shut = e; shut.throttle = 0;
        CHECK(S::engine_step(shut).power_w == 0 && S::engine_step(shut).steam_l == 0);
        auto short_steam = e; short_steam.steam_avail_l = o.steam_l / 2;
        auto so = S::engine_step(short_steam);
        CHECK(std::fabs(so.steam_l - o.steam_l / 2) < 1e-9 && std::fabs(so.power_w - o.power_w / 2) < 1e-6);
        CHECK(S::shaft_torque(100, 0.04, 1) == 2.0 && std::fabs(S::shaft_torque(100, 0.04, 1000) - 4) < 1e-12 && S::shaft_torque(-5, 0.04, 1) == 0);
        // thermal efficiency at full: shaft power over firebox heat, a few percent to a fifth
        double eff = o.power_w / (steam_per_s / boiler_per_s * S::kFireboxW);
        CHECK(eff > 0.1 && eff < 0.25);
    }

    // ---- a whole plant over ten minutes: water goes down, the engine runs, the pressure sits under the safety valve
    {
        S::FireIn f; f.fuel_mj = 60; f.damper = 1;
        S::BoilerIn b; b.water_l = 100; b.water_cap_l = 110; b.steam_cap_l = 60;
        double steam = 60, rps = 0, max_p = 0, energy = 0;   // steam litres in the drum (pressure = steam / cap)
        for (int i = 0; i < 60 * 600; ++i) {
            auto fo = S::fire_step(f); f.fire = fo.fire; f.fuel_mj -= fo.fuel_used_mj;
            b.heat_w = fo.heat_w * S::kTransfer; b.steam_p = steam / b.steam_cap_l;
            auto bo = S::boiler_step(b); b.water_c = bo.water_c; b.metal_c = bo.metal_c; b.water_l -= bo.water_used_l;
            steam += bo.steam_l - bo.vent_l;
            S::EngineIn e; e.p_in = steam / b.steam_cap_l; e.rps = rps; e.throttle = 1; e.governor = 25; e.steam_avail_l = std::max(0.0, steam - b.steam_cap_l);
            auto eo = S::engine_step(e); steam -= eo.steam_l; energy += eo.joules;
            rps += eo.power_w * dt * 0.04 / 20 - rps * 0.004;   // a shaft with a load
            max_p = std::max(max_p, steam / b.steam_cap_l);
        }
        CHECK(b.water_l < 95 && b.water_l > 70);
        CHECK(max_p <= S::kSafetyP + 0.01 && max_p > 3);
        CHECK(energy > 1e6);
        CHECK(rps > 5 && rps < 28);
        std::printf("plant: 10 min -> %.1f L water left, %.0f kJ shaft, %.1f rps, max %.1f kPa\n", b.water_l, energy / 1e3, rps, S::gauge_kpa(max_p));
    }

    // ---- settings, links, saves
    {
        L::SteamState s;
        CHECK(S::apply_setting(s, L::PartKind::Firebox, 1, 40) && std::fabs(s.damper - 0.4) < 1e-12);
        CHECK(!S::apply_setting(s, L::PartKind::Boiler, 1, 40) && !S::apply_setting(s, L::PartKind::Firebox, 1, 140));
        CHECK(S::apply_setting(s, L::PartKind::SteamEngine, 2, 75) && std::fabs(s.throttle - 0.75) < 1e-12);
        CHECK(S::apply_setting(s, L::PartKind::SteamEngine, 3, 12) && s.governor == 12 && !S::apply_setting(s, L::PartKind::SteamEngine, 3, 99));
        CHECK(!S::apply_setting(s, L::PartKind::Boiler, 4, 0));
        s.burnt = 1; s.metal_c = 600; s.water_c = 90;
        CHECK(S::apply_setting(s, L::PartKind::Boiler, 4, 0) && !s.burnt && s.metal_c == 90);
        CHECK(!S::apply_setting(s, L::PartKind::Boiler, 9, 0));
        const L::PartDef* fb = L::part_def("apoc_steam_firebox"); const L::PartDef* bo = L::part_def("apoc_steam_boiler");
        CHECK(fb && bo && fb->kind == L::PartKind::Firebox && S::is_steam(bo->kind) && !S::is_steam(L::PartKind::Generator));
        double a[3] = {0, 0.42, 0}, b[3] = {1.4, 0.58, 0}, c[3] = {3, 0.5, 0};
        CHECK(S::touching(a, fb->cells, b, bo->cells) && !S::touching(a, fb->cells, c, bo->cells));
        L::WorldState w;
        w.steam["v1/c2"] = {12.5, 0.6, 0.8, 0.7, 15, 121.5, 130, 1};
        L::WorldState r = L::load_text(L::save_text(w));
        CHECK(r.steam.size() == 1);
        const auto& x = r.steam["v1/c2"];
        CHECK(std::fabs(x.fuel_mj - 12.5) < 1e-3 && std::fabs(x.damper - 0.6) < 1e-3 && std::fabs(x.fire - 0.8) < 1e-3 && std::fabs(x.throttle - 0.7) < 1e-3);
        CHECK(x.governor == 15 && std::fabs(x.water_c - 121.5) < 0.01 && std::fabs(x.metal_c - 130) < 0.01 && x.burnt == 1);
        L::Request rq, sent; sent.act = L::Act::Steam; sent.a = 2; sent.b = 50;
        CHECK(L::decode_request(L::encode_request(sent), rq) && rq.act == L::Act::Steam && rq.a == 2 && rq.b == 50);
    }

    // ---- definitions: valid JSON, the stock class, nodes and the torque face where the looks put them; recipes; looks
    {
        int parts = 0;
        for (const auto& p : L::kParts) {
            if (!S::is_steam(p.kind)) continue;
            ++parts;
            std::string e = S::steam_entry(p, "meshes/components/x.mesh");
            assetjson::Value v;
            bool ok = true;
            try { v = assetjson::Parser(e).parse(); } catch (const std::exception&) { ok = false; }
            CHECK(ok);
            if (!ok) { std::printf("%s\n", e.c_str()); continue; }
            std::string cls = v.get("class").text;
            CHECK(cls == (p.kind == L::PartKind::Boiler ? "heat_exchanger_gas_liquid" : "gas_pump_centrifugal"));
            CHECK(v.get("id").text == p.id);
            int torque = 0, ports = 0, mounts = 0;
            for (const auto& s : v.get("surfaces").array) {
                if (s.get("type").text == "torque") ++torque;
                else if (s.get("type").text == "port") ++ports;
                else ++mounts;
                for (int i = 0; i < 3 && !s.get("pos").array.empty(); ++i) {
                    int c = std::atoi(s.get("pos").array[size_t(i)].text.c_str());
                    CHECK(c >= 0 && c < p.cells[i]);
                }
            }
            int want_ports = 0;
            for (const auto& f : S::steam_faces(p)) if (!f.node && f.port != L::Port::Torque) ++want_ports;
            // The firebox's dead shaft takes one bottom cell (no mounting face under it); the others mount on every cell.
            CHECK(torque == (cls == "gas_pump_centrifugal" ? 1 : 0) && ports == want_ports && mounts == p.cells[0] * p.cells[2] - (p.kind == L::PartKind::Firebox ? 1 : 0));
            for (const auto& s : v.get("surfaces").array) {   // the stock torque face format: id "torque", pos, dir, type, nothing else
                if (s.get("type").text != "torque") continue;
                CHECK(s.get("id").text == "torque" && s.get("pos").array.size() == 3 && s.object.count("dir") && s.object.size() == 4);
            }
            CHECK(int(v.get("mateable_port_types").number) == L::mate_bits(S::steam_faces(p)));
            // APOC_PORTS: every input and output has its face, on the boundary, on the shipped look's fitting.
            auto faces = S::steam_faces(p);
            auto has = [&](L::Port port, bool node, int dir) { for (const auto& f : faces) if (f.port == port && f.node == node && (dir < 0 || f.dir == dir)) return true; return false; };
            anylaser::MeshBuilder shipped;
            CHECK(looks::build_steam_picked(shipped, p.id, p.cells, 1.0 / 12));
            for (const auto& f : faces) {
                CHECK(L::face_on_part(f, p.cells));
                CHECK(looks::look_touches_face(shipped, f, 1.0 / 12, -1.0 / 24, 0.004));
            }
            if (p.kind == L::PartKind::Firebox) {
                CHECK(has(L::Port::Gas, true, 4) && has(L::Port::Gas, true, 3) && has(L::Port::Data, false, -1) && has(L::Port::Torque, false, -1));
                CHECK(faces[0].y <= 2 && faces[0].z == 0);              // air in low on the front
                CHECK(faces[1].y == p.cells[1] - 1);                    // flue out on top
                for (const auto& f : faces) if (f.port == L::Port::Torque) {   // the dead shaft: underneath, inside the footprint
                    CHECK(f.dir == 2 && f.y == 0 && f.x > 0 && f.x < p.cells[0] - 1 && f.z > 0 && f.z < p.cells[2] - 1);
                }
            } else if (p.kind == L::PartKind::Boiler) {
                CHECK(has(L::Port::Gas, false, 3) && has(L::Port::Liquid, false, -1) && has(L::Port::Data, false, -1));
                for (const auto& f : faces) {
                    if (f.port == L::Port::Gas) CHECK(f.y == p.cells[1] - 1);           // steam off the dome
                    if (f.port == L::Port::Liquid) CHECK(f.y + f.b <= p.cells[1] / 2);    // feed water low
                }
            } else {
                CHECK(has(L::Port::Gas, true, 3) && has(L::Port::Gas, true, 4) && has(L::Port::Torque, false, 5) && has(L::Port::Data, false, -1));
            }
            {   // APOC_STEAM: the engine's data plate takes a microcontroller's throttle and governor (stock input format)
                int inputs = 0; bool throttle = false, governor = false;
                for (const auto& d : v.get("data_descriptors").array) {
                    if (d.get("type").text != "type_f64_input") continue;
                    ++inputs;
                    throttle = throttle || d.get("name").text == S::kEngineInThrottle;
                    governor = governor || d.get("name").text == S::kEngineInGovernor;
                }
                if (p.kind == L::PartKind::SteamEngine) CHECK(inputs == 2 && throttle && governor);
                else CHECK(inputs == 0);
            }
            CHECK(v.get("logic_nodes").array.size() == (cls == "gas_pump_centrifugal" ? 2u : 0u));
            CHECK(v.get("inspection_geometry").array.size() == (cls == "gas_pump_centrifugal" ? 1u : 2u));
            bool recipe = false;
            for (const auto& r : L::own_recipes()) if (r.output == p.id) { recipe = true; CHECK(r.kind == L::OutKind::Part && (r.bench == L::Bench::Forge || r.bench == L::Bench::MachineShop)); }
            CHECK(recipe);
            for (int look = 0; look < 2; ++look) {
                anylaser::MeshBuilder mb;
                CHECK(looks::build_steam(mb, p.id, look, {p.cells[0] / 12.0, p.cells[1] / 12.0, p.cells[2] / 12.0}));
                double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
                for (const auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], double(q.pos[j])); hi[j] = std::max(hi[j], double(q.pos[j])); }
                for (int j = 0; j < 3; ++j) { CHECK(lo[j] > -0.08); CHECK(hi[j] < p.cells[j] / 12.0 + 0.08); }   // fills its cells, a lip over at most
                CHECK(mb.verts.size() > 800);                            // modelled, not a box
            }
            anylaser::MeshBuilder picked;
            CHECK(looks::build_steam_picked(picked, p.id, p.cells, 1.0 / 12));
        }
        CHECK(parts == 3);
    }
    // ---- data inputs win over the menu once written, clamped; -1 (never written) or negative falls back to the menu
    {
        CHECK(S::data_or(-1, 0.4, 0, 1) == 0.4 && S::data_or(0.75, 0.4, 0, 1) == 0.75 && S::data_or(3, 0.4, 0, 1) == 1);
        CHECK(S::data_or(0, 12, 0, S::kMaxRps) == 0 && S::data_or(99, 12, 0, S::kMaxRps) == S::kMaxRps && S::data_or(NAN, 12, 0, S::kMaxRps) == 12);
    }
    std::printf("anyapocalypse_steam: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures ? 1 : 0;
}
