// Tests for AnyApocalypse vehicle mining, gunsmithing and hauling (anyapocalypse_drills.h, the gun recipes in
// anyapocalypse_logic.h): the cut model, the shaft load, yields, the drill and bin definitions and looks, the
// stock-calibre ammo and parts-built guns, the gun-part looks, the carried-load speed factor and its message line.
#include "../anyapocalypse_drills.h"
#include "../anyapocalypse_drill_mesh.h"
#include "../anyapocalypse_item_mesh.h"
#include <cstdio>
#include <map>
#include <set>

using namespace anyapocalypse;
namespace Dr = anyapocalypse::drill;
namespace Hl = anyapocalypse::haul;
namespace L = anyapocalypse::logic;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

static L::Entry item(const char* id, const char* cls, int tier) { L::Entry e; e.id = id; e.name = id; e.cls = cls; e.tech_tier = tier; return e; }
static bool has_input(const L::Recipe& r, const char* id) { for (const auto& s : r.inputs) if (s.id == id) return true; return false; }

int main() {
    const double dt = 1.0 / 60;
    // ---- cutting: nothing slow or in the air, more with speed (to the cap), more in a deposit, less when worn
    {
        L::Deposit bare, outcrop, quarry;
        outcrop.ore = L::Ore::Iron; outcrop.richness = 0.6;
        quarry.ore = L::Ore::Iron; quarry.richness = 3; quarry.quarry = true;
        CHECK(Dr::cut_step(0.5, dt, true, 1, 1).units == 0);                         // under kMinRps
        CHECK(Dr::cut_step(10, dt, false, 1, 1).units == 0);                          // not touching
        CHECK(Dr::cut_step(10, dt, false, 1, 1).joules > 0);                          // but it still drags a little
        CHECK(Dr::cut_step(10, 0, true, 1, 1).units == 0 && Dr::cut_step(10, -1, true, 1, 1).units == 0 && Dr::cut_step(std::nan(""), dt, true, 1, 1).units == 0);
        double a = Dr::cut_step(5, dt, true, 1, 1).ups, b = Dr::cut_step(10, dt, true, 1, 1).ups, c = Dr::cut_step(15, dt, true, 1, 1).ups, d = Dr::cut_step(40, dt, true, 1, 1).ups;
        CHECK(a > 0 && b > a && c > b && std::fabs(d - c) < 1e-12);                  // capped at kMaxRps
        CHECK(Dr::cut_step(-10, dt, true, 1, 1).ups == b);                             // either direction cuts
        double per_min = Dr::cut_step(10, dt, true, Dr::richness_factor(bare), 1).ups * 60;
        CHECK(per_min > 3 && per_min < 12);                                            // a handful a minute on bare rock at 600 rpm
        CHECK(Dr::richness_factor(quarry) > Dr::richness_factor(outcrop) && Dr::richness_factor(outcrop) > Dr::richness_factor(bare));
        CHECK(Dr::cut_step(10, dt, true, 1, 0.5).ups == 0.5 * b && Dr::cut_step(10, dt, true, 1, 0).ups == 0);
        Dr::Cut k = Dr::cut_step(10, dt, true, 1, 1);
        CHECK(std::fabs(k.joules - (k.units * Dr::kJoulesPerUnit + Dr::kIdleJoulesPerRev * 10 * dt)) < 1e-9);
        double watts = k.joules / dt;
        CHECK(watts > 1000 && watts < 10000);                                          // a few kW: a car engine drives it, a weak steam engine slows
        CHECK(Dr::cut_load(0) == 0 && Dr::cut_load(1e9) == 1 && Dr::cut_load(b) > 0 && Dr::cut_load(b) < 1);
        // An hour at 600 rpm on a quarry fills a fair part of a bin, and wears the bit without killing it.
        L::Wear w;
        double units = 0;
        for (int i = 0; i < 3600; ++i) { auto s = Dr::cut_step(10, 1.0, true, Dr::richness_factor(quarry), L::wear_fx(w, L::WearKind::Pump).power); units += s.units; L::wear_tick(w, 1.0 * L::wear_rate(L::WearKind::Pump) * Dr::kWearScale, Dr::cut_load(s.ups), 0); }
        CHECK(units > 300 && units < 1500);
        CHECK(w.condition < 100 && w.condition > 0);
    }
    // ---- the shaft load: against the spin, never more than the spin can give
    {
        CHECK(Dr::brake_torque(1000, 1, 1e9, 10) < 0 && Dr::brake_torque(1000, 1, 1e9, -10) > 0 && Dr::brake_torque(1000, 1, 1e9, 0) == 0);
        CHECK(std::fabs(Dr::brake_torque(1e9, 1, 2, 10)) <= 0.8 * 10 * 2 + 1e-9);
    }
    // ---- yields: a deposit gives its ore, bare rock stone with some sand
    {
        L::Deposit iron; iron.ore = L::Ore::Iron; iron.richness = 3;
        L::Deposit bare;
        std::map<std::string, int> a, b;
        for (uint64_t r = 0; r < 4000; ++r) { ++a[Dr::pick_yield(iron, r * 7919)]; ++b[Dr::pick_yield(bare, r * 104729)]; }
        CHECK(a["apoc_iron_ore"] > 3000 && a["apoc_stone"] > 0 && a.size() == 2);
        CHECK(b["apoc_stone"] > 3000 && b["apoc_sand"] > 200 && b.size() == 2);
        L::Deposit oil; oil.ore = L::Ore::Oil; oil.richness = 1;
        int oils = 0; for (uint64_t r = 0; r < 2000; ++r) if (Dr::pick_yield(oil, r * 31) == "apoc_crude_oil") ++oils;
        CHECK(oils > 200 && oils < 1000);
        CHECK(Dr::rock_group(1, 1, 16) && Dr::rock_group(16, 1, 16) && !Dr::rock_group(8, 1, 16) && !Dr::rock_group(4, 1, 16));
    }
    // ---- definitions: valid JSON, stock classes, the exact stock torque face, faces on the boundary, recipes
    {
        int drills = 0, bins = 0;
        std::set<std::string> made;
        for (const auto& r : L::own_recipes()) made.insert(r.output);
        for (const auto& p : L::kParts) {
            if (!Dr::is_ours(p.kind)) continue;
            CHECK(made.count(p.id));
            std::string e = Dr::part_entry(p, "meshes/components/x.mesh");
            assetjson::Value v;
            bool ok = true;
            try { v = assetjson::Parser(e).parse(); } catch (const std::exception&) { ok = false; }
            CHECK(ok);
            if (!ok) { std::printf("%s\n", e.c_str()); continue; }
            CHECK(v.get("id").text == p.id);
            int torque = 0, data = 0, mounts = 0;
            for (const auto& s : v.get("surfaces").array) {
                for (int i = 0; i < 3; ++i) { int c = int(s.get("pos").array[size_t(i)].number); CHECK(c >= 0 && c < p.cells[i]); }
                if (s.get("type").text == "torque") {
                    ++torque;
                    CHECK(s.object.size() == 4 && s.get("id").text == "torque" && s.get("pos").kind == 'a' && s.get("dir").kind == 'd');   // exactly the stock face
                    CHECK(int(s.get("pos").array[0].number) == p.cells[0] - 1 && int(s.get("dir").number) == 1);
                    CHECK(int(s.get("pos").array[1].number) >= int(p.cells[1] * Dr::kDrillHeadFrom));   // on the gear head
                } else if (s.get("type").text == "port") ++data;
                else ++mounts;
            }
            if (Dr::is_drill(p.kind)) {
                ++drills;
                CHECK(v.get("class").text == "liquid_pump");
                CHECK(torque == 1 && data == 1 && mounts > 100);
                CHECK(int(v.get("mateable_port_types").number) == L::kPortData);
                for (const auto& f : Dr::drill_faces(p)) CHECK(L::face_on_part(f, p.cells));
                double tip[3]; Dr::drill_tip(tip);
                CHECK(tip[1] < 0 && tip[0] > 0.4 && tip[0] < 0.5);
            } else {
                ++bins;
                CHECK(v.get("class").text == "inventory" && v.get("category").text == "storage");
                CHECK(torque == 0 && data == 0 && mounts > 0);
                CHECK(int(v.get("inventory_ui_grid_size").array[0].number) == 8 && int(v.get("inventory_ui_grid_size").array[1].number) == 24);
                CHECK(v.get("interaction_zones").array.size() == 1);
            }
        }
        CHECK(drills == 1 && bins == 1);
    }
    // ---- looks: two designs each, inside the part box, the shaft stub on the torque face
    {
        for (const char* id : {"apoc_drill_head", "apoc_ore_bin"}) {
            const L::PartDef* p = L::part_def(id);
            CHECK(p);
            if (!p) continue;
            const double c = L::cell_metres();
            size_t n[2] = {0, 0};
            for (int v = 0; v < 2; ++v) {
                anylaser::MeshBuilder mb;
                CHECK(looks::build_drill(mb, id, v, {p->cells[0] * c, p->cells[1] * c, p->cells[2] * c}));
                n[v] = mb.verts.size();
                float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
                for (const auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], q.pos[j]); hi[j] = std::max(hi[j], q.pos[j]); }
                for (int j = 0; j < 3; ++j) { CHECK(lo[j] > -0.06); CHECK(hi[j] < p->cells[j] * c + 0.4); }   // an open lid may stand above
                if (std::string(id) == "apoc_drill_head") {   // something reaches the torque face's cell face (the shaft end)
                    double fx = p->cells[0] * c;
                    bool reach = false;
                    for (const auto& q : mb.verts) if (std::fabs(q.pos[0] - fx) < 0.003 && std::fabs(q.pos[1] - (Dr::kDrillTorque.y + 0.5) * c) < 0.05) reach = true;
                    CHECK(reach);
                    CHECK(lo[1] < 0.02);                                   // the tip reaches the bottom of the box
                }
            }
            CHECK(n[0] > 200 && n[1] > 200 && n[0] != n[1]);
            anylaser::MeshBuilder picked;
            CHECK(looks::build_drill_picked(picked, id, p->cells, c) && picked.verts.size() >= n[looks::picked_drill(id)]);
        }
        anylaser::MeshBuilder none;
        CHECK(!looks::build_drill(none, "apoc_nothing", 0, {1, 1, 1}));
    }
    // ---- gunsmithing: every stock calibre loads from gunpowder, brass and lead; guns from parts; attachments
    {
        const char* boxes[] = {"9mm_ammo_box", "357_magnum_ammobox", "45_ammo_box", "556_rifle_ammo_box", "762_rifle_ammo_box", "308_rifle_ammo_box", "12_gauge_shotgun_cartridges_ammobox"};
        std::set<int> rounds;
        for (const char* b : boxes) {
            CHECK(L::calibre_of(b) != nullptr);
            L::Recipe r;
            CHECK(L::auto_recipe(item(b, "ammo_box", 2), r));
            CHECK(r.bench == L::Bench::Gunsmith && has_input(r, "apoc_gunpowder") && has_input(r, "apoc_brass") && has_input(r, "apoc_lead"));
            CHECK(r.count >= 12 && r.count <= 30);
            rounds.insert(r.count);
        }
        CHECK(L::calibre_of("12_gauge_shotgun_cartridges_ammobox")->rounds == 12 && L::calibre_of("9mm_ammo_box")->rounds == 30 && L::calibre_of("556_rifle_ammo_box")->rounds == 20);
        CHECK(std::string(L::calibre_of("45_ammo_box")->key) == "45_" && std::string(L::calibre_of("357_magnum_ammobox")->key) == "357");
        L::Recipe odd; CHECK(L::auto_recipe(item("mystery_ammo_box", "ammo_box", 2), odd) && has_input(odd, "apoc_brass") && odd.count > 0);
        struct G { const char* cls; int tier; bool stock; int barrels; };
        for (G g : {G{"gun_pistol_semi_automatic", 2, false, 1}, G{"gun_revolver", 1, false, 1}, G{"gun_submachine_a3", 3, true, 1}, G{"gun_pump_action_shotgun", 1, true, 1},
                    G{"gun_rifle_long_barrel", 4, true, 1}, G{"gun_bolt_action_sniper_rifle", 5, true, 1}, G{"gun_general_purpose_machine_gun", 5, true, 2}, G{"gun_mg3", 5, true, 2}}) {
            L::Recipe r;
            CHECK(L::auto_recipe(item("x", g.cls, g.tier), r));
            CHECK(r.bench == L::Bench::Gunsmith && r.quality && r.blueprint);
            CHECK(has_input(r, "apoc_gun_barrel") && has_input(r, "apoc_gun_receiver") && has_input(r, "apoc_gun_spring"));
            CHECK(has_input(r, "apoc_gun_stock") == g.stock);
            CHECK(has_input(r, "apoc_military_alloy") == (g.tier >= 4));
            for (const auto& s : r.inputs) if (s.id == "apoc_gun_barrel") CHECK(s.count == g.barrels);
        }
        L::Recipe mag, sil, sil2, shell;
        CHECK(L::auto_recipe(item("smg_mag", "gun_magazine_submachine", 3), mag) && has_input(mag, "apoc_gun_spring"));
        CHECK(L::auto_recipe(item("rifle_silencer", "", 5), sil) && sil.bench == L::Bench::Gunsmith && has_input(sil, "apoc_gun_spring"));
        CHECK(L::auto_recipe(item("machine_pistol_silencer", "", 3), sil2));
        CHECK(L::auto_recipe(item("40_365mm_shell", "component_accessory", 5), shell) && has_input(shell, "apoc_brass") && has_input(shell, "apoc_gunpowder"));
        // The parts themselves: made at the Machine Shop and the Gunsmith Bench, each with two looks.
        std::map<std::string, std::set<L::Bench>> where;
        for (const auto& r : L::own_recipes()) where[r.output].insert(r.bench);
        for (const char* id : {"apoc_gun_barrel", "apoc_gun_receiver", "apoc_gun_spring"}) CHECK(where[id].count(L::Bench::MachineShop) && where[id].count(L::Bench::Gunsmith));
        CHECK(where["apoc_gun_stock"].count(L::Bench::Gunsmith) && !where["apoc_brass"].empty() && !where["apoc_lead"].empty());
        for (const char* id : {"apoc_gun_barrel", "apoc_gun_receiver", "apoc_gun_stock", "apoc_gun_spring", "apoc_brass", "apoc_lead"}) {
            CHECK(L::material(id) != nullptr);
            size_t n[2];
            for (int v = 0; v < 2; ++v) {
                anylaser::MeshBuilder mb;
                CHECK(looks::build(mb, id, v));
                n[v] = mb.verts.size();
                float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
                for (const auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], q.pos[j]); hi[j] = std::max(hi[j], q.pos[j]); }
                CHECK(hi[0] - lo[0] < 0.9 && hi[1] - lo[1] < 0.3 && lo[1] > -0.02);
            }
            CHECK(n[0] > 50 && n[1] > 50 && n[0] != n[1]);
        }
    }
    // ---- weight: the speed factor, carried mass by kind, the HUD line, the footprints, the message line
    {
        CHECK(Hl::speed_factor(0) == 1 && Hl::speed_factor(30) == 1 && std::fabs(Hl::speed_factor(60) - Hl::kAtMax) < 1e-12);
        CHECK(Hl::speed_factor(200) == Hl::kFloor && Hl::speed_factor(std::nan("")) == 1);
        double last = 2;
        for (int kg = 0; kg <= 150; kg += 5) { double f = Hl::speed_factor(kg); CHECK(f <= last + 1e-12 && f >= Hl::kFloor); last = f; }
        CHECK(std::fabs(Hl::item_kg("apoc_stone", "ammo_box", 30, false) - 60) < 1e-9);    // a full stack of stone is a load on its own
        CHECK(Hl::item_kg("apoc_log", "ammo_box", 10, false) > Hl::kMaxKg);
        CHECK(Hl::item_kg("9mm_ammo_box", "ammo_box", 30, false) < 1);
        CHECK(Hl::item_kg("x", "gun_mg3", 1, false) > Hl::item_kg("x", "gun_rifle_a3", 1, false) && Hl::item_kg("x", "gun_rifle_a3", 1, false) > Hl::item_kg("x", "gun_pistol_automatic", 1, false));
        CHECK(Hl::item_kg("can", "water_container", 1, false, 5) > 5 && Hl::item_kg("engine", "part", 2, true) == 8);
        CHECK(Hl::hud_text(5).empty() && !Hl::hud_text(25).empty() && Hl::hud_text(45).find("slowed") != std::string::npos && Hl::hud_text(80).find("overloaded") != std::string::npos);
        for (const auto& m : L::kMaterials) { CHECK(m.kg > 0 && m.kg < 20); CHECK(m.bulk_w >= 1 && m.bulk_h >= 1 && m.bulk_w * m.bulk_h <= 6); }
        const std::string box = "{\"id\": \"t\", \"class\": \"ammo_box\", \"gun_magazine_capacity\": 30, \"inventory\": {\"types\": [], \"grids\": []}}";
        assetjson::Value v = assetjson::Parser(L::material_entry(box, *L::material("apoc_log"))).parse();
        CHECK(int(v.get("inventory").get("size").array[0].number) == 3 && int(v.get("inventory").get("size").array[1].number) == 1);
        CHECK(v.get("description").text.find("8.0 kg each") != std::string::npos);
        assetjson::Value s = assetjson::Parser(L::material_entry(box, *L::material("apoc_stone"))).parse();
        CHECK(s.get("inventory").get("size").kind != 'a');                          // one-cell things keep the stock grid entry
        L::Screen sc; sc.title = "x"; sc.load_kg = 42.5;
        L::Screen back;
        CHECK(L::decode_screen(L::encode_screen(sc), back) && std::fabs(back.load_kg - 42.5) < 0.01);
        L::Screen old; old.title = "x";
        CHECK(L::decode_screen(L::encode_screen(old), back) && back.load_kg == -1);  // an older host: unknown, nobody slows
    }
    std::printf("anyapocalypse_drill: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    return failures ? 1 : 0;
}
