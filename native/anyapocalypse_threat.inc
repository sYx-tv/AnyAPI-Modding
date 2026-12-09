// AnyApocalypse threats, the game side (included by anyapocalypse_mod.cpp; server thread, host only). The rules are
// anyapocalypse_threat.h. Log lines: APOC_NOISE (heat per base, wild noise), APOC_HORDE (wanderers, hordes, their
// spawn checks), APOC_RAID (raiders), APOC_HOOK threat_* (what was found at install).
//
// Noise sources (each reports metres at a position): running generators (by fuel), lit Fireboxes, running Steam
// Engines, stock vehicle engines by how hard they turn, jobs at powered and fuelled benches, chainsaw/sledge/salvage
// tool hits (melee hook), and gunshots (server.on_event(projectiles_actor_add), optional, logged).
//
// Spawning: zombies come from create_zombie_investigate (walk to a point: the base's loudest recent noise), placed
// on the ring around the base, out of sight of every player, on land (the tile land map) and on the ground (a
// downward raycast that must hit terrain above sea level, y = 0). 15 s later each spawn is looked up again
// (get_actor_by_id) and the log says how many still stand and how far they got. Raiders are the game's hostile
// survivors, made the way survivor_patrol.spawn_contents does it: create_character (not a peer actor), team 2, the
// game's own appearance-and-loadout and random loot for an outfit tier, and a patrol route through the base.
namespace threatglue {
namespace TH = anyapocalypse::threat;

using create_character_t = void (*)(uint8_t** ret, uint8_t* actors, uint8_t* scene, const Mat34* at, const bool* is_peer_actor);
using set_team_t = void (*)(uint8_t* character, const int32_t* team);
using outfit_t = void (*)(uint8_t* scene, uint8_t* character, const int32_t* outfitting, uint32_t* rand);
using patrol_t = void (*)(uint8_t* character, const anymaker::gc_vector_raw* waypoints);
using vec_life_t = void (*)(anymaker::gc_vector_raw* v);
using vec_push_t = void (*)(Vec3** ret, anymaker::gc_vector_raw* v);
using actor_by_id_t = void (*)(uint8_t** ret, uint8_t* actors, const int32_t* id);
using on_projectiles_t = void (*)(uint8_t* server, uint8_t* peer_data, const uint8_t* event);

namespace to {   // 0.2.0 types.json
constexpr ptrdiff_t actor_id = 64;                      // server_scene.actor.m_id
constexpr ptrdiff_t actor_incapacitated = 120 + 24;     // _m_is_incapacitated (property_bool), its value
constexpr ptrdiff_t actor_position = 336 + 72;          // m_transform (mat34), its translation
constexpr int slot_patrol = 65;                         // server_scene.actor method slot of set_ai_patrol_route
}  // namespace to

create_character_t create_character;
set_team_t set_team;
outfit_t loadout, random_loot;
patrol_t patrol;
vec_life_t vec_ctor, vec_dtor;
vec_push_t vec_push;
actor_by_id_t actor_by_id;
anymaker::cell_hook h_projectiles;
bool raiders_ready = false;
constexpr const char* kPatrolSig = "48 83 ec 38 48 89 4c 24 20 48 89 54 24 28 48 8d 89 f0 09 00 00";   // actor_character.set_ai_patrol_route

std::map<std::string, TH::Base> bases;                  // beacon key -> its heat and cooldowns
uint8_t* session_scene = nullptr;
double session_start = 0, last_roam = -1e9, last_any_raid = -1e9, last_raid_check = 0, last_roam_check = 0, last_wild = -1e9, last_log = 0;
struct Spawned { int32_t id; bool raider; double made, next_check; Vec3 target; const char* why; };
std::vector<Spawned> spawned;
struct PendingRaid { std::string base; double when; int count; TH::Point from; Vec3 home; int value; };
std::vector<PendingRaid> pending_raids;
std::mutex shots_mu;                                    // gunshots from the event hook
std::vector<Vec3> shots;
std::map<const void*, double> shot_last;
// AnyMap pins for hordes and raiders (the render thread puts them on the host's map; joiners get the toast only).
struct Pin { std::string id, label; double x = 0, z = 0, until = 0; uint32_t color = 0; };
std::mutex pin_mu;
std::vector<Pin> pins_wanted;

double session_age() { return seconds_now() - session_start; }
struct Player { int32_t toast_id; Vec3 at; };
std::vector<Player> players(uint8_t* scene) {
    std::vector<Player> out;
    int32_t host_peer = first_peer(scene);
    for (int32_t id = 0; id < 64; ++id) {
        uint8_t* peer = nullptr; int32_t i = id;
        peer_by_id(&peer, scene + off::server_peers, &i);
        if (peer && anymaker::readable(peer + off::peer_position, 24)) out.push_back({id == host_peer ? -1 : id, peer_pos(peer)});
    }
    return out;
}
std::vector<TH::Point> flat(const std::vector<Player>& ps) { std::vector<TH::Point> o; for (const auto& p : ps) o.push_back({p.at.x, p.at.z}); return o; }
bool someone_within(const std::vector<Player>& ps, const Vec3& at, double r) { for (const auto& p : ps) if (dist2(p.at, at) < r * r) return true; return false; }
void tell_near(const std::vector<Player>& ps, const Vec3& at, double r, const std::string& text) { for (const auto& p : ps) if (dist2(p.at, at) < r * r) toast(p.toast_id, text); }
void pin(const std::string& id, const std::string& label, double x, double z, double seconds, uint32_t color) {
    std::lock_guard lock(pin_mu);
    for (auto& p : pins_wanted) if (p.id == id) { p = {id, label, x, z, seconds_now() + seconds, color}; return; }
    pins_wanted.push_back({id, label, x, z, seconds_now() + seconds, color});
}
// Render thread (pins::update): show the wanted pins, take the old ones off.
void apply_pins(const AnyMapPinsV1* api) {
    static std::vector<std::string> shown;
    std::vector<Pin> want;
    { std::lock_guard lock(pin_mu); double now = seconds_now(); pins_wanted.erase(std::remove_if(pins_wanted.begin(), pins_wanted.end(), [&](const Pin& p) { return p.until < now; }), pins_wanted.end()); want = pins_wanted; }
    for (const auto& id : shown) {
        bool keep = false;
        for (const auto& p : want) if (p.id == id) keep = true;
        if (!keep) api->remove(kModId, id.c_str());
    }
    shown.clear();
    for (const auto& p : want) {
        AnyMapPinV1 m;
        m.x = p.x; m.z = p.z; m.color = p.color;
        std::snprintf(m.owner, sizeof m.owner, "%s", kModId);
        std::snprintf(m.id, sizeof m.id, "%s", p.id.c_str());
        std::snprintf(m.label, sizeof m.label, "%s", p.label.c_str());
        if (api->set(&m)) shown.push_back(p.id);
    }
}

// The ground under (x, z): the first terrain hit of a ray down from well above `near_y`. False over water (sea
// level is y = 0), off the land map, or where no terrain is loaded.
bool ground_at(uint8_t* scene, double x, double z, double near_y, Vec3& out) {
    if (!L::land().is_land(x, z)) return false;
    if (!raycast || !hit_vector_ctor || !hit_vector_dtor || !get_group) { out = {x, near_y + 1.0, z}; return true; }   // the 0.1.x guess
    Ray ray{{x, near_y + 120, z}, {0, -1, 0}};
    double reach = 320;
    anymaker::gc_vector_raw hits{};
    hit_vector_ctor(&hits);
    bool any = false;
    raycast(&any, scene + off::server_physics, &ray, &reach, &hits);
    double best = 1e9;
    if (any && hits.element_size == 72 && hits.count > 0 && hits.count < 256 && anymaker::readable(hits.buffer, size_t(hits.capacity) * 72))
        for (int32_t i = 0; i < hits.count; ++i) {
            const uint8_t* h = reinterpret_cast<const uint8_t*>(hits.at<RaycastHit>(i));
            if (!h) continue;
            int32_t g = 0;
            get_group(&g, h);
            double d = rd<double>(h, 16);
            if (!(uint32_t(g) & kGroupTerrain) || d >= best) continue;
            best = d;
        }
    hit_vector_dtor(&hits);
    if (best >= 1e9) return false;
    double y = ray.origin[1] - best;
    if (y < 0.5) return false;
    out = {x, y + 0.6, z};
    return true;
}
// A spot on the ring around `centre` that is on dry ground and out of every player's sight; tries a few.
bool ring_spot(uint8_t* scene, const Vec3& centre, double min_r, double max_r, const std::vector<Player>& ps, double angle_u, double spread_u, Vec3& out) {
    auto seen_from = flat(ps);
    for (int tryn = 0; tryn < 14; ++tryn) {
        double a = angle_u + (tryn ? (L::unit(roll()) - 0.5) * spread_u * (1 + tryn * 0.3) : 0);
        a -= std::floor(a);
        TH::Point p = TH::ring_point(centre.x, centre.z, min_r, max_r, a, L::unit(roll()));
        if (!TH::out_of_sight(p.x, p.z, seen_from)) continue;
        if (ground_at(scene, p.x, p.z, centre.y, out)) return true;
    }
    return false;
}

// ------------------------------------------------------------------ zombies
uint8_t* zombie_at(uint8_t* scene, const Vec3& at, const Vec3& target) {
    if (!create_zombie_investigate && !create_zombie) return nullptr;
    const uint8_t* def = zombie_kind(scene, roll());
    if (!def) return nullptr;
    Mat34 m{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {at.x, at.y, at.z}};
    uint8_t* z = nullptr;
    if (create_zombie_investigate) create_zombie_investigate(&z, scene + off::server_actors, scene, def, &m, &target);
    else create_zombie(&z, scene + off::server_actors, scene, def, &m);
    return z;
}
void track(uint8_t* actor, bool raider, const Vec3& target, const char* why) {
    if (!actor || !anymaker::readable(actor, to::actor_position + 24)) return;
    double now = seconds_now();
    spawned.push_back({rd<int32_t>(actor, to::actor_id), raider, now, now + 15, target, why});
}
// `count` zombies from around one compass bearing (angle_u), walking to `target`. Returns how many stand.
int zombie_group(uint8_t* scene, const Vec3& centre, const Vec3& target, int count, double min_r, double max_r, double angle_u, double spread_u,
                 const std::vector<Player>& ps, const char* why, Vec3* first = nullptr) {
    int made = 0, no_ground = 0;
    for (int i = 0; i < count; ++i) {
        Vec3 at{};
        if (!ring_spot(scene, centre, min_r, max_r, ps, angle_u, spread_u, at)) { ++no_ground; continue; }
        uint8_t* z = zombie_at(scene, at, target);
        if (!z) continue;
        if (!made && first) *first = at;
        ++made;
        track(z, false, target, why);
    }
    log(made ? 0 : 1, "APOC_HORDE spawn why=%s made=%d/%d no_spot=%d centre=(%.0f, %.0f) target=(%.0f, %.0f) investigate=%d", why, made, count, no_ground, centre.x, centre.z,
        target.x, target.z, create_zombie_investigate ? 1 : 0);
    return made;
}

// ------------------------------------------------------------------ raiders
void** vcell(const uint8_t* self, int slot) {
    if (!anymaker::readable(self, 8)) return nullptr;
    const uint8_t* ti = rd<const uint8_t*>(self, 0);
    if (!anymaker::readable(ti, 0x88)) return nullptr;
    void* const* table = rd<void* const*>(ti, 0x80);
    if (!anymaker::readable(table, size_t(8 * (slot + 1)))) return nullptr;
    auto** cell = static_cast<void**>(table[slot]);
    return anymaker::readable(cell, 8) && route::executable(*cell) ? cell : nullptr;
}
uint8_t* raider_at(uint8_t* scene, const Vec3& at, int outfit, const std::vector<Vec3>& route_points) {
    if (!raiders_ready) return nullptr;
    Mat34 m{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {at.x, at.y + 0.4, at.z}};
    bool peer_actor = false;
    uint8_t* ch = nullptr;
    create_character(&ch, scene + off::server_actors, scene, &m, &peer_actor);
    if (!ch || !anymaker::readable(ch, 0xc20)) return nullptr;
    int32_t team = TH::kHostileTeam, outfitting = outfit;
    set_team(ch, &team);   // actor_character.set_team_id (unique code: writes _m_team_id, +0xc10)
    uint32_t rand_a = uint32_t(roll()) | 1u, rand_b = uint32_t(roll()) | 1u;   // math.random: one u32 state
    loadout(scene, ch, &outfitting, &rand_a);
    random_loot(scene, ch, &outfitting, &rand_b);
    anymaker::gc_vector_raw v{};
    vec_ctor(&v);
    int pushed = 0;
    for (const auto& p : route_points) { Vec3* slot = nullptr; vec_push(&slot, &v); if (slot && anymaker::readable(slot, 24)) { *slot = p; ++pushed; } }
    // set_ai_patrol_route: the character's own method (slot 65), checked to be actor_character's (it hands the
    // route to its _m_ai at +0x9f0), else the bound one under the same check.
    patrol_t route_fn = nullptr;
    if (void** c = vcell(ch, to::slot_patrol); c && route::code_is(*c, kPatrolSig)) route_fn = reinterpret_cast<patrol_t>(*c);
    else if (patrol && route::code_is((void*)patrol, kPatrolSig)) route_fn = patrol;
    static int route_logs = 3;
    if (route_logs-- > 0) log(route_fn ? 0 : 1, "APOC_RAID patrol_route=%d points=%d", route_fn ? 1 : 0, pushed);
    if (pushed && route_fn) route_fn(ch, &v);
    vec_dtor(&v);
    return ch;
}
int raiders_alive() { int n = 0; for (const auto& s : spawned) if (s.raider) ++n; return n; }
int raider_group(uint8_t* scene, const Vec3& from, const Vec3& to_point, int count, bool raid, int value, const char* why) {
    int made = 0;
    Vec3 mid{(from.x + to_point.x) / 2, (from.y + to_point.y) / 2, (from.z + to_point.z) / 2};
    for (int i = 0; i < count; ++i) {
        double a = L::unit(roll()) * 6.2831853, r = 2 + 4 * L::unit(roll());
        Vec3 at{};
        if (!ground_at(scene, from.x + r * std::sin(a), from.z + r * std::cos(a), from.y, at)) at = from;
        std::vector<Vec3> route_points{at, mid, to_point};
        if (raid) {   // round the base, then back through it
            for (int k = 0; k < 3; ++k) {
                double b = L::unit(roll()) * 6.2831853;
                Vec3 g{};
                if (ground_at(scene, to_point.x + 14 * std::sin(b), to_point.z + 14 * std::cos(b), to_point.y, g)) route_points.push_back(g);
            }
            route_points.push_back(to_point);
        } else route_points.push_back(at);
        int outfit = TH::outfit_for(raid, value, L::unit(roll()));
        uint8_t* ch = raider_at(scene, at, outfit, route_points);
        if (!ch) continue;
        ++made;
        track(ch, true, to_point, why);
    }
    log(made ? 0 : 1, "APOC_RAID spawn why=%s made=%d/%d from=(%.0f, %.0f) to=(%.0f, %.0f) value=%d", why, made, count, from.x, from.z, to_point.x, to_point.z, value);
    return made;
}

// ------------------------------------------------------------------ noise in
// One noise: heats the base whose zone it is in (the nearest beacon), or is wild noise.
void noise(uint8_t* scene, TH::Source s, const Vec3& at, double metres, double dt = 0) {
    if (metres <= 0) return;
    bool steady = TH::continuous(s);
    TH::Base* best = nullptr; double bd = 1e18;
    for (auto& [k, b] : bases) {
        if (!TH::in_zone(b, at.x, at.z)) continue;
        double d = (b.x - at.x) * (b.x - at.x) + (b.z - at.z) * (b.z - at.z);
        if (d < bd) { bd = d; best = &b; }
    }
    if (best) { TH::add(*best, s, TH::heat_of(metres, steady, dt), at.x, at.y, at.z, metres); return; }
    // Wild: moving vehicles don't drag walkers along; a generator or bench out in the open does, slowly (0.1.x).
    if (s == TH::Source::VehicleEngine) return;
    double now = seconds_now();
    double chance = steady ? TH::wild_chance(metres, true) * dt / 20.0 : TH::wild_chance(metres, false);
    if (now - last_wild < 45 || L::unit(roll()) >= chance) return;
    last_wild = now;
    noise_spawn(scene, at, TH::wild_count(metres), TH::source_name(s));
}
void noise_of_tool(uint8_t* scene, L::Tool tool, const Vec3& at, double metres) {
    TH::Source s = tool == L::Tool::Chainsaw ? TH::Source::Chainsaw : tool == L::Tool::Grinder ? TH::Source::Grinder : tool == L::Tool::Sledge ? TH::Source::Sledge
                 : tool == L::Tool::Torch ? TH::Source::Torch : TH::Source::Tool;
    noise(scene, s, at, metres);
}
void hk_projectiles(uint8_t* server, uint8_t* peer_data, const uint8_t* event) {
    reinterpret_cast<on_projectiles_t>(h_projectiles.original)(server, peer_data, event);
    if (g_stop || !g_ready || !peer_data || !anymaker::readable(peer_data, off::peer_data_scene_peer + 8)) return;
    uint8_t* peer = rd<uint8_t*>(peer_data, off::peer_data_scene_peer);
    if (!peer || !anymaker::readable(peer + off::peer_position, 24)) return;
    double now = seconds_now();
    std::lock_guard lock(shots_mu);
    double& last = shot_last[peer];
    if (now - last < 0.3) return;   // a shotgun's pellets, an automatic's burst: one noise each 0.3 s
    last = now;
    if (shots.size() < 64) shots.push_back(peer_pos(peer));
}

// ------------------------------------------------------------------ once a second (host tick)
void base_scan(double now, const std::vector<Player>& ps) {
    for (const auto& p : T.placed) {
        if (p.def->kind != L::PartKind::Beacon || p.furn) continue;
        TH::Base& b = bases[p.key];
        b.x = p.at.x; b.y = p.at.y; b.z = p.at.z; b.seen = now;
        int benches = 0, machines = 0, other = 0;
        for (const auto& q : T.placed) {
            if (q.furn || &q == &p || dist2(q.at, p.at) > 60.0 * 60.0) continue;
            if (L::is_bench(q.def)) ++benches;
            else if (q.def->kind == L::PartKind::Generator || steam::is_steam(q.def->kind)) ++machines;
            else ++other;
        }
        b.value = TH::base_value(benches, machines, other);
    }
    // A beacon someone stands next to that the scan no longer finds is gone.
    for (auto it = bases.begin(); it != bases.end();) {
        Vec3 at{it->second.x, it->second.y, it->second.z};
        if (now - it->second.seen > 20 && someone_within(ps, at, 60)) { log(0, "APOC_NOISE base=%s removed (beacon gone)", it->first.c_str()); it = bases.erase(it); }
        else ++it;
    }
}
void steady_noise(uint8_t* scene, double dt) {
    for (const auto& p : T.placed) {
        if (p.def->kind == L::PartKind::Generator) {
            auto f = T.world.fuel.find(p.key);
            if (f != T.world.fuel.end() && f->second > 0) noise(scene, TH::Source::Generator, p.at, L::generator_noise(p.def->fuel), dt);
        } else if (p.def->kind == L::PartKind::Firebox) {
            auto r = steamglue::readouts.find(p.key);
            if (r != steamglue::readouts.end() && seconds_now() - r->second.seen < 3 && r->second.lit) noise(scene, TH::Source::Firebox, p.at, steam::kFireboxNoise, dt);
        } else if (p.def->kind == L::PartKind::SteamEngine) {
            auto r = steamglue::readouts.find(p.key);
            if (r != steamglue::readouts.end() && seconds_now() - r->second.seen < 3 && std::fabs(r->second.rps) > 0.5) noise(scene, TH::Source::SteamEngine, p.at, TH::kSteamEngineNoise, dt);
        }
    }
    for (const auto& e : T.engines) if (e.running) noise(scene, TH::Source::VehicleEngine, e.at, TH::engine_noise(e.load), dt);
    std::set<std::string> busy;
    for (const auto& j : T.jobs) {
        const Placed* bench = nullptr;
        for (const auto& p : T.placed) if (p.key == j.bench_key || (j.bench_key.empty() && dist2(p.at, j.at) < 4 && L::is_bench(p.def))) { bench = &p; break; }
        if (!bench || !busy.insert(bench->key).second) continue;
        L::Power need = need_of(*bench);
        if (need == L::Power::Electric) noise(scene, TH::Source::MachineBench, bench->at, TH::kMachineBenchNoise, dt);
        else if (need == L::Power::Fuel) noise(scene, TH::Source::FuelBench, bench->at, TH::kFuelBenchNoise, dt);
    }
    std::vector<Vec3> got;
    { std::lock_guard lock(shots_mu); got.swap(shots); }
    for (const auto& at : got) noise(scene, TH::Source::Gunshot, at, TH::kGunshotNoise);
}
// Spawn checks: 15 s after each spawn, does it still stand, and how far has it got? Raiders are looked up every 30 s
// (they count against kMaxRaiders while they live).
void check_spawns(uint8_t* scene, double now) {
    static double last = 0;
    if (now - last < 5) return;
    last = now;
    struct Tally { int n = 0, alive = 0, down = 0, gone = 0; double closest = 1e9, mean_to = 0; };
    std::map<std::string, Tally> tally;
    for (auto it = spawned.begin(); it != spawned.end();) {
        if (now < it->next_check) { ++it; continue; }
        if (!actor_by_id) {   // no lookup: zombies are forgotten, raiders count for ten minutes
            if (!it->raider || now - it->made > 600) it = spawned.erase(it); else { it->next_check = now + 30; ++it; }
            continue;
        }
        uint8_t* a = nullptr; int32_t id = it->id;
        actor_by_id(&a, scene + off::server_actors, &id);
        Tally& t = tally[std::string(it->why) + (it->raider ? "/raider" : "")];
        ++t.n;
        bool alive = a && anymaker::readable(a, to::actor_position + 24) && rd<int32_t>(a, to::actor_id) == id;
        bool down = alive && rd<bool>(a, to::actor_incapacitated);
        if (!alive) ++t.gone;
        else if (down) ++t.down;
        else {
            ++t.alive;
            Vec3 p = rd<Vec3>(a, to::actor_position);
            double d = std::sqrt(dist2(p, it->target));
            t.closest = std::min(t.closest, d); t.mean_to += d;
        }
        // Zombies are looked at once; raiders every 30 s while they stand (down: their gear stays on the body).
        if (!alive || down || !it->raider) it = spawned.erase(it);
        else { it->next_check = now + 30; ++it; }
    }
    for (const auto& [why, t] : tally)
        log(t.alive ? 0 : 1, "APOC_HORDE check why=%s looked=%d standing=%d down=%d gone=%d closest_to_target=%.0fm mean=%.0fm", why.c_str(), t.n, t.alive, t.down, t.gone,
            t.alive ? t.closest : -1.0, t.alive ? t.mean_to / t.alive : -1.0);
}
void events(uint8_t* scene, double now, double dt, const std::vector<Player>& ps) {
    double age = session_age();
    for (auto& [key, b] : bases) {
        TH::decay(b, dt);
        Vec3 home{b.x, b.y, b.z};
        if (!someone_within(ps, home, TH::kHomeRange)) continue;
        TH::Decision d = TH::decide(b, now, age, roll());
        if (d.event == TH::Event::None) continue;
        Vec3 target = b.loud_m > 0 ? Vec3{b.loud_x, b.loud_y, b.loud_z} : home;
        double angle = L::unit(roll());
        if (d.event == TH::Event::Wanderers) {
            int made = zombie_group(scene, target, target, d.count, TH::kWanderMin, TH::kWanderMax, angle, 1.0, ps, "wanderers");
            if (made) tell_near(ps, home, TH::kHomeRange, "The noise carries. Something is shambling closer.");
            log(0, "APOC_HORDE event=wanderers base=%s heat=%.0f made=%d/%d", key.c_str(), b.heat, made, d.count);
        } else {
            Vec3 first{};
            int made = zombie_group(scene, home, target, d.count, TH::kSpawnMin, TH::kSpawnMax, angle, 0.12, ps, "horde", &first);
            if (made) {
                const char* dir = TH::compass(first.x - home.x, first.z - home.z);
                tell_near(ps, home, TH::kHomeRange + 100, std::string("You hear groaning from the ") + dir + "... a horde is coming for the noise.");
                pin("horde_" + key, "Horde (" + std::to_string(made) + ")", first.x, first.z, 240, 0xffc83c3c);
            }
            log(made ? 0 : 1, "APOC_HORDE event=horde base=%s heat_left=%.0f made=%d/%d from=(%.0f, %.0f)", key.c_str(), b.heat, made, d.count, first.x, first.z);
        }
    }
    if (now - last_log > 60) {
        last_log = now;
        for (auto& [key, b] : bases) {
            if (b.heat < 1) continue;
            std::string src;
            for (int i = 0; i < int(TH::Source::Count); ++i) if (b.by_source[i] > 0.05) { char s[48]; std::snprintf(s, sizeof s, "%s%s=%.0f", src.empty() ? "" : ",", TH::kSourceNames[i], b.by_source[i]); src += s; b.by_source[i] = 0; }
            log(0, "APOC_NOISE base=%s heat=%.0f (%s) value=%d added_last_min=%s", key.c_str(), b.heat, TH::heat_label(b.heat), b.value, src.empty() ? "-" : src.c_str());
        }
    }
}
void raids(uint8_t* scene, double now, const std::vector<Player>& ps) {
    if (!raiders_ready) return;
    for (auto it = pending_raids.begin(); it != pending_raids.end();) {
        if (now < it->when) { ++it; continue; }
        Vec3 from{};
        if (!ground_at(scene, it->from.x, it->from.z, it->home.y, from)) from = {it->from.x, it->home.y + 1, it->from.z};
        int made = raider_group(scene, from, it->home, it->count, true, it->value, "raid");
        log(made ? 0 : 1, "APOC_RAID event=raid base=%s made=%d/%d", it->base.c_str(), made, it->count);
        it = pending_raids.erase(it);
    }
    double age = session_age();
    if (now - last_raid_check >= TH::kRaidCheck) {
        last_raid_check = now;
        for (auto& [key, b] : bases) {
            Vec3 home{b.x, b.y, b.z};
            if (!someone_within(ps, home, TH::kHomeRange)) continue;
            TH::RaidRoll r = TH::raid_roll(b, now, age, last_any_raid, raiders_alive(), L::unit(roll()), roll());
            log(0, "APOC_RAID roll base=%s value=%d chance=%.3f go=%d", key.c_str(), b.value, TH::raid_chance(b.value), r.go ? 1 : 0);
            if (!r.go) continue;
            Vec3 from{};
            if (!ring_spot(scene, home, 120, TH::kSpawnMax, ps, L::unit(roll()), 0.3, from)) { log(1, "APOC_RAID base=%s no_spot", key.c_str()); b.last_raid = -1e9; continue; }
            last_any_raid = now;
            pending_raids.push_back({key, now + TH::kRaidWarning, r.count, {from.x, from.z}, home, b.value});
            const char* dir = TH::compass(from.x - home.x, from.z - home.z);
            tell_near(ps, home, TH::kHomeRange + 100, std::string("Raiders! ") + std::to_string(r.count) + " armed survivors are coming from the " + dir + ", after your workshop.");
            pin("raid_" + key, "Raiders (" + std::to_string(r.count) + ")", from.x, from.z, 300, 0xffe08a1e);
            log(0, "APOC_RAID warned base=%s count=%d from=(%.0f, %.0f) in=%.0fs", key.c_str(), r.count, from.x, from.z, TH::kRaidWarning);
            break;   // one raid at a time
        }
    }
    if (now - last_roam_check >= TH::kRoamCheck) {
        last_roam_check = now;
        if (age < TH::kQuietAfterLoad * 2 || now - last_roam < TH::kRoamCooldown || raiders_alive() >= TH::kMaxRaiders || ps.empty()) return;
        const Player& p = ps[size_t(roll() % ps.size())];
        for (const auto& [k, b] : bases) if (dist2(p.at, {b.x, b.y, b.z}) < TH::kRoamBaseClear * TH::kRoamBaseClear) return;
        bool town = false;
        for (const auto& q : T.placed) if (q.furn && dist2(q.at, p.at) < TH::kRoamTownRange * TH::kRoamTownRange) { town = true; break; }
        if (L::unit(roll()) >= TH::roam_chance(town)) return;
        Vec3 from{};
        if (!ring_spot(scene, p.at, 90, 130, ps, L::unit(roll()), 0.3, from)) return;
        last_roam = now;
        int n = std::min(TH::roam_size(roll()), TH::kMaxRaiders - raiders_alive());
        double a = L::unit(roll()) * 6.2831853;
        Vec3 ground{}, aim{p.at.x + 20 * std::sin(a), p.at.y, p.at.z + 20 * std::cos(a)};
        if (ground_at(scene, aim.x, aim.z, p.at.y, ground)) aim = ground;
        int made = raider_group(scene, from, aim, n, false, 0, town ? "roam_town" : "roam");
        if (made) tell_near(ps, from, 220, std::string("Voices carry from the ") + TH::compass(from.x - p.at.x, from.z - p.at.z) + ". Someone armed is out there.");
        log(0, "APOC_RAID event=roam town=%d made=%d/%d near_peer=%d", town ? 1 : 0, made, n, p.toast_id);
    }
}
void second(uint8_t* scene, double dt) {
    double now = seconds_now();
    if (scene != session_scene) {
        session_scene = scene; session_start = now; bases.clear(); spawned.clear(); pending_raids.clear();
        last_roam = last_any_raid = -1e9; last_raid_check = last_roam_check = now; last_log = now;
    }
    std::vector<Player> ps = players(scene);
    if (ps.empty()) return;
    base_scan(now, ps);
    steady_noise(scene, dt);
    events(scene, now, dt, ps);
    raids(scene, now, ps);
    check_spawns(scene, now);
}
// What the Base Beacon's menu says.
std::pair<std::string, std::string> beacon_rows(const Placed& p) {
    auto it = bases.find(p.key);
    double heat = it == bases.end() ? 0 : it->second.heat;
    int value = it == bases.end() ? 0 : it->second.value;
    char b[200];
    std::snprintf(b, sizeof b, "Noise within %.0f m heats this base: generators, engines, machines, power tools, gunshots. It fades over minutes. Value to raiders: %d%s.",
                  TH::kBaseRadius, value, value >= TH::kRaidMinValue ? " (worth a raid)" : "");
    return {std::string("Noise: ") + TH::heat_label(heat), b};
}

void install() {
    auto f = [](const anymaker::func_desc& d) { return route::function(d); };
    create_character = (create_character_t)f(bind::create_character);
    set_team = (set_team_t)f(bind::character_set_team);
    loadout = (outfit_t)f(bind::character_loadout);
    random_loot = (outfit_t)f(bind::character_random_loot);
    patrol = (patrol_t)f(bind::character_patrol_route);
    vec_ctor = (vec_life_t)f(bind::vec3_vector_ctor);
    vec_dtor = (vec_life_t)f(bind::vec3_vector_dtor);
    vec_push = (vec_push_t)f(bind::vec3_vector_push_back);
    actor_by_id = (actor_by_id_t)f(bind::actor_by_id);
    raiders_ready = TH::kRaidersEnabled && create_character && set_team && loadout && random_loot && patrol && vec_ctor && vec_dtor && vec_push && vec_ctor != vec_dtor;
    log(raiders_ready ? 0 : 1, "APOC_HOOK threat_raiders=%d (character=%d team=%d loadout=%d loot=%d patrol=%d vec=%d%d%d enabled=%d)", raiders_ready ? 1 : 0, !!create_character,
        !!set_team, !!loadout, !!random_loot, !!patrol, !!vec_ctor, !!vec_dtor, !!vec_push, TH::kRaidersEnabled ? 1 : 0);
    log(actor_by_id ? 0 : 1, "APOC_HOOK threat_spawn_checks=%d ground=%d", actor_by_id ? 1 : 0, raycast && get_group ? 1 : 0);
    void** c = route::cell(bind::on_projectiles_add);
    void* now = c && anymaker::readable(c, 8) ? *c : nullptr;
    bool right = now && (route::code_is(now, bind::on_projectiles_add.code_sig) || route::in_other_module(now));
    bool ok = right && h_projectiles.install(c, (void*)&hk_projectiles);
    log(ok ? 0 : 1, "APOC_HOOK threat_gunshots=%d (cell=%d right=%d)", ok ? 1 : 0, !!c, right ? 1 : 0);
}
void remove() { h_projectiles.remove((void*)&hk_projectiles); }
}  // namespace threatglue
// Wild noise and quarry guards: `count` walkers investigating `at` from 25-45 m, on the ground (APOC_NOISE, then an
// APOC_HORDE spawn line and its check). `why` must be a literal: the spawn check keeps it.
void noise_spawn(uint8_t* scene, const Vec3& at, int count, const char* why) {
    log(0, "APOC_NOISE wild why=%s count=%d at=(%.0f, %.0f)", why, count, at.x, at.z);
    threatglue::zombie_group(scene, at, at, count, 25, 45, L::unit(roll()), 1.0, {}, why);
}
