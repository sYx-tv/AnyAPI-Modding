// Tests for AnyApocalypse custom zombies (anyapocalypse_custom_zombies.h): file names to ids and names, the settings
// file, the boosted spawn weight on spawn_probability, the definition clone and the whole model -> .anim build on a
// synthetic one-bone look (no game files).
#include "../anyapocalypse_custom_zombies.h"
#include <cstdio>

namespace C = anyapocalypse::customz;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

static void put(std::vector<uint8_t>& o, const void* p, size_t n) { auto* q = static_cast<const uint8_t*>(p); o.insert(o.end(), q, q + n); }
static void u32(std::vector<uint8_t>& o, uint32_t v) { put(o, &v, 4); }
static void str(std::vector<uint8_t>& o, const std::string& s) { u32(o, uint32_t(s.size())); put(o, s.data(), s.size()); }

int main() {
    // ---- names
    CHECK(C::stem_id("Zombie_X Barnaclebob.glb") == "zombie_x_barnaclebob");
    CHECK(C::look_of("zombie_x_barnaclebob") == "zombie_x");
    CHECK(C::look_of("venom_zombie_big") == "venom_zombie");
    CHECK(C::look_of("zombie_y_bob").empty() && C::look_of("bob").empty() && C::look_of("venom_zombiex").empty());
    CHECK(C::name_of("zombie_x_barnaclebob", "zombie_x") == "barnaclebob");
    CHECK(C::name_of("zombie_x", "zombie_x").empty());
    CHECK(C::display_name("barnaclebob") == "Barnaclebob" && C::display_name("big_helmet") == "Big Helmet");
    CHECK(C::stock_anim_path("zombie_x") == "animations/zombie/zombie/zombie_x.anim");
    CHECK(C::stock_anim_path("venom_zombie") == "animations/venom_zombie/venom_zombie/venom_zombie.anim");
    // ---- Nate's settings file (2026-12-09), as AnyModelLab writes it
    const std::string nate =
        "# AnyModelLab zombie settings. Lines are \"key = value\"; delete a line to keep the stock value.\n"
        "kind = basic      # behaves like: basic, fast, tank, acid or ambush\n"
        "health = 6        # stock basic 6, fast 4, tank 18\n"
        "walk = 0.8        # walking speed, m/s\n"
        "run = 1.8         # running speed, m/s (fast zombie 4.0)\n"
        "damage = 0.1      # per hit\n"
        "spawn = 1.0       # how often it spawns next to the basic zombie's 1.0 (0 = never)\n";
    auto s = C::parse_settings(nate);
    CHECK(s.kind == "basic" && s.numbers.size() == 5 && s.numbers["health"] == 6 && s.numbers["run"] == 1.8 && s.numbers["spawn"] == 1.0);
    CHECK(C::kCustomZombieSpawnBoost == 3.0);
    CHECK(C::spawn_weight(s, 1.0) == 3.0);                       // spawn = 1.0: 3x the basic zombie's weight
    CHECK(C::spawn_weight(C::parse_settings(""), 1.0) == C::kDefaultSpawn * C::kCustomZombieSpawnBoost);
    CHECK(C::spawn_weight(C::parse_settings("spawn = 0"), 1.0) == 0 && C::spawn_weight(C::parse_settings("spawn = -2"), 1.0) == 0);
    // ---- the definition: the stock kind's entry with our id, name, look and stats on the stock fields
    const std::string stock = R"({"definitions": [
      {"id": "zombie_basic", "name": "Zombie", "anim": ["animations/zombie/zombie/zombie_a.anim", "animations/zombie/zombie/zombie_x.anim"],
       "spawn_probability": 1.0, "spawn_tier": 0, "move_speed_walk": 0.8, "move_speed_run": 1.8, "maximum_blood": 6.0, "sfx_idle": "infected_a_alert"},
      {"id": "zombie_spawn", "class": "spawn", "name": "Zombie", "anim": ["x.anim"], "spawn_group_size": 0},
      {"id": "zombie_fast", "class": "fast", "name": "Mutated Zombie", "anim": ["y.anim"], "spawn_probability": 0.1, "spawn_tier": 1, "move_speed_run": 4.0}]})";
    auto root = assetjson::Parser(stock).parse();
    double spawn = 0; std::string err;
    std::string e = C::definition_entry(stock, root, "apoc_custom_barnaclebob", "Barnaclebob", "animations/apoc/apoc_custom_barnaclebob.anim", s, "basic", spawn, err);
    CHECK(!e.empty() && err.empty() && spawn == 3.0);
    auto v = assetjson::Parser(e).parse();
    CHECK(v.get("id").text == "apoc_custom_barnaclebob" && v.get("name").text == "Barnaclebob");
    CHECK(v.get("anim").array.size() == 1 && v.get("anim").array[0].text == "animations/apoc/apoc_custom_barnaclebob.anim");
    CHECK(v.get("spawn_probability").number == 3.0);                    // the same field kZombies sets
    CHECK(v.get("maximum_blood").number == 6.0 && v.get("move_speed_run").number == 1.8 && v.get("attack_damage").number == 0.1);
    CHECK(v.get("spawn_tier").number == 0 && v.get("sfx_idle").text == "infected_a_alert");   // the rest stays stock
    CHECK(C::definition_entry(stock, root, "a", "A", "a.anim", C::parse_settings("kind = dragon"), "basic", spawn, err).empty() && !err.empty());
    err.clear();
    auto f = assetjson::Parser(C::definition_entry(stock, root, "b", "B", "b.anim", C::parse_settings("kind = fast\nspawn = 0.5"), "basic", spawn, err)).parse();
    CHECK(err.empty() && f.get("class").text == "fast" && f.get("move_speed_run").number == 4.0 && f.get("spawn_probability").number == 1.5);
    // ---- the build: a one-bone synthetic stock look and a .glb of two triangles
    std::vector<zombiemodel::SkinVertex> sv(3);
    for (int i = 0; i < 3; ++i) { sv[size_t(i)] = {}; sv[size_t(i)].pos[0] = float(i) * 0.5f; sv[size_t(i)].pos[1] = float(i == 2); sv[size_t(i)].weight[2] = 1; sv[size_t(i)].uv[0] = float(i); }
    std::vector<uint8_t> skel;
    u32(skel, 1); str(skel, "root_bone");
    double ident[12] = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    put(skel, ident, sizeof ident); u32(skel, 0xFFFFFFFFu); u32(skel, 0);
    std::vector<uint8_t> phys(281, 0); put(skel, phys.data(), phys.size());
    u32(skel, 1); str(skel, "idle"); u32(skel, 1); put(skel, ident, sizeof ident);
    auto stock_anim = zombiemodel::write_anim("zombie_x", sv, {0, 1, 2}, skel);
    CHECK(zombiemodel::parse_anim(std::string_view((const char*)stock_anim.data(), stock_anim.size())).ok());
    std::vector<partmodel::Vertex> mv(4);
    for (int i = 0; i < 4; ++i) { mv[size_t(i)] = {}; mv[size_t(i)].pos[0] = float(i % 2) * 0.5f; mv[size_t(i)].pos[1] = float(i / 2); mv[size_t(i)].rgba[0] = 200; mv[size_t(i)].rgba[3] = 255; mv[size_t(i)].normal[2] = 1; }
    auto glb = partmodel::export_static_glb("bob", mv, {0, 1, 2, 1, 3, 2});
    std::string_view sa((const char*)stock_anim.data(), stock_anim.size()), sg((const char*)glb.data(), glb.size());
    auto b = C::build("zombie_x_barnaclebob.glb", sa, sg);
    CHECK(b.ok() && b.id == "apoc_custom_barnaclebob" && b.name == "Barnaclebob" && b.look == "zombie_x" && b.kind == "basic" && b.triangles == 2);
    auto back = zombiemodel::parse_anim(std::string_view((const char*)b.anim.data(), b.anim.size()));
    CHECK(back.ok() && back.name == "apoc_custom_barnaclebob" && back.vertices.size() >= 4 && back.indices.size() == 6 && back.bones.size() == 1 && back.poses.size() == 1);
    CHECK(back.ok() && back.skeleton.size() == skel.size());
    auto lod = zombiemodel::parse_anim(std::string_view((const char*)b.lod.data(), b.lod.size()));
    CHECK(lod.ok() && lod.name == "apoc_custom_barnaclebob_lod");
    CHECK(C::report("zombie_x_barnaclebob.glb", b, 3.0).find("OK: zombie kind apoc_custom_barnaclebob") != std::string::npos);
    CHECK(!C::build("bob.glb", sa, sg).ok() && !C::build("zombie_x.glb", sa, sg).ok() && !C::build("zombie_x_bob.glb", "", sg).ok());
    CHECK(!C::build("zombie_x_bob.glb", sa, "not a glb").ok());
    CHECK(C::report("bob.glb", C::build("bob.glb", sa, sg), 0).find("FAILED:") != std::string::npos);
    std::printf(failures ? "customz tests: %d failures\n" : "customz tests ok\n", failures);
    return failures ? 1 : 0;
}
