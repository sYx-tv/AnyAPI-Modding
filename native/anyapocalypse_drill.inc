// AnyApocalypse vehicle mining and hauling, the game side (included by anyapocalypse_mod.cpp after the water glue).
// The model is anyapocalypse_drills.h.
//   APOC_DRILL (host, server thread, every tick): each Drill Head near a player reads its shaft (the liquid_pump
//     class's torque node 0, as the Well: get_rps), casts a short ray down its bit from the tip (the gathering
//     raycast, every quarter second) for the ground or a rock prop, cuts at the shaft's speed, brakes the shaft with
//     the cut's work (apply_torque), wears (T.world.wear, repaired from its menu), makes noise, and hands every whole
//     unit to a storage part on its own vehicle (server_scene.vehicle_component.inventory.try_store_item: merges into
//     stacks there, then any free cells) or drops it under the bit.
//   APOC_WEIGHT (every PC): the host sums each player's carried kg into his screen message (Screen.load_kg); each
//     PC slows its own character: client_scene.actor_character.tick marks the authority character's physics, and
//     physics.actor_character.tick scales that one's tick_data.m_movement_input (x and z) by haul::speed_factor.
//     The HUD shows the load once it matters. Both hooks optional and logged; without them only the HUD line shows.
// Reuses the steam glue's shaft functions and the water glue's pump_shaft; without them the drills only show.
namespace drillglue {
namespace Dr = anyapocalypse::drill;
namespace Hl = anyapocalypse::haul;
using vstore_t = void (*)(uint8_t* inventory_component, uint8_t* item_ref, int32_t* out_stored_id);
vstore_t vstore = nullptr;
bool ready = false;

struct Readout {
    double rps = 0, ups = 0, power = 1, last_ray = -100, seen = 0, logged = 0, last_noise = 0;
    bool contact = false, shaft = false, broken = false;
    std::string under = "nothing", yield;
    L::Deposit deposit;
    int stores = -1, delivered = 0, dropped = 0;
    std::map<std::string, double> owed;   // units cut but not handed over yet
    Vec3 tip{};
};
std::map<std::string, Readout> readouts;

void install() {
    vstore = (vstore_t)route::function(bind::vehicle_inventory_try_store);
    ready = steamglue::get_rps && steamglue::apply_torque && steamglue::newtons_per_joule && raycast && hit_vector_ctor && hit_vector_dtor && get_group;
    log(ready ? 0 : 1, "APOC_HOOK drill=%d store=%d (rps=%d torque=%d raycast=%d): %s", ready ? 1 : 0, vstore && item_ref_ctor ? 1 : 0, !!steamglue::get_rps,
        !!steamglue::apply_torque, !!raycast, ready ? (vstore && item_ref_ctor ? "drills cut into storage on their vehicle" : "drills cut, output drops under the bit")
                                                    : "drill heads stand idle");
}

Vec3 rotate(const Mat34& m, const double p[3]) { return {m.v0[0] * p[0] + m.v1[0] * p[1] + m.v2[0] * p[2], m.v0[1] * p[0] + m.v1[1] * p[1] + m.v2[1] * p[2], m.v0[2] * p[0] + m.v1[2] * p[1] + m.v2[2] * p[2]}; }
Vec3 to_world(const Mat34& vt, const Mat34& ct, const double local[3]) {
    Vec3 inv = rotate(ct, local);
    double in_vehicle[3] = {ct.t[0] + inv.x, ct.t[1] + inv.y, ct.t[2] + inv.z};
    Vec3 w = rotate(vt, in_vehicle);
    return {vt.t[0] + w.x, vt.t[1] + w.y, vt.t[2] + w.z};
}
// What lies under the bit: a ray from inside the bit, down its own axis, past the tip by kContactReach.
bool touches(uint8_t* scene, const Vec3& tip, const Vec3& down, std::string& under) {
    double back = 0.3;
    Ray ray{{tip.x - down.x * back, tip.y - down.y * back, tip.z - down.z * back}, {down.x, down.y, down.z}};
    double reach = back + Dr::kContactReach;
    anymaker::gc_vector_raw hits{};
    hit_vector_ctor(&hits);
    bool any = false, rock = false;
    raycast(&any, scene + off::server_physics, &ray, &reach, &hits);
    uint32_t got = 0;
    if (any && hits.element_size == 72 && hits.count > 0 && hits.count < 256 && anymaker::readable(hits.buffer, size_t(hits.capacity) * 72))
        for (int32_t i = 0; i < hits.count; ++i) {
            const uint8_t* h = reinterpret_cast<const uint8_t*>(hits.at<RaycastHit>(i));
            if (!h) continue;
            int32_t g = 0;
            get_group(&g, h);
            if (Dr::rock_group(uint32_t(g), kGroupTerrain, kGroupProp)) { rock = true; got |= uint32_t(g); }
        }
    hit_vector_dtor(&hits);
    under = !rock ? "nothing (lower it to the ground)" : (got & kGroupTerrain) ? "rock" : "a rock prop";
    return rock;
}
// The storage parts (stock class inventory: our Ore Bin, tool boxes, vehicle containers) on a vehicle.
std::vector<uint8_t*> stores_of(uint8_t* vehicle) {
    std::vector<uint8_t*> out;
    for_each_component(vehicle, [&](uint8_t* c) {
        const uint8_t* def = rd<const uint8_t*>(c, off::component_definition);
        if (!def || !anymaker::readable(def, off::part_class + 32)) return;
        if (read_string(def + off::part_class) == "inventory" && anymaker::readable(c, 616)) out.push_back(c);
    });
    return out;
}
// One storage part takes the item (whole or a merge of part of it). True when nothing is left to place.
bool store_in(uint8_t* comp, const Ref& item) {
    if (!vstore || !item_ref_ctor || g_store_off || !item.ptr) return false;
    alignas(16) uint8_t ref[64]{};
    bool stored = false;
    APOC_TRY {
        item_ref_ctor(ref);
        auto reset = reinterpret_cast<item_ref_reset_t>(anymaker::typeinfo_of(ref).method(4));
        if (!route::executable(reinterpret_cast<void*>(reset))) return false;
        reset(ref, &item);
        if (rd<uint8_t*>(ref, off::item_ref_element + 8) != item.ptr) return false;
        int32_t stored_id = -1;
        vstore(comp, ref, &stored_id);
        stored = rd<uint8_t*>(ref, off::item_ref_element + 8) == nullptr;
        if (!stored) ref_dtor(reinterpret_cast<Ref*>(ref + off::item_ref_element));
    } APOC_EXCEPT { vstore = nullptr; log(2, "APOC_DRILL store=off reason=native_exception"); return false; }
    return stored;
}
// Hands `count` of a material to the vehicle's storage, the rest drops at `at`. Returns how many went in.
int deliver(uint8_t* scene, uint8_t* vehicle, const std::string& id, int count, const Vec3& at, Readout& r) {
    auto ii = T.item_defs.find(id);
    if (ii == T.item_defs.end() || count <= 0) return 0;
    std::vector<uint8_t*> stores = stores_of(vehicle);
    r.stores = int(stores.size());
    int in = 0;
    while (count > 0) {
        Ref item{};
        create_item(&item, ii->second, scene);
        if (!item.ptr) break;
        const L::Material* m = L::material(id);
        int n = std::min(count, m ? m->stack : 1);
        set_count(item.ptr, off::ammo_count, n);
        count -= n;
        bool stored = false;
        for (uint8_t* s : stores) if (store_in(s, item)) { stored = true; break; }
        if (stored) { in += n; ref_dtor(&item); continue; }
        int left = std::max(0, rd<int32_t>(item.ptr, off::ammo_count + off::property_value));   // a partial merge leaves the rest here
        in += n - std::min(n, left);
        Vec3 drop{at.x, at.y + 0.3, at.z};
        drop_at(scene, drop, item);
        r.dropped += left;
    }
    return in;
}

// ------------------------------------------------------------------ the tick (host, every tick)
void tick(uint8_t* scene) {
    if (!ready) return;
    std::unordered_map<std::string, const Placed*> by_key;
    std::set<int32_t> vehicles;
    for (const auto& p : T.placed) if (Dr::is_drill(p.def->kind) && !p.furn) { by_key[p.key] = &p; vehicles.insert(p.vehicle); }
    if (by_key.empty()) return;
    double dt = steamglue::delta_time && std::isfinite(*steamglue::delta_time) && *steamglue::delta_time > 0 && *steamglue::delta_time < 0.5 ? *steamglue::delta_time : 1.0 / 60;
    double now = seconds_now();
    vehicle_reads::for_each_ref(scene + off::server_vehicles, 65536, [&](uint8_t* vehicle) {
        if (!anymaker::readable(vehicle, off::vehicle_transform + 96)) return true;
        int32_t vid = rd<int32_t>(vehicle, off::vehicle_id);
        if (!vehicles.count(vid)) return true;
        Mat34 vt = rd<Mat34>(vehicle, off::vehicle_transform);
        for_each_component(vehicle, [&](uint8_t* c) {
            auto it = by_key.find(key_of(vid, rd<int32_t>(c, off::component_id)));
            if (it == by_key.end()) return;
            const Placed& p = *it->second;
            auto d = T.part_defs.find(p.def->id);
            if (d == T.part_defs.end() || d->second != rd<const uint8_t*>(c, off::component_definition)) return;
            if (!anymaker::readable(c, waterglue::wo::pump_torque + 16)) return;
            Readout& r = readouts[p.key];
            uint8_t* shaft = waterglue::pump_shaft(c);
            double rps = 0;
            if (shaft) steamglue::get_rps(&rps, shaft);
            if (!std::isfinite(rps)) rps = 0;
            if (!r.shaft && shaft) log(0, "APOC_DRILL drill=%s shaft=1", p.key.c_str());
            r.shaft = shaft != nullptr; r.rps = rps; r.seen = now;
            L::Wear& w = T.world.wear[p.key];
            L::WearFx fx = L::wear_fx(w, L::WearKind::Pump);
            r.broken = w.condition <= 0.5;
            r.power = r.broken ? 0 : std::max(0.0, std::min(1.0, fx.power));
            if (std::fabs(rps) >= Dr::kMinRps && now - r.last_ray >= 0.25) {   // what is under the bit, four times a second
                r.last_ray = now;
                Mat34 ct{};
                component_transform(&ct, c);
                double tip[3]; Dr::drill_tip(tip);
                double up[3] = {0, 1, 0};
                Vec3 at = to_world(vt, ct, tip), uc = rotate(ct, up);
                double ucv[3] = {uc.x, uc.y, uc.z};
                Vec3 u = rotate(vt, ucv);
                double len = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
                Vec3 down = len > 0.5 ? Vec3{-u.x / len, -u.y / len, -u.z / len} : Vec3{0, -1, 0};
                r.tip = at;
                APOC_TRY { r.contact = touches(scene, at, down, r.under); } APOC_EXCEPT { r.contact = false; }
                r.deposit = L::deposit_at(T.seed, at.x, at.z);
            } else if (std::fabs(rps) < Dr::kMinRps) r.contact = false;
            Dr::Cut cut = Dr::cut_step(rps, dt, r.contact, Dr::richness_factor(r.deposit), r.power);
            r.ups = cut.ups;
            if (shaft && cut.joules > 0) {
                double mass = anymaker::readable(shaft + steamglue::so::node_mass, 8) ? rd<double>(shaft, steamglue::so::node_mass) : 0;
                double t = Dr::brake_torque(cut.joules, *steamglue::newtons_per_joule, mass, rps);
                if (t != 0) steamglue::apply_torque(shaft, &t);
            }
            if (cut.units <= 0) return;
            L::wear_tick(w, dt * L::wear_rate(L::WearKind::Pump) * Dr::kWearScale, Dr::cut_load(cut.ups), 0);
            T.dirty = true;
            // Cut units become material: each whole unit picks what it is from the deposit under the bit.
            double& owe = r.owed["cut"];
            owe += cut.units;
            while (owe >= 1) {
                owe -= 1;
                r.owed[Dr::pick_yield(r.deposit, roll())] += 1;
            }
            for (auto& [id, n] : r.owed) {
                if (id == "cut" || n < 1) continue;
                int whole = int(n);
                n -= whole;
                int in = deliver(scene, vehicle, id, whole, r.tip, r);
                r.delivered += in;
                r.yield = id;
            }
            if (now - r.last_noise > Dr::kNoiseEvery) {
                r.last_noise = now;
                if (L::unit(roll()) < Dr::kNoiseChance) noise_spawn(scene, r.tip, 1 + int(roll() % 2), "drill");
            }
            if (now - r.logged > 60) {
                r.logged = now;
                log(0, "APOC_DRILL drill=%s rps=%.1f cut=%.2f/min under=%s ore=%s rich=%.2f stores=%d delivered=%d dropped=%d condition=%.0f", p.key.c_str(), rps,
                    cut.ups * 60, r.under.c_str(), L::kOreNames[int(r.deposit.ore)], r.deposit.richness, r.stores, r.delivered, r.dropped, w.condition);
            }
        });
        return true;
    });
}

// ------------------------------------------------------------------ the drill's menu
L::Screen panel(const Placed& p, const std::vector<L::Have>& have) {
    L::Screen s;
    s.panel = true; s.any = true; s.title = shown(p);
    L::Tab main{p.def->name, {}};
    auto info = [&](const std::string& label, const std::string& detail) { main.rows.push_back({label, detail, "", L::Act::None, 0, 0, false, ""}); };
    auto it = readouts.find(p.key);
    const Readout* r = it != readouts.end() && seconds_now() - it->second.seen < 3 ? &it->second : nullptr;
    if (!ready) info("Not running", "The shaft or raycast functions weren't found in this game build (see the log, APOC_HOOK drill).");
    if (!r) info("Idle", "Drive its shaft (the torque face on the right of the gear head) from an engine, gearbox or belt.");
    else {
        char b[200];
        std::snprintf(b, sizeof b, "Shaft: %.0f rpm", std::fabs(r->rps) * 60);
        info(b, std::fabs(r->rps) < Dr::kMinRps ? "It needs at least " + std::to_string(int(Dr::kMinRps * 60)) + " rpm to cut." : "Best up to " + std::to_string(int(Dr::kMaxRps * 60)) + " rpm; the cut brakes the shaft, so a weak engine slows.");
        info("Under the bit: " + r->under, r->contact ? (r->deposit.ore == L::Ore::None ? std::string("Bare rock: stone and some sand.")
                                                                                  : std::string(r->deposit.quarry ? "A quarry: " : "An outcrop: ") + L::kOreNames[int(r->deposit.ore)] + " (" + std::to_string(int(std::lround(r->deposit.richness * 100))) + "% rich).")
                                                      : "Lower it until the bit's tip touches the ground or a rock.");
        std::snprintf(b, sizeof b, "Cutting: %.1f a minute", r->ups * 60);
        info(b, r->stores > 0 ? "Into " + std::to_string(r->stores) + " storage part" + (r->stores == 1 ? "" : "s") + " on this vehicle." : r->stores == 0 ? "No storage on this vehicle: it drops under the bit. Fit an Ore Bin." : "Fit an Ore Bin (or any storage) on this vehicle to catch it.");
        if (r->delivered || r->dropped) info("So far: " + std::to_string(r->delivered) + " stored, " + std::to_string(r->dropped) + " dropped", r->yield.empty() ? "" : "Last: " + name_of(r->yield) + ".");
    }
    auto w = T.world.wear.find(p.key);
    if (w != T.world.wear.end()) {
        char b[160];
        std::snprintf(b, sizeof b, "Bit: %.0f%% (%s)", w->second.condition, w->second.condition <= 0.5 ? "worn out: it cuts nothing" : "worn bits cut slower");
        std::vector<L::Stack> cost = L::repair_cost_for(w->second, L::WearKind::Pump);
        L::Recipe rc; rc.inputs = cost;
        std::vector<L::Take> take; std::vector<L::Stack> missing;
        bool can = !cost.empty() && L::plan_craft(rc, have, take, missing);
        main.rows.push_back({b, cost.empty() ? std::string("Like new.") : "Repair: " + L::stacks_text(cost) + " (at a Workbench or Machine Shop within 4 m)", "Repair", L::Act::Repair, p.vehicle, p.component, can, ""});
    }
    s.tabs.push_back(std::move(main));
    s.footer = "Drill Head: torque face on the gear head's right side, data port on its left. Loud: it draws zombies.";
    return s;
}
}  // namespace drillglue

