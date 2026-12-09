// AnyApocalypse water, the game side (included by anyapocalypse_mod.cpp after the steam glue, server thread / host
// only). The model is anyapocalypse_water.h; this runs it on the parts' own game contents (APOC_WATER in the log):
//   Rain Catcher (gas/liquid heat exchanger class): rain goes into its liquid content while the game's weather at its
//     position says it rains (weather_manager.get_weather_data + weather_data.rain_factor).
//   Well (liquid pump class): water goes into its liquid content 0 from presses, steady pumping and its shaft (the
//     shaft's speed through get_rps, the lift's work taken back with apply_torque, as the stock pump does).
//   Town water points (water_tank_a, watercooler_a): a supply in the world file, no game content.
//   Fills: a carried liquid container gets the water in its own m_liquid_content (the stock item tick shows the
//     fill); a canteen gets its uses back. The source loses the same litres.
// It reuses the steam glue's content and torque functions; without them nothing here runs (logged). Without the
// weather functions the catchers stay dry and planters get no rain (logged), the rest still works.
namespace waterglue {
namespace W = anyapocalypse::water;
namespace wo {
constexpr ptrdiff_t pump_content_0 = 480, pump_content_1 = 712;   // liquid_pump.m_content_0 / _1 (0.2.0 types.json)
constexpr ptrdiff_t pump_nodes = 944;                             // m_liquid_nodes._m_nodes (a vector: count at +12)
constexpr ptrdiff_t pump_torque = 1024;                           // m_torque_data
constexpr ptrdiff_t hx_liquid = 536;                              // heat_exchanger_gas_liquid.m_content_b
constexpr ptrdiff_t item_liquid = 296;                            // item_world.liquid_container.m_liquid_content
constexpr ptrdiff_t canteen_uses = 152;                           // item_world.canteen.m_uses
constexpr ptrdiff_t scene_weather = 2992;                         // server_scene.m_weather
constexpr ptrdiff_t weather_precipitation = 8;                    // weather_data.m_precipitation_factor
}  // namespace wo
using weather_get_t = void (*)(void* ret, const void* manager, const Vec3* at, const double* time_of_day);
using rain_factor_t = void (*)(double* ret, const void* data);
weather_get_t weather_get;
rain_factor_t rain_factor_fn;
bool ready = false, weather_ok = false;
double cycle = 0.5;                 // the time of day the weather is read at (the host's world time)
double hours_per_second = 24.0 / 1800.0;   // in-game hours a real second, from the day clock (a 30 min day until known)

struct Readout {
    double level = 0, cap = 0, rain = -1, lph = 0, rps = 0, shaft_lps = 0, steady_lps = 0;
    int ports = 0;
    bool site_ok = true, shaft = false;
    double seen = 0, last_press = 0, logged = 0, last_rain_read = -100;
    Vec3 at{};
};
std::map<std::string, Readout> readouts;
std::map<std::string, double> pending;            // key -> litres to add (+) or draw (-) at its next tick
std::map<std::string, int32_t> steady_peer;       // well key -> the peer pumping it steadily

// The rain factor at a point (0..1), -1 if the weather can't be read.
double rain_at(uint8_t* scene, const Vec3& at) {
    if (!weather_ok || !scene) return -1;
    double out = -1;
    APOC_TRY {
        alignas(16) uint8_t data[64] = {};
        double tod = cycle;
        weather_get(data, scene + wo::scene_weather, &at, &tod);
        double r = -1;
        if (rain_factor_fn) rain_factor_fn(&r, data);
        else r = W::clampd(rd<double>(data, wo::weather_precipitation), 0, 1);   // the raw factor (no threshold) as a fallback
        out = std::isfinite(r) ? W::clampd(r, 0, 1) : -1;
    } APOC_EXCEPT { out = -1; }
    return out;
}

void install() {
    auto fn = [](const anymaker::func_desc& d) { return route::function(d); };
    weather_get = (weather_get_t)fn(bind::weather_get_data);
    rain_factor_fn = (rain_factor_t)fn(bind::weather_rain_factor);
    ready = steamglue::liquid_modify && steamglue::get_rps && steamglue::apply_torque && steamglue::newtons_per_joule;
    weather_ok = weather_get != nullptr;
    g_item_liquid_modify = steamglue::liquid_modify;
    log(ready && weather_ok ? 0 : 1, "APOC_HOOK water=%d weather=%d (liquid_modify=%d rps=%d torque=%d get_weather_data=%d rain_factor=%d)", ready ? 1 : 0,
        weather_ok ? 1 : 0, !!steamglue::liquid_modify, !!steamglue::get_rps, !!steamglue::apply_torque, !!weather_get, !!rain_factor_fn);
}

// The liquid pump class's shaft: torque node 0, made for its "torque" surface.
uint8_t* pump_shaft(uint8_t* comp) {
    uint8_t* arr = comp + wo::pump_torque;
    if (!anymaker::readable(arr, 16)) return nullptr;
    uint8_t* buf = rd<uint8_t*>(arr, 0);
    int32_t count = rd<int32_t>(arr, 8), size = rd<int32_t>(arr, 12);
    if (!buf || count < 1 || count > 8 || size != steamglue::so::node_size || !anymaker::readable(buf, size_t(size))) return nullptr;
    return rd<uint8_t*>(buf, steamglue::so::node_component) == comp ? buf : nullptr;
}
double water_in(const uint8_t* c) { return steamglue::amount_of(c, steamglue::so::kWater); }
void add_water(uint8_t* c, double litres) { if (litres != 0 && std::isfinite(litres)) steamglue::liquid_modify(c, &steamglue::so::kWater, &litres); }

// Once a second (host): the rain at each catcher and planter, the day clock's pace, town supplies refilling.
void second(uint8_t* scene, double dt, double day_delta, double time_of_day) {
    if (time_of_day >= 0 && time_of_day < 1) cycle = time_of_day;
    if (dt > 0 && day_delta > 0 && day_delta < 0.5) hours_per_second = W::clampd(day_delta * 24 / dt, 1e-4, 1.0);
    double now = seconds_now();
    for (const auto& p : T.placed) {
        if (p.def->kind != L::PartKind::RainCatcher && p.def->kind != L::PartKind::Planter) continue;
        Readout& r = readouts[p.key];
        if (p.furn) {                                   // town water: its supply refills by the in-game day
            W::Supply s = W::town_supply(p.furn->id);
            L::WaterState& st = T.world.water[p.key];
            double before = st.supply;
            st.supply = W::supply_refill(st.supply, s, day_delta > 0 && day_delta < 0.5 ? day_delta : 0);
            if (st.supply != before) T.dirty = true;
            r.level = st.supply; r.cap = s.start_l; r.seen = now; r.at = p.at;
            continue;
        }
        if (now - r.last_rain_read >= 1.0) { r.rain = rain_at(scene, p.at); r.last_rain_read = now; }
        r.lph = W::rain_lph(r.rain);
    }
}
// Is it raining at this planter (the last second's read)? Planters the scan hasn't seen count as dry.
bool raining_at_key(const std::string& key) { auto it = readouts.find(key); return it != readouts.end() && W::raining(it->second.rain); }

// ------------------------------------------------------------------ the tick
void tick(uint8_t* scene) {
    if (!ready) return;
    std::unordered_map<std::string, const Placed*> by_key;
    std::set<int32_t> vehicles;
    for (const auto& p : T.placed) if (W::is_water(p.def->kind) && !p.furn) { by_key[p.key] = &p; vehicles.insert(p.vehicle); }
    if (by_key.empty()) return;
    double dt = steamglue::delta_time && std::isfinite(*steamglue::delta_time) && *steamglue::delta_time > 0 && *steamglue::delta_time < 0.5 ? *steamglue::delta_time : 1.0 / 60;
    double now = seconds_now();
    vehicle_reads::for_each_ref(scene + off::server_vehicles, 65536, [&](uint8_t* vehicle) {
        if (!anymaker::readable(vehicle, off::vehicle_id + 4)) return true;
        int32_t vid = rd<int32_t>(vehicle, off::vehicle_id);
        if (!vehicles.count(vid)) return true;
        for_each_component(vehicle, [&](uint8_t* c) {
            auto it = by_key.find(key_of(vid, rd<int32_t>(c, off::component_id)));
            if (it == by_key.end()) return;
            const Placed& p = *it->second;
            auto d = T.part_defs.find(p.def->id);
            if (d == T.part_defs.end() || d->second != rd<const uint8_t*>(c, off::component_definition)) return;
            bool well = p.def->kind == L::PartKind::Well;
            if (!anymaker::readable(c, well ? wo::pump_torque + 16 : wo::hx_liquid + 56)) return;
            uint8_t* content = c + (well ? wo::pump_content_0 : wo::hx_liquid);
            if (!steamglue::content_ok(content)) return;
            Readout& r = readouts[p.key];
            double level = water_in(content), cap = steamglue::capacity_of(content);
            double add = 0;
            auto q = pending.find(p.key);
            if (q != pending.end()) { add += q->second; pending.erase(q); }
            if (!well) {                                                       // rain
                add += W::rain_step(level + add, cap, r.rain, hours_per_second * dt);
            } else {
                L::WaterState& st = T.world.water[p.key];
                r.site_ok = W::well_site_ok(L::land().is_land(p.at.x, p.at.z), p.at.y);
                if (!r.site_ok) { if (add > 0) add = 0; st.steady = 0; }
                // Steady hand pumping, while the one pumping stays by it.
                r.steady_lps = 0;
                if (st.steady && r.site_ok) {
                    auto sp = steady_peer.find(p.key);
                    uint8_t* peer = peer_of(scene, sp == steady_peer.end() ? -1 : sp->second);
                    if (!peer || dist2(peer_pos(peer), p.at) > W::kSteadyRange * W::kSteadyRange) {
                        st.steady = 0; T.dirty = true;
                        if (peer) toast(sp == steady_peer.end() ? -1 : sp->second, "You stopped pumping the well.");
                    } else {
                        double l = W::steady_step(level + add, cap, dt);
                        add += l; r.steady_lps = l / dt;
                    }
                }
                // The shaft: water for every turn, the lift's work off the shaft.
                uint8_t* shaft = pump_shaft(c);
                double rps = 0;
                if (shaft) steamglue::get_rps(&rps, shaft);
                if (!std::isfinite(rps)) rps = 0;
                W::ShaftOut o = r.site_ok ? W::shaft_step(rps, dt, level + add, cap) : W::ShaftOut{};
                if (shaft && o.joules > 0) {
                    double mass = anymaker::readable(shaft + steamglue::so::node_mass, 8) ? rd<double>(shaft, steamglue::so::node_mass) : 0;
                    double t = W::brake_torque(o.joules, *steamglue::newtons_per_joule, mass, rps);
                    if (t != 0) steamglue::apply_torque(shaft, &t);
                }
                add += o.litres;
                if (!r.shaft && shaft) log(0, "APOC_WATER well=%s shaft=1 cap=%.1fL site=%d", p.key.c_str(), cap, r.site_ok ? 1 : 0);
                r.shaft = shaft != nullptr; r.rps = rps; r.shaft_lps = o.lps;
                const uint8_t* nodes = c + wo::pump_nodes;
                int32_t n = anymaker::readable(nodes, 16) ? rd<int32_t>(nodes, 12) : 0;
                r.ports = n >= 0 && n <= 8 ? n : 0;
            }
            if (add < 0) add = -std::min(-add, level);                        // a draw takes what is there
            add = std::min(add, std::max(0.0, cap - level));                  // never over the content's capacity
            if (add != 0) add_water(content, add);
            r.level = level + add; r.cap = cap; r.seen = now; r.at = p.at;
            if (now - r.logged > 120 && (r.lph > 0 || r.shaft_lps > 0)) {
                r.logged = now;
                log(0, "APOC_WATER part=%s level=%.1f/%.1fL rain=%.2f (%.1f L/h) shaft=%.1frps %.2fL/s", p.key.c_str(), r.level, cap, r.rain, r.lph, r.rps, r.shaft_lps);
            }
        });
        return true;
    });
}

// ------------------------------------------------------------------ the menu
std::string litres(double l) { char b[32]; std::snprintf(b, sizeof b, l < 10 ? "%.1f L" : "%.0f L", std::max(0.0, l)); return b; }
const Readout* fresh(const std::string& key) { auto it = readouts.find(key); return it != readouts.end() && seconds_now() - it->second.seen < 3 ? &it->second : nullptr; }
// Litres a source can give now (the last tick's level, less draws already queued).
double available(const Placed& p) {
    const Readout* r = fresh(p.key);
    if (!r) return 0;
    double queued = 0;
    auto q = pending.find(p.key);
    if (q != pending.end()) queued = q->second;
    return std::max(0.0, r->level + std::min(0.0, queued));
}
double container_litres(const Carried& c) {
    const uint8_t* lc = c.item + wo::item_liquid;
    return anymaker::readable(lc, 56) ? steamglue::amount_of(lc, steamglue::so::kWater) : 0;
}
double container_cap(const Carried& c) {
    const uint8_t* lc = c.item + wo::item_liquid;
    double cap = anymaker::readable(lc, 56) ? rd<double>(lc, steamglue::so::capacity) : 0;
    return std::isfinite(cap) && cap > 0 && cap < 1000 ? cap : 0;
}
// The stock liquid content holds one liquid: a container with petrol or oil in it takes no water.
bool holds_other(const Carried& c) {
    const uint8_t* lc = c.item + wo::item_liquid;
    if (!anymaker::readable(lc, 56)) return true;
    double vol = rd<double>(lc, steamglue::so::volume);
    return std::isfinite(vol) && vol > container_litres(c) + 0.01;
}
int canteen_uses(const Carried& c) {
    if (!anymaker::readable(c.item + wo::canteen_uses, 4)) return W::kCanteenUses;
    return std::max(0, std::min(W::kCanteenUses, rd<int32_t>(c.item, wo::canteen_uses)));
}

L::Screen panel(const Placed& p, const std::vector<Carried>& carry) {
    L::Screen s;
    s.panel = true; s.any = true; s.title = shown(p);
    const Readout* r = fresh(p.key);
    L::WaterState& st = T.world.water[p.key];
    L::Tab main{p.furn ? std::string("Water") : std::string(p.def->name), {}};
    auto info = [&](const std::string& label, const std::string& detail) { main.rows.push_back({label, detail, "", L::Act::None, 0, 0, false, ""}); };
    if (!ready) info("Not running", "The liquid functions weren't found in this game build (see the log, APOC_HOOK water).");
    double avail = available(p);
    if (p.furn) {
        W::Supply sup = W::town_supply(p.furn->id);
        info("Water left: " + litres(r ? r->level : W::supply_refill(st.supply, sup, 0)) + " of " + litres(sup.start_l),
             sup.refill_l_per_day > 0 ? "Its roof tank tops up about " + litres(sup.refill_l_per_day) + " a day." : "One bottle: it doesn't refill.");
    } else if (p.def->kind == L::PartKind::RainCatcher) {
        double cap = r ? std::min(r->cap, W::kCatcherCapL) : W::kCatcherCapL;
        info("Level: " + litres(r ? r->level : 0) + " of " + litres(cap), r && r->cap < W::kCatcherCapL - 1 ? "The game sized its cistern at " + litres(r->cap) + "." :
             "Bolt a Liquid Port on low down (by the tap) and pipe it to a tank or a boiler.");
        if (!weather_ok) info("Raining: unknown", "The weather functions weren't found in this game build (see the log, APOC_HOOK water).");
        else if (r && r->rain >= 0) info(std::string("Raining: ") + (W::raining(r->rain) ? "yes" : "no"),
                                         W::raining(r->rain) ? "Catching " + litres(r->lph) + " an in-game hour (" + std::to_string(int(std::lround(r->rain * 100))) + "% rain)." :
                                                               "Fills " + litres(W::kRainMmPerHour * W::kCatchM2) + " an in-game hour in steady rain. It needs open sky.");
        else info("Raining: ...", "Reading the weather.");
    } else {
        double cap = r ? std::min(r->cap, W::kWellCapL) : W::kWellCapL;
        info("Pump head: " + litres(r ? r->level : 0) + " of " + litres(cap), r && r->ports == 0 ? "Bolt a Liquid Port on the spout and pipe it to a tank, or fill a container here." :
             "The first Liquid Port bolted on takes the water.");
        if (r && !r->site_ok) info("No water here", "A well has to stand on land, above the sea.");
        if (r) {
            double rate = r->shaft_lps + r->steady_lps;
            info("Rate: " + (rate > 0 ? litres(rate * 60) + " a minute" : std::string("idle")),
                 r->shaft_lps > 0 ? "Shaft " + std::to_string(int(std::lround(r->rps * 60))) + " rpm: " + litres(r->shaft_lps * 60) + " a minute." :
                 "Drive the shaft on its side from an engine or belt: " + litres(W::kLitresPerRev) + " a turn, up to " + litres(W::kMaxShaftLps * 60) + " a minute.");
        }
        bool room = r && r->site_ok && r->level < std::min(r->cap, W::kWellCapL) - 0.05;
        main.rows.push_back({"Pump", "Work the handle: about " + litres(W::kPressL) + " a press.", "Pump", L::Act::WaterSource, int(W::Do::Press), 0, room, ""});
        main.rows.push_back({std::string("Pump steadily: ") + (st.steady ? "on" : "off"), st.steady ? "About " + litres(W::kSteadyLps * 60) + " a minute while you stay by it." : "Keep pumping, slowly, while you stand here.",
                             st.steady ? "Stop" : "Start", L::Act::WaterSource, int(W::Do::Steady), st.steady ? 0 : 1, r && r->site_ok, ""});
    }
    // Fill what the player carries.
    int fills = 0;
    for (const auto& c : carry) {
        if (c.part) continue;
        if (W::is_liquid_container(c.cls)) {
            double have = container_litres(c), cap = container_cap(c);
            if (cap <= 0) continue;
            bool other = holds_other(c);
            double l = W::fill_litres(have, cap, avail);
            main.rows.push_back({"Fill " + name_of(c.def_id) + " (" + litres(have) + " of " + litres(cap) + ")",
                                 other ? "It has something else in it: empty it first." : l > 0 ? "Takes " + litres(l) + " from here." : have >= cap - 0.01 ? "It's full." : "No water here yet.",
                                 "Fill", L::Act::WaterSource, int(W::Do::Fill), c.id, !other && l > 0.05, c.def_id});
            ++fills;
        } else if (c.cls == "canteen") {
            int uses = canteen_uses(c), add = W::canteen_fill(uses, avail);
            main.rows.push_back({"Fill " + name_of(c.def_id) + " (" + std::to_string(uses) + " of " + std::to_string(W::kCanteenUses) + " drinks)",
                                 add > 0 ? "Takes " + litres(add * W::kLitresPerCanteenUse) + " from here." : uses >= W::kCanteenUses ? "It's full." : "No water here yet.",
                                 "Fill", L::Act::WaterSource, int(W::Do::Fill), c.id, add > 0, c.def_id});
            ++fills;
        }
    }
    if (!fills) info("Nothing to fill", "Carry a Water Container or a Canteen to fill it here. Boil it at a stove for clean water.");
    s.tabs.push_back(std::move(main));
    s.footer = p.furn ? "Town water: finite. Build a Rain Catcher or a Well for your own." :
               p.def->kind == L::PartKind::RainCatcher ? "Data port: total_liquid_volume / liquid_capacity = level." :
                                                        "Torque face on the side of the drive box; liquid port on the spout.";
    return s;
}

// The menu's buttons (host).
void act(uint8_t* scene, uint8_t* peer, int32_t peer_id, const Placed& p, const L::Request& q) {
    (void)scene;
    double now = seconds_now();
    Readout& r = readouts[p.key];
    L::WaterState& st = T.world.water[p.key];
    if (W::Do(q.a) == W::Do::Press && p.def->kind == L::PartKind::Well && !p.furn) {
        if (!r.site_ok) { toast(peer_id, "This well is dry: it has to stand on land."); return; }
        if (now - r.last_press < W::kPressCooldownS) return;
        r.last_press = now;
        double l = W::press(r.level + std::max(0.0, pending[p.key]), r.cap > 0 ? r.cap : W::kWellCapL);
        if (l <= 0) { toast(peer_id, "The pump head is full: pipe it away or fill a container."); return; }
        pending[p.key] += l;
        return;
    }
    if (W::Do(q.a) == W::Do::Steady && p.def->kind == L::PartKind::Well && !p.furn) {
        st.steady = q.b ? 1 : 0;
        if (st.steady) steady_peer[p.key] = peer_id; else steady_peer.erase(p.key);
        T.dirty = true;
        log(0, "APOC_WATER well=%s steady=%d peer=%d", p.key.c_str(), st.steady, peer_id);
        toast(peer_id, st.steady ? "Pumping steadily. Stay by the well." : "Stopped pumping.");
        return;
    }
    if (W::Do(q.a) != W::Do::Fill) return;
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    const Carried* c = nullptr;
    for (const auto& x : carry) if (x.id == q.b && !x.part) c = &x;
    if (!c) return;
    double avail = available(p);
    if (p.furn) avail = std::max(0.0, W::supply_refill(st.supply, W::town_supply(p.furn->id), 0));
    double taken = 0;
    if (W::is_liquid_container(c->cls)) {
        if (holds_other(*c)) { toast(peer_id, "It has something else in it."); return; }
        double l = W::fill_litres(container_litres(*c), container_cap(*c), avail);
        if (l <= 0.05 || !g_item_liquid_modify) { toast(peer_id, avail <= 0.05 ? "No water here yet." : "It's full."); return; }
        APOC_TRY { g_item_liquid_modify(c->item + wo::item_liquid, &steamglue::so::kWater, &l); taken = l; } APOC_EXCEPT { taken = 0; }
    } else if (c->cls == "canteen") {
        int uses = canteen_uses(*c), add = W::canteen_fill(uses, avail);
        if (add <= 0 || !anymaker::readable(c->item + wo::canteen_uses, 4)) { toast(peer_id, avail <= 0.05 ? "No water here yet." : "It's full."); return; }
        *reinterpret_cast<int32_t*>(c->item + wo::canteen_uses) = uses + add;
        taken = add * W::kLitresPerCanteenUse;
    } else return;
    if (taken <= 0) { log(1, "APOC_WATER fill=failed part=%s item=%s", p.key.c_str(), c->def_id.c_str()); return; }
    if (p.furn) { st.supply = std::max(0.0, avail - taken); T.dirty = true; }
    else pending[p.key] -= taken;
    log(0, "APOC_WATER fill part=%s item=%s litres=%.1f peer=%d", p.key.c_str(), c->def_id.c_str(), taken, peer_id);
    toast(peer_id, "Filled the " + name_of(c->def_id) + " (" + litres(taken) + ").");
}
}  // namespace waterglue
