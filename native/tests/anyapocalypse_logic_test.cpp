// AnyApocalypse logic checks: tables are consistent, every recipe can be made from things that exist, the
// processing chains close (every material has a way in), and the models behave (wear, quality, gathering, save).
#include "../anyapocalypse_logic.h"
#include "../anyapocalypse_item_mesh.h"
#include "../anyapocalypse_bench_mesh.h"
#include "../anyapocalypse_boss_looks.h"
#include <cassert>
#include <cstdio>
#include <map>
#include <set>
using namespace anyapocalypse::logic;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

// Made-up stock entries in the game's shape (not game data).
static std::vector<Entry> fake_stock() {
    std::vector<Entry> s;
    auto part = [&](const char* id, const char* cat, const char* cls, int tier, int cells = 8) { Entry e; e.part = true; e.id = id; e.name = id; e.category = cat; e.cls = cls; e.tech_tier = tier; e.cells = cells; s.push_back(e); };
    auto item = [&](const char* id, const char* cls, int tier) { Entry e; e.id = id; e.name = id; e.cls = cls; e.tech_tier = tier; s.push_back(e); };
    part("test_engine_small", "engine", "engine", 1, 64); part("test_engine_v8", "engine", "engine", 3, 400);
    part("test_gearbox", "torque", "gearbox", 1); part("test_wheel", "wheel", "wheel", 1); part("test_seat", "control", "seat", 1);
    part("test_lamp", "light", "light", 2); part("test_mc", "data", "microcontroller", 3); part("test_sofa", "furniture", "furniture", 1);
    part("test_turret", "weapon", "mounted_gun", 4); part("test_jet", "aircraft", "jet_engine", 5, 300);
    item("test_ammo_9mm", "ammo_box", 2); item("test_pistol", "gun_pistol_semi_automatic", 2); item("test_mag", "gun_magazine_pistol_semi_automatic", 2);
    item("test_bandage", "bandage", 0); item("test_shirt", "clothing", 1); item("test_plate", "vehicle_editor_add_plate", 0);
    item("test_axe", "melee_axe", 1); item("test_can", "jerry_can", 1); item("test_beans", "food_canned", 1);
    return s;
}

// A stand-in stock zombie .anim (the real ones are private game data): the 20 stock bones at zombie-like rest
// positions, a rough body of rings round each bone (weights to that bone), two poses. Same layout as the stock files.
static std::string fake_zombie_anim(bool lod) {
    namespace A = anyapocalypse::bossanim;
    struct B { const char* n; int parent; double t[3]; double r; };
    const B bones[20] = {{"root_bone", -1, {0, 0, 0}, 0}, {"hip_root", 0, {0, 1.0, 0}, 0.15}, {"spine_a", 1, {0, 0.13, -0.04}, 0.14},
        {"spine_b", 2, {0, 0.14, -0.02}, 0.16}, {"right_shoulder", 3, {0.17, 0.14, 0.04}, 0.06}, {"right_elbow", 4, {0.23, -0.12, 0}, 0.045},
        {"right_hand", 5, {0.2, -0.1, 0}, 0.03}, {"left_shoulder", 3, {-0.17, 0.14, 0.04}, 0.06}, {"left_elbow", 7, {-0.23, -0.12, 0}, 0.045},
        {"left_hand", 8, {-0.2, -0.1, 0}, 0.03}, {"neck", 3, {0, 0.22, 0.03}, 0.05}, {"head", 10, {0, 0.06, 0.03}, 0.095},
        {"right_hip", 1, {0.1, -0.09, 0}, 0.08}, {"right_knee", 12, {0.01, -0.38, 0}, 0.055}, {"right_foot", 13, {0.03, -0.48, -0.05}, 0.04},
        {"right_toe", 14, {0, -0.07, 0.12}, 0.03}, {"left_hip", 1, {-0.1, -0.09, 0}, 0.08}, {"left_knee", 16, {-0.01, -0.38, 0}, 0.055},
        {"left_foot", 17, {-0.03, -0.48, -0.05}, 0.04}, {"left_toe", 18, {0, -0.07, 0.12}, 0.03}};
    double w[20][3];
    for (int i = 0; i < 20; ++i) for (int k = 0; k < 3; ++k) w[i][k] = bones[i].t[k] + (bones[i].parent >= 0 ? w[bones[i].parent][k] : 0);
    std::vector<A::SkinVertex> vs; std::vector<uint32_t> is;
    const int around = lod ? 6 : 12;
    for (int i = 1; i < 20; ++i) {
        int child = -1; for (int j = 0; j < 20; ++j) if (bones[j].parent == i) { child = j; break; }
        double a[3] = {w[i][0], w[i][1], w[i][2]}, b[3];
        for (int k = 0; k < 3; ++k) b[k] = child >= 0 ? w[child][k] : w[i][k] + (i == 11 ? (k == 1 ? 0.2 : 0) : 0.05);
        for (int s = 0; s <= 4; ++s)
            for (int q = 0; q < around; ++q) {
                double f = s / 4.0, ang = q * 6.2831853 / around;
                A::SkinVertex v{};
                double c[3] = {a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f};
                double r = bones[i].r * (i == 11 ? std::sin(0.2 + f * 2.9) : 1);
                v.pos[0] = float(c[0] + std::cos(ang) * r); v.pos[1] = float(c[1] + (i == 1 || i == 2 || i == 3 ? 0 : std::sin(ang) * r * 0.3)); v.pos[2] = float(c[2] + std::sin(ang) * r);
                v.rgba[0] = 120; v.rgba[1] = 100; v.rgba[2] = 90; v.rgba[3] = 255; v.normal[1] = 1;
                v.weight[0] = float(i); v.weight[1] = float(i); v.weight[2] = 1;
                vs.push_back(v);
                if (vs.size() >= 3) { uint32_t n = uint32_t(vs.size()); is.push_back(n - 3); is.push_back(n - 2); is.push_back(n - 1); }
            }
    }
    std::vector<uint8_t> o;
    auto put = [&](const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); o.insert(o.end(), q, q + n); };
    auto u32 = [&](uint32_t v) { put(&v, 4); };
    auto str = [&](const std::string& t) { u32(uint32_t(t.size())); put(t.data(), t.size()); };
    put("mesh", 4); u32(5); u32(1); str("zombie_test");
    for (uint32_t f : A::kFormat) u32(f);
    u32(0); for (int i = 0; i < 5; ++i) str("");
    double bounds[6] = {-1, 0, -1, 1, 2, 1}; put(bounds, 48);
    u32(uint32_t(vs.size() * 52)); put(vs.data(), vs.size() * 52);
    u32(uint32_t(is.size() * 4)); put(is.data(), is.size() * 4);
    u32(20);
    for (int i = 0; i < 20; ++i) {
        str(bones[i].n);
        double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, bones[i].t[0], bones[i].t[1], bones[i].t[2]}; put(m, 96);
        int32_t par = bones[i].parent; put(&par, 4); u32(0);
        std::vector<uint8_t> phys(281, 0); put(phys.data(), phys.size());
    }
    u32(2);
    for (const char* pn : {"idle", "attack"}) {
        str(pn); u32(20);
        for (int i = 0; i < 20; ++i) { double m[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, pn[0] == 'a' ? 0.01 : 0.0, 0}; put(m, 96); }
    }
    return std::string(o.begin(), o.end());
}

