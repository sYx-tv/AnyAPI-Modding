// AnyApocalypse modular steam, the game side (included by anyapocalypse_mod.cpp, server thread / host only). The model
// is anyapocalypse_steam.h; this runs it on the parts' own game contents every server tick (APOC_STEAM in the log):
//   Firebox (impeller class): air comes out of its air box (content 0), exhaust goes into its flue (content 1).
//   Boiler (gas/liquid heat exchanger class): water leaves its liquid content, steam enters its gas content; the
//     safety valve vents what goes over; the heat comes from fireboxes it touches on the same vehicle.
//   Steam Engine (impeller class): steam moves from its steam chest (content 0) to its exhaust (content 1) and the
//     work turns its crankshaft: apply_torque on its torque node, as the stock impeller and engine do.
// The game's pipes, islands and torque system do the rest (and replicate it to every player). The stock impeller
// tick is skipped for our two impeller-class parts (APOC_HOOK steam_impeller): it would pump, drag the shaft and
// push the flue back into the air box. Without that hook the parts still work, a little worse (logged).
namespace steamglue {
namespace S = anyapocalypse::steam;
namespace so {
constexpr ptrdiff_t imp_content_0 = 528, imp_content_1 = 584;     // gas_pump_centrifugal.m_content_0 / _1 (0.2.0 types.json)
constexpr ptrdiff_t imp_torque = 808;                             // m_torque_data: its m_nodes array (buffer, count, element size)
constexpr ptrdiff_t imp_pressure = 872, imp_display_power = 888, imp_flow = 896;   // what its stock data channels read
constexpr ptrdiff_t hx_gas = 480, hx_liquid = 536;                // heat_exchanger_gas_liquid.m_content_a (gas) / m_content_b (liquid)
constexpr ptrdiff_t amounts = 0, volume = 32, capacity = 40, temperature = 48;   // vehicle_{gas,liquid}_content
constexpr ptrdiff_t node_component = 0, node_mass = 24;          // vehicle_torque_node.m_component, m_mass
constexpr int32_t node_size = 104;
constexpr int32_t kAir = 0, kExhaust = 1, kWater = 0;            // e_vehicle_gas_type, e_vehicle_liquid_type
}  // namespace so
using gas_modify_t = void (*)(void* content, const int32_t* type, const double* amount, const double* temperature);
using gas_move_t = void (*)(void* from, void* to, const double* volume);
using liquid_modify_t = void (*)(void* content, const int32_t* type, const double* amount);
using get_rps_t = void (*)(double* ret, const void* node);
using apply_torque_t = void (*)(void* node, const double* torque);
using imp_tick_t = void (*)(void* self, void* vehicle, void* scene);
gas_modify_t gas_modify;
gas_move_t gas_move;
liquid_modify_t liquid_modify;
get_rps_t get_rps;
apply_torque_t apply_torque;
const double* newtons_per_joule;
const double* delta_time;
bool ready = false;
anymaker::cell_hook h_imp_tick, h_imp_data;
std::atomic<const void*> def_firebox{nullptr}, def_engine{nullptr};
// APOC_STEAM data inputs: what a microcontroller wrote to a Steam Engine's "throttle" and "governor" (the game keeps
// the pointers get_data_f64 hands out, so these never move: unordered_map elements stay put). -1 = nothing written.
struct DataIn { double throttle = -1, governor = -1; std::string key; };
std::unordered_map<const void*, DataIn> data_in;

// What each part did last tick, for its menu (server thread writes and reads).
struct Readout {
    double heat_w = 0, air = 0, draught = 0, air_p = 1, flue_p = 1;                              // firebox
    double water_l = 0, water_cap = 0, steam_p = 1, steam_cap = 0, heat_in_w = 0, steam_lps = 0;  // boiler
    double rps = 0, power_w = 0, p_in = 1, p_out = 1, steam_use_lps = 0;                          // engine
    double mc_throttle = -1, mc_governor = -1;                                                    // engine: from its data inputs
    bool linked = false, dry = false, glowing = false, venting = false, shaft = false;
    double seen = 0, warned = 0, vent_logged = 0, last_water = -1;
};
std::map<std::string, Readout> readouts;

bool content_ok(const uint8_t* c) { return c && anymaker::readable(c, 56); }
double volume_of(const uint8_t* c) { return rd<double>(c, so::volume); }
double capacity_of(const uint8_t* c) { return rd<double>(c, so::capacity); }
double pressure_of(const uint8_t* c) { double cap = capacity_of(c); return cap > 0 && std::isfinite(cap) ? volume_of(c) / cap : 1.0; }
double amount_of(const uint8_t* c, int32_t type) {
    const double* a = rd<const double*>(c, so::amounts);
    int32_t n = rd<int32_t>(c, so::amounts + 8);
    if (!a || type < 0 || type >= n || n > 8 || !anymaker::readable(a, sizeof(double) * size_t(n))) return 0;
    double v = a[type];
    return std::isfinite(v) ? std::max(0.0, v) : 0;
}
// Removes `litres` from a gas content, every gas in proportion (the safety valve, a choked flue).
void remove_gas(uint8_t* c, double litres) {
    double vol = volume_of(c);
    if (!(litres > 0) || !(vol > 0)) return;
    litres = std::min(litres, vol);
    double t = rd<double>(c, so::temperature);
    for (int32_t i = 0; i < 2; ++i) {
        double take = -litres * amount_of(c, i) / vol;
        if (take < 0) gas_modify(c, &i, &take, &t);
    }
}
// The impeller class's shaft: torque node 0, made for its "torque" surface (as Turbo reads it).
uint8_t* shaft_of(uint8_t* comp) {
    uint8_t* arr = comp + so::imp_torque;
    if (!anymaker::readable(arr, 16)) return nullptr;
    uint8_t* buf = rd<uint8_t*>(arr, 0);
    int32_t count = rd<int32_t>(arr, 8), size = rd<int32_t>(arr, 12);
    if (!buf || count < 1 || count > 8 || size != so::node_size || !anymaker::readable(buf, size_t(size))) return nullptr;
    return rd<uint8_t*>(buf, so::node_component) == comp ? buf : nullptr;
}
int32_t nearest_peer(uint8_t* scene, const Vec3& at) {
    int32_t who = -1; double best = 1e18;
    for (int32_t id = 0; id < 64; ++id) {
        uint8_t* peer = nullptr; int32_t i = id;
        peer_by_id(&peer, scene + off::server_peers, &i);
        if (!peer || !anymaker::readable(peer + off::peer_position, 24)) continue;
        double d = dist2(peer_pos(peer), at);
        if (d < best) { best = d; who = id; }
    }
    return who == first_peer(scene) ? -1 : who;
}

// The stock impeller tick, skipped for the Firebox and the Steam Engine (their contents and shaft are ours).
void hk_imp_tick(void* self, void* vehicle, void* scene) {
    if (self && anymaker::readable(static_cast<uint8_t*>(self) + off::component_definition, 8)) {
        const void* def = rd<const void*>(static_cast<uint8_t*>(self), off::component_definition);
        if (def && (def == def_firebox.load(std::memory_order_relaxed) || def == def_engine.load(std::memory_order_relaxed))) return;
    }
    reinterpret_cast<imp_tick_t>(h_imp_tick.original)(self, vehicle, scene);
}

// The impeller class's data channels: our Steam Engine adds its two inputs (the stock channels stay as they are).
using get_f64_t = void (*)(double** ret, void* self, const anymaker::gc_string_view* name);
void hk_imp_data(double** ret, void* self, const anymaker::gc_string_view* name) {
    reinterpret_cast<get_f64_t>(h_imp_data.original)(ret, self, name);
    if (!ret || *ret || !self || !name || !anymaker::readable(static_cast<uint8_t*>(self) + off::component_definition, 8)) return;
    const void* def = rd<const void*>(static_cast<uint8_t*>(self), off::component_definition);
    if (!def_engine.load()) { auto e = T.part_defs.find("apoc_steam_engine"); if (e != T.part_defs.end()) def_engine = e->second; }
    if (!def || def != def_engine.load()) return;
    std::string_view n = name->view();
    if (n == S::kEngineInThrottle) *ret = &data_in[self].throttle;
    else if (n == S::kEngineInGovernor) *ret = &data_in[self].governor;
    else return;
    static int logs = 6;
    if (logs-- > 0) log(0, "APOC_STEAM data_input=%.*s (a microcontroller or data link asked for it)", int(n.size()), n.data());
}

void install() {
    auto fn = [](const anymaker::func_desc& d) { return route::function(d); };
    auto glob = [](const anymaker::global_desc& d) { return anymaker::experimental::global(d); };
    gas_modify = (gas_modify_t)fn(bind::gas_content_modify);
    gas_move = (gas_move_t)fn(bind::gas_content_move);
    liquid_modify = (liquid_modify_t)fn(bind::liquid_content_modify);
    get_rps = (get_rps_t)fn(bind::torque_node_get_rps);
    apply_torque = (apply_torque_t)fn(bind::torque_node_apply_torque);
    newtons_per_joule = static_cast<const double*>(glob(bind::torque_newtons_per_joule));
    delta_time = static_cast<const double*>(glob(bind::server_delta_time));
    ready = gas_modify && gas_move && liquid_modify && get_rps && apply_torque && newtons_per_joule && std::isfinite(*newtons_per_joule) && *newtons_per_joule > 0;
    log(ready ? 0 : 1, "APOC_HOOK steam=%d (gas_modify=%d gas_move=%d liquid_modify=%d rps=%d torque=%d newtons_per_joule=%d dt=%d)", ready ? 1 : 0, !!gas_modify, !!gas_move,
        !!liquid_modify, !!get_rps, !!apply_torque, !!newtons_per_joule, !!delta_time);
    void** cell = route::cell(bind::centrifugal_tick);
    void* now = cell && anymaker::readable(cell, 8) ? *cell : nullptr;
    bool right = now && (route::code_is(now, bind::centrifugal_tick.code_sig) || route::in_other_module(now));
    bool ok = ready && right && h_imp_tick.install(cell, (void*)&hk_imp_tick);
    log(ok ? 0 : 1, "APOC_HOOK steam_impeller=%d (cell=%d right=%d): %s", ok ? 1 : 0, !!cell, right ? 1 : 0,
        ok ? "the stock impeller tick skips the Firebox and Steam Engine" : "the stock impeller tick also runs on them (some drag and backflow)");
    void** dcell = route::cell(bind::centrifugal_get_data_f64);
    void* dnow = dcell && anymaker::readable(dcell, 8) ? *dcell : nullptr;
    bool dright = dnow && (route::code_is(dnow, bind::centrifugal_get_data_f64.code_sig) || route::in_other_module(dnow));
    bool dok = dright && h_imp_data.install(dcell, (void*)&hk_imp_data);
    log(dok ? 0 : 1, "APOC_HOOK steam_data_in=%d (cell=%d right=%d): %s", dok ? 1 : 0, !!dcell, dright ? 1 : 0,
        dok ? "a microcontroller can write the Steam Engine's throttle and governor" : "the Steam Engine takes its regulator and governor from its menu only");
}
void remove() { h_imp_data.remove((void*)&hk_imp_data); h_imp_tick.remove((void*)&hk_imp_tick); }

// ------------------------------------------------------------------ the tick
struct Live { const Placed* p; uint8_t* comp; };
void tick(uint8_t* scene) {
    if (!ready) return;
    if (!def_firebox.load()) {
        auto f = T.part_defs.find("apoc_steam_firebox"), e = T.part_defs.find("apoc_steam_engine");
        if (f != T.part_defs.end()) def_firebox = f->second;
        if (e != T.part_defs.end()) def_engine = e->second;
    }
    std::unordered_map<std::string, const Placed*> by_key;
    std::set<int32_t> vehicles;
    for (const auto& p : T.placed) if (S::is_steam(p.def->kind)) { by_key[p.key] = &p; vehicles.insert(p.vehicle); }
    if (by_key.empty()) return;
    double dt = delta_time && std::isfinite(*delta_time) && *delta_time > 0 && *delta_time < 0.5 ? *delta_time : 1.0 / 60;
    double now = seconds_now();
    // This tick's parts, found by walking the vehicles that have them (never a pointer kept from an older tick).
    std::vector<Live> fireboxes, boilers, engines;
    vehicle_reads::for_each_ref(scene + off::server_vehicles, 65536, [&](uint8_t* vehicle) {
        if (!anymaker::readable(vehicle, off::vehicle_id + 4)) return true;
        int32_t vid = rd<int32_t>(vehicle, off::vehicle_id);
        if (!vehicles.count(vid)) return true;
        for_each_component(vehicle, [&](uint8_t* c) {
            auto it = by_key.find(key_of(vid, rd<int32_t>(c, off::component_id)));
            if (it == by_key.end()) return;
            const uint8_t* def = rd<const uint8_t*>(c, off::component_definition);
            auto d = T.part_defs.find(it->second->def->id);
            if (d == T.part_defs.end() || d->second != def) return;
            L::PartKind k = it->second->def->kind;
            if (!anymaker::readable(c, k == L::PartKind::Boiler ? so::hx_liquid + 56 : so::imp_flow + 8)) return;
            (k == L::PartKind::Firebox ? fireboxes : k == L::PartKind::Boiler ? boilers : engines).push_back({it->second, c});
        });
        return true;
    });
    std::map<std::string, double> heat;   // boiler key -> W this tick
    // Fireboxes: burn, breathe, heat the boilers they touch.
    for (const auto& f : fireboxes) {
        uint8_t* air = f.comp + so::imp_content_0;
        uint8_t* flue = f.comp + so::imp_content_1;
        if (!content_ok(air) || !content_ok(flue)) continue;
        L::SteamState& st = T.world.steam[f.p->key];
        Readout& r = readouts[f.p->key];
        double cap = capacity_of(air);
        S::FireIn in;
        in.fuel_mj = st.fuel_mj; in.damper = st.damper; in.fire = st.fire; in.dt = dt;
        in.air_p = cap > 0 ? amount_of(air, so::kAir) / cap : 0;
        in.flue_p = pressure_of(flue);
        S::FireOut o = S::fire_step(in);
        double air_take = -std::min(o.air_l, amount_of(air, so::kAir)), t_air = rd<double>(air, so::temperature), exhaust = o.exhaust_l, t_flue = S::kFlueC;
        if (air_take < 0) gas_modify(air, &so::kAir, &air_take, &t_air);
        if (exhaust > 0) gas_modify(flue, &so::kExhaust, &exhaust, &t_flue);
        bool was_lit = st.fire > 0.02;
        st.fuel_mj = std::max(0.0, st.fuel_mj - o.fuel_used_mj); st.fire = o.fire;
        if (was_lit != o.lit) log(0, "APOC_STEAM firebox=%s lit=%d fuel_mj=%.1f air=%.2f draught=%.2f air_cap=%.1fL flue_cap=%.1fL", f.p->key.c_str(), o.lit ? 1 : 0, st.fuel_mj,
                                  o.air, o.draught, cap, capacity_of(flue));
        r.heat_w = o.heat_w; r.air = o.air; r.draught = o.draught; r.air_p = in.air_p; r.flue_p = in.flue_p; r.seen = now;
        *reinterpret_cast<double*>(f.comp + so::imp_pressure) = st.fire * 100;      // data "pressure": fire %
        *reinterpret_cast<double*>(f.comp + so::imp_display_power) = o.heat_w;      // data "power": heat, W
        *reinterpret_cast<double*>(f.comp + so::imp_flow) = 0;
        std::vector<const Live*> touch;
        for (const auto& b : boilers) {
            if (b.p->vehicle != f.p->vehicle) continue;
            double a[3] = {f.p->at.x, f.p->at.y, f.p->at.z}, c[3] = {b.p->at.x, b.p->at.y, b.p->at.z};
            if (S::touching(a, f.p->def->cells, c, b.p->def->cells)) touch.push_back(&b);
        }
        r.linked = !touch.empty();
        for (const Live* b : touch) heat[b->p->key] += o.heat_w * S::kTransfer / double(touch.size());
        if (o.lit && now - T.last_noise > 20) {
            T.last_noise = now;
            if (L::unit(roll()) < S::kFireboxNoise / 400.0) noise_spawn(scene, f.p->at, 1, "firebox");
        }
        T.dirty = true;
    }
    // Boilers: boil, vent, burn out if run dry.
    for (const auto& b : boilers) {
        uint8_t* gas = b.comp + so::hx_gas;
        uint8_t* water = b.comp + so::hx_liquid;
        if (!content_ok(gas) || !content_ok(water)) continue;
        L::SteamState& st = T.world.steam[b.p->key];
        Readout& r = readouts[b.p->key];
        double w = amount_of(water, so::kWater);
        if (r.last_water >= 0 && w > r.last_water + 1e-6) {   // feed water came in cold
            double mix = std::min(1.0, (w - r.last_water) / std::max(S::kWorkingWaterL, w));
            st.water_c -= (st.water_c - S::kAmbientC) * mix;
        }
        S::BoilerIn in;
        in.heat_w = heat[b.p->key]; in.water_l = w; in.water_cap_l = capacity_of(water); in.water_c = st.water_c; in.metal_c = st.metal_c;
        in.steam_p = pressure_of(gas); in.steam_cap_l = capacity_of(gas); in.dt = dt; in.burnt = st.burnt != 0;
        S::BoilerOut o = S::boiler_step(in);
        if (o.water_used_l > 0) { double take = -o.water_used_l; liquid_modify(water, &so::kWater, &take); }
        if (o.steam_l > 0) { double add = o.steam_l, t = o.steam_c; gas_modify(gas, &so::kAir, &add, &t); }
        if (o.vent_l > 0) remove_gas(gas, o.vent_l);
        st.water_c = o.water_c; st.metal_c = o.metal_c;
        *reinterpret_cast<double*>(water + so::temperature) = o.water_c;                // the liquid_temperature channel
        if (o.steam_l > 0 || pressure_of(gas) > 1.05) *reinterpret_cast<double*>(gas + so::temperature) = std::max(rd<double>(gas, so::temperature), o.steam_c * 0.98);
        if (o.burnt && !st.burnt) {
            st.burnt = 1;
            log(1, "APOC_STEAM boiler=%s burnt=1 metal_c=%.0f level=%.2f", b.p->key.c_str(), o.metal_c, o.level);
            toast(nearest_peer(scene, b.p->at), "The boiler ran dry and burnt out its crown sheet. Repair it at its menu (4 Steel).");
        } else if (o.glowing && now - r.warned > 30) {
            r.warned = now;
            toast(nearest_peer(scene, b.p->at), "Boiler running dry: the crown sheet is glowing. Get water in or draw the fire!");
        }
        if (o.venting && now - r.vent_logged > 30) { r.vent_logged = now; log(0, "APOC_STEAM boiler=%s safety_valve=lifting p=%.2f cap=%.1fL", b.p->key.c_str(), in.steam_p, in.steam_cap_l); }
        r.water_l = w - o.water_used_l; r.water_cap = in.water_cap_l; r.steam_p = in.steam_p; r.steam_cap = in.steam_cap_l; r.heat_in_w = in.heat_w;
        r.steam_lps = o.steam_l / dt; r.dry = o.dry; r.glowing = o.glowing; r.venting = o.venting; r.last_water = r.water_l; r.seen = now;
        T.dirty = true;
    }
    // Engines: steam through, torque out.
    for (const auto& e : engines) {
        uint8_t* chest = e.comp + so::imp_content_0;
        uint8_t* exhaust = e.comp + so::imp_content_1;
        if (!content_ok(chest) || !content_ok(exhaust)) continue;
        L::SteamState& st = T.world.steam[e.p->key];
        Readout& r = readouts[e.p->key];
        uint8_t* shaft = shaft_of(e.comp);
        double rps = 0;
        if (shaft) get_rps(&rps, shaft);
        if (!std::isfinite(rps)) rps = 0;
        DataIn* di = nullptr;
        { auto d = data_in.find(e.comp); if (d != data_in.end()) di = &d->second; }
        if (di && di->key.empty()) di->key = e.p->key;
        else if (di && di->key != e.p->key) { di->key = e.p->key; di->throttle = -1; di->governor = -1; }   // a new part at a freed address
        S::EngineIn in;
        in.p_in = pressure_of(chest); in.p_out = pressure_of(exhaust); in.rps = rps; in.dt = dt;
        in.throttle = di ? S::data_or(di->throttle, st.throttle, 0, 1) : st.throttle;
        in.governor = di ? S::data_or(di->governor, st.governor, 0, S::kMaxRps) : st.governor;
        r.mc_throttle = di && di->throttle >= 0 ? in.throttle : -1;
        r.mc_governor = di && di->governor >= 0 ? in.governor : -1;
        in.steam_avail_l = std::max(0.0, volume_of(chest) - capacity_of(chest) * std::max(1.0, in.p_out));
        S::EngineOut o = shaft ? S::engine_step(in) : S::EngineOut{};
        if (o.steam_l > 0) gas_move(chest, exhaust, &o.steam_l);
        if (shaft && o.joules > 0) {
            double mass = anymaker::readable(shaft + so::node_mass, 8) ? rd<double>(shaft, so::node_mass) : 0;
            double t = S::shaft_torque(o.joules, *newtons_per_joule, mass);
            if (t > 0) apply_torque(shaft, &t);
        }
        if (!r.shaft && shaft) log(0, "APOC_STEAM engine=%s shaft=1 chest_cap=%.1fL exhaust_cap=%.1fL", e.p->key.c_str(), capacity_of(chest), capacity_of(exhaust));
        if (!shaft && now - r.warned > 60) { r.warned = now; log(1, "APOC_STEAM engine=%s shaft=0 (torque node not found: no power)", e.p->key.c_str()); }
        r.shaft = shaft != nullptr;
        *reinterpret_cast<double*>(e.comp + so::imp_pressure) = S::gauge_kpa(in.p_in);   // data "pressure": steam chest, kPa
        *reinterpret_cast<double*>(e.comp + so::imp_display_power) = o.power_w;          // data "power": W
        *reinterpret_cast<double*>(e.comp + so::imp_flow) = o.steam_l;
        r.rps = rps; r.power_w = o.power_w; r.p_in = in.p_in; r.p_out = in.p_out; r.steam_use_lps = o.steam_l / dt; r.seen = now;
    }
    static double logged = 0;
    if (now - logged > 60 && (!fireboxes.empty() || !engines.empty())) {
        logged = now;
        for (const auto& e : engines) { const Readout& r = readouts[e.p->key]; log(0, "APOC_STEAM engine=%s rps=%.1f power=%.0fW chest=%.2f exhaust=%.2f steam=%.1fL/s", e.p->key.c_str(), r.rps, r.power_w, r.p_in, r.p_out, r.steam_use_lps); }
        for (const auto& b : boilers) { const Readout& r = readouts[b.p->key]; log(0, "APOC_STEAM boiler=%s heat=%.0fW water=%.1f/%.1fL p=%.2f steam=%.1fL/s", b.p->key.c_str(), r.heat_in_w, r.water_l, r.water_cap, r.steam_p, r.steam_lps); }
    }
}

// ------------------------------------------------------------------ the menus
std::string pct(double v) { char b[16]; std::snprintf(b, sizeof b, "%.0f%%", v * 100); return b; }
std::string kpa(double p) { char b[32]; std::snprintf(b, sizeof b, "%.0f kPa", std::max(0.0, S::gauge_kpa(p))); return b; }
std::string num(const char* fmt, double v) { char b[64]; std::snprintf(b, sizeof b, fmt, v); return b; }
L::Screen panel(const Placed& p, const std::vector<L::Have>& have) {
    L::Screen s;
    s.panel = true; s.any = true; s.title = p.def->name;
    L::SteamState& st = T.world.steam[p.key];
    const Readout* r = nullptr;
    { auto it = readouts.find(p.key); if (it != readouts.end() && seconds_now() - it->second.seen < 3) r = &it->second; }
    L::Tab main{p.def->name, {}};
    auto info = [&](const std::string& label, const std::string& detail) { main.rows.push_back({label, detail, "", L::Act::None, 0, 0, false, ""}); };
    auto set = [&](const std::string& label, S::Setting what, int value, bool current) {
        main.rows.push_back({label, current ? "Set now" : "", current ? "" : "Set", L::Act::Steam, int(what), value, !current, ""});
    };
    if (!ready) info("Not running", "The steam functions weren't found in this game build (see the log, APOC_HOOK steam).");
    if (p.def->kind == L::PartKind::Firebox) {
        double full_s = st.fuel_mj * 1e6 / S::kFireboxW;
        info(st.fire > 0.02 ? "Burning: " + pct(st.fire) + (r ? ", " + num("%.0f kW", r->heat_w / 1000) : "") : st.fuel_mj > 0 ? "Laid, not burning" : "Cold: no fuel",
             "Fuel: " + num("%.1f MJ", st.fuel_mj) + " (" + minutes(full_s) + " at full fire, longer banked down)");
        if (r) {
            info("Air intake: " + pct(r->air) + (r->air < 0.5 ? " - starved" : ""), r->air < 0.5 ? "Pipe its front intake from an Air Filter or a Gas Vent." : "Air box " + num("%.2f", r->air_p) + " of ambient");
            info("Flue draught: " + pct(r->draught) + (r->draught < 0.5 ? " - choked" : ""), r->draught < 0.5 ? "Lead the flue on top to a Gas Vent: the smoke has nowhere to go." : "Flue at " + kpa(r->flue_p));
            info(r->linked ? "Heating a boiler" : "No boiler", r->linked ? "Its heat goes into the Boiler it touches." : "Place a Boiler against it: the heat goes to waste.");
        }
        std::string fuel_id;
        for (const auto& h : have) if (S::fuel_mj(h.id) > 0 && h.count > 0) { fuel_id = h.id; break; }
        bool room = st.fuel_mj < 300;
        main.rows.push_back({"Fuel slot: " + num("%.1f MJ", st.fuel_mj), fuel_id.empty() ? "Burns logs, planks, charcoal or coal. You carry none." : !room ? "The box is full." :
                             "Adds 1 " + name_of(fuel_id) + " (" + num("%.1f MJ", S::fuel_mj(fuel_id)) + ")", "Add fuel", L::Act::Fuel, p.vehicle, p.component, !fuel_id.empty() && room, fuel_id});
        for (int d : {25, 50, 75, 100}) set("Damper " + std::to_string(d) + "%", S::Setting::Damper, d, std::lround(st.damper * 100) == d);
        s.footer = "Data port on the back: pressure = fire %, power = heat (W).";
    } else if (p.def->kind == L::PartKind::Boiler) {
        if (st.burnt) info("BURNT OUT", "It ran dry. Re-plate it to make steam again.");
        if (r) {
            double level = r->water_cap > 0 ? r->water_l / r->water_cap : 0;
            info("Water: " + pct(level) + num(" (%.0f L)", r->water_l), r->dry ? "LOW: the crown sheet is uncovered! Feed water through a Liquid Port." : "Water from a tank through a Liquid Port and pipe.");
            info("Steam: " + kpa(r->steam_p) + (r->venting ? " - safety valve lifting" : ""), "Working pressure " + kpa(S::kDesignP) + ", the safety valve lifts at " + kpa(S::kSafetyP) + ".");
            info("Water " + num("%.0f C", st.water_c) + (r->glowing ? ", crown sheet GLOWING " + num("%.0f C", st.metal_c) : ""), "Boils at " + num("%.0f C", S::boiling_c(r->steam_p)) + " at this pressure.");
            info(r->heat_in_w > 0 ? "Heat in: " + num("%.0f kW", r->heat_in_w / 1000) + num(", %.1f L/s steam", r->steam_lps) : "No heat", r->heat_in_w > 0 ? "From the firebox it touches." : "Place a lit Firebox against it.");
        } else info("Idle", "Fit a Liquid Port (water in) and a Gas Port (steam out) to it.");
        if (st.burnt) {
            int steel = L::count_of(have, "apoc_steel");
            main.rows.push_back({"Repair the crown sheet", "Uses " + std::to_string(int(S::kRepairSteel)) + " Steel (you carry " + std::to_string(steel) + ")", "Repair", L::Act::Steam,
                                 int(S::Setting::Repair), 0, steel >= int(S::kRepairSteel), "apoc_steel"});
        }
        s.footer = "Data ports: total_gas_volume / gas_capacity = pressure, total_liquid_volume / liquid_capacity = water level, gas and liquid temperature.";
    } else {
        if (r) {
            info(r->power_w > 1 ? "Running: " + num("%.1f kW", r->power_w / 1000) : "Stopped", num("%.1f rev/s", r->rps) + num(" (%.0f rpm)", r->rps * 60) + num(", %.1f L/s of steam", r->steam_use_lps));
            info("Steam chest: " + kpa(r->p_in), r->p_in < 1.5 ? "No steam: pipe it from the Boiler's Gas Port to the top of the steam chest." : "From the boiler.");
            info("Exhaust: " + kpa(r->p_out), r->p_out > 2 ? "Backed up: lead the exhaust (the side of the cylinder) to a Gas Vent." : "Venting freely.");
            if (!r->shaft) info("No crankshaft", "The torque node wasn't found: see the log.");
        }
        if (r && (r->mc_throttle >= 0 || r->mc_governor >= 0))
            info("Microcontroller in charge", (r->mc_throttle >= 0 ? "regulator " + pct(r->mc_throttle) : std::string("regulator from the menu")) + ", " +
                 (r->mc_governor >= 0 ? (r->mc_governor > 0 ? num("governor %.1f rev/s", r->mc_governor) : std::string("governor off")) : std::string("governor from the menu")) +
                 ". Setting one here hands it back to the menu until the controller writes again.");
        for (int t : {0, 25, 50, 75, 100}) set("Regulator " + std::to_string(t) + "%", S::Setting::Throttle, t, std::lround(st.throttle * 100) == t);
        for (int g : {0, 8, 12, 16, 20, 25}) set(g ? "Governor " + std::to_string(g) + " rev/s" : std::string("Governor off"), S::Setting::Governor, g, std::lround(st.governor) == g);
        s.footer = "Belt or shaft its crankshaft face to an Alternator, gearbox or wheels. Data port: pressure (kPa), power (W), rps out; throttle (0-1) and governor (rev/s) in.";
    }
    s.tabs.push_back(std::move(main));
    return s;
}
// The menu's buttons (host): a setting, or the boiler repair (takes the steel).
void setting(uint8_t* peer, int32_t peer_id, const Placed& p, const L::Request& q) {
    L::SteamState& st = T.world.steam[p.key];
    if (S::Setting(q.a) == S::Setting::Repair) {
        uint8_t* inventory = peer_inventory(peer);
        std::vector<Carried> carry = carried(inventory);
        std::vector<L::Take> take;
        int need = int(S::kRepairSteel);
        for (const auto& c : carry) if (need > 0 && !c.part && c.def_id == "apoc_steel") { int n = std::min(need, c.count); take.push_back({c.id, n}); need -= n; }
        if (need > 0 || !st.burnt) { toast(peer_id, "You need " + std::to_string(int(S::kRepairSteel)) + " Steel to re-plate the boiler."); return; }
        if (!take_items(inventory, carry, take)) return;
    }
    if (!S::apply_setting(st, p.def->kind, q.a, q.b)) return;
    for (auto& [comp, d] : data_in) {   // the menu takes the setting back from a microcontroller (until it writes again)
        if (d.key != p.key) continue;
        if (S::Setting(q.a) == S::Setting::Throttle) d.throttle = -1;
        if (S::Setting(q.a) == S::Setting::Governor) d.governor = -1;
    }
    T.dirty = true;
    log(0, "APOC_STEAM set part=%s setting=%d value=%d peer=%d", p.key.c_str(), q.a, q.b, peer_id);
    if (S::Setting(q.a) == S::Setting::Repair) toast(peer_id, "Boiler re-plated.");
}
// Fuel into a firebox (the Fuel button). True if this was a firebox.
bool add_fuel(uint8_t* peer, int32_t peer_id, const Placed& p) {
    if (p.def->kind != L::PartKind::Firebox) return false;
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    L::SteamState& st = T.world.steam[p.key];
    if (st.fuel_mj >= 300) { toast(peer_id, "The firebox is full."); return true; }
    for (const auto& c : carry) {
        double mj = S::fuel_mj(c.def_id);
        if (mj <= 0 || c.count <= 0 || c.part) continue;
        if (!take_items(inventory, carry, {{c.id, 1}})) return true;
        st.fuel_mj += mj;
        T.dirty = true;
        toast(peer_id, "Firebox: " + num("%.1f MJ", st.fuel_mj) + " of fuel.");
        return true;
    }
    toast(peer_id, "Nothing you carry burns in the firebox.");
    return true;
}
}  // namespace steamglue
