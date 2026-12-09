// Tests for the AnyApocalypse water model (anyapocalypse_water.h): rain, the well's pump, town water, fills, saves,
// definitions and looks.
#include "../anyapocalypse_water.h"
#include "../anyapocalypse_water_mesh.h"
#include <cstdio>

using namespace anyapocalypse;
namespace W = anyapocalypse::water;
namespace L = anyapocalypse::logic;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

int main() {
    const double dt = 1.0 / 60;
    // ---- rain: a few litres an in-game hour in steady rain, nothing dry, never over the barrel
    {
        CHECK(!W::raining(0) && !W::raining(-1) && !W::raining(0.01) && W::raining(0.3) && !W::raining(std::nan("")));
        CHECK(W::rain_lph(0) == 0 && W::rain_lph(-1) == 0);
        CHECK(W::rain_lph(1) >= 3 && W::rain_lph(1) <= 10);                       // "a few litres an hour"
        CHECK(std::fabs(W::rain_lph(0.5) - 0.5 * W::rain_lph(1)) < 1e-9);
        CHECK(W::rain_lph(3) == W::rain_lph(1));                                   // the factor is clamped
        double level = 0, hours = 0;
        for (int i = 0; i < 60 * 60; ++i) { level += W::rain_step(level, 300, 1.0, 1.0 / 60 / 60 * 1); hours += 1.0 / 3600; }   // one in-game hour, finely
        CHECK(std::fabs(level - W::rain_lph(1)) < 1e-6);
        CHECK(W::rain_step(199.5, 300, 1, 10) <= 0.5 + 1e-9);                       // our 200 L cap
        CHECK(W::rain_step(10, 12, 1, 10) <= 2 + 1e-9);                              // and the content's own capacity
        CHECK(W::rain_step(50, 300, 1, 100) <= W::rain_lph(1) * 2 + 1e-9);           // a long gap is not a flood
        CHECK(W::rain_step(0, 300, 0, 1) == 0 && W::rain_step(0, 300, 1, 0) == 0 && W::rain_step(0, 300, 1, -1) == 0);
        CHECK(W::rain_step(std::nan(""), 300, 1, 1) > 0 && W::rain_step(0, std::nan(""), 1, 1) == 0);
        // About a week of on-and-off rain (a quarter of the time, half strength) fills a barrel.
        double barrel = 0;
        for (int h = 0; h < 24 * 30 && barrel < W::kCatcherCapL; ++h) barrel += W::rain_step(barrel, 400, h % 4 == 0 ? 0.5 : 0, 1);
        CHECK(barrel > 50);
    }
    // ---- the well: presses, steady pumping, the shaft and its braking torque
    {
        CHECK(W::press(0, 100) == W::kPressL && W::press(39, 100) == 1 && W::press(40, 100) == 0 && W::press(5, 6) == 1);
        CHECK(W::press(0, 0) == 0 && W::press(-3, 100) == W::kPressL);
        double l = 0;
        for (int i = 0; i < 60 * 60; ++i) l += W::steady_step(l, 1000, dt);         // a minute
        CHECK(std::fabs(l - W::kSteadyLps * 60) < 1e-6 && l > 4 && l < 12);
        CHECK(W::steady_step(W::kWellCapL, 1000, dt) == 0);
        W::ShaftOut slow = W::shaft_step(0.1, dt, 0, 100), mid = W::shaft_step(4, dt, 0, 100), fast = W::shaft_step(40, dt, 0, 100), back = W::shaft_step(-4, dt, 0, 100);
        CHECK(slow.litres == 0 && slow.joules == 0);
        CHECK(mid.litres > 0 && std::fabs(mid.lps - (4 - W::kMinRps * 0.5) * W::kLitresPerRev) < 1e-9);
        CHECK(fast.lps == W::kMaxShaftLps && back.litres == mid.litres);             // either direction lifts
        CHECK(std::fabs(mid.joules - mid.litres * W::kJoulesPerLitre) < 1e-9 && W::kJoulesPerLitre > 100 && W::kJoulesPerLitre < 300);
        CHECK(W::shaft_step(4, dt, W::kWellCapL, 100).litres == 0 && W::shaft_step(4, 0, 0, 100).litres == 0 && W::shaft_step(std::nan(""), dt, 0, 100).litres == 0);
        // Steady flow: a 10 rev/s shaft gives the head-full in well under a minute, about 160 W of work.
        double head = 0, joules = 0;
        for (int i = 0; i < 60 * 10; ++i) { auto o = W::shaft_step(10, dt, head, 1000); head += o.litres; joules += o.joules; }
        CHECK(head > 20 && head <= W::kWellCapL + 1e-9);
        CHECK(joules / 10 > 50 && joules / 10 < 600);
        CHECK(W::brake_torque(100, 0.5, 0, 5) == -50 && W::brake_torque(100, 0.5, 0, -5) == 50 && W::brake_torque(100, 0.5, 0, 0) == 0);
        CHECK(W::brake_torque(100, 0.5, 2, 5) == -8);                                 // capped by the shaft's mass and speed: no reversal
        CHECK(W::brake_torque(-5, 0.5, 0, 5) == 0 && W::brake_torque(std::nan(""), 1, 0, 5) == 0);
        CHECK(W::well_site_ok(true, 12) && !W::well_site_ok(false, 12) && !W::well_site_ok(true, -2) && !W::well_site_ok(true, std::nan("")));
    }
    // ---- town water, fills
    {
        W::Supply tank = W::town_supply("water_tank_a"), cooler = W::town_supply("watercooler_a"), none = W::town_supply("sofa_a");
        CHECK(tank.start_l >= 100 && tank.refill_l_per_day > 0 && cooler.start_l > 0 && cooler.refill_l_per_day == 0 && none.start_l == 0);
        CHECK(W::supply_refill(-1, tank, 0) == tank.start_l);                         // untouched: full
        CHECK(W::supply_refill(10, tank, 1) == 10 + tank.refill_l_per_day && W::supply_refill(10, tank, 100) == tank.start_l);
        CHECK(W::supply_refill(0, cooler, 5) == 0 && W::supply_refill(-1, cooler, 0) == cooler.start_l);
        for (const char* id : {"water_tank_a", "watercooler_a"}) {
            const L::FurnitureDef* f = L::furniture(id);
            CHECK(f && f->use_key && L::part_def(f->as_part) && L::part_def(f->as_part)->kind == L::PartKind::RainCatcher && L::power_need(*L::part_def(f->as_part), f) == L::Power::None);
        }
        CHECK(W::fill_litres(0, 20, 200) == 20 && W::fill_litres(15, 20, 200) == 5 && W::fill_litres(0, 20, 3) == 3 && W::fill_litres(20, 20, 50) == 0 && W::fill_litres(25, 20, 50) == 0);
        CHECK(W::fill_litres(0, 20, -4) == 0 && W::fill_litres(std::nan(""), 20, 5) == 5);
        CHECK(W::canteen_fill(0, 100) == 3 && W::canteen_fill(2, 100) == 1 && W::canteen_fill(3, 100) == 0 && W::canteen_fill(0, 1.0) == 2 && W::canteen_fill(0, 0.4) == 0);
        CHECK(W::is_liquid_container("water_container") && W::is_liquid_container("liquid_container") && !W::is_liquid_container("jerry_can") && !W::is_liquid_container("canteen"));
        // A carried water container counts as "water" for the stove and the planters.
        CHECK(L::input_matches("water", "water_container", "water_container"));
    }
    // ---- saves, the menu's request
    {
        L::WorldState w;
        w.water["v3/c9"] = {1, -1};
        w.water["v8/c1"] = {0, 123.25};
        L::WorldState r = L::load_text(L::save_text(w));
        CHECK(r.water.size() == 2 && r.water["v3/c9"].steady == 1 && r.water["v3/c9"].supply == -1 && std::fabs(r.water["v8/c1"].supply - 123.25) < 1e-3);
        L::Request q, sent; sent.act = L::Act::WaterSource; sent.a = int(W::Do::Fill); sent.b = 4711; sent.panel = true; sent.pa = 3; sent.pb = 9;
        CHECK(L::decode_request(L::encode_request(sent), q) && q.act == L::Act::WaterSource && q.a == 3 && q.b == 4711 && q.panel && q.pb == 9);
        CHECK(int(L::Act::Last) >= int(L::Act::WaterSource));   // later acts (APOC_VAULT OpenVault) come after it
    }
    // ---- definitions: valid JSON, the stock class, the tap / spout / torque cells where the looks put them; recipes; looks
    {
        int parts = 0;
        for (const auto& p : L::kParts) {
            if (!W::is_water(p.kind)) continue;
            ++parts;
            std::string e = W::water_entry(p, "meshes/components/x.mesh");
            assetjson::Value v;
            bool ok = true;
            try { v = assetjson::Parser(e).parse(); } catch (const std::exception&) { ok = false; }
            CHECK(ok);
            if (!ok) { std::printf("%s\n", e.c_str()); continue; }
            bool well = p.kind == L::PartKind::Well;
            std::string cls = v.get("class").text;
            CHECK(cls == (well ? "liquid_pump" : "heat_exchanger_gas_liquid"));
            CHECK(v.get("id").text == p.id && v.get("category").text == "liquid");
            int torque = 0, ports = 0, mounts = 0;
            bool tap = false, spout = false, shaft = false;
            for (const auto& s : v.get("surfaces").array) {
                int pos[3] = {0, 0, 0};
                for (int i = 0; i < 3 && !s.get("pos").array.empty(); ++i) {
                    pos[i] = int(s.get("pos").array[size_t(i)].number);
                    CHECK(pos[i] >= 0 && pos[i] < p.cells[i]);
                }
                int dir = int(s.get("dir").number);
                auto at = [&](W::Cell c) { return pos[0] == c.x && pos[1] == c.y && pos[2] == c.z && dir == c.dir; };
                if (s.get("type").text == "torque") { ++torque; shaft = at(W::kWellTorque); }
                else if (s.get("type").text == "port") { ++ports; tap |= at(W::kCatcherTap); spout |= at(W::kWellSpout); }
                else ++mounts;
            }
            auto faces = W::water_faces(p);
            int want_ports = 0;
            for (const auto& f : faces) if (!f.node && f.port != L::Port::Torque) ++want_ports;
            CHECK(torque == (well ? 1 : 0) && ports == want_ports && mounts == p.cells[0] * p.cells[2]);
            CHECK(int(v.get("mateable_port_types").number) == L::mate_bits(faces));
            // APOC_PORTS: every input and output has its face, on the boundary, on the shipped look's fitting.
            anylaser::MeshBuilder shipped;
            CHECK(looks::build_water_picked(shipped, p.id, p.cells, 1.0 / 12));
            int liquid = 0, data = 0;
            for (const auto& f : faces) {
                CHECK(L::face_on_part(f, p.cells) && !f.node);
                CHECK(looks::look_touches_face(shipped, f, 1.0 / 12, -1.0 / 24, 0.004));
                liquid += f.port == L::Port::Liquid; data += f.port == L::Port::Data;
            }
            CHECK(liquid == (well ? 2 : 1) && data == 1);
            CHECK(faces[0].port == L::Port::Liquid && faces[0].a == 1 && faces[0].b == 1);   // the stock port sits exactly on the tap / spout
            CHECK(well ? (spout && shaft) : tap);
            CHECK(v.get("inspection_geometry").array.size() == 2u && v.get("logic_nodes").array.empty());
            CHECK((int(v.get("mateable_port_types").number) & 4) != 0);   // liquid ports bolt on
            int recipes = 0;
            for (const auto& r : L::own_recipes()) if (r.output == p.id) { ++recipes; CHECK(r.kind == L::OutKind::Part && !r.blueprint && (r.bench == L::Bench::Workbench || r.bench == L::Bench::Forge)); }
            CHECK(recipes >= 1);
            for (int look = 0; look < 2; ++look) {
                anylaser::MeshBuilder mb;
                CHECK(looks::build_water(mb, p.id, look, {p.cells[0] / 12.0, p.cells[1] / 12.0, p.cells[2] / 12.0}));
                double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
                for (const auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], double(q.pos[j])); hi[j] = std::max(hi[j], double(q.pos[j])); }
                for (int j = 0; j < 3; ++j) { CHECK(lo[j] > -0.08); CHECK(hi[j] < p.cells[j] / 12.0 + 0.08); if (lo[j] <= -0.08 || hi[j] >= p.cells[j] / 12.0 + 0.08) std::printf("  %s %c axis %d: %.3f .. %.3f of %.3f\n", p.id, 'A' + look, j, lo[j], hi[j], p.cells[j] / 12.0); }   // fills its cells, a lip over at most
                CHECK(hi[1] - lo[1] > p.cells[1] / 12.0 * 0.8);
                CHECK(mb.verts.size() > 800);                                        // modelled, not a box
            }
            anylaser::MeshBuilder picked;
            CHECK(looks::build_water_picked(picked, p.id, p.cells, 1.0 / 12));
        }
        CHECK(parts == 2);
        // A catcher stands in the rain without a bench; a well's recipe needs stone (it's a well).
        bool stone = false;
        for (const auto& r : L::own_recipes()) if (r.output == std::string("apoc_well")) for (const auto& in : r.inputs) stone |= in.id == "apoc_stone";
        CHECK(stone);
    }
    std::printf("anyapocalypse_water: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures ? 1 : 0;
}