// ------------------------------------------------------------------ APOC_WEIGHT: the carried load (every PC)
namespace haulglue {
namespace Hl = anyapocalypse::haul;
namespace wo {
constexpr ptrdiff_t client_actor_is_authority = 488;     // client_scene.actor.m_is_authority (0.2.0 types.json)
constexpr ptrdiff_t client_character_physics = 2072;     // client_scene.actor_character._m_physics
constexpr ptrdiff_t tick_data_movement_input = 32;       // physics_actor.tick_data.m_movement_input (vec3)
}  // namespace wo
using client_tick_t = void (*)(void*, void*, void*, void*, void*, void*);
using physics_tick_t = void (*)(void*, void*, void*, void*, void*, void*, void*, void*, void*, void*, void*);
anymaker::cell_hook h_client, h_physics;
thread_local void* t_local_physics = nullptr;   // the authority character's physics, during its client tick
std::atomic<double> g_factor{1.0};
std::atomic<int> g_applied{0};

double carried_kg(const std::vector<Carried>& carry) {
    double kg = 0;
    for (const auto& c : carry) kg += Hl::item_kg(c.def_id, c.cls, c.count, c.part, c.litres);
    return kg;
}
void hk_client(void* self, void* client, void* scene, void* a, void* b, void* c) {
    auto* s = static_cast<uint8_t*>(self);
    void* before = t_local_physics;
    if (s && anymaker::readable(s + wo::client_actor_is_authority, 1) && s[wo::client_actor_is_authority]) t_local_physics = s + wo::client_character_physics;
    reinterpret_cast<client_tick_t>(h_client.original)(self, client, scene, a, b, c);
    t_local_physics = before;
}
void hk_physics(void* self, void* debug, void* physics, void* data, void* a, void* b, void* c, void* d, void* e, void* f, void* g) {
    double k = g_factor.load();
    if (self && self == t_local_physics && k < 0.999 && data && anymaker::readable(static_cast<uint8_t*>(data) + wo::tick_data_movement_input, 24)) {
        auto* in = reinterpret_cast<double*>(static_cast<uint8_t*>(data) + wo::tick_data_movement_input);
        if (std::isfinite(in[0]) && std::isfinite(in[2])) { in[0] *= k; in[2] *= k; }   // horizontal only: jumps and swimming up stay
        if (g_applied.fetch_add(1) == 0) log(0, "APOC_WEIGHT applied factor=%.2f (the first slowed tick)", k);
    }
    reinterpret_cast<physics_tick_t>(h_physics.original)(self, debug, physics, data, a, b, c, d, e, f, g);
}
void install() {
    int c = wearglue::hook(bind::client_character_tick, h_client, (void*)&hk_client);
    int p = c == 1 ? wearglue::hook(bind::physics_character_tick, h_physics, (void*)&hk_physics) : 0;
    if (c == 1 && p != 1) h_client.remove((void*)&hk_client);
    log(c == 1 && p == 1 ? 0 : 1, "APOC_HOOK weight=%d (client_tick=%d physics_tick=%d; 0 no route, 2 not writable, 3 wrong function): %s", c == 1 && p == 1 ? 1 : 0, c, p,
        c == 1 && p == 1 ? "a heavy load slows the player" : "the load shows on the HUD only");
}
void remove() {
    h_physics.remove((void*)&hk_physics);
    h_client.remove((void*)&hk_client);
}
// The load the local player carries, from his screen (the host's own or the host's message): sets the factor.
void set_load(double kg) {
    double f = kg >= 0 ? Hl::speed_factor(kg) : 1.0;
    double was = g_factor.exchange(f);
    if (std::fabs(was - f) > 0.05) log(0, "APOC_WEIGHT load=%.1fkg factor=%.2f", kg, f);
}
}  // namespace haulglue