int main() {
    // ---- tables
    std::set<std::string> ids;
    for (const auto& m : kMaterials) { CHECK(ids.insert(m.id).second); CHECK(m.stack > 0 && m.stack <= 50); CHECK(std::string(m.id).rfind("apoc_", 0) == 0); }
    for (const auto& t : kTools) CHECK(ids.insert(t.id).second);
    for (const auto& g : kGuns) CHECK(ids.insert(g.id).second);
    for (const auto& p : kParts) { CHECK(ids.insert(p.id).second); CHECK(p.cells[0] > 0 && p.cells[1] > 0 && p.cells[2] > 0); }
    for (const auto& x : kExtraItems) { CHECK(ids.insert(x.id).second); CHECK(std::string(x.id).rfind("apoc_", 0) == 0 && x.stack >= 1); }
    for (const char* x : kStockOutputs) { CHECK(std::string(x).rfind("apoc_", 0) != 0); ids.insert(x); }
    CHECK(material("apoc_steel") && !material("nope"));
    CHECK(part_def("apoc_bench_forge") && is_bench(part_def("apoc_bench_forge")) && !is_bench(part_def("apoc_wall_wood")));
    // Every bench kind but Hand has a part.
    for (int b = 1; b < kBenchCount; ++b) {
        bool found = false;
        for (const auto& p : kParts) if (p.kind == PartKind::Bench && int(p.bench) == b) found = true;
        CHECK(found);
    }

    // ---- recipes: inputs exist, outputs exist, every material (bar bunker-only, crops, blueprints) can be made or gathered
    auto recipes = own_recipes();
    std::set<std::string> rids;
    std::set<std::string> made;
    for (const auto& r : recipes) {
        CHECK(rids.insert(r.id).second);
        CHECK(ids.count(r.output));
        CHECK(r.count > 0 && !r.inputs.empty());
        made.insert(r.output);
        for (const auto& in : r.inputs) CHECK(ids.count(in.id) || in.id == "meat" || in.id == "water");
        CHECK(!(r.output == r.inputs[0].id && r.inputs.size() == 1 && r.count <= r.inputs[0].count));   // no free loops
    }
    std::set<std::string> gathered = {"apoc_log", "apoc_stone", "apoc_iron_ore", "apoc_copper_ore", "apoc_coal", "apoc_sand", "apoc_crude_oil",
                                      "apoc_scrap_metal", "apoc_latex", "apoc_aluminium", "apoc_glass", "apoc_rubber", "apoc_plastic", "apoc_copper", "apoc_steel", "apoc_wiring"};
    for (const auto& m : kMaterials) {
        if (m.kind == MatKind::Bunker || m.kind == MatKind::Crop || std::string(m.id) == "apoc_blueprint") continue;
        bool way_in = made.count(m.id) || gathered.count(m.id);
        if (!way_in) std::printf("no way to get %s\n", m.id);
        CHECK(way_in);
    }
    // Every tool, gun and part has a recipe.
    for (const auto& t : kTools) CHECK(made.count(t.id));
    for (const auto& g : kGuns) CHECK(made.count(g.id));
    for (const auto& p : kParts) CHECK(made.count(p.id));
    // The starter loop is reachable with no blueprint: workbench, sawmill, forge, steel.
    for (const char* id : {"apoc_bench_workbench", "apoc_bench_sawmill", "apoc_bench_forge", "apoc_steel", "apoc_pickaxe"}) {
        bool open = false;
        for (const auto& r : recipes) if (r.output == id && !r.blueprint) open = true;
        CHECK(open);
    }

    // ---- auto recipes for stock definitions
    auto stock = fake_stock();
    auto all = all_recipes(stock);
    auto find = [&](const char* id) -> const Recipe* { for (const auto& r : all) if (r.output == id) return &r; return nullptr; };
    CHECK(find("test_engine_small") && find("test_engine_small")->bench == Bench::MachineShop && find("test_engine_small")->quality);
    CHECK(find("test_engine_v8") && find("test_engine_v8")->blueprint);
    CHECK(find("test_seat") && find("test_seat")->bench == Bench::Workbench && !find("test_seat")->blueprint);
    CHECK(find("test_lamp") && find("test_lamp")->bench == Bench::Electronics);
    CHECK(!find("test_sofa"));
    CHECK(!find("test_shirt") && !find("test_beans"));
    CHECK(find("test_ammo_9mm") && find("test_ammo_9mm")->bench == Bench::Gunsmith);
    CHECK(find("test_pistol") && find("test_pistol")->blueprint && find("test_pistol")->quality);
    CHECK(find("test_plate") && find("test_plate")->count == 10 && !find("test_plate")->blueprint);
    CHECK(find("test_jet") && [&] { for (auto& s : find("test_jet")->inputs) if (s.id == "apoc_military_alloy") return true; return false; }());
    // Bigger engines cost more.
    auto total = [](const Recipe* r) { int n = 0; for (auto& s : r->inputs) n += s.count; return n; };
    CHECK(total(find("test_engine_v8")) > total(find("test_engine_small")));
    // Every auto recipe's inputs are our materials.
    for (const auto& r : all) if (r.stock) for (const auto& in : r.inputs) CHECK(material(in.id) != nullptr);

    // ---- crafting plan
    {
        const Recipe* steel = nullptr;
        for (const auto& r : recipes) if (r.id == "apoc_steel") steel = &r;
        assert(steel);
        std::vector<Have> have = {{"apoc_iron_ore", "ammo_box", 1, 10}, {"apoc_iron_ore", "ammo_box", 3, 11}, {"apoc_coal", "ammo_box", 5, 12}};
        std::vector<Take> take; std::vector<Stack> missing;
        CHECK(plan_craft(*steel, have, take, missing));
        CHECK(take.size() == 3 && take[0].item_id == 10 && take[0].count == 1 && take[1].item_id == 11 && take[1].count == 1);
        CHECK(!plan_craft(*steel, have, take, missing, 3) && missing.size() == 1 && missing[0].id == "apoc_iron_ore" && missing[0].count == 2);
        CHECK(count_of(have, "apoc_iron_ore") == 4);
        // Family inputs.
        CHECK(input_matches("meat", "raw_meat_deer", "food") && !input_matches("meat", "cooked_meat", "food"));
        CHECK(input_matches("water", "water_bottle", "drink_bottle") && !input_matches("water", "apoc_clean_water", "ammo_box"));
    }

    // ---- blueprints
    {
        Knowledge k;
        int i = study_pick(all, k, 1, 42);
        CHECK(i >= 0 && all[i].blueprint && all[i].tier <= 2);
        std::set<std::string> learned;
        for (int n = 0; n < 2000; ++n) { int j = study_pick(all, k, 5, n); if (j < 0) break; k.known.insert(all[j].id); learned.insert(all[j].id); }
        CHECK(study_pick(all, k, 5, 7) == -1);
        for (const auto& r : all) CHECK(k.knows(r));
    }

    // ---- quality and wear
    {
        int fine_lo = 0, fine_hi = 0;
        for (int n = 0; n < 4000; ++n) {
            fine_lo += roll_crafted(n, Bench::MachineShop, 0) >= Quality::Fine;
            fine_hi += roll_crafted(n, Bench::MachineShop, 25) >= Quality::Fine;
        }
        CHECK(fine_hi > fine_lo * 2);
        int junk = 0;
        for (int n = 0; n < 4000; ++n) junk += roll_found(n, false) <= Quality::Worn;
        CHECK(junk > 3000);   // found loot is mostly junk or worn
        Wear w; w.quality = Quality::Standard;
        for (int s = 0; s < 60 * 3600; s += 10) wear_tick(w, 10, 1.0, 0.0);
        CHECK(w.condition < 5 && w.condition >= 0);
        Wear easy; for (int s = 0; s < 60 * 3600; s += 10) wear_tick(easy, 10, 0.3, 0.0);
        CHECK(easy.condition > 40);
        CHECK(failure_chance(Wear{}, 1, 1) == 0);
        Wear bad; bad.condition = 10; bad.quality = Quality::Junk;
        CHECK(failure_chance(bad, 1, 1) > failure_chance(Wear{Quality::Military, 10, 100, 0, 0}, 1, 1));
        CHECK(wear_power(bad) < 0.9);
        Wear r = bad; repair(r);
        CHECK(r.condition == 100 && r.top == 95 && r.repairs == 1);
        CHECK(!repair_cost(bad, true).empty() && repair_cost(Wear{}, true).empty());
    }

    // ---- APOC_WEAR: real wear on stock mechanical parts
    {
        CHECK(wear_kind("engine") == WearKind::Engine && wear_kind("jet_engine_combustion") == WearKind::Engine);
        CHECK(wear_kind("gearbox") == WearKind::Gearbox && wear_kind("gearbox_b") == WearKind::Gearbox && wear_kind("differential_gearbox") == WearKind::Differential);
        CHECK(wear_kind("roller_wheel_fixed_small") == WearKind::Wheel && wear_kind("wheel") == WearKind::Wheel && wear_kind("battery") == WearKind::Battery);
        CHECK(wear_kind("alternator") == WearKind::Alternator && wear_kind("gas_pump_centrifugal") == WearKind::Turbo && wear_kind("liquid_pump") == WearKind::Pump);
        CHECK(wear_kind("seat") == WearKind::None && wear_kind("gas_tank") == WearKind::None);
        auto at = [](Quality q, double condition) { Wear w; w.quality = q; w.condition = condition; return w; };
        // New Standard: full power, no misfires, no slip, full battery.
        WearFx n = wear_fx(at(Quality::Standard, 100), WearKind::Engine);
        CHECK(std::fabs(n.power - 1) < 1e-9 && n.misfire_rate == 0 && n.stall_rate == 0);
        CHECK(wear_fx(at(Quality::Standard, 100), WearKind::Gearbox).slip == 0 && wear_fx(at(Quality::Standard, 100), WearKind::Battery).capacity == 1);
        // Nate's numbers: 100% wear = 60% power, about 5% of the time misfiring (Standard).
        WearFx dead = wear_fx(at(Quality::Standard, 0), WearKind::Engine);
        CHECK(std::fabs(dead.power - 0.6) < 1e-9);
        CHECK(std::fabs(dead.misfire_rate * kMisfireSeconds - 0.05) < 1e-9 && dead.stall_rate > 0 && dead.stall_rate < 0.01);
        // Power falls steadily with wear; misfires only past 30%; stalls only past 85%.
        double last = 2;
        for (int c = 100; c >= 0; c -= 10) { double p = wear_fx(at(Quality::Standard, c), WearKind::Engine).power; CHECK(p < last + 1e-12); last = p; }
        CHECK(wear_fx(at(Quality::Standard, 71), WearKind::Engine).misfire_rate == 0 && wear_fx(at(Quality::Standard, 60), WearKind::Engine).misfire_rate > 0);
        CHECK(wear_fx(at(Quality::Standard, 20), WearKind::Engine).stall_rate == 0 && wear_fx(at(Quality::Standard, 10), WearKind::Engine).stall_rate > 0);
        // Grades: a few percent of power each way, and reliability (Military misfires less, Junk more, capped).
        CHECK(wear_fx(at(Quality::Military, 100), WearKind::Engine).power > 1.05 && wear_fx(at(Quality::Junk, 100), WearKind::Engine).power < 0.9);
        CHECK(wear_fx(at(Quality::Military, 0), WearKind::Engine).misfire_rate < dead.misfire_rate && wear_fx(at(Quality::Junk, 0), WearKind::Engine).misfire_rate > dead.misfire_rate);
        CHECK(wear_fx(at(Quality::Junk, 0), WearKind::Engine).misfire_rate * kMisfireSeconds <= 0.08 + 1e-12);
        // Gearbox slip, battery capacity, alternator output at full wear; wheels have no output to scale.
        CHECK(std::fabs(wear_fx(at(Quality::Standard, 0), WearKind::Gearbox).slip - 0.25) < 1e-9);
        CHECK(std::fabs(wear_fx(at(Quality::Standard, 0), WearKind::Battery).capacity - 0.6) < 1e-9);
        CHECK(std::fabs(wear_fx(at(Quality::Standard, 0), WearKind::Alternator).power - 0.6) < 1e-9);
        WearFx wheel = wear_fx(at(Quality::Standard, 0), WearKind::Wheel);
        CHECK(wheel.power == 1 && wheel.slip == 0 && wheel.capacity == 1 && wheel.misfire_rate == 0);
        // Scaling the engine's push: drive is scaled, drag passes, a misfire gives nothing.
        CHECK(std::fabs(scale_gain(1.0, 3.0, 10, 0.6, false) - 2.2) < 1e-9);    // +2 rev/s drive at 60% = +1.2
        CHECK(scale_gain(1.0, 0.5, 10, 0.6, false) == 0.5);                     // slowing: untouched
        CHECK(scale_gain(1.0, 3.0, 10, 0.6, true) == 1.0);                      // misfire: no drive
        CHECK(std::fabs(scale_gain(-1.0, -3.0, -10, 0.5, false) - -2.0) < 1e-9);  // turning backwards: same rule
        CHECK(std::fabs(scale_gain(0, 2, 0, 0.5, false) - 1) < 1e-9);           // from standstill
        CHECK(scale_gain(NAN, 2, 0, 0.5, false) == 2);
        CHECK(std::fabs(slipped_clutch(1.0, 0.25) - 0.75) < 1e-12 && slipped_clutch(0.0, 0.25) == 0 && slipped_clutch(1.0, 5) > 0.09);
        CHECK(battery_cap(90, 100, 0.6) == 60 && battery_cap(40, 100, 0.6) == 40 && battery_cap(90, 0, 0.6) == 90);
        // Battery wear: 500 full cycles from new to worn out (Standard).
        Wear b; for (int i = 0; i < 500; ++i) battery_wear(b, 2.0, 3600);
        CHECK(b.condition < 1 && b.condition >= 0);
        Wear b2; for (int i = 0; i < 250; ++i) battery_wear(b2, 2.0, 3600);
        CHECK(std::fabs(b2.condition - 50) < 1e-6);
        // Wear rates by kind: gearboxes outlast engines; a part that wears slower lasts longer.
        Wear e, g;
        for (int s = 0; s < 30 * 3600; s += 10) { wear_tick(e, 10 * wear_rate(WearKind::Engine), 1.0, 0); wear_tick(g, 10 * wear_rate(WearKind::Gearbox), 1.0, 0); }
        CHECK(g.condition > e.condition && e.condition < 55 && g.condition > 60);
        // Found parts come pre-worn, better at higher tiers, never over the grade's top.
        double lo_sum = 0, hi_sum = 0;
        for (uint64_t r = 0; r < 2000; ++r) {
            double lo = found_condition(Quality::Standard, r, 0), hi = found_condition(Quality::Standard, r, 5);
            CHECK(lo >= 35 - 1e-9 && lo <= 80 + 1e-9 && hi >= 55 - 1e-9 && hi <= 95 + 1e-9);
            CHECK(found_condition(Quality::Junk, r, 5) <= quality_stats(Quality::Junk).top_condition);
            lo_sum += lo; hi_sum += hi;
        }
        CHECK(hi_sum > lo_sum * 1.2);
        // Repairs: scaled to the wear, the right materials per kind, nothing when new.
        Wear half = at(Quality::Standard, 50), most = at(Quality::Standard, 5);
        auto total = [](const std::vector<Stack>& c) { int n = 0; for (const auto& s : c) n += s.count; return n; };
        CHECK(total(repair_cost_for(most, WearKind::Engine)) > total(repair_cost_for(half, WearKind::Engine)));
        CHECK(repair_cost_for(at(Quality::Standard, 100), WearKind::Wheel).empty());
        auto has = [](const std::vector<Stack>& c, const char* id) { for (const auto& s : c) if (s.id == id) return true; return false; };
        CHECK(has(repair_cost_for(half, WearKind::Engine), "apoc_lubricant") && has(repair_cost_for(half, WearKind::Wheel), "apoc_rubber"));
        CHECK(has(repair_cost_for(half, WearKind::Battery), "apoc_copper") && has(repair_cost_for(half, WearKind::Alternator), "apoc_wiring"));
        for (int k = 0; k < int(WearKind::Count); ++k) for (const auto& st : repair_cost_for(half, WearKind(k))) CHECK(material(st.id) != nullptr);
        CHECK(std::string(wear_kind_name(WearKind::Battery)) == "Battery" && std::string(wear_kind_name(WearKind(99))) == "Part");
    }

    // ---- gathering
    {
        int deposits = 0, n = 0;
        for (double x = 0; x < 9600; x += 96) for (double z = 0; z < 9600; z += 96) {
            Deposit d = deposit_at(1234, x + 48, z + 48);
            Deposit c = deposit_at(1234, d.cx ? d.cx : x + 48, d.cz ? d.cz : z + 48);
            ++n;
            if (c.ore != Ore::None && !c.quarry) ++deposits;
        }
        CHECK(deposits > n / 12 && deposits < n / 4);   // about one cell in seven
        CHECK(deposit_at(1, 500, 500).ore == deposit_at(1, 500, 500).ore);   // deterministic
        // quarries: rare, over the whole map, each a real guarded deposit at its centre
        auto all = all_quarries(31368);
        CHECK(all.size() > 200 && all.size() < 1400);   // no land map loaded: the whole rectangle counts
        for (const auto& d : all) { Deposit c = deposit_at(31368, d.cx + 5, d.cz); CHECK(c.quarry && c.ore == d.ore && c.richness > 2.5); }
        // with a land map, only land quarries (one island of tiles)
        {
            LandMap& m = land();
            for (int tx = 140; tx < 170 - 10; ++tx) for (int tz = 100; tz < 120; ++tz) { m.set(tx, tz, 0); m.set(tx, tz, 1); }
            m.loaded = true;
            auto on_land = all_quarries(31368);
            CHECK(!on_land.empty() && on_land.size() < 60);
            for (const auto& d : on_land) CHECK(m.is_land(d.cx, d.cz));
            int tx, tz, t;
            CHECK(LandMap::tile_of(512 * 91 + 256 * 111 + 256, 256 * std::sqrt(3.0) * (111 + 1.0 / 3), tx, tz, t) && tx == 91 && tz == 111 && t == 0);
            CHECK(LandMap::tile_of(512 * 91 + 256 * 111 + 512, 256 * std::sqrt(3.0) * (111 + 2.0 / 3), tx, tz, t) && tx == 91 && tz == 111 && t == 1);
            std::printf("quarries: %d on the whole rectangle, %d on a %d-tile test island\n", int(all.size()), int(on_land.size()), m.land_tiles);
            m = LandMap();
        }
        auto q = quarries_near(31368, 85600, 49880, 6000);
        for (const auto& d : q) { CHECK(d.quarry); CHECK(std::hypot(d.cx - 85600, d.cz - 49880) <= 6000); }
        Deposit iron; iron.ore = Ore::Iron; iron.richness = 1;
        int ore = 0;
        for (int s = 0; s < 1000; ++s) for (auto& st : mine_swing(Tool::Pickaxe, iron, s)) if (st.id == "apoc_iron_ore") ore += st.count;
        CHECK(ore > 300 && ore < 700);
        CHECK(mine_swing(Tool::Axe, iron, 1).empty());
        TreeYield t = tree_size(99);
        CHECK(t.chops >= 4 && t.chops <= 12 && !t.felled.empty());
        CHECK(chop_power(Tool::Chainsaw) > chop_power(Tool::Axe) && chop_power(Tool::Wrench) == 0);
        CHECK(tree_key(5, 10.1, 10.1) == tree_key(5, 10.4, 10.2));
        CHECK(salvage_swing(Tool::Grinder, 1, 10).noise > salvage_swing(Tool::Wrench, 1, 10).noise);
        CHECK(salvage_swing(Tool::Grinder, 1, 0).got.empty());
        CHECK(tool_of("apoc_chainsaw") == Tool::Chainsaw && tool_of("fire_axe") == Tool::Axe && tool_of("crowbar") == Tool::PryBar && tool_of("knife") == Tool::None);
    }

    // ---- loot, farming, body
    {
        Entry eng; eng.part = true; eng.category = "engine"; eng.id = "x";
        CHECK(loot_factor(eng, true) < 1 && loot_factor(eng, false) == 1);
        Plot p; p.crop = "apoc_potato"; p.water = 3;
        for (int d = 0; d < 34; ++d) plot_tick(p, 0.1, false);
        CHECK(p.grown >= 1 && !p.dead && harvest(p) == 6);
        Plot dry; dry.crop = "apoc_corn";
        for (int d = 0; d < 40; ++d) plot_tick(dry, 0.1, false);
        CHECK(dry.dead && harvest(dry) == 0);
        CHECK(sickness_chance("raw_meat", "food") > 0 && sickness_chance("apoc_cooked_meat", "ammo_box") == 0);
        CHECK(body_profile(true).cold < 1 && body_profile(false).cold == 1);
    }

    // ---- JSON entries
    {
        const std::string box = "{\"id\": \"test_box\", \"name\": \"Test\", \"class\": \"ammo_box\", \"gun_magazine_capacity\": 30, \"loot_group\": \"ammo\"}";
        std::string m = material_entry(box, kMaterials[0]);
        assetjson::Value v = assetjson::Parser(m).parse();
        CHECK(v.get("id").text == "apoc_log" && v.get("class").text == "ammo_box" && v.get("gun_magazine_capacity").number == 10);
        CHECK(v.get("loot_group").text == "construction");
        std::string p = "{\n  \"definitions\": [\n" + part_entry(kParts[0], "meshes/components/x.mesh") + "\n  ]\n}";
        assetjson::Value pv = assetjson::Parser(p).parse();
        CHECK(pv.get("definitions").array.size() == 1 && pv.get("definitions").array[0].get("class").text == "compass_sensor");
        CHECK(clone_entry("not json", {}).empty());
        CHECK(quoted("a\"b") == "\"a\\\"b\"");
    }

    // ---- save round trip
    {
        WorldState w;
        w.overhaul = false; w.day = 12;
        w.knowledge.known = {"apoc_gen_coal", "test_engine_v8"};
        w.knowledge.crafted["apoc_steel"] = 7;
        w.trees[123] = {123, 5, 9};
        w.salvage_used["veh_4"] = 30;
        w.wear["veh_4/eng_2"] = Wear{Quality::Fine, 55.5, 95, 1, 3.25};
        w.plots["p1"] = Plot{"apoc_wheat", 4.5, 1.25, 0.5, false};
        w.fuel["g1"] = 300;
        w.quarries_guarded.insert("12,-4");
        WorldState r = load_text(save_text(w));
        CHECK(!r.overhaul && r.day == 12 && r.knowledge.known.size() == 2 && r.knowledge.crafted["apoc_steel"] == 7);
        CHECK(r.trees[123].chops == 5 && r.trees[123].felled_day == 9 && r.salvage_used["veh_4"] == 30);
        CHECK(r.wear["veh_4/eng_2"].quality == Quality::Fine && std::abs(r.wear["veh_4/eng_2"].condition - 55.5) < 1e-6);
        CHECK(r.plots["p1"].crop == "apoc_wheat" && std::abs(r.plots["p1"].grown - 0.5) < 1e-6);
        CHECK(r.fuel["g1"] == 300 && r.quarries_guarded.count("12,-4"));
        CHECK(load_text("garbage\nwear x 9\n").wear.empty());
    }

    // ---- bench slots, felled trees, look target
    {
        WorldState w;
        TreeState t{77, 8, 3}; t.x = 10.25; t.z = -4.5; t.spot = true;
        w.trees[77] = t;
        w.trees[78] = {78, 2, 0};
        w.stores["v1/c2"].in = {{"apoc_iron_ore", 4}, {"apoc_coal", 1}};
        w.stores["v1/c2"].out = {{"apoc_steel", 2}};
        w.stores["v9/c9"];   // empty: not saved
        WorldState r = load_text(save_text(w));
        CHECK(r.trees[77].spot && std::abs(r.trees[77].x - 10.25) < 0.01 && std::abs(r.trees[77].z + 4.5) < 0.01 && r.trees[77].felled_day == 3);
        CHECK(!r.trees[78].spot && r.trees[78].chops == 2);
        CHECK(r.stores.size() == 1 && r.stores["v1/c2"].in.size() == 2 && r.stores["v1/c2"].in[0].count == 4 && r.stores["v1/c2"].out[0].id == "apoc_steel");
        CHECK(load_text("tree 5 1 2\n").trees[5].felled_day == 2 && !load_text("tree 5 1 2\n").trees[5].spot);   // old files still load
        CHECK(load_text("store k - -\n").stores["k"].in.empty());
        // felled spots: only felled, not grown back, with a position
        auto sp = felled_spots(r, 4);
        CHECK(sp.size() == 1 && std::abs(sp[0].x - 10.25) < 0.01);
        CHECK(felled_spots(r, 3 + kTreeRegrowDays).empty());
        std::vector<Spot> pos = {{0, 0}, {11, -4}, {10.5, -4.4}, {30, 30}};
        auto hit = felled_hits(pos, {{10.25, -4.5}, {10.3, -4.5}, {100, 100}});
        CHECK(hit.size() == 1 && hit[0] == 2);
        CHECK(felled_hits(pos, {{5, 5}}).empty());
        CHECK(nearest_spots({{0, 0}, {50, 0}, {1, 1}, {-30, 2}}, 0, 0, 2).size() == 2);
        auto box = spots_in_box({{0, 0}, {10, 10}, {-3, 5}, {23, 0}}, 0, 0, 20, 20, 2);
        CHECK(box.size() == 2 && box[0] == 0 && box[1] == 1);
        CHECK(spots_in_box({{0, 0}}, 5, 5, 1, 1, 10).empty());   // an empty (inverted) box holds nothing
        CHECK(!tree_sunk(250) && !tree_sunk(-50) && tree_sunk(kTreeSunkY) && tree_sunk(kTreeSunkY - 500));
        // slots
        std::vector<Stack> sl;
        CHECK(slots_add(sl, "a", 5) == 5 && slots_add(sl, "a", 3) == 3 && sl.size() == 1 && sl[0].count == 8);
        CHECK(slots_add(sl, "b", 1) == 1 && slots_add(sl, "c", 1) == 1 && slots_add(sl, "d", 1) == 1 && slots_add(sl, "e", 1) == 0 && sl.size() == size_t(kBenchSlots));
        CHECK(slots_add(sl, "a", 2) == 2 && sl[0].count == 10);
        CHECK(slots_take(sl, 0, 4) == 4 && sl[0].count == 6 && slots_take(sl, 0, 99) == 6 && sl.size() == 3 && sl[0].id == "b");
        CHECK(slots_take(sl, 7, 1) == 0 && slots_add(sl, "", 1) == 0);
        std::vector<Stack> st = {{"apoc_iron_ore", 3}, {"apoc_coal", 2}};
        auto h = slot_haves(st);
        CHECK(h.size() == 2 && slot_of_item_id(h[1].item_id) == 1 && slot_of_item_id(42) == -1);
        Recipe rr; rr.inputs = {{"apoc_iron_ore", 2}, {"apoc_coal", 1}}; rr.bench = Bench::Forge;
        std::vector<Take> tk; std::vector<Stack> miss;
        h.push_back({"apoc_iron_ore", "ammo_box", 5, 900});
        CHECK(plan_craft(rr, h, tk, miss) && tk.size() == 2);
        int from_slots = 0; for (auto& x : tk) if (slot_of_item_id(x.item_id) >= 0) ++from_slots;
        CHECK(from_slots == 2);   // smaller slot stacks go first
        auto all = [](const Recipe&) { return true; };
        CHECK(bench_accepts({rr}, Bench::Forge, "apoc_coal", all) && !bench_accepts({rr}, Bench::Forge, "apoc_steel", all) && !bench_accepts({rr}, Bench::Stove, "apoc_coal", all));
        // look target
        std::vector<Target> tg = {{0, 1, 3, 0.8}, {0, 1, 1.5, 0.8}, {3, 1, 3, 0.8}, {0, 1, -2, 0.8}};
        double eye[3] = {0, 1.6, 0}, fwd[3] = {0, 0, 1}, back[3] = {0, 0, -1}, side[3] = {1, 0, 0};
        CHECK(pick_target(tg, eye, fwd) == 1);
        CHECK(pick_target(tg, eye, back) == 3);
        CHECK(pick_target(tg, eye, side) == -1);
        CHECK(part_radius(*part_def("apoc_bench_forge")) > 0.6 && part_radius(*part_def("apoc_bench_forge")) < 2);
    }


    // ---- wire format
    {
        Screen s; s.title = "Workshop"; s.status = "Made 1 x Steel"; s.footer = "K closes";
        s.tabs.push_back({"Forge", {{"Steel", "2 Iron Ore, 1 Coal", "Craft", Act::Craft, 31, 1, true, "apoc_steel"}, {"Glass\tx", "no", "", Act::None, 0, 0, false, ""}}});
        s.tabs.push_back({"Blueprints", {}});
        Screen r;
        CHECK(decode_screen(encode_screen(s), r));
        CHECK(r.tabs.size() == 2 && r.tabs[0].rows.size() == 2 && r.tabs[0].rows[0].act == Act::Craft && r.tabs[0].rows[0].a == 31);
        CHECK(r.tabs[0].rows[1].label == "Glass x" && !r.tabs[0].rows[1].enabled && r.status == "Made 1 x Steel");
        CHECK(!decode_screen("junk", r));
        Request q; q.act = Act::Scrap; q.a = 77; q.b = -1; q.open = true; q.yaw = 1.5f;
        Request q2;
        CHECK(decode_request(encode_request(q), q2) && q2.act == Act::Scrap && q2.a == 77 && q2.b == -1 && q2.open);
        CHECK(!decode_request("APOC1 Q 99 0 0 0 0", q2) && !decode_request("hello", q2));
        q.panel = true; q.pa = 12; q.pb = -3; q.act = Act::TakeOut;
        CHECK(decode_request(encode_request(q), q2) && q2.panel && q2.pa == 12 && q2.pb == -3 && q2.act == Act::TakeOut);
        CHECK(decode_request("APOC1 Q 1 4 5 1 0.5", q2) && q2.act == Act::Craft && q2.a == 4 && !q2.panel);   // an older joiner
        Screen ps; ps.target = "Forge"; ps.ta = 3; ps.tb = 44; ps.panel = true; ps.has_felled = true; ps.felled = {{1.5, -2.25}, {300, 4}};
        ps.tabs.push_back({"Forge", {{"Fuel", "8 min", "Add fuel", Act::Fuel, 3, 44, true, "apoc_coal"}}});
        Screen pr;
        CHECK(decode_screen(encode_screen(ps), pr) && pr.target == "Forge" && pr.ta == 3 && pr.tb == 44 && pr.panel && pr.has_felled && pr.felled.size() == 2 &&
              std::abs(pr.felled[0].z + 2.25) < 0.01);
        Screen plain; plain.title = "x"; plain.tabs.push_back({"A", {}});
        CHECK(decode_screen(encode_screen(plain), pr) && pr.target.empty() && !pr.panel && !pr.has_felled);
        DayClock c;
        for (double t : {0.5, 0.8, 0.95, 0.02, 0.3, 0.99, 0.01}) c.step(t);
        CHECK(c.days == 2);
    }

    // ---- fuel
    CHECK(fuel_seconds("apoc_coal", Fuel::Coal) > 0 && fuel_seconds("apoc_log", Fuel::Coal) == 0 && fuel_seconds("apoc_diesel", Fuel::Diesel) > 0);
    CHECK(bench_fuel_seconds("apoc_log") > 0 && bench_fuel_seconds("apoc_steel") == 0);

    {   // melee feel: every tool and weapon has a row, values in range, the pose matches the template class
        std::set<std::string> seen;
        CHECK(kMeleeCount == kToolCount);
        for (const auto& t : kTools) {
            const MeleeDef* m = melee_def(t.id);
            CHECK(m && seen.insert(t.id).second);
            if (!m) continue;
            CHECK(m->damage >= kMinDamage && m->damage <= kMaxDamage);
            CHECK(m->reach >= kMinReach && m->reach <= kMaxReach && melee_reach(*m) == m->reach);
            CHECK(m->speed >= kMinSpeed && m->speed <= kMaxSpeed);
            CHECK(m->pose == pose_of_class(t.template_class));
            CHECK(stock_melee_damage(t.template_class) > 0);
            CHECK(melee_index(t.id) >= 0 && &kMelee[melee_index(t.id)] == m);
        }
        CHECK(!melee_def("apoc_steel") && !melee_def("melee_axe") && melee_index("nope") == -1);
        // Each item its own numbers: no two rows share damage, reach and speed all at once.
        for (int i = 0; i < kMeleeCount; ++i)
            for (int j = i + 1; j < kMeleeCount; ++j)
                CHECK(!(kMelee[i].damage == kMelee[j].damage && kMelee[i].reach == kMelee[j].reach && kMelee[i].speed == kMelee[j].speed));
        // The spear reaches clearly furthest (2.6 to 3 m), the sledge hits hardest and swings slowest.
        const MeleeDef* spear = melee_def("apoc_spear");
        CHECK(spear && spear->reach >= 2.6 && spear->reach <= 3.0);
        for (const auto& m : kMelee) if (spear && &m != spear) CHECK(m.reach + 0.5 <= spear->reach);
        const MeleeDef* sledge = melee_def("apoc_sledgehammer");
        for (const auto& m : kMelee) if (sledge && &m != sledge) CHECK(m.damage < sledge->damage && m.speed > sledge->speed);
        // Damage scaling: the class's own number becomes ours; the secondary swing keeps its ratio; junk passes.
        const MeleeDef& sp = *melee_def("apoc_spear");
        CHECK(std::fabs(melee_damage(sp, "melee_machete", 0.55) - sp.damage) < 1e-12);
        CHECK(std::fabs(melee_damage(sp, "melee_machete", 1.10) - 2 * sp.damage) < 1e-12);
        CHECK(std::fabs(melee_damage(*melee_def("apoc_wrench_set"), "melee_knife", 0.35) - 0.30) < 1e-12);
        CHECK(std::fabs(melee_damage(*melee_def("apoc_sledgehammer"), "melee_axe", 0.75) - 0.95) < 1e-12);
        CHECK(melee_damage(sp, "gun_pistol", 0.55) == 0.55 && melee_damage(sp, "melee_axe", 0) == 0 && melee_damage(sp, "melee_axe", -1) == -1);
        CHECK(std::isnan(melee_damage(sp, "melee_axe", std::nan(""))));
        MeleeDef wild{"x", 9, 9, 9, Pose::OneHanded};
        CHECK(std::fabs(melee_damage(wild, "melee_knife", 0.35) - kMaxDamage) < 1e-12 && melee_reach(wild) == kMaxReach && melee_speed(wild, 1) == kMaxSpeed);
        CHECK(std::fabs(melee_speed(*sledge, 2.0) - 1.3) < 1e-12 && melee_speed(*sledge, 0) == 0);
        CHECK(pose_of_class("melee_axe") == Pose::TwoHandedChop && pose_of_class("melee_knife") == Pose::OneHanded);
    }
    {   // held poses and swings: the matrix maths, the table, the swing phase, the pose, the left hand
        auto near = [](double a, double b, double eps = 1e-9) { return std::fabs(a - b) <= eps; };
        auto same = [&](const PoseMat& a, const PoseMat& b, double eps = 1e-9) {
            for (int j = 0; j < 3; ++j) for (int i = 0; i < 3; ++i) if (!near(a.c[j][i], b.c[j][i], eps)) return false;
            for (int i = 0; i < 3; ++i) if (!near(a.t[i], b.t[i], eps)) return false;
            return true;
        };
        auto rot_y = [](double a, const double t[3]) { PoseMat m{{{std::cos(a), 0, -std::sin(a)}, {0, 1, 0}, {std::sin(a), 0, std::cos(a)}}, {t[0], t[1], t[2]}}; return m; };
        auto rot_x = [](double a) { PoseMat m{{{1, 0, 0}, {0, std::cos(a), std::sin(a)}, {0, -std::sin(a), std::cos(a)}}, {0, 0, 0}}; return m; };
        // maths: identity, a after b, the inverse, what counts as rigid
        const double t0[3] = {0.18, 1.24, 0.37};
        PoseMat a = pose_mul(rot_y(0.3, t0), rot_x(0.4)), inv;
        CHECK(same(pose_mul(a, pose_identity()), a) && same(pose_mul(pose_identity(), a), a));
        const double p[3] = {0.1, -0.2, 0.3};
        double ab[3], b1[3], b2[3];
        pose_apply(pose_mul(a, rot_x(0.7)), p, ab); pose_apply(rot_x(0.7), p, b1); pose_apply(a, b1, b2);
        CHECK(near(ab[0], b2[0]) && near(ab[1], b2[1]) && near(ab[2], b2[2]));
        CHECK(pose_inverse(a, inv) && same(pose_mul(a, inv), pose_identity(), 1e-12) && same(pose_mul(inv, a), pose_identity(), 1e-12));
        PoseMat scaled = a; for (auto& c : scaled.c) for (double& x : c) x *= 2;
        CHECK(pose_inverse(scaled, inv) && same(pose_mul(scaled, inv), pose_identity(), 1e-12));
        PoseMat mirror = a; for (double& x : mirror.c[0]) x = -x;
        PoseMat flat{};   // all zero: singular
        CHECK(pose_rigid(a) && !pose_rigid(scaled) && !pose_rigid(mirror) && !pose_inverse(flat, inv));
        PoseMat junk = a; junk.t[1] = std::nan("");
        CHECK(!pose_finite(junk) && !pose_rigid(junk) && !pose_inverse(junk, inv));

        // the table: every tool and weapon its own swing, keys inside the clamps, two hands where wanted
        CHECK(kSwingCount == kMeleeCount);
        std::set<int> kinds;
        for (const auto& t : kTools) {
            const SwingDef* s = swing_def(t.id);
            CHECK(s && swing_index(t.id) >= 0 && &kSwings[swing_index(t.id)] == s);
            if (!s) continue;
            CHECK(kinds.insert(int(s->swing)).second);
            for (const SwingKey* k : {&s->rest, &s->windup, &s->impact}) {
                SwingKey c = clamp_key(*k);
                CHECK(std::memcmp(&c, k, sizeof c) == 0);   // authored inside the limits, so nothing is cut
            }
            CHECK(s->recoil >= 0 && s->recoil <= 1 && s->shake_idle >= 0 && s->shake_swing <= kPoseMaxShake && s->left_hand >= 0 && s->left_hand <= 0.6);
            CHECK(s->impact.off[2] > s->windup.off[2]);                         // every strike goes forward
            bool axe = std::string(t.template_class) == "melee_axe";
            CHECK(!(axe && s->left_hand > 0));                                   // the axe has its own left hand
        }
        for (const char* two : {"apoc_spear", "apoc_chainsaw", "apoc_angle_grinder", "apoc_cutting_torch"}) CHECK(swing_def(two) && swing_def(two)->left_hand > 0);
        for (const char* one : {"apoc_wrench_set", "apoc_pry_bar", "apoc_pipe_club", "apoc_cleaver"}) CHECK(swing_def(one) && swing_def(one)->left_hand == 0);
        const SwingDef& spear = *swing_def("apoc_spear");
        const SwingDef& sledge = *swing_def("apoc_sledgehammer");
        const SwingDef& saw = *swing_def("apoc_chainsaw");
        CHECK(std::fabs(spear.impact.elev) < 0.2 && std::fabs(spear.rest.elev) < 0.2 && spear.impact.off[2] - spear.windup.off[2] >= 0.4);   // level thrust
        CHECK(sledge.windup.elev > 1.6 && sledge.impact.elev < -0.3 && sledge.windup.off[1] > 0.25);   // over the head, then down
        CHECK(std::fabs(saw.rest.elev) < 0.1 && saw.shake_idle > 0 && saw.shake_swing > saw.shake_idle && !swing_def("apoc_steel"));

        // the phase: idle 0, each state a quarter, junk -1
        CHECK(swing_phase(0, 0.7) == 0 && swing_phase(1, 0.5) == 0.5 && swing_phase(2, 0.25) == 1.25 && swing_phase(4, 1) == 4);
        CHECK(swing_phase(3, 7) == 3 && swing_phase(1, -2) == 0 && swing_phase(5, 0) == -1 && swing_phase(-1, 0) == -1 && swing_phase(2, std::nan("")) == -1);
        // the keys: the authored poses at the ends of each part, no jumps between parts
        auto key_eq = [&](const SwingKey& x, const SwingKey& y, double eps) {
            return near(x.off[0], y.off[0], eps) && near(x.off[1], y.off[1], eps) && near(x.off[2], y.off[2], eps) && near(x.elev, y.elev, eps) && near(x.azim, y.azim, eps) && near(x.roll, y.roll, eps);
        };
        for (const auto& s : kSwings) {
            SwingDef still = s; still.shake_idle = still.shake_swing = 0;
            CHECK(key_eq(swing_key(still, 0), s.rest, 1e-12) && key_eq(swing_key(still, 1), s.windup, 1e-12) && key_eq(swing_key(still, 2), s.impact, 1e-12));
            CHECK(key_eq(swing_key(still, 3), s.impact, 1e-9) && key_eq(swing_key(still, 4), s.rest, 1e-12));
            for (double edge : {1.0, 2.0, 3.0}) CHECK(key_eq(swing_key(still, edge - 1e-7), swing_key(still, edge + 1e-7), 1e-4));
            CHECK(key_eq(swing_key(still, 1e-7), s.rest, 1e-4) && key_eq(swing_key(still, 4 - 1e-7), s.rest, 1e-4));
        }
        // the buzz: only where asked, small, and it moves
        double lo = 1, hi = -1;
        for (int i = 0; i < 200; ++i) { double x = swing_key(saw, 0, i * 0.0013).off[0] - saw.rest.off[0]; lo = std::min(lo, x); hi = std::max(hi, x); }
        CHECK(hi - lo > saw.shake_idle && hi <= saw.shake_idle + 1e-12 && lo >= -saw.shake_idle - 1e-12);
        CHECK(key_eq(swing_key(spear, 0, 12.345), spear.rest, 1e-12));
        // clamps: nothing flies off
        SwingKey wild{{9, -9, 9}, 9, -9, 99};
        SwingKey c = clamp_key(wild);
        CHECK(std::sqrt(c.off[0] * c.off[0] + c.off[1] * c.off[1] + c.off[2] * c.off[2]) <= kPoseMaxReach + 1e-12 && c.elev == kPoseMaxElev && c.azim == -kPoseMaxAzim && c.roll <= 3.2);
        SwingKey nan_key{{std::nan(""), 0, 0}, std::nan(""), 0, 0};
        c = clamp_key(nan_key);
        CHECK(c.off[0] == 0 && c.elev == 0);

        // the pose: a stock-like rest (shoulder twisted 0.3, tilted 0.4, a mesh_transform turned about y)
        const double sh[3] = {0.18, 1.24, 0.37}, zero[3] = {0, 0, 0};
        PoseMat mesh = rot_y(3.14159265358979, zero); mesh.t[2] = 0.02;
        PoseMat grip_frame = pose_mul(rot_y(0.3, sh), rot_x(0.4));
        PoseMat rest = pose_mul(grip_frame, mesh);
        PoseFrame f = body_frame(grip_frame);
        CHECK(near(f.fwd[0], std::sin(0.3), 1e-12) && near(f.fwd[2], std::cos(0.3), 1e-12) && f.fwd[1] == 0 && near(f.right[0], std::cos(0.3), 1e-12) && near(f.right[2], -std::sin(0.3), 1e-12));
        PoseMat up_frame = rot_x(-1.5707963267949);   // z straight up: the model's own axes
        PoseFrame f0 = body_frame(up_frame);
        CHECK(f0.fwd[2] == 1 && f0.right[0] == 1);
        const double grip[3] = {0.01, 0.0, 0.06};
        auto check_pose = [&](const SwingKey& k) {
            PoseMat out;
            if (!held_pose(rest, &mesh, grip, k, out)) return false;
            SwingKey kk = clamp_key(k);
            bool ok = pose_rigid(out, 1e-9);
            double q0[3], q1[3];
            pose_apply(rest, grip, q0); pose_apply(out, grip, q1);
            double want[3];
            for (int i = 0; i < 3; ++i) want[i] = q0[i] + f.right[i] * kk.off[0] + f.up[i] * kk.off[1] + f.fwd[i] * kk.off[2];
            for (int i = 0; i < 3; ++i) ok = ok && near(q1[i], want[i], 1e-9);   // the grip lands where the key says
            double d[3] = {std::cos(kk.elev) * std::sin(kk.azim), std::sin(kk.elev), std::cos(kk.elev) * std::cos(kk.azim)};
            for (int i = 0; i < 3; ++i) ok = ok && near(-out.c[2][i], f.right[i] * d[0] + f.up[i] * d[1] + f.fwd[i] * d[2], 1e-9);   // head
            return ok;
        };
        for (const auto& s : kSwings) for (double ph : {0.0, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5}) CHECK(check_pose(swing_key(s, ph, 1.0)));
        CHECK(check_pose(wild));
        PoseMat level;
        CHECK(held_pose(rest, &mesh, grip, SwingKey{{0, 0, 0}, 0, 0, 0}, level));
        CHECK(near(level.c[0][1], -1, 1e-9));   // no roll: the profile's top (mesh -x) points up
        PoseMat rolled;
        CHECK(held_pose(rest, &mesh, grip, SwingKey{{0, 0, 0}, 0, 0, 1.5707963267949}, rolled));
        CHECK(near(-rolled.c[0][0], f.right[0], 1e-9) && near(-rolled.c[0][2], f.right[2], 1e-9));   // rolled right
        PoseMat back;   // past straight up, the head tips back over the shoulder
        CHECK(held_pose(rest, &mesh, grip, SwingKey{{0, 0, 0}, 2.1, 0, 0}, back));
        CHECK(-back.c[2][1] > 0.8 && (-back.c[2][0] * f.fwd[0] - back.c[2][2] * f.fwd[2]) < -0.4);
        // a scaled mesh keeps its scale; bad inputs leave the stock pose
        PoseMat big_mesh = mesh; for (auto& col : big_mesh.c) for (double& x : col) x *= 1.5;
        PoseMat big_rest = pose_mul(grip_frame, big_mesh), big_out;
        CHECK(held_pose(big_rest, &big_mesh, grip, spear.impact, big_out));
        for (int j = 0; j < 3; ++j) CHECK(near(std::sqrt(big_out.c[j][0] * big_out.c[j][0] + big_out.c[j][1] * big_out.c[j][1] + big_out.c[j][2] * big_out.c[j][2]), 1.5, 1e-9));
        PoseMat out;
        CHECK(held_pose(rest, nullptr, grip, spear.rest, out) && held_pose(rest, &mesh, nullptr, spear.rest, out));
        CHECK(!held_pose(junk, &mesh, grip, spear.rest, out) && !held_pose(mirror, &mesh, grip, spear.rest, out) && !held_pose(flat, &mesh, grip, spear.rest, out));
        PoseMat sheared = rest; sheared.c[0][1] += 0.3;
        CHECK(!held_pose(sheared, &mesh, grip, spear.rest, out));
        const double far_grip[3] = {5, 0, 0};   // a nonsense hand place: the mesh origin instead
        CHECK(held_pose(rest, &mesh, far_grip, spear.rest, out) && held_pose(rest, &flat, far_grip, spear.rest, out));

        // what held_pose leans on: fit_to_stock turns a tool's head (+x drawn) to mesh -z and its profile top (+y
        // drawn) to mesh -x, without a mirror
        {
            anylaser::MeshBuilder mb;
            const uint8_t col[3] = {0, 0, 0};
            mb.vertex(1, 0, 0, 0, 0, 0, col); mb.vertex(0, 1, 0, 0, 0, 0, col); mb.vertex(0, 0, 1, 0, 0, 0, col); mb.vertex(0, 0, 0, 0, 0, 0, col);
            const double slo[3] = {-1, -1, -1}, shi[3] = {1, 1, 1};
            anyapocalypse::looks::fit_to_stock(mb, anyapocalypse::looks::Fit::HandleFirst, slo, shi);
            double dz = mb.verts[3].pos[2];   // the fit's shift along z
            auto at = [&](int v, double x, double y, double z) { return near(mb.verts[v].pos[0], x, 1e-6) && near(mb.verts[v].pos[1], y, 1e-6) && near(mb.verts[v].pos[2] - dz, z, 1e-6); };
            CHECK(at(0, 0, 0, -1) && at(1, -1, 0, 0) && at(2, 0, 1, 0));   // head -z, top -x, thin side +y = (-z) x (-x)
        }
        // the left hand: the donor's left pose onto our handle, toward the head
        std::string ours = R"({"id": "apoc_spear", "class": "melee_machete", "handheld": {"mesh_transform": {"t": [0, 0, 0]}, "poses_primary": [{"transform": {"t": [0.01, 0.02, 0.10]}, "pose": "knife"}], "poses_secondary": []}})";
        std::string donor = R"({"id": "axe", "class": "melee_axe", "handheld": {"is_two_handed": true, "poses_primary": [{"transform": {"t": [0, 0, 0.2]}}], "poses_secondary": [{"id": "l", "transform": {"m": [1, 0, 0, 0, 0, 1, 0, -1, 0], "t": [0.03, -0.01, 0.5]}, "pose": "large_cylinder"}]}})";
        std::string two = with_second_hand(ours, donor, 0.4);
        CHECK(!two.empty() && two.find("\"is_two_handed\": true") != std::string::npos && two.find("[1, 0, 0, 0, 0, 1, 0, -1, 0]") != std::string::npos);
        CHECK(two.find("[0.0400, 0.0100, -0.3000]") != std::string::npos && two.find("\"large_cylinder\"") != std::string::npos && two.find("\"knife\"") != std::string::npos);
        {
            assetjson::Value v = assetjson::Parser(two).parse();
            CHECK(v.get("handheld").get("poses_secondary").array.size() == 1 && v.get("handheld").get("is_two_handed").kind == 'b' && v.get("id").text == "apoc_spear");
        }
        CHECK(with_second_hand(two, donor, 0.4) == two);   // already two hands: unchanged
        std::string no_key = R"({"id": "x", "handheld": {"poses_primary": [{"transform": {"t": [0, 0, 0]}}]}})";
        std::string added = with_second_hand(no_key, donor, 0.3);
        CHECK(!added.empty() && added.find("poses_secondary") != std::string::npos && added.find("is_two_handed") != std::string::npos);
        CHECK(with_second_hand(ours, R"({"handheld": {"poses_primary": [], "poses_secondary": []}})", 0.4).empty());
        CHECK(with_second_hand("nope", donor, 0.4).empty() && with_second_hand(R"({"id": "x", "handheld": {}})", donor, 0.4).empty());
    }
    {   // APOC_POWER: which parts take a stock electric port, the network sums, the menu row
        const PartDef& shop = *part_def("apoc_bench_machine_shop");
        const PartDef& wb = *part_def("apoc_bench_workbench");
        CHECK(port_types(shop) == 1 && port_types(wb) == 0 && port_types(*part_def("apoc_gen_wood")) == 1 && port_types(*part_def("apoc_fridge")) == 1);
        CHECK(port_types(*part_def("apoc_wall_wood")) == 0 && port_types(*part_def("apoc_bench_forge")) == 0);
        for (const auto& p : kParts) if (p.kind == PartKind::Generator) CHECK(takes_power_cable(p));
        for (const auto& p : kParts) if (power_need(p, nullptr) == Power::Electric) { CHECK(takes_power_cable(p)); CHECK(part_watts(p) > 0); }
        CHECK(part_entry(shop, "m").find("\"mateable_port_types\": 1,") != std::string::npos);
        CHECK(part_entry(wb, "m").find("\"mateable_port_types\": 0,") != std::string::npos);
        CHECK(generator_watts(Fuel::Wood) > 0 && generator_watts(Fuel::Coal) > generator_watts(Fuel::Wood) && generator_watts(Fuel::Diesel) > generator_watts(Fuel::Coal));
        CHECK(generator_watts(Fuel::None) == 0);
        Network n; n.supply = 2500; n.demand = 2000; n.stored = 0; n.capacity = 1000; n.running = 1;
        NetTick t = tick_network(n, 1);
        CHECK(std::fabs(t.battery_delta - 450) < 1e-9 && !t.brownout);            // 500 W spare, 90%
        n.stored = 900;
        CHECK(std::fabs(tick_network(n, 1).battery_delta - 100) < 1e-9);           // capped at the room left
        n.supply = 0; n.running = 0; n.stored = 5000; n.demand = 600;
        t = tick_network(n, 2);
        CHECK(std::fabs(t.battery_delta + 1200) < 1e-9 && !t.brownout);            // drained, enough left
        n.stored = 100;
        t = tick_network(n, 1);
        CHECK(t.brownout && std::fabs(t.battery_delta + 100) < 1e-9);
        CHECK(tick_network(n, 0).battery_delta == 0);
        Network g; g.supply = 2500; g.running = 1; g.generators = 1;
        CHECK(power_state(false, g, 2000, false) == PowerState::NoCable);
        CHECK(power_state(true, g, 2000, false) == PowerState::Connected);
        CHECK(power_state(true, g, 4000, false) == PowerState::Short);              // a fab lab on a wood generator
        g.demand = 2000;
        CHECK(power_state(true, g, 2000, true) == PowerState::Connected);           // its own draw is counted once
        CHECK(power_state(true, g, 2000, false) == PowerState::Short);              // a second machine shop
        g.stored = 2000.0 * 60; g.capacity = 1e6;
        CHECK(power_state(true, g, 2000, false) == PowerState::Connected);          // the battery covers a minute
        Network off; off.generators = 1;
        CHECK(power_state(true, off, 600, false) == PowerState::NoGenerator);
        Network bat; bat.stored = 600.0 * 120; bat.capacity = 1e6;
        CHECK(power_state(true, bat, 600, false) == PowerState::Connected);         // battery only
        bat.stored = 10;
        CHECK(power_state(true, bat, 600, false) == PowerState::NoGenerator);
        CHECK(power_text(PowerState::NoCable, Network{}, 2000, false).first == "Power: no cable");
        CHECK(power_text(PowerState::NoCable, Network{}, 2000, false, "the plug socket low on the back").second.find("the plug socket low on the back") != std::string::npos);
        CHECK(power_text(PowerState::NoCable, Network{}, 2000, true).second.find("2 m") != std::string::npos);   // the fallback's text
        CHECK(power_text(PowerState::NoGenerator, off, 2000, false).first == "Power: no generator running");
        auto con = power_text(PowerState::Connected, g, 2000, false);
        CHECK(con.first == "Power: connected" && con.second.find("2.0 kW") != std::string::npos && con.second.find("kWh") != std::string::npos);
        CHECK(watts_text(600) == "600 W" && watts_text(2500) == "2.5 kW");
    }
    {   // APOC_PORTS: every input and output of our compass-class parts has a face, on the part's boundary and its look
        for (const auto& p : kParts) {
            if (p.kind >= PartKind::Firebox) continue;   // steam and water: their own tests
            auto faces = compass_faces(p);
            int electric = 0;
            for (const auto& f : faces) {
                CHECK(face_on_part(f, p.cells));
                CHECK(!f.node && f.what && std::string(f.what).size() > 8);
                if (f.port == Port::Electric) ++electric;
                CHECK(f.port == Port::Electric);   // no data readout, liquid, gas or shaft on these
            }
            CHECK(electric == (takes_power_cable(p) ? 1 : 0));
            CHECK(port_types(p) == (takes_power_cable(p) ? kPortElectric : 0));
            if (takes_power_cable(p)) CHECK(!electric_face_where(p.id).empty());
            std::string e = part_entry(p, "meshes/components/x.mesh");
            assetjson::Value v;
            bool ok = true;
            try { v = assetjson::Parser(e).parse(); } catch (const std::exception&) { ok = false; }
            CHECK(ok);
            if (!ok) continue;
            int ports = 0, mounts = 0;
            for (const auto& s : v.get("surfaces").array) {
                if (s.get("type").text == "port") {
                    ++ports;
                    CHECK(int(s.get("gender").number) == 2 && s.get("size").array.size() == 2u);
                } else if (s.get("type").text.empty()) {
                    ++mounts;
                    CHECK(int(s.get("dir").number) == 2 && int(s.get("size").array[0].number) == p.cells[0] && int(s.get("size").array[1].number) == p.cells[2]);
                }
            }
            CHECK(ports == int(faces.size()) && mounts == 1);
            CHECK(int(v.get("mateable_port_types").number) == port_types(p));
        }
        // Faces: the cells they cover and the boundary rule, in the stock size order.
        Face f{Port::Electric, "t", 2, 3, 9, 5, 2, 3};
        int lo[3], hi[3];
        face_cells(f, lo, hi);
        CHECK(lo[0] == 2 && hi[0] == 3 && lo[1] == 3 && hi[1] == 5 && lo[2] == 9 && hi[2] == 9);
        Face side{Port::Liquid, "t", 0, 1, 4, 0, 3, 2};
        face_cells(side, lo, hi);
        CHECK(lo[2] == 4 && hi[2] == 6 && lo[1] == 1 && hi[1] == 2);   // dir 0/1: [z, y]
        Face top{Port::Gas, "t", 1, 7, 2, 3, 2, 4};
        face_cells(top, lo, hi);
        CHECK(lo[0] == 1 && hi[0] == 2 && lo[2] == 2 && hi[2] == 5);   // dir 2/3: [x, z]
        int cells[3] = {10, 8, 10};
        CHECK(face_on_part(f, cells) && face_on_part(side, cells) && face_on_part(top, cells));
        Face inside{Port::Electric, "t", 2, 3, 5, 5, 2, 2}, over{Port::Electric, "t", 9, 3, 9, 5, 2, 2};
        CHECK(!face_on_part(inside, cells) && !face_on_part(over, cells));
        CHECK(face_json(f).find("\"size\": [2, 3], \"dir\": 5, \"gender\": 2, \"type\": \"port\"") != std::string::npos);
        CHECK(face_json(Face{Port::Torque, "t", 1, 2, 3, 1}).find("\"id\": \"torque\"") != std::string::npos);
        CHECK(face_json(Face{Port::Gas, "t", 1, 2, 3, 4, 1, 1, true}).find("\"direction\": 4, \"type\": \"gas\"") != std::string::npos);
        CHECK(mate_bits({f, side, top, Face{Port::Torque, "t", 0, 0, 0, 0}, Face{Port::Gas, "t", 0, 0, 0, 0, 1, 1, true}}) == (1 | 4 | 8));
        // The shipped looks draw a port fitting on every face.
        for (const auto& pf : kCompassFaces) {
            const PartDef* p = part_def(pf.id);
            CHECK(p != nullptr);
            if (!p) continue;
            anylaser::MeshBuilder mb;
            CHECK(anyapocalypse::looks::build_bench_picked(mb, p->id, p->cells, 1.0 / 12));
            CHECK(anyapocalypse::looks::look_touches_face(mb, pf.face, 1.0 / 12, -1.0 / 24, 0.003));
            CHECK(!pf.face.fitted);
        }
    }
    {   // APOC_PORTS: the town machines' port faces and the stock definitions patch
        std::set<std::string> powered;
        for (const auto& f : kFurniture) if (f.power == Power::Electric) powered.insert(f.id);
        CHECK(int(powered.size()) == kFurniturePortCount);
        for (const auto& fp : kFurniturePorts) {
            CHECK(powered.count(fp.id) == 1);
            CHECK(face_on_box(fp.face, fp.zone_lo, fp.zone_hi));
            CHECK(fp.face.port == Port::Electric && !fp.face.node && fp.face.a >= 1 && fp.face.b >= 1);
            CHECK(electric_face_where(fp.id) == fp.face.what);
        }
        // Made-up entries in the stock shape (not game data): one with ports already, one without the key, one whose
        // zones don't hold its face, one we don't touch.
        std::string stock = R"({
    "definitions": [
        {
            "id": "fridge_a",
            "class": "inventory",
            "zones": [{"bounds_min": [0, 0, 1], "bounds_max": [7, 20, 7]}],
            "surfaces": [
                {"pos": [0, 0, 1], "size": [8, 6], "dir": 2}
            ],
            "tags_generated": "building,",
            "inventory_ui_grid_size": [4, 6]
        },
        {
            "id": "metal_lathe_a",
            "zones": [{"bounds_min": [2, 0, 1], "bounds_max": [23, 14, 11]}],
            "surfaces": [],
            "mateable_port_types": 2
        },
        {
            "id": "minifridge_a",
            "zones": [{"bounds_min": [1, 0, 3], "bounds_max": [6, 7, 6]}],
            "surfaces": [{"pos": [1, 0, 1], "size": [6, 6], "dir": 2}]
        },
        {"id": "sofa_a", "surfaces": [{"dir": 2}]}
    ]
})";
        std::vector<std::string> patched, skipped;
        std::string out = patch_stock_ports(stock, patched, skipped);
        CHECK(!out.empty() && patched.size() == 2u && skipped.size() == 1u && skipped[0] == "minifridge_a");
        assetjson::Value v;
        bool ok = true;
        try { v = assetjson::Parser(out).parse(); } catch (const std::exception&) { ok = false; }
        CHECK(ok);
        if (ok) {
            const auto& d = v.get("definitions").array;
            CHECK(d.size() == 4u);
            CHECK(int(d[0].get("mateable_port_types").number) == 1 && d[0].get("surfaces").array.size() == 2u);
            const auto& face = d[0].get("surfaces").array[1];
            CHECK(face.get("type").text == "port" && int(face.get("gender").number) == 2 && int(face.get("dir").number) == 4);
            CHECK(int(face.get("pos").array[0].number) == 5 && int(face.get("pos").array[2].number) == 1);
            CHECK(d[0].get("tags_generated").text == "building,port," && d[0].get("inventory_ui_grid_size").array.size() == 2u);
            CHECK(int(d[1].get("mateable_port_types").number) == 3 && d[1].get("surfaces").array.size() == 1u);
            CHECK(d[2].get("surfaces").array.size() == 1u && d[2].get("mateable_port_types").kind == 'n');   // skipped: stock
            CHECK(out.find(R"({"id": "sofa_a", "surfaces": [{"dir": 2}]})") != std::string::npos);        // untouched bytes
        }
        std::vector<std::string> p2, s2;
        CHECK(patch_stock_ports("{\"definitions\": [{\"id\": \"sofa_a\"}]}", p2, s2).empty() && p2.empty());
        CHECK(patch_stock_ports("not json", p2, s2).empty());
    }
    {   // APOC_FURN: the stock furniture table
        std::set<std::string> fid;
        for (const auto& f : kFurniture) {
            CHECK(fid.insert(f.id).second);
            const PartDef* p = part_def(f.as_part);
            CHECK(p && (p->kind == PartKind::Bench || p->kind == PartKind::Fridge || p->kind == PartKind::Rack || p->kind == PartKind::RainCatcher));   // RainCatcher: town water
            CHECK(f.radius > 0.3 && f.radius < 3);
            if (p && f.power == Power::Electric) CHECK(part_watts(*p) > 0);
            CHECK(f.power != Power::Fuel);
        }
        const FurnitureDef* lathe = furniture("metal_lathe_a");
        CHECK(lathe && std::string(lathe->as_part) == "apoc_bench_machine_shop" && power_need(*part_def(lathe->as_part), lathe) == Power::Electric && lathe->use_key);
        const FurnitureDef* desk = furniture("workshop_desk_b");
        CHECK(desk && power_need(*part_def(desk->as_part), desk) == Power::None);
        const FurnitureDef* cook = furniture("cooker_a");
        CHECK(cook && !cook->use_key && power_need(*part_def(cook->as_part), cook) == Power::None);   // town stoves need no fuel
        CHECK(power_need(*part_def("apoc_bench_stove"), nullptr) == Power::Fuel && power_need(*part_def("apoc_fridge"), nullptr) == Power::Electric);
        CHECK(furniture("fridge_a") && furniture("shelving_d") && furniture("saw_a") && furniture("lab_standing_autoclave_a") && !furniture("sofa_a") && !furniture("apoc_bench_sawmill"));
    }
    {   // bunker bosses (phase 1): off until Nate approves the looks; 3 per bunker, escalating, one final per bunker
        static_assert(kBossesEnabled, "Nate picked the boss looks (2026-12-09): bosses are on");
        {   // Nate's picks: Orderly A, Incubator B, Mother A, Sergeant B, Breacher A, Colonel B, Lineman A, Stoker B, Warden A
            namespace BL = anyapocalypse::looks::bosses;
            const std::map<std::string, int> picks = {{"apoc_boss_orderly", 0}, {"apoc_boss_incubator", 1}, {"apoc_boss_mother", 0}, {"apoc_boss_sergeant", 1},
                {"apoc_boss_breacher", 0}, {"apoc_boss_colonel", 1}, {"apoc_boss_lineman", 0}, {"apoc_boss_stoker", 1}, {"apoc_boss_warden", 0}};
            CHECK(int(picks.size()) == kBossCount);
            for (const auto& b : kBosses) CHECK(picks.count(b.id) && BL::picked_boss(b.id) == picks.at(b.id));
            // every boss builds its .anim on a stock-shaped body: gear in budget, every vertex on a real bone, scaled
            std::string body = fake_zombie_anim(false), lod = fake_zombie_anim(true);
            namespace A = anyapocalypse::bossanim;
            A::Anim src = A::parse(body);
            CHECK(src.ok() && src.bones.size() == 20 && src.poses.size() == 2);
            for (const auto& b : kBosses) {
                BL::BossAnim a = BL::build_boss(b, body, lod);
                CHECK(a.error.empty());
                CHECK(a.gear_tris > 3000 && a.gear_tris < 25000);
                A::Anim out = A::parse(std::string_view(reinterpret_cast<const char*>(a.bytes.data()), a.bytes.size()));
                CHECK(out.ok() && out.node == b.id);
                if (!out.ok()) continue;
                CHECK(out.vertices.size() == src.vertices.size() + a.gear_verts && out.indices.size() == src.indices.size() + a.gear_tris * 3);
                CHECK(out.bones.size() == src.bones.size() && out.poses.size() == src.poses.size());
                bool weights = true, finite = true; float top = 0;
                for (const auto& v : out.vertices) {
                    weights &= v.weight[0] >= 0 && v.weight[0] < 20 && v.weight[1] >= 0 && v.weight[1] < 20 && std::fabs(v.weight[2] + v.weight[3] - 1) < 1e-4;
                    for (int k = 0; k < 3; ++k) finite &= std::isfinite(v.pos[k]) && std::isfinite(v.normal[k]);
                    top = std::max(top, v.pos[1]);
                }
                CHECK(weights && finite);
                CHECK(top > 1.6 * b.scale && top < 2.4 * b.scale);
                CHECK(std::fabs(out.bones[1].local.m[10] - 1.0 * b.scale) < 1e-9 && std::fabs(out.poses[1].t[3].m[10] - 0.01 * b.scale) < 1e-9);
                CHECK(std::fabs(out.bones[4].local.m[0] - 1.0) < 1e-12);   // rotations untouched
                A::Anim l = A::parse(std::string_view(reinterpret_cast<const char*>(a.lod.data()), a.lod.size()));
                CHECK(!a.lod.empty() && l.ok() && l.vertices.size() < out.vertices.size());
            }
            CHECK(!BL::build_boss(kBosses[0], "not an anim").error.empty());
            std::string cut = body.substr(0, body.size() - 9);
            CHECK(!BL::build_boss(kBosses[0], cut).error.empty());
        }
        CHECK(kBossCount == 3 * kBunkerCount);
        std::set<std::string> bids;
        const std::set<std::string> bases = {"basic", "fast", "tank", "acid"};
        for (const auto& z : kZombies) bids.insert(z.id);
        for (const auto& b : kBosses) {
            CHECK(bids.insert(b.id).second);
            CHECK(std::string(b.id).rfind("apoc_boss_", 0) == 0);
            CHECK(bases.count(b.base));
            CHECK(b.bunker >= 0 && b.bunker < kBunkerCount);
            CHECK(ability_count(b.abilities) >= 1 && ability_count(b.abilities) <= 3);
            CHECK(((b.abilities & AbPlating) != 0) == (b.plating > 0));
            CHECK(((b.abilities & AbEnrage) != 0) == (b.enrage_at > 0));
            if (b.abilities & AbSummon) CHECK(b.summon_at > 0 && b.summon_at < 1 && b.summon_count > 0);
            if ((b.abilities & AbSummon) || (b.abilities & AbScream)) {
                bool kind = false;
                for (const auto& z : kZombies) if (b.summon_kind && std::string(b.summon_kind) == z.id) kind = true;
                CHECK(kind);
            }
            if (b.abilities & AbAcidSpit) CHECK(std::string(b.base) == "acid");
            CHECK(b.health >= 5 * 6.0 && b.damage > 0.1 && b.run > 1.0 && b.scale >= 1.0 && b.scale <= 1.6);   // all far above a stock walker
            int drops = 0;
            for (const auto& d : b.drops) if (d.id) {
                ++drops;
                CHECK(d.min >= 1 && d.max >= d.min);
                const Material* m = material(d.id);
                CHECK(boss_material(d.id) || (m && (m->kind == MatKind::Bunker || std::string(d.id) == "apoc_blueprint")));
            }
            CHECK(drops >= 2);
        }
        for (int k = 0; k < kBunkerCount; ++k) {
            int finals = 0, a = 0, bb = 0;
            for (const auto& b : kBosses) if (b.bunker == k) (b.role == BossRole::Final ? finals : b.role == BossRole::MiniA ? a : bb)++;
            CHECK(finals == 1 && a == 1 && bb == 1);
            const BossDef *ma = bunker_boss(k, BossRole::MiniA), *mb = bunker_boss(k, BossRole::MiniB), *fi = bunker_boss(k, BossRole::Final);
            CHECK(ma && mb && fi);
            if (!ma || !mb || !fi) continue;
            CHECK(ma->health < mb->health && mb->health < fi->health);
            CHECK(ma->damage <= mb->damage && mb->damage < fi->damage);
            CHECK(ma->scale < mb->scale && mb->scale < fi->scale);
            CHECK(boss_threat(*ma) < boss_threat(*mb) && boss_threat(*mb) < boss_threat(*fi));
            CHECK(std::string(fi->base) == "tank");   // the final boss is always the big body
            bool reactor = false;
            for (const auto& d : fi->drops) if (d.id && boss_material(d.id)) reactor = true;
            CHECK(reactor);   // every final drops a boss-only material
            if (k > 0) {   // later bunkers are harder too
                CHECK(fi->health > bunker_boss(k - 1, BossRole::Final)->health);
                CHECK(boss_threat(*fi) > boss_threat(*bunker_boss(k - 1, BossRole::Final)));
                CHECK(ma->health > bunker_boss(k - 1, BossRole::MiniA)->health && mb->health > bunker_boss(k - 1, BossRole::MiniB)->health);
            }
        }
        CHECK(bunker_boss(4, BossRole::Final) == bunker_boss(1, BossRole::Final) && boss("apoc_boss_colonel") && !boss("apoc_armoured"));
        CHECK(boss_progress(0) == 1.0 && boss_progress(2) > boss_progress(1) && boss_progress(9) == boss_progress(3));
        for (const auto& m : kBossMaterials) { const Material* mm = material(m.id); CHECK(mm && mm->kind == MatKind::Bunker && mm->spawn == 0); }   // shipped (APOC_VAULT), never world loot
        CHECK(sizeof(kBossMaterials) / sizeof(kBossMaterials[0]) >= 4);
        // plating: guns mostly soak, melee breaks it, explosions ignore it, acid and falls pass
        double pool = 10;
        CHECK(std::fabs(plating_absorb(pool, 1.0, 1) - 0.2) < 1e-9 && std::fabs(pool - 9.2) < 1e-9);
        CHECK(std::fabs(plating_absorb(pool, 1.0, 0) - 0.5) < 1e-9 && std::fabs(pool - 7.7) < 1e-9);
        CHECK(std::fabs(plating_absorb(pool, 1.0, 4) - 1.0) < 1e-9 && std::fabs(pool - 5.7) < 1e-9);
        CHECK(plating_absorb(pool, 1.0, 6) == 1.0 && std::fabs(pool - 5.7) < 1e-9);
        pool = 0.4;   // the last of it: 0.5 of the hit caught (20% through), the other 0.5 full
        CHECK(std::fabs(plating_absorb(pool, 1.0, 1) - 0.6) < 1e-9 && pool == 0);
        CHECK(plating_absorb(pool, 1.0, 1) == 1.0);
        const BossDef* w = boss("apoc_boss_warden");
        CHECK(w && boss_triggers(*w, 0.6, 0.45).summon && !boss_triggers(*w, 0.45, 0.4).summon && !boss_triggers(*w, 0.6, 0.45).enrage);
        CHECK(w && boss_triggers(*w, 0.3, 0.2).enrage && !boss_triggers(*boss("apoc_boss_sergeant"), 0.9, 0.1).enrage);
        // placement: final on the last layer; minis on two different earlier layers (B the deeper); one-layer bunkers
        for (uint64_t s = 1; s < 400; ++s)
            for (int layers = 1; layers <= 6; ++layers) {
                BossPlan p = boss_plan(s * 7919, layers);
                CHECK(p.final_layer == layers - 1);
                if (layers >= 3) CHECK(p.mini_a_layer != p.mini_b_layer && p.mini_a_layer < p.final_layer && p.mini_b_layer < p.final_layer && p.mini_a_layer < p.mini_b_layer);
                if (layers == 2) CHECK(p.mini_a_layer == 0 && p.mini_b_layer == 0);
                if (layers == 1) CHECK(p.mini_a_layer == 0 && p.mini_b_layer == 0);
            }
        CHECK(boss_pick_room(5, 1, 0) == -1 && boss_pick_room(5, 2, 0) == 1 && boss_pick_room(5, 3, 0, 1) == 2 && boss_pick_room(5, 0) == -1);
        for (uint64_t s = 0; s < 200; ++s) { int r = boss_pick_room(s, 5, 2); CHECK(r >= 0 && r < 5 && r != 2); }
    }
    {   // APOC_VAULT: materials, recipes, vaults, keys, harder layers
        for (const char* id : {"apoc_mutagen_gland", "apoc_composite_plate", "apoc_servo_actuator", "apoc_reactor_core"}) {
            const Material* m = material(id);
            CHECK(m && m->kind == MatKind::Bunker && m->spawn == 0 && boss_material(id));
            bool used = false;
            for (const auto& r : own_recipes()) for (const auto& in : r.inputs) if (in.id == id) used = true;
            CHECK(used);   // each one unlocks something
        }
        const PartDef* reactor = part_def("apoc_gen_reactor");
        CHECK(reactor && reactor->kind == PartKind::Generator && needs_no_fuel(reactor->fuel) && generator_watts(reactor->fuel) > generator_watts(Fuel::Diesel));
        CHECK(fuel_seconds("apoc_coal", Fuel::Core) == 0 && fuel_seconds("apoc_diesel", Fuel::Core) == 0 && !needs_no_fuel(Fuel::Diesel));
        CHECK(generator_noise(Fuel::Core) < generator_noise(Fuel::Diesel) && port_types(*reactor) == kPortElectric && takes_power_cable(*reactor));
        CHECK(stock_output("military_plate_vest") && !stock_output("apoc_steel"));
        for (const auto& r : own_recipes()) if (r.output == "military_plate_vest") CHECK(r.kind == OutKind::Item && r.bench == Bench::FabLab);
        // keys, cases, sentries: one each per bunker, all items exist
        for (int b = 0; b < kBunkerCount; ++b) {
            CHECK(extra_item(kVaultKeys[b]) && std::string(extra_item(kVaultKeys[b])->template_class) == "keycard" && !extra_item(kVaultKeys[b])->look);
            CHECK(extra_item(kVaultCases[b]) && std::string(extra_item(kVaultCases[b])->template_class) == "ammo_box" && extra_item(kVaultCases[b])->look);
            CHECK(vault_of_key(kVaultKeys[b]) == b && vault_of_case(kVaultCases[b]) == b && vault_of_guard(kVaultGuards[b].id) == b);
            CHECK(vault_key_of_death(kVaultGuards[b].id, false) == b && vault_key_of_death(kVaultGuards[b].id, true) == -1);
            CHECK(vault_key_of_death(bunker_boss(b, BossRole::Final)->id, true) == b && vault_key_of_death(bunker_boss(b, BossRole::Final)->id, false) == -1);
            CHECK(vault_key_of_death(bunker_boss(b, BossRole::MiniA)->id, true) == -1);
            if (b > 0) CHECK(kVaultGuards[b].health > kVaultGuards[b - 1].health && kVaultGuards[b].damage > kVaultGuards[b - 1].damage);
            for (const auto& z : kZombies) CHECK(std::string(z.id) != kVaultGuards[b].id);   // never in the natural pools
            // the loot: rich, its own material most, every id real
            for (uint64_t s = 1; s < 50; ++s) {
                auto loot = vault_loot(b, s * 977, int(s % 4));
                int bp = 0, own = 0;
                static const char* const mats[] = {"apoc_mutagen_gland", "apoc_composite_plate", "apoc_servo_actuator"};
                for (const auto& st : loot) {
                    CHECK(st.count > 0 && ids.count(st.id));
                    if (st.id == "apoc_blueprint") bp += st.count;
                    if (st.id == mats[b]) own += st.count;
                }
                CHECK(bp >= 3 && own >= 3);
            }
        }
        bool core = false;
        for (const auto& st : vault_loot(2, 5, 0)) if (st.id == "apoc_reactor_core") core = true;
        CHECK(core);
        for (const auto& st : vault_loot(0, 5, 0)) CHECK(st.id != "apoc_reactor_core");
        CHECK(vault_of_key("keycard") == -1 && vault_of_case("apoc_steel") == -1 && bunker_index(-1) == 2 && bunker_index(4) == 1);
        // the vault room: never the button room when another exists
        for (uint64_t s = 0; s < 200; ++s) { int r = vault_pick_room(s, 4, 1); CHECK(r >= 0 && r < 4 && r != 1); }
        CHECK(vault_pick_room(3, 1, 0) == 0 && vault_pick_room(3, 0, -1) == -1 && vault_pick_room(3, 1, -1) == 0);
        // save and load
        WorldState w;
        w.vaults[0] = {kVaultSealed, false, 1.5, -2.25, 300.0};
        w.vaults[2] = {kVaultOpened, true, 0, 0, 0};
        WorldState r = load_text(save_text(w));
        CHECK(r.vaults.size() == 2 && r.vaults[0].state == kVaultSealed && !r.vaults[0].key && std::fabs(r.vaults[0].z - 300.0) < 1e-6 && std::fabs(r.vaults[0].y + 2.25) < 1e-6);
        CHECK(r.vaults[2].state == kVaultOpened && r.vaults[2].key);
        CHECK(load_text("vault 7 1 0 0 0 0\nvault 1 9 1 0 0 0\n").vaults.size() == 1 && load_text("vault 1 9 1 0 0 0\n").vaults[1].state == kVaultOpened);
        // harder layers: more on deeper layers, more in later bunkers and after completions, capped; tougher kinds deeper
        for (int layers = 1; layers <= 6; ++layers)
            for (int b = 0; b < kBunkerCount; ++b)
                for (int l = 0; l < layers; ++l) {
                    int n = layer_extra_zombies(l, layers, b, 0);
                    CHECK(n >= 1 && n <= kMaxLayerExtras);
                    if (l > 0) CHECK(n >= layer_extra_zombies(l - 1, layers, b, 0));
                    if (b > 0) CHECK(n >= layer_extra_zombies(l, layers, b - 1, 0));
                    CHECK(layer_extra_zombies(l, layers, b, 3) >= n);
                }
        CHECK(layer_extra_zombies(5, 6, 0, 0) > layer_extra_zombies(0, 6, 0, 0) && layer_extra_zombies(5, 6, 2, 0) > layer_extra_zombies(5, 6, 0, 0));
        CHECK(layer_extra_zombies(9, 6, 0, 0) == 0 && layer_extra_zombies(0, 0, 0, 0) == 0);
        for (int b = 0; b < kBunkerCount; ++b) {
            double shallow = 0, deep = 0;
            int theme_deep = 0;
            for (uint64_t s = 0; s < 4000; ++s) {
                int i = layer_zombie_pick(s, 0, 5, b), j = layer_zombie_pick(s, 4, 5, b);
                CHECK(i >= 0 && i < kZombieCount && j >= 0 && j < kZombieCount);
                shallow += zombie_toughness(kZombies[i]); deep += zombie_toughness(kZombies[j]);
                if (theme_kind(b, kZombies[j].id)) ++theme_deep;
            }
            CHECK(deep > shallow * 1.2);
            CHECK(theme_deep > 1000);
        }
        // the Workshop act survives the wire
        Request q; q.act = Act::OpenVault; q.a = 77;
        Request back; CHECK(decode_request(encode_request(q), back) && back.act == Act::OpenVault && back.a == 77);
    }
    std::printf("anyapocalypse_logic: %s (%d failures)\n", failures ? "FAIL" : "ok", failures);
    {   // item looks: mesh, hidden dynamic meshes, floor box; every item has a picked design
        const double lo[3] = {-0.1, 0, -0.05}, hi[3] = {0.1, 0.2, 0.05};
        std::string e = R"({"id": "x", "mesh_file": "meshes/a.mesh", "meshes_dynamic": [{"id": "slide", "mesh_file": "meshes/s.mesh"}], "floor": {"physics_min": [0, 0, 0], "physics_max": [1, 1, 1]}})";
        std::string o = with_look(e, "meshes/components/x_look.mesh", "meshes/components/apoc_hidden.mesh", lo, hi);
        CHECK(o.find("x_look.mesh") != std::string::npos && o.find("meshes/s.mesh") == std::string::npos && o.find("\"slide\"") != std::string::npos);
        CHECK(o.find("[0.1000, 0.2000, 0.0500]") != std::string::npos && o.find("meshes/a.mesh") == std::string::npos);
        int looked = 0, total = 0;
        auto has = [&](const char* id) { anylaser::MeshBuilder mb; double a[3], b[3]; ++total; if (anyapocalypse::looks::build_picked(mb, id, a, b) && b[0] > a[0] && b[0] - a[0] < 1.6) ++looked; };
        for (const auto& m : kMaterials) has(m.id);
        for (const auto& t : kTools) has(t.id);
        for (const auto& g : kGuns) has(g.id);
        for (const auto& x : kExtraItems) if (x.look) has(x.id);
        CHECK(looked == total);
        // APOC_VAULT looks: both designs for each new material, the serum and the strongboxes; Nate picked 2B, 3B, 5B, rest A.
        for (const char* id : {"apoc_mutagen_gland", "apoc_composite_plate", "apoc_servo_actuator", "apoc_reactor_core", "apoc_antiviral_serum",
                               "apoc_vault_case_0", "apoc_vault_case_1", "apoc_vault_case_2"}) {
            for (int v = 0; v < 2; ++v) { anylaser::MeshBuilder mb; CHECK(anyapocalypse::looks::build(mb, id, v) && !mb.verts.empty()); }
            const std::string sid = id; CHECK(anyapocalypse::looks::picked(id) == ((sid == "apoc_composite_plate" || sid == "apoc_servo_actuator" || sid == "apoc_antiviral_serum") ? 1 : 0));   // Nate 2026-12-09 picks
        }
        for (int v = 0; v < 2; ++v) {
            anylaser::MeshBuilder mb;
            const PartDef* r = part_def("apoc_gen_reactor");
            CHECK(r && anyapocalypse::looks::build_bench(mb, r->id, v, {r->cells[0] / 12.0, r->cells[1] / 12.0, r->cells[2] / 12.0}));
        }
        CHECK(anyapocalypse::looks::picked_bench("apoc_gen_reactor") == 0);
        std::printf("looks %d/%d\n", looked, total);
    }
    return failures ? 1 : 0;
}
