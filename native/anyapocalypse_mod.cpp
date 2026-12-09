// AnyApocalypse: the survival overhaul. Materials, tools and guns (new items), benches, generators, planters and
// base pieces (new parts), new zombie kinds, gathering (trees and rock with melee tools), salvage (wrecks, with
// noise that pulls zombies), crafting at specialist benches (instant and timed, fuel and power), blueprints shared
// by the crew, quality and wear on engines with bench repairs, farming, loot reweighting (with a vanilla toggle),
// bunker bonus loot, and harsher cold and sickness rates. The rules live in anyapocalypse_logic.h; this file is the
// game glue.
//
// Benches: look at a placed bench, generator or planter and press E (the "use_bench" control) for its own menu:
// state, fuel slot, input and output slots (the mod's own, kept in the world file) and its recipes. K still opens
// the Workshop (everything near you in tabs). Stripped map props break and are removed; felled trees go at once on
// every PC (big ones drop a log that tips over) and are left out of their tile the next time it loads.
//
// Power (APOC_POWER): powered benches, fridges and generators take the stock electric port on their electric port
// face (APOC_PORTS: one marked fitting on each look; steam and water parts have their pipe, shaft and data faces
// where their looks have the flanges); the electric cable tool links ports. Once a second the host reads each vehicle's electric nodes (which island the
// game flooded each port into, and what part each port mates with), sums generators, consumers and stock batteries
// per island, charges or drains those batteries, and a bench runs when its network has the watts. If the read
// fails the 0.1.4 rule (a running generator within 25 m) comes back, logged as mode=radius.
// Town furniture (APOC_FURN): the stock lathes, desks, saws, lab gear, cookers, fridges and shelves listed in
// kFurniture work as our benches wherever they stand. The powered ones get a real electric port face: the stock
// definitions file loads as our copy with those faces added (APOC_PORTS), so a machine runs only from a port bolted
// on it and cabled to a generator; if that copy can't be made or doesn't take, an electric port within 2 m is the
// machine's plug (logged).
//
// Co-op: everything runs on the host's server thread. A joiner's Workshop screen (or part menu) is built by the
// host at the joiner's position and from the joiner's inventory, sent over the mod's own Steam message line
// (steam_messages.h), and the joiner sends back which button he pressed. Gathering runs on the host's melee hook,
// so it works for every player. Every player needs the mod (the items and parts are definitions).
//
// EXPERIMENTAL. Hooks game functions through the experimental SDK (anyapocalypse_bindings.h): Anymaker 0.2.0 /
// Steam build 26328453 only. First runs are diagnostic: read anymaker_modding.log (lines start APOC_).
#define NOMINMAX
#include <windows.h>
#include "anyapi_services_v1.h"
#include "anyapi_gpu_draw_v1.h"
#include "anyapi_session_v1.h"
#include "anyapi_players_v1.h"
#include "anyapi_ui_state_v1.h"
#include "anyapi_world_time_v1.h"
#include "mod_controls_v1.h"
#include "anymap_pins_v1.h"
#include "anyapi_experimental.hpp"
#include "anyapocalypse_bindings.h"
#include "anyapocalypse_logic.h"
#include "anylaser_mesh.h"
#include "anyapocalypse_item_mesh.h"
#include "anyapocalypse_bench_mesh.h"
#include "anyapocalypse_steam.h"
#include "anyapocalypse_steam_mesh.h"
#include "anyapocalypse_steam_bindings.h"
#include "anyapocalypse_water.h"
#include "anyapocalypse_water_mesh.h"
#include "anyapocalypse_water_bindings.h"
#include "anyapocalypse_threat.h"
#include "anyapocalypse_threat_bindings.h"
#include "anyapocalypse_drills.h"
#include "anyapocalypse_drill_mesh.h"
#include "anyapocalypse_boss_looks.h"
#include "anyapocalypse_custom_zombies.h"
#include "anyapocalypse_drill_bindings.h"
#include "steam_messages.h"
#include "route_cell.h"
#include "vehicle_reads.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// MSVC builds guard the risky game walks with SEH; MinGW (the cloud test build) has no SEH keywords, so there a
// fault is not caught (as steam_messages.h).
#if defined(_MSC_VER)
#define APOC_TRY __try
#define APOC_EXCEPT __except (EXCEPTION_EXECUTE_HANDLER)
#else
#define APOC_TRY if (true)
#define APOC_EXCEPT else
#endif

namespace anyapocalypse {
namespace {
constexpr const char* kModId = "anyapocalypse";
using vehicle_reads::rd;
namespace L = logic;

// Layouts from the 0.2.0 SDK reference (metadata).
namespace off {
constexpr ptrdiff_t server_world_seed = 72 + 24;    // m_world_seed (property_s32), its value
constexpr ptrdiff_t server_peers = 0xa8;
constexpr ptrdiff_t server_floor_items = 280;
constexpr ptrdiff_t server_vehicles = 432 + 24;     // m_vehicles container -> _m_elements vector<ref<vehicle>>
constexpr ptrdiff_t server_actors = 592;            // m_actors (server_scene.actor.container)
constexpr ptrdiff_t server_physics = 2656;
constexpr ptrdiff_t server_inventory_defs = 4032;   // its m_definitions vector at +0 (as AnyCareer reads it)
constexpr ptrdiff_t server_component_defs = 4200 + 8;
constexpr ptrdiff_t server_zombie_defs = 4392 + 8;
constexpr ptrdiff_t server_loot_level = 5400;
// Bunkers (0.2.0 reference types; APOC_BOSSES only)
constexpr ptrdiff_t server_dungeons = 2200;          // server_scene.m_dungeons (dungeon_manager)
constexpr ptrdiff_t dungeons_completed = 152;        // dungeon_manager.m_completed_count
constexpr ptrdiff_t dungeon_transform = 8 + 24;      // server_scene.dungeon.m_transform (property_mat34 _m_value)
constexpr ptrdiff_t dungeon_tiles = 224 + 24;        // m_tiles (tile_container) -> _m_elements vector<ref<tile>>
constexpr ptrdiff_t dungeon_layers = 456;            // m_layers vector<server_scene.dungeon.layer>
constexpr ptrdiff_t tile_definition = 64, tile_transform = 72 + 24, tile_layer = 312;
constexpr ptrdiff_t tiledef_creatures = 160, tiledef_entities = 200;   // creature spots (96 B: mat34), entities (144 B)
constexpr ptrdiff_t tiledef_entity_type = 96;        // entity_spawn_position.m_type (string)
// server_scene.actor / actor_zombie (AnyCareer's, proven by its kill jobs in game)
constexpr ptrdiff_t actor_blood = 72 + 24;           // _m_blood_factor (property_f64_compressed_u8), its value
constexpr ptrdiff_t zombie_definition = 536;         // m_definition (ptr<const zombie_definition>); its m_id string at +0
constexpr ptrdiff_t server_actor_position = 336 + 72;   // server_scene.actor.m_transform (mat34) .t
constexpr ptrdiff_t peer_position = 0x1a18;
constexpr ptrdiff_t peer_actor = 6648;
constexpr ptrdiff_t actor_inventory = 1920;
constexpr ptrdiff_t actor_hotbar = 2168;            // server_scene.actor_character.m_hotbar (APOC_CRAFT)
constexpr ptrdiff_t peer_data = 6640;               // server_scene.peer.m_peer_data -> server_peer.data
constexpr ptrdiff_t peer_data_scene_peer = 1736;    // server_peer.data.m_scene_data -> back to the server_scene.peer
constexpr ptrdiff_t server_scene_ref = 152;         // server.m_scene (ref<server_scene>: its pointer at +8)
constexpr ptrdiff_t item_ref_element = 24;          // item_world_ref's _m_element ref<item_world> (its pointer at +8)
constexpr ptrdiff_t item_id = 0, item_name = 16, item_class = 48;
constexpr ptrdiff_t item_tech_tier = 792, item_spawn_probability = 800, item_category = 816;
constexpr ptrdiff_t part_id = 0, part_name = 16, part_class = 48, part_category = 440, part_is_building = 433;
constexpr ptrdiff_t part_tech_tier = 728, part_spawn_probability = 736;
constexpr ptrdiff_t item_world_id = 64 + 24;
constexpr ptrdiff_t item_world_definition = 144;
constexpr ptrdiff_t ammo_count = 152;
constexpr ptrdiff_t item_is_loot = 128;      // server_scene.item_world.m_is_loot (atlas, items)
constexpr ptrdiff_t part_stack_count = 184;
constexpr ptrdiff_t part_definition = 216;
constexpr ptrdiff_t property_value = 24;
constexpr ptrdiff_t vehicle_id = 64;
constexpr ptrdiff_t vehicle_grids = 72 + 24;
constexpr ptrdiff_t vehicle_transform = 1512;
constexpr ptrdiff_t grid_components = 72 + 24;
constexpr ptrdiff_t component_id = 64;
constexpr ptrdiff_t component_definition = 312;
constexpr ptrdiff_t engine_rps = 1424;
constexpr ptrdiff_t engine_temperature = 1432;
// Props (0.2.0 reference fields, carried from 0.1.27): server_scene.m_props, .m_tile_container; the prop's own fields.
constexpr ptrdiff_t server_props = 912;              // server_scene.prop.container (its _m_elements at +24)
constexpr ptrdiff_t server_tiles = 3208;             // server_scene.environment_tile_container
constexpr ptrdiff_t prop_id = 64, prop_transform = 152, prop_physics = 472, prop_user_data = 488, prop_size = 608;
constexpr ptrdiff_t user_data_prop = 88;             // application_physics_user_data.m_prop_server
constexpr ptrdiff_t physics_object_data = 8, physics_data_user = 0x10;   // physics.object ref -> its user data (the
                                                     // application.get/set_physics_user_data thunks: [obj+8]+0x10)
// Tiles (both scenes): m_vegetation_positions vector<vec3> at +304 (the load_vegetation code pushes into +0x130).
constexpr ptrdiff_t tile_vegetation_positions = 304, tile_grid_position = 368;
// Instant tree removal (0.2.0 reference fields, carried from 0.1.27): the loaded tiles of each scene
// (vector<ref<tile>>), each tile's vegetation physics (vector<physics.object>) and, on clients, its render layers
// (client_scene.environment_tile_vegetation_layer, 112 B: m_bounds aab +8, m_elements +56 of 48 B render data whose
// m_position_phase x, y, z come first). environment_tile.render reads every element's position each frame for the
// near (mesh) trees, so moving one element moves that tree on the next frame (0.1.27 decompile, read statically).
constexpr ptrdiff_t server_tiles_loaded = 440, stile_physics_vegetation = 496;
constexpr ptrdiff_t client_scene_physics = 1952, client_scene_tiles = 1976, client_tiles_loaded = 3336;
constexpr ptrdiff_t ctile_physics_vegetation = 600, ctile_vegetation_layers = 784, veg_layer_bounds = 8, veg_layer_elements = 56;
constexpr uint32_t veg_layer_size = 112, veg_element_size = 48;
}  // namespace off

constexpr int kPropertySetSlot = 5;
constexpr int32_t kStoreSystem = 1;
constexpr uint32_t kRefDtorRva = 0x4e1b0;
constexpr uint32_t kGroupTerrain = 1u << 0, kGroupTree = 1u << 1, kGroupVehicle = 1u << 3, kGroupProp = 1u << 4;
constexpr double kReach = 3.2;                       // metres a melee swing reaches for gathering
constexpr double kScanRange = 150;                   // vehicles this close to a player are scanned for parts and wear

struct Vec3 { double x, y, z; };
struct Mat34 { double v0[3], v1[3], v2[3], t[3]; };
struct GamePath { int32_t store; uint32_t pad; anymaker::gc_string_view path; };
struct Ray { double origin[3]; double normal[3]; };
struct RaycastHit { uint8_t bytes[72]; };            // physics.raycast_hit: m_object +0, m_distance +16, m_position +24, m_normal +48
static_assert(sizeof(Mat34) == 96 && sizeof(GamePath) == 24 && sizeof(Ray) == 48 && sizeof(RaycastHit) == 72, "layouts");
using Ref = anymaker::gc_ref_raw<uint8_t>;

using tick_t = void (*)(uint8_t* scene, uint8_t* server);
using get_by_id_t = void (*)(uint8_t** ret, uint8_t* container, const int32_t* id);
using inv_add_t = void (*)(void* container, const void* file, const void* outfit);
using add2_t = void (*)(void* container, const void* file);
using file_ctor_t = void (*)(void* file);
using file_load_t = void (*)(bool* ret, void* file, const void* path);
using get_definition_t = void (*)(const uint8_t** ret, const void* container, const anymaker::gc_string_view* id);
using create_item_t = void (*)(Ref* ret, const uint8_t* definition, uint8_t* scene);
using floor_create_t = void (*)(uint8_t** ret, uint8_t* floor_items, uint8_t* physics, const Mat34* transform, const Vec3* velocity, const Ref* item);
using property_set_s32_t = void (*)(uint8_t* property, const int32_t* value);
using string_ctor_t = void (*)(anymaker::gc_string_view*, const char*);
using vector_life_t = void (*)(anymaker::gc_vector_raw*);
using get_items_t = void (*)(uint8_t* inventory, anymaker::gc_vector_raw* out);
using destroy_item_t = void (*)(Ref* ret, uint8_t* inventory, const int32_t* item_id);
using component_set_t = void (*)(uint8_t* item, const uint8_t* component_definition, const int32_t* count);
using ref_dtor_t = void (*)(Ref*);
using ammo_box_init_t = void (*)(uint8_t* item);
using melee_t = void (*)(uint8_t* self, uint8_t* server, uint8_t* scene, uint8_t* actor, const int32_t* arg, bool* out);
using raycast_t = void (*)(bool* ret, uint8_t* physics, const Ray* ray, const double* length, anymaker::gc_vector_raw* hits);
using get_group_t = void (*)(int32_t* ret, const void* object);
using transform_t = void (*)(Mat34* ret, const uint8_t* object);
using create_zombie_t = void (*)(uint8_t** ret, uint8_t* actors, uint8_t* scene, const uint8_t* definition, const Mat34* at, const Vec3* target);
using create_zombie_plain_t = void (*)(uint8_t** ret, uint8_t* actors, uint8_t* scene, const uint8_t* definition, const Mat34* at);
using generate_loot_t = void (*)(uint8_t* tile, uint8_t* scene, const Mat34* at, const int32_t* level);
using dungeon_populate_t = void (*)(uint8_t* dungeon, uint8_t* scene, const int32_t* dungeon_id, const int32_t* layer);
using zombie_damage_t = void (*)(uint8_t* zombie, uint8_t* scene, const double* amount, const double* extra, const uint8_t* src);
using destroy_prop_t = void (*)(uint8_t* props, const int32_t* id, uint8_t* physics, uint8_t* tiles);
using prop_damage_t = void (*)(uint8_t* prop, uint8_t* physics, const Vec3* normal, const Vec3* at);
using load_vegetation_t = void (*)(uint8_t* tile);
using store_item_t = void (*)(uint8_t* inventory, uint8_t* item_ref, int32_t* out_stored_id, uint8_t* physics, uint8_t* floor_items, uint8_t* hotbar,
                              const Mat34* drop, const Vec3* velocity);
using item_ref_ctor_t = void (*)(uint8_t* item_ref);
using item_ref_reset_t = void (*)(uint8_t* item_ref, const Ref* element);
using on_pickup_t = void (*)(uint8_t* inventory, uint8_t* server, uint8_t* peer_data, uint8_t* scene, uint8_t* const* item);
using body_transform_t = void (*)(Mat34* ret, const void* object);
using body_added_t = void (*)(bool* ret, const void* object);
using remove_body_t = void (*)(uint8_t* physics, void* object);

AnyModHostV1 host;
const AnyUiStateV1* ui;
const AnyGpuDrawV1* gpu;
const AnyWorldTimeV1* world_time;
const AnySessionV1* session;
const AnyServicesV1* services_api;
const ModControlsV1* controls;
uint64_t workshop_action, use_action;
std::atomic<bool> g_stop{false}, g_ready{false};
std::atomic<uint32_t> g_mode{ANY_MODE_UNKNOWN};

anymaker::cell_hook h_tick, h_inv_add, h_part_add, h_zombie_add, h_ammo_init, h_melee, h_loot, h_veg_server, h_veg_client, h_populate, h_zombie_damage;
destroy_prop_t destroy_prop;
prop_damage_t prop_damage;
get_by_id_t peer_by_id;
file_ctor_t inv_file_ctor, inv_file_dtor, part_file_ctor, part_file_dtor, zombie_file_ctor, zombie_file_dtor;
file_load_t inv_file_load, part_file_load, zombie_file_load;
get_definition_t inv_get, part_get;
create_item_t create_item;
floor_create_t floor_create;
string_ctor_t string_ctor;
vector_life_t item_vector_ctor, item_vector_dtor, hit_vector_ctor, hit_vector_dtor;
get_items_t get_items;
destroy_item_t destroy_item;
component_set_t component_set;
ref_dtor_t ref_dtor;
raycast_t raycast;
get_group_t get_group;
transform_t view_transform, component_transform;
create_zombie_t create_zombie_investigate;
create_zombie_plain_t create_zombie;
store_item_t store_item;                            // APOC_CRAFT: optional, made things go to the floor without them
item_ref_ctor_t item_ref_ctor;
on_pickup_t on_pickup;
// APOC_TREE instant removal: a felled tree goes at once on every PC (its physics body out of the scene, its render
// element underground) instead of when its tile next loads. Off: the old load-time hiding only.
constexpr bool kTreeInstantRemove = true;
body_transform_t body_transform;
body_added_t body_added;
remove_body_t remove_body;
uint8_t* g_tick_server = nullptr;                   // the server the running host tick came with (server thread)
bool g_store_off = false;                           // set when a check at first use fails: drops from then on
double* g_rate_globals[3]{};                        // infection, cold, hot max seconds
double g_rate_stock[3]{};

std::filesystem::path g_data_dir;                   // mods/AnyApocalypse
std::string g_items_json, g_parts_json, g_zombies_json;
std::string g_stock_parts_json;                     // APOC_PORTS: the player's stock definitions with the town machines' port faces
std::atomic<bool> g_furn_ports{false};              // APOC_PORTS: a loaded definition container holds them (else the 2 m fallback)
thread_local bool t_adding = false;

void log(int level, const char* fmt, ...) {
    if (!host.log) return;
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    host.log(uint32_t(level), kModId, buf);
}
std::string read_string(const uint8_t* at) {
    if (!anymaker::readable(at, sizeof(anymaker::gc_string_view))) return {};
    anymaker::gc_string_view s; std::memcpy(&s, at, sizeof s);
    if (!s.data || s.length <= 0 || s.length > 256 || !anymaker::readable(s.data, size_t(s.length))) return {};
    return std::string(s.data, size_t(s.length));
}
std::string utf8(const std::filesystem::path& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }
std::wstring wide(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(std::max(n, 0)), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
std::string read_text(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
bool write_text(const std::filesystem::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    out.write(text.data(), std::streamsize(text.size()));
    out.close();
    return bool(out);
}
bool gameplay() { AnyUiSnapshotV1 s; return ui && ui->copy(&s) && s.kind == ANY_UI_GAMEPLAY; }
bool survival_mode() { uint32_t m = g_mode; return m != ANY_MODE_CREATIVE && m != ANY_MODE_SANDBOX; }
double seconds_now() { return double(GetTickCount64()) / 1000.0; }

// ================================================================== land tiles (background thread, once)
// Which world triangles are land, from the stock tile files (a missing file is ocean; height in 32 m steps, 0 and
// below and the "shallow" pieces are water). Quarries are only placed on land.
void load_land(const std::filesystem::path& game) {
    L::LandMap& m = L::land();
    std::error_code ec;
    int files = 0;
    for (const auto& e : std::filesystem::directory_iterator(game / L"rom" / L"data" / L"tiles" / L"0", ec)) {
        std::string name = utf8(e.path().filename());
        int tx = 0, tz = 0, t = 0;
        if (std::sscanf(name.c_str(), "tile_%d_%d_%d.json", &tx, &tz, &t) != 3) continue;
        ++files;
        std::string text = read_text(e.path());
        auto value = [&](const char* key) -> std::string {
            size_t k = text.find(key);
            if (k == std::string::npos) return {};
            size_t c = text.find(':', k);
            if (c == std::string::npos) return {};
            size_t b = text.find_first_not_of(" \t\r\n\"", c + 1), en = text.find_first_of(",}\"\r\n", b);
            return b == std::string::npos ? std::string() : text.substr(b, en == std::string::npos ? std::string::npos : en - b);
        };
        std::string def = value("\"definition_name\""), height = value("\"height\"");
        int h = height.empty() ? 0 : std::atoi(height.c_str());
        if (h >= 1 && def.rfind("shallow", 0) != 0) m.set(tx, tz, t);
    }
    std::atomic_thread_fence(std::memory_order_release);
    m.loaded = files > 0;
    log(files ? 0 : 1, "APOC_LAND files=%d land=%d", files, m.land_tiles);
}

// ================================================================== definition files (background thread, once)
// Items are clones of stock entries by class (every field kept, a few replaced), so the game's own parser and
// look apply. Materials clone the ammo box (stacks, counts), tools and guns clone the class named in the table.
namespace pose { void mark_turned(const std::string& id); }
std::string stock_entry_of_class(const assetjson::Value& root, const std::string& text, const std::string& cls) {
    for (const auto& def : root.get("definitions").array)
        if (def.kind == 'o' && def.get("class").text == cls) return text.substr(def.begin, def.end - def.begin);
    return {};
}

bool write_items(const std::filesystem::path& game) {
    std::string text = read_text(game / L"rom" / L"data" / L"inventory_definitions.json");
    if (text.empty()) { log(2, "APOC_ITEMS ok=0 reason=no_stock_item_file"); return false; }
    assetjson::Value root;
    try { root = assetjson::Parser(text).parse(); } catch (const std::exception&) { log(2, "APOC_ITEMS ok=0 reason=stock_items_unreadable"); return false; }
    std::string ammo = stock_entry_of_class(root, text, "ammo_box");
    if (ammo.empty()) { log(2, "APOC_ITEMS ok=0 reason=no_ammo_box"); return false; }
    std::vector<std::string> entries;
    int materials = 0, tools = 0, guns = 0, looks = 0;
    // Own looks (Nate's picks): the model, on the stock compass mesh's header like the parts and AnyCareer's Cash.
    std::string compass = read_text(game / L"rom" / L"meshes" / L"components" / L"compass_sensor_a.mesh");
    std::vector<uint8_t> stock_mesh(compass.begin(), compass.end());
    std::string hidden;
    {
        anylaser::MeshBuilder tiny;
        const uint8_t c[3] = {0, 0, 0};
        tiny.box(-0.0005, -0.0005, -0.0005, 0.0005, 0.0005, 0.0005, c);
        std::vector<uint8_t> bytes = anylaser::encode_mesh(stock_mesh, tiny, "apoc_hidden");
        if (!bytes.empty() && write_text(game / L"rom" / L"meshes" / L"components" / L"apoc_hidden.mesh", std::string(bytes.begin(), bytes.end())))
            hidden = "meshes/components/apoc_hidden.mesh";
    }
    // The template's own mesh bounds (its mesh_file, read from the game folder), to line tools and guns up with it.
    auto stock_bounds = [&](const std::string& e, double lo[3], double hi[3]) {
        assetjson::Value v;
        try { v = assetjson::Parser(e).parse(); } catch (const std::exception&) { return false; }
        std::string path = v.get("mesh_file").text;
        if (path.empty()) return false;
        std::string b = read_text(game / L"rom" / wide(path));
        if (b.size() < 200) return false;
        uint32_t nl = 0; std::memcpy(&nl, b.data() + 12, 4);
        size_t vb = 16 + size_t(nl) + 32 + 56 + 48;
        if (vb + 4 > b.size()) return false;
        uint32_t bytes = 0; std::memcpy(&bytes, b.data() + vb, 4);
        size_t n = bytes / 36;
        if (!n || vb + 4 + n * 36 > b.size()) return false;
        for (int j = 0; j < 3; ++j) { lo[j] = 1e9; hi[j] = -1e9; }
        for (size_t i = 0; i < n; ++i) {
            float p[3]; std::memcpy(p, b.data() + vb + 4 + i * 36, 12);
            for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], double(p[j])); hi[j] = std::max(hi[j], double(p[j])); }
        }
        return hi[2] > lo[2];
    };
    auto dress = [&](const std::string& id, std::string& e, anyapocalypse::looks::Fit fit = anyapocalypse::looks::Fit::None) {
        if (e.empty() || hidden.empty()) return;
        anylaser::MeshBuilder mb;
        double lo[3], hi[3], slo[3], shi[3];
        bool have_stock = fit != anyapocalypse::looks::Fit::None && stock_bounds(e, slo, shi);
        if (fit != anyapocalypse::looks::Fit::None && !have_stock) log(1, "APOC_LOOKS id=%s template mesh unreadable, look not turned", id.c_str());
        if (!anyapocalypse::looks::build_picked(mb, id, lo, hi, have_stock ? fit : anyapocalypse::looks::Fit::None, slo, shi)) return;
        if (have_stock) {
            for (int j = 0; j < 3; ++j) { lo[j] = 1e9; hi[j] = -1e9; }
            for (const auto& q : mb.verts) for (int j = 0; j < 3; ++j) { lo[j] = std::min(lo[j], double(q.pos[j])); hi[j] = std::max(hi[j], double(q.pos[j])); }
        }
        std::string name = id + "_look";
        std::vector<uint8_t> bytes = anylaser::encode_mesh(stock_mesh, mb, name.c_str());
        if (bytes.empty() || !write_text(game / L"rom" / L"meshes" / L"components" / wide(name + ".mesh"), std::string(bytes.begin(), bytes.end()))) return;
        std::string dressed = L::with_look(e, "meshes/components/" + name + ".mesh", hidden, lo, hi);
        if (!dressed.empty()) { e = dressed; ++looks; if (have_stock) pose::mark_turned(id); }
    };
    for (const auto& m : L::kMaterials) { std::string e = L::material_entry(ammo, m); dress(m.id, e, anyapocalypse::looks::Fit::Centre); if (!e.empty()) { entries.push_back(e); ++materials; } }
    std::string axe_entry;   // the stock axe, read once if a two-handed swing needs its left hand
    for (const auto& t : L::kTools) {
        // The table's class first, then any stock melee class (0.1.1: "melee" doesn't exist, so the Pry Bar and Pipe
        // Club were never made).
        std::string tmpl = stock_entry_of_class(root, text, t.template_class);
        for (const char* other : {"melee_machete", "melee_knife", "melee_axe"}) if (tmpl.empty()) tmpl = stock_entry_of_class(root, text, other);
        std::string e = tmpl.empty() ? std::string() : L::tool_entry(tmpl, t);
        dress(t.id, e, std::string(t.template_class) == "melee_axe" && tmpl.find("\"melee_axe\"") != std::string::npos ? anyapocalypse::looks::Fit::HeadFirst : anyapocalypse::looks::Fit::HandleFirst);
        // A two-handed swing on a one-handed template: the stock axe's left hand, moved onto our handle (logic::with_second_hand).
        if (const L::SwingDef* sw = L::swing_def(t.id); sw && sw->left_hand > 0 && !e.empty() && tmpl.find("\"melee_axe\"") == std::string::npos) {
            if (axe_entry.empty()) axe_entry = stock_entry_of_class(root, text, "melee_axe");
            std::string two = axe_entry.empty() ? std::string() : L::with_second_hand(e, axe_entry, sw->left_hand);
            if (!two.empty()) e = two;
            log(two.empty() ? 1 : 0, "APOC_POSE id=%s left hand %s", t.id, two.empty() ? "not added (no stock axe left hand), one-handed" : "added from the stock axe");
        }
        if (!e.empty()) { entries.push_back(e); ++tools; } else log(1, "APOC_ITEMS tool=%s skipped (no stock %s)", t.id, t.template_class);
    }
    for (const auto& g : L::kGuns) {
        std::string tmpl = stock_entry_of_class(root, text, g.template_class);
        std::string e = tmpl.empty() ? std::string() : L::gun_entry(tmpl, g);
        dress(g.id, e, anyapocalypse::looks::Fit::Gun);
        if (!e.empty()) { entries.push_back(e); ++guns; } else log(1, "APOC_ITEMS gun=%s skipped (no stock %s)", g.id, g.template_class);
    }
    // APOC_VAULT: the serum (pills), the vault keys (keycard: the stock keycard look) and the strongboxes (ammo_box).
    int extras = 0;
    for (const auto& x : L::kExtraItems) {
        std::string tmpl = stock_entry_of_class(root, text, x.template_class);
        std::string e = tmpl.empty() ? std::string() : L::extra_entry(tmpl, x);
        if (x.look) dress(x.id, e, anyapocalypse::looks::Fit::Centre);
        if (!e.empty()) { entries.push_back(e); ++extras; } else log(1, "APOC_VAULT item=%s skipped (no stock %s)", x.id, x.template_class);
    }
    log(extras == L::kExtraItemCount ? 0 : 1, "APOC_VAULT items=%d/%d", extras, L::kExtraItemCount);
    std::string out = "{\n  \"definitions\": [\n";
    for (size_t i = 0; i < entries.size(); ++i) out += entries[i] + (i + 1 < entries.size() ? ",\n" : "\n");
    out += "  ]\n}\n";
    std::filesystem::path file = g_data_dir / L"apoc_items.json";
    if (!write_text(file, out)) { log(2, "APOC_ITEMS ok=0 reason=could_not_write"); return false; }
    g_items_json = utf8(file);
    log(0, "APOC_ITEMS ok=1 materials=%d tools=%d guns=%d own_looks=%d hidden=%d", materials, tools, guns, looks, hidden.empty() ? 0 : 1);
    return true;
}

// Placeholder part looks (Nate: real looks come in phase 2, three options each): a coloured block of the part's
// size with a darker band, on the stock compass mesh's header (the GpsPart / AnyLaser route).
std::string write_part_mesh(const std::filesystem::path& game, const L::PartDef& p, const std::vector<uint8_t>& stock) {
    anylaser::MeshBuilder b;
    const double c = L::cell_metres();
    double lo[3], hi[3];
    for (int i = 0; i < 3; ++i) { lo[i] = -c / 2; hi[i] = (std::max(1, p.cells[i]) - 0.5) * c; }
    if (anyapocalypse::looks::build_bench_picked(b, p.id, p.cells, c)) {   // its own model (benches, generators, utility)
        std::string name = std::string(p.id) + "_look";
        std::vector<uint8_t> mesh = anylaser::encode_mesh(stock, b, name.c_str());
        std::filesystem::path file = game / L"rom" / L"meshes" / L"components" / wide(name + ".mesh");
        if (!mesh.empty() && write_text(file, std::string(mesh.begin(), mesh.end()))) return "meshes/components/" + name + ".mesh";
        b = anylaser::MeshBuilder();
    }
    b.box(lo, hi, p.colour);
    uint8_t dark[3] = {uint8_t(p.colour[0] / 2), uint8_t(p.colour[1] / 2), uint8_t(p.colour[2] / 2)};
    double band_lo[3] = {lo[0] - 0.004, lo[1] + (hi[1] - lo[1]) * 0.8, lo[2] - 0.004};
    double band_hi[3] = {hi[0] + 0.004, lo[1] + (hi[1] - lo[1]) * 0.9, hi[2] + 0.004};
    if (p.kind != L::PartKind::Base) b.box(band_lo, band_hi, dark);
    std::string name = std::string(p.id) + "_a";
    std::vector<uint8_t> mesh = anylaser::encode_mesh(stock, b, name.c_str());
    if (mesh.empty()) return "meshes/components/compass_sensor_a.mesh";
    std::filesystem::path file = game / L"rom" / L"meshes" / L"components" / wide(name + ".mesh");
    if (!write_text(file, std::string(mesh.begin(), mesh.end()))) return "meshes/components/compass_sensor_a.mesh";
    return "meshes/components/" + name + ".mesh";
}

// A steam part's look (anyapocalypse_steam_mesh.h), on the same stock header.
// A steam or water part's look (anyapocalypse_steam_mesh.h, anyapocalypse_water_mesh.h), on the same stock header.
std::string write_steam_mesh(const std::filesystem::path& game, const L::PartDef& p, const std::vector<uint8_t>& stock) {
    anylaser::MeshBuilder b;
    bool built = anyapocalypse::water::is_water(p.kind) ? anyapocalypse::looks::build_water_picked(b, p.id, p.cells, L::cell_metres())
                                                        : anyapocalypse::looks::build_steam_picked(b, p.id, p.cells, L::cell_metres());
    if (!built) return write_part_mesh(game, p, stock);
    std::string name = std::string(p.id) + "_look";
    std::vector<uint8_t> mesh = anylaser::encode_mesh(stock, b, name.c_str());
    std::filesystem::path file = game / L"rom" / L"meshes" / L"components" / wide(name + ".mesh");
    if (mesh.empty() || !write_text(file, std::string(mesh.begin(), mesh.end()))) return write_part_mesh(game, p, stock);
    return "meshes/components/" + name + ".mesh";
}

// A drill head's or ore bin's look (anyapocalypse_drill_mesh.h), on the same stock header.
std::string write_drill_mesh(const std::filesystem::path& game, const L::PartDef& p, const std::vector<uint8_t>& stock) {
    anylaser::MeshBuilder b;
    if (!anyapocalypse::looks::build_drill_picked(b, p.id, p.cells, L::cell_metres())) return write_part_mesh(game, p, stock);
    std::string name = std::string(p.id) + "_look";
    std::vector<uint8_t> mesh = anylaser::encode_mesh(stock, b, name.c_str());
    std::filesystem::path file = game / L"rom" / L"meshes" / L"components" / wide(name + ".mesh");
    if (mesh.empty() || !write_text(file, std::string(mesh.begin(), mesh.end()))) return write_part_mesh(game, p, stock);
    return "meshes/components/" + name + ".mesh";
}

bool write_parts(const std::filesystem::path& game) {
    std::string s = read_text(game / L"rom" / L"meshes" / L"components" / L"compass_sensor_a.mesh");
    std::vector<uint8_t> stock(s.begin(), s.end());
    std::string out = "{\n  \"definitions\": [\n";
    int looks = 0;
    for (int i = 0; i < L::kPartCount; ++i) {
        const L::PartDef& p = L::kParts[i];
        bool wet = anyapocalypse::water::is_water(p.kind), own_class = wet || steam::is_steam(p.kind), mining = anyapocalypse::drill::is_ours(p.kind);
        std::string mesh = mining ? write_drill_mesh(game, p, stock) : own_class ? write_steam_mesh(game, p, stock) : write_part_mesh(game, p, stock);
        if (mesh.find("compass_sensor_a") == std::string::npos) ++looks;
        out += (mining ? anyapocalypse::drill::part_entry(p, mesh) : wet ? anyapocalypse::water::water_entry(p, mesh) : steam::is_steam(p.kind) ? steam::steam_entry(p, mesh) : L::part_entry(p, mesh)) +
               (i + 1 < L::kPartCount ? ",\n" : "\n");
    }
    out += "  ]\n}\n";
    std::filesystem::path file = g_data_dir / L"apoc_parts.json";
    if (!write_text(file, out)) { log(2, "APOC_PARTS ok=0 reason=could_not_write"); return false; }
    g_parts_json = utf8(file);
    log(0, "APOC_PARTS ok=1 parts=%d own_meshes=%d", L::kPartCount, looks);
    return true;
}

// APOC_PORTS: the stock definitions file with the town machines' port faces (logic.h kFurniturePorts), written next
// to our own definitions from the player's own game files at every start (never shipped). hk_part_add hands it to
// the container in place of the stock file. Not written: the town machines keep the 2 m plug rule (logged).
bool write_stock_ports(const std::filesystem::path& game) {
    std::string text = read_text(game / L"rom" / L"data" / L"vehicle_component_definitions.json");
    std::vector<std::string> patched, skipped;
    std::string out = text.empty() ? std::string() : L::patch_stock_ports(text, patched, skipped);
    std::string skip;
    for (const auto& id : skipped) skip += (skip.empty() ? "" : ",") + id;
    if (out.empty()) { log(1, "APOC_PORTS stock=0 reason=%s (town machines keep the 2 m plug rule)", text.empty() ? "stock_file_unreadable" : "nothing_patched"); return false; }
    std::filesystem::path file = g_data_dir / L"apoc_stock_parts.json";
    if (!write_text(file, out)) { log(1, "APOC_PORTS stock=0 reason=could_not_write (town machines keep the 2 m plug rule)"); return false; }
    g_stock_parts_json = utf8(file);
    log(skipped.empty() ? 0 : 1, "APOC_PORTS stock=1 patched=%d/%d skipped=%s", int(patched.size()), L::kFurniturePortCount, skip.empty() ? "none" : skip.c_str());
    return true;
}

// APOC_BOSSES: a boss's own .anim, from the player's own stock zombie look (never shipped): the stock body with the
// boss's gear (anyapocalypse_boss_looks.h, Nate's picked look) skinned to its bones, scaled to the boss size, written
// to rom/animations/apoc/<id>.anim (and _lod.anim when the stock look has one). The stock look is the base kind's
// anim entry named after anyapocalypse::looks::bosses::boss_body (zombie_<letter>), else its first (venom for acid).
// Returns the path for the definition's "anim" list, or "" (logged) to keep the stock looks.
std::string write_boss_anim(const std::filesystem::path& game, const L::BossDef& b, const assetjson::Value& anims) {
    namespace BL = anyapocalypse::looks::bosses;
    std::string pick;
    const std::string want = std::string("zombie_") + BL::boss_body(b.id) + ".anim";
    for (const auto& a : anims.array) {
        if (a.text.empty()) continue;
        if (pick.empty()) pick = a.text;
        if (a.text.size() >= want.size() && a.text.compare(a.text.size() - want.size(), want.size(), want) == 0) { pick = a.text; break; }
    }
    if (pick.empty() || pick.size() < 6 || pick.compare(pick.size() - 5, 5, ".anim") != 0 || pick.find("..") != std::string::npos) {
        log(1, "APOC_BOSS_LOOK id=%s ok=0 reason=no_stock_anim", b.id); return "";
    }
    std::string body = read_text(game / L"rom" / wide(pick));
    std::string lod = read_text(game / L"rom" / wide(pick.substr(0, pick.size() - 5) + "_lod.anim"));
    BL::BossAnim a = BL::build_boss(b, body, lod);
    if (!a.error.empty()) { log(1, "APOC_BOSS_LOOK id=%s ok=0 stock=%s reason=%s", b.id, pick.c_str(), a.error.c_str()); return ""; }
    std::error_code ec;
    std::filesystem::path dir = game / L"rom" / L"animations" / L"apoc";
    std::filesystem::create_directories(dir, ec);
    std::string rel = std::string("animations/apoc/") + b.id + ".anim";
    if (!write_text(dir / wide(std::string(b.id) + ".anim"), std::string(a.bytes.begin(), a.bytes.end()))) {
        log(1, "APOC_BOSS_LOOK id=%s ok=0 reason=could_not_write", b.id); return "";
    }
    if (!a.lod.empty()) write_text(dir / wide(std::string(b.id) + "_lod.anim"), std::string(a.lod.begin(), a.lod.end()));
    log(0, "APOC_BOSS_LOOK id=%s ok=1 stock=%s look=%c gear_tris=%zu scale=%.2f lod=%d", b.id, pick.c_str(), 'A' + BL::picked_boss(b.id), a.gear_tris, b.scale, a.lod.empty() ? 0 : 1);
    return rel;
}

// APOC_CUSTOM_ZOMBIE: the player's own zombie models (anyapocalypse_custom_zombies.h). Every <look>_<name>.glb in
// AnyApocalypse/zombies (created here, like AnyModelLab's folder) with its optional <same>.txt becomes the kind
// apoc_custom_<name>: skinned onto the player's own stock <look>.anim, written to rom/animations/apoc/<id>.anim
// (+ _lod), its definition (the stock kind's, the .txt stats) added to `entries`, so it loads through the same
// apoc_zombies.json and the one zombie-definition hook. A <name>.report.txt beside each model says OK / FAILED.
int write_custom_zombies(const std::filesystem::path& game, const std::string& text, const assetjson::Value& root, std::vector<std::string>& entries) {
    namespace C = customz;
    std::error_code ec;
    std::filesystem::path dir = g_data_dir / L"zombies", out_dir = game / L"rom" / L"animations" / L"apoc";
    std::filesystem::create_directories(dir, ec);
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        std::string ext = utf8(e.path().extension());
        for (char& c : ext) c = char(std::tolower((unsigned char)c));
        if (e.is_regular_file(ec) && ext == ".glb") files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    if (files.size() > C::kMaxModels) { log(1, "APOC_CUSTOM_ZOMBIE models=%zu only the first %zu are read", files.size(), C::kMaxModels); files.resize(C::kMaxModels); }
    std::set<std::string> ids;
    int added = 0;
    for (const auto& path : files) {
        std::string file = utf8(path.filename());
        auto beside = [&](const wchar_t* ext) { std::filesystem::path p = path; p.replace_extension(); p += ext; return p; };
        C::Built b;
        double spawn = 0;
        try {
            std::string look = C::look_of(C::stem_id(file));
            std::string stock = look.empty() ? std::string() : read_text(game / L"rom" / wide(C::stock_anim_path(look)));
            auto size = std::filesystem::file_size(path, ec);
            std::string glb = !ec && size <= C::kMaxFileBytes ? read_text(path) : std::string();
            if (!look.empty() && glb.empty()) b.error = "the model could not be read (or is over 64 MB)";
            else b = C::build(file, stock, glb);
            if (b.ok() && !ids.insert(b.id).second) b.error = "another model already makes " + b.id + "; give this one another name";
            std::string rel = "animations/apoc/" + b.id + ".anim";
            if (b.ok()) {
                std::filesystem::create_directories(out_dir, ec);
                if (!write_text(out_dir / wide(b.id + ".anim"), std::string(b.anim.begin(), b.anim.end())) ||
                    !write_text(out_dir / wide(b.id + "_lod.anim"), std::string(b.lod.begin(), b.lod.end())))
                    b.error = "could not write into rom/animations/apoc";
            }
            if (b.ok()) {
                std::string err;
                std::string entry = C::definition_entry(text, root, b.id, b.name, rel, C::parse_settings(read_text(beside(L".txt"))), b.kind, spawn, err);
                if (entry.empty()) b.error = err; else { entries.push_back(entry); ++added; }
            }
        } catch (const std::exception& e) { b.error = std::string("unexpected error: ") + e.what(); }
        std::string rep = C::report(file, b, spawn);
        write_text(beside(L".report.txt"), rep);
        if (b.ok())
            log(b.warnings.empty() ? 0 : 1, "APOC_CUSTOM_ZOMBIE file=%s ok=1 id=%s name=%s look=%s tris=%zu far_vertices=%zu spawn=%.3f warnings=%zu",
                file.c_str(), b.id.c_str(), b.name.c_str(), b.look.c_str(), b.triangles, b.far_vertices, spawn, b.warnings.size());
        else log(1, "APOC_CUSTOM_ZOMBIE file=%s ok=0 reason=%s", file.c_str(), b.error.c_str());
    }
    log(0, "APOC_CUSTOM_ZOMBIE kinds=%d/%zu folder=%s spawn_boost=%.1f", added, files.size(), utf8(dir).c_str(), C::kCustomZombieSpawnBoost);
    return added;
}

// Zombie kinds: clones of a stock kind with health, speed and damage scaled. Keys a stock entry leaves out take
// the game's defaults, so the stock values are read with those defaults (zombie_definitions.schema.md).
bool write_zombies(const std::filesystem::path& game) {
    std::string text = read_text(game / L"rom" / L"data" / L"zombie_definitions.json");
    assetjson::Value root;
    try { root = assetjson::Parser(text).parse(); } catch (const std::exception&) { log(1, "APOC_ZOMBIES ok=0 reason=stock_file_unreadable"); return false; }
    auto num = [](const assetjson::Value& v, const char* k, double d) { const auto& x = v.get(k); return x.kind == 'd' ? x.number : d; };
    std::vector<std::string> entries;
    for (const auto& z : L::kZombies) {
        std::string base_id = std::string("zombie_") + z.base;
        for (const auto& def : root.get("definitions").array) {
            if (def.kind != 'o' || def.get("id").text != base_id) continue;
            std::string entry = text.substr(def.begin, def.end - def.begin);
            char b[6][32];
            std::snprintf(b[0], 32, "%.4f", num(def, "maximum_blood", 6.0) * z.health);
            std::snprintf(b[1], 32, "%.4f", num(def, "move_speed_walk", 0.8) * z.speed);
            std::snprintf(b[2], 32, "%.4f", num(def, "move_speed_run", 1.8) * z.speed);
            std::snprintf(b[3], 32, "%.4f", num(def, "attack_damage", 0.1) * z.damage);
            std::snprintf(b[4], 32, "%.4f", z.spawn);
            std::snprintf(b[5], 32, "%.1f", num(def, "attack_knockback", 200.0) * std::max(1.0, z.damage));
            std::string e = L::clone_entry(entry, {{"id", L::quoted(z.id)}, {"name", L::quoted(z.name)}, {"maximum_blood", b[0]}, {"move_speed_walk", b[1]},
                                                    {"move_speed_run", b[2]}, {"attack_damage", b[3]}, {"spawn_probability", b[4]}, {"attack_knockback", b[5]}});
            if (!e.empty()) entries.push_back(e);
            break;
        }
    }
    // Bunker bosses (APOC_BOSSES), once Nate approved the looks (2026-12-09). Never in the natural or room pools
    // (spawn_probability 0, group size 0, tier -1): the populate hook places them. Each boss's "anim" is its own
    // .anim (write_boss_anim: the player's stock look with our gear skinned in, scaled); if that fails it keeps the
    // base kind's stock looks (a plain big zombie, still a working boss).
    if (L::kBossesEnabled) {
        int bosses = 0, looks = 0;
        for (const auto& z : L::kBosses) {
            std::string base_id = std::string("zombie_") + z.base;
            for (const auto& def : root.get("definitions").array) {
                if (def.kind != 'o' || def.get("id").text != base_id) continue;
                std::string entry = text.substr(def.begin, def.end - def.begin);
                std::string anim = write_boss_anim(game, z, def.get("anim"));
                if (!anim.empty()) {
                    std::string with = L::clone_entry(entry, {{"anim", "[" + L::quoted(anim) + "]"}});
                    if (!with.empty()) { entry = with; ++looks; }
                }
                char b[12][48];
                std::snprintf(b[0], 48, "%.4f", z.health);
                std::snprintf(b[1], 48, "%.4f", z.walk);
                std::snprintf(b[2], 48, "%.4f", z.run);
                std::snprintf(b[3], 48, "%.4f", z.damage);
                std::snprintf(b[4], 48, "%.1f", z.knockback);
                std::snprintf(b[5], 48, "%.1f", z.jump_force);
                std::snprintf(b[6], 48, "%.4f", num(def, "phys_capsule_radius", 0.2) * z.scale);
                std::snprintf(b[7], 48, "%.4f", num(def, "phys_capsule_length", 0.6) * z.scale);
                std::snprintf(b[8], 48, "[%d, %d, %d, 255]", z.eye[0], z.eye[1], z.eye[2]);
                std::snprintf(b[9], 48, "%.3f", z.eye_scale);
                std::snprintf(b[10], 48, "[0.0, %.3f, 0.12]", 1.62 * z.scale);   // eye height: unproven, check in game
                std::string e = L::clone_entry(entry, {{"id", L::quoted(z.id)}, {"name", L::quoted(z.name)}, {"maximum_blood", b[0]}, {"move_speed_walk", b[1]},
                                                        {"move_speed_run", b[2]}, {"attack_damage", b[3]}, {"attack_knockback", b[4]}, {"attack_jump_force", b[5]},
                                                        {"phys_capsule_radius", b[6]}, {"phys_capsule_length", b[7]}, {"eye_shine_color", b[8]},
                                                        {"eye_shine_scale", b[9]}, {"eye_shine_offset", b[10]}, {"spawn_probability", "0.0"},
                                                        {"spawn_group_size", "0"}, {"spawn_tier", "-1"}});
                if (!e.empty()) { entries.push_back(e); ++bosses; }
                break;
            }
        }
        log(bosses == L::kBossCount && looks == L::kBossCount ? 0 : 1, "APOC_BOSSES defs=%d/%d own_looks=%d", bosses, L::kBossCount, looks);
    }
    // APOC_VAULT: the vault sentries (scaled stock kinds, no new look), only placed by the populate hook.
    int guards = 0;
    for (const auto& z : L::kVaultGuards) {
        std::string base_id = std::string("zombie_") + z.base;
        for (const auto& def : root.get("definitions").array) {
            if (def.kind != 'o' || def.get("id").text != base_id) continue;
            std::string entry = text.substr(def.begin, def.end - def.begin);
            char b[5][32];
            std::snprintf(b[0], 32, "%.4f", num(def, "maximum_blood", 18.0) * z.health);
            std::snprintf(b[1], 32, "%.4f", num(def, "move_speed_walk", 0.5) * z.speed);
            std::snprintf(b[2], 32, "%.4f", num(def, "move_speed_run", 1.2) * z.speed);
            std::snprintf(b[3], 32, "%.4f", num(def, "attack_damage", 0.1) * z.damage);
            std::snprintf(b[4], 32, "%.1f", num(def, "attack_knockback", 400.0) * std::max(1.0, z.damage * 0.8));
            std::string e = L::clone_entry(entry, {{"id", L::quoted(z.id)}, {"name", L::quoted(z.name)}, {"maximum_blood", b[0]}, {"move_speed_walk", b[1]},
                                                    {"move_speed_run", b[2]}, {"attack_damage", b[3]}, {"attack_knockback", b[4]}, {"spawn_probability", "0.0"},
                                                    {"spawn_group_size", "0"}, {"spawn_tier", "-1"}});
            if (!e.empty()) { entries.push_back(e); ++guards; }
            break;
        }
    }
    log(guards == L::kBunkerCount ? 0 : 1, "APOC_VAULT guards=%d/%d", guards, L::kBunkerCount);
    write_custom_zombies(game, text, root, entries);
    if (entries.empty()) { log(1, "APOC_ZOMBIES ok=0 reason=no_base_kinds"); return false; }
    std::string out = "{\n  \"definitions\": [\n";
    for (size_t i = 0; i < entries.size(); ++i) out += entries[i] + (i + 1 < entries.size() ? ",\n" : "\n");
    out += "  ]\n}\n";
    std::filesystem::path file = g_data_dir / L"apoc_zombies.json";
    if (!write_text(file, out)) return false;
    g_zombies_json = utf8(file);
    log(0, "APOC_ZOMBIES ok=1 kinds=%d", int(entries.size()));
    return true;
}

// ================================================================== adding our definitions (both scenes)
const uint8_t* find_item_def(const void* container, const char* id) {
    if (!inv_get || !string_ctor) return nullptr;
    anymaker::gc_string_view s{}; string_ctor(&s, id);
    const uint8_t* found = nullptr; inv_get(&found, container, &s);
    return found;
}
const uint8_t* find_part_def(const void* container, const char* id) {
    if (!part_get || !string_ctor) return nullptr;
    anymaker::gc_string_view s{}; string_ctor(&s, id);
    const uint8_t* found = nullptr; part_get(&found, container, &s);
    return found;
}
const uint8_t* find_zombie_def(const uint8_t* vector_address, const char* id) {
    const uint8_t* found = nullptr;
    vehicle_reads::for_each_ref(vector_address, 4096, [&](uint8_t* def) {
        if (read_string(def) == id) { found = def; return false; }
        return true;
    });
    return found;
}

// Loads one of our files into a fresh definition file and hands it to the container through the original add.
// The path's characters must outlive the call ($string_ctor_cstr makes a non-owning view).
template <class Add> bool load_and_add(file_ctor_t ctor, file_ctor_t dtor, file_load_t load, const std::string& text, Add&& add) {
    static std::string kept[8];
    static std::atomic<int> next{0};
    for (int attempt = 0; attempt < 2; ++attempt) {
        std::string& chars = kept[next++ % 8];
        chars = text;
        if (attempt) for (char& c : chars) if (c == '\\') c = '/';
        GamePath path{kStoreSystem, 0, {}};
        string_ctor(&path.path, chars.c_str());
        alignas(16) uint8_t file[512]{};
        ctor(file);
        bool ok = false;
        load(&ok, file, &path);
        if (ok) { t_adding = true; add(file); t_adding = false; }
        dtor(file);
        if (ok) return true;
    }
    return false;
}

void hk_inv_add(void* container, const void* file, const void* outfit) {
    reinterpret_cast<inv_add_t>(h_inv_add.original)(container, file, outfit);
    if (!g_ready || g_stop || t_adding || !container || g_items_json.empty() || find_item_def(container, L::kMaterials[0].id)) return;
    bool ok = load_and_add(inv_file_ctor, inv_file_dtor, inv_file_load, g_items_json,
                           [&](void* f) { reinterpret_cast<inv_add_t>(h_inv_add.original)(container, f, outfit); });
    static std::atomic<int> logs{4};
    if (logs.fetch_sub(1) > 0) log(ok ? 0 : 2, "APOC_ITEMS added=%d found_after=%d", ok ? 1 : 0, find_item_def(container, L::kMaterials[0].id) ? 1 : 0);
}
// True when a definition file (a vector<ref<definition>> at +0) holds the given id: the stock file, for APOC_PORTS.
bool file_holds(const void* file, const char* id) {
    bool found = false;
    vehicle_reads::for_each_ref(static_cast<const uint8_t*>(file), 8192, [&](uint8_t* def) {
        if (anymaker::readable(def, 16) && read_string(def) == id) { found = true; return false; }
        return true;
    });
    return found;
}
// APOC_PORTS check: the container's definition of `id` carries our port face last in m_surfaces (+144, 72 B
// surfaces: m_position +16, m_direction +36, m_type +56) and the face's bit in m_mateable_port_types (+608).
bool furniture_face_live(const void* container, const L::FurniturePort& fp) {
    const uint8_t* def = find_part_def(container, fp.id);
    if (!def || !anymaker::readable(def, 616)) return false;
    anymaker::gc_vector_raw v;
    std::memcpy(&v, def + 144, sizeof v);
    if (v.count <= 0 || v.element_size != 72) return false;
    auto* last = v.at<std::array<uint8_t, 72>>(v.count - 1);
    if (!last || !anymaker::readable(last->data(), 72)) return false;
    int32_t pos[3], dir;
    std::memcpy(pos, last->data() + 16, 12); std::memcpy(&dir, last->data() + 36, 4);
    uint32_t bits = rd<uint32_t>(def, 608);
    return pos[0] == fp.face.x && pos[1] == fp.face.y && pos[2] == fp.face.z && dir == fp.face.dir &&
           read_string(last->data() + 56) == "port" && (bits & uint32_t(L::port_bit(fp.face.port))) != 0;
}
void hk_part_add(void* container, const void* file) {
    // APOC_PORTS: the stock file goes in as our patched copy (the same definitions, the town machines with port faces).
    bool swapped = false;
    if (g_ready && !g_stop && !t_adding && container && file && !g_stock_parts_json.empty()) {
        bool stock = false;
        APOC_TRY { stock = file_holds(file, L::kFurniturePorts[0].id); } APOC_EXCEPT { stock = false; }
        if (stock) {
            swapped = load_and_add(part_file_ctor, part_file_dtor, part_file_load, g_stock_parts_json,
                                   [&](void* f) { reinterpret_cast<add2_t>(h_part_add.original)(container, f); });
            int live = 0;
            if (swapped) for (const auto& fp : L::kFurniturePorts) { bool ok = false; APOC_TRY { ok = furniture_face_live(container, fp); } APOC_EXCEPT { ok = false; } live += ok; }
            if (live > 0) g_furn_ports = true;
            static std::atomic<int> logs{4};
            if (logs.fetch_sub(1) > 0)
                log(swapped && live == L::kFurniturePortCount ? 0 : 1, "APOC_HOOK furniture_ports=%d (stock definitions loaded from our copy=%d, port faces live %d/%d; %s)",
                    live > 0 ? 1 : 0, swapped ? 1 : 0, live, L::kFurniturePortCount, live > 0 ? "town machines take a bolted electric port" : "2 m plug fallback");
        }
    }
    if (!swapped) reinterpret_cast<add2_t>(h_part_add.original)(container, file);
    if (!g_ready || g_stop || t_adding || !container || g_parts_json.empty() || find_part_def(container, L::kParts[0].id)) return;
    bool ok = load_and_add(part_file_ctor, part_file_dtor, part_file_load, g_parts_json,
                           [&](void* f) { reinterpret_cast<add2_t>(h_part_add.original)(container, f); });
    static std::atomic<int> logs{4};
    if (logs.fetch_sub(1) > 0) log(ok ? 0 : 2, "APOC_PARTS added=%d found_after=%d", ok ? 1 : 0, find_part_def(container, L::kParts[0].id) ? 1 : 0);
}
// One file (apoc_zombies.json) for every kind we add, custom zombies included. Chaining with AnyModelLab (which
// hooks the same _add_definitions cell for its own zombie looks): cell_hook keeps whichever hook was there as
// `original`, so the stock file always reaches both mods; each mod adds its own file once, guarded by its
// thread-local flag and by "is our first kind already in the container", so neither adds twice through the other.
void hk_zombie_add(void* container, const void* file) {
    reinterpret_cast<add2_t>(h_zombie_add.original)(container, file);
    auto* vec = static_cast<const uint8_t*>(container) + 8;
    if (!g_ready || g_stop || t_adding || !container || g_zombies_json.empty() || find_zombie_def(vec, L::kZombies[0].id)) return;
    bool ok = load_and_add(zombie_file_ctor, zombie_file_dtor, zombie_file_load, g_zombies_json,
                           [&](void* f) { reinterpret_cast<add2_t>(h_zombie_add.original)(container, f); });
    static std::atomic<int> logs{4};
    if (logs.fetch_sub(1) > 0) log(ok ? 0 : 1, "APOC_ZOMBIES added=%d", ok ? 1 : 0);
}

// ================================================================== host state (server thread)
struct Placed {                                     // one of our parts standing in the world
    const L::PartDef* def = nullptr;
    std::string key;                                // "v<vehicle id>/c<component id>"
    int32_t vehicle = 0, component = 0;
    Vec3 at{};
    double seen = 0;
    const L::FurnitureDef* furn = nullptr;          // a stock furniture piece working as this part (APOC_FURN)
    uint8_t* comp = nullptr;                        // the game component, valid only during the scan that found it
};
// APOC_POWER: what the last scan found about one powered thing's cable.
struct PowerInfo { bool cabled = false; bool plug = false; L::Network net; L::PowerState state = L::PowerState::NoCable; double watts = 0; bool drawing = false; uintptr_t net_id = 0; };
struct Job { int id; int32_t peer_id; int recipe; double done_at; Vec3 at; double yaw; std::string bench_key; };   // bench_key: output slots it fills
struct PropDoom { int32_t id; Vec3 at; double destroy_at; std::string salvage_key; bool damaged; Vec3 push; };   // a stripped prop on its way out
struct Toast { std::string text; double until = 0; };
struct EngineSeen { std::string key, name; Vec3 at; double seen; bool running = false; double load = 0; };   // running, load: APOC_NOISE
// APOC_WEAR: how one stock definition wears: its kind, tech tier, and where its speed is read (a direct f64 rev/s
// field, or torque node 0 of its m_torque_data array), with the speed that counts as full load.
struct WearDef { L::WearKind kind = L::WearKind::None; int tier = 0; ptrdiff_t rps = 0, torque = 0, temperature = 0; double full_rps = 100; };
// A wearing stock part the last scan saw (look + E shows its condition, the Repair tab lists it).
struct WornSeen { std::string key, id, name; L::WearKind kind; Vec3 at; int32_t vehicle, component, tier; };

struct Host {
    uint8_t* scene = nullptr;
    bool loaded = false, defs_scanned = false;
    int32_t seed = 0;
    L::WorldState world;
    L::DayClock clock;
    std::vector<L::Recipe> recipes;
    std::unordered_map<std::string, const uint8_t*> item_defs, part_defs;   // id -> definition (server container)
    std::unordered_map<const uint8_t*, std::string> def_ids;               // definition -> id (items and parts)
    std::unordered_map<const uint8_t*, bool> def_is_part;
    std::unordered_map<std::string, std::string> names;                    // id -> display name
    std::unordered_map<std::string, int> recipe_of;                        // output id -> first recipe
    std::unordered_map<const uint8_t*, double> stock_spawn;                // loot weights as the game loaded them
    std::vector<Placed> placed;
    std::vector<EngineSeen> engines;
    std::vector<WornSeen> worn;                                            // APOC_WEAR: stock parts that wear, near players
    std::unordered_map<const uint8_t*, WearDef> def_wear;                  // definition -> how it wears (lazy)
    std::map<std::string, double> battery_prev;                            // battery key -> its charge a second ago
    std::map<std::string, PowerInfo> power;                                // placed key -> its cable and network (APOC_POWER)
    bool cable_mode = true;                                                // false: the electric read failed, 25 m radius rule
    std::unordered_map<const uint8_t*, int> def_kind;                      // definition -> 1 electric port, 2 battery, 0 other
    std::unordered_map<const uint8_t*, const L::FurnitureDef*> furn_of;    // definition -> its furniture row or nullptr (APOC_FURN)
    std::map<std::string, std::vector<L::Quality>> pending_quality;        // crafted part id -> grades waiting to be placed
    std::vector<Job> jobs;
    int next_job = 1;
    std::map<int32_t, Toast> toasts;                                       // peer id (-1 host) -> message
    double last_second = 0, last_save = 0;
    double last_day_now = -1;
    bool dirty = false;
    uint64_t rolls = 0;
    const uint8_t* part_item_def = nullptr;
    const uint8_t* zombie_basic = nullptr;
    std::vector<PropDoom> doomed;
    double felled_shared = -100;
};
Host T;
std::mutex g_queue_mutex;
struct Pending { L::Request req; int32_t peer_id; double posted; };
std::deque<Pending> g_queue;
std::mutex g_screen_mutex;
L::Screen g_host_screen;                            // the host's own screen (render thread reads)
std::atomic<bool> g_host_open{false};
std::atomic<uint64_t> g_last_tick{0};
// The part menu the host's own player has open (UI thread writes, server thread reads).
std::atomic<bool> g_host_panel{false};
std::atomic<int32_t> g_host_pa{0}, g_host_pb{0};
std::atomic<float> g_host_yaw{0};
// Felled trees still down, for the vegetation hooks (tile loader threads on every PC): the host fills it from its
// world, a joiner from the host's messages.
std::mutex g_felled_mutex;
std::vector<L::Spot> g_felled;
bool g_felled_known = false;
std::atomic<uint32_t> g_felled_gen{0};              // bumped whenever g_felled changes (the client tree pass runs then)
std::atomic<bool> g_felled_push{false};             // a tree just fell: send every joiner the list now (server thread)
bool same_spots(const std::vector<L::Spot>& a, const std::vector<L::Spot>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) if (a[i].x != b[i].x || a[i].z != b[i].z) return false;
    return true;
}
// Sets g_felled (the caller holds g_felled_mutex).
void set_felled_locked(std::vector<L::Spot> spots) {
    if (!g_felled_known || !same_spots(spots, g_felled)) ++g_felled_gen;
    g_felled.swap(spots);
    g_felled_known = true;
}

uint64_t roll() { return L::mix(++T.rolls ^ (uint64_t(T.seed) << 20) ^ GetTickCount64()); }
void toast(int32_t peer_id, const std::string& text) { T.toasts[peer_id] = {text, seconds_now() + 6}; log(0, "APOC_TOAST peer=%d %s", peer_id, text.c_str()); }

std::filesystem::path world_file() { return g_data_dir / L"worlds" / (std::to_wstring(T.seed) + L".txt"); }
void save_world() {
    if (!T.loaded) return;
    T.world.day = T.clock.days;
    std::error_code ec;
    std::filesystem::create_directories(world_file().parent_path(), ec);
    write_text(world_file(), L::save_text(T.world));
    T.dirty = false;
}

std::string name_of(const std::string& id) {
    if (const auto* m = L::material(id)) return m->name;
    for (const auto& t : L::kTools) if (id == t.id) return t.name;
    for (const auto& g : L::kGuns) if (id == g.id) return g.name;
    if (const auto* p = L::part_def(id)) return p->name;
    if (id == "meat") return "Raw Meat";
    if (id == "water") return "Water";
    auto it = T.names.find(id);
    return it != T.names.end() && !it->second.empty() ? it->second : id;
}

L::Entry entry_of(const uint8_t* def, bool part) {
    L::Entry e;
    if (!anymaker::readable(def, size_t(part ? off::part_category + 16 : off::item_category + 16))) return e;
    e.part = part;
    e.id = read_string(def + (part ? off::part_id : off::item_id));
    e.name = read_string(def + (part ? off::part_name : off::item_name));
    e.cls = read_string(def + (part ? off::part_class : off::item_class));
    e.category = read_string(def + (part ? off::part_category : off::item_category));
    e.tech_tier = rd<int32_t>(def, part ? off::part_tech_tier : off::item_tech_tier);
    e.spawn_probability = rd<double>(def, part ? off::part_spawn_probability : off::item_spawn_probability);
    if (part) e.building = rd<bool>(def, off::part_is_building);
    return e;
}

// Every definition on the host: names, lookups, the auto recipes and the stock loot weights. Once per world.
void scan_definitions(uint8_t* scene) {
    std::vector<L::Entry> stock;
    auto add = [&](uint8_t* def, bool part) {
        L::Entry e = entry_of(def, part);
        if (e.id.empty()) return;
        (part ? T.part_defs : T.item_defs)[e.id] = def;
        T.def_ids[def] = e.id;
        T.def_is_part[def] = part;
        T.names[e.id] = e.name;
        T.stock_spawn[def] = e.spawn_probability;
        stock.push_back(e);
    };
    vehicle_reads::for_each_ref(scene + off::server_component_defs, 16384, [&](uint8_t* d) { add(d, true); return true; });
    vehicle_reads::for_each_ref(scene + off::server_inventory_defs, 16384, [&](uint8_t* d) { add(d, false); return true; });
    T.recipes = L::all_recipes(stock);
    for (int i = 0; i < int(T.recipes.size()); ++i) {
        auto& r = T.recipes[size_t(i)];
        if (r.name.empty()) r.name = name_of(r.output);
        T.recipe_of.emplace(r.output, i);
    }
    T.part_item_def = find_item_def(scene + off::server_inventory_defs, "vehicle_editor_add_component");
    T.zombie_basic = find_zombie_def(scene + off::server_zombie_defs, "zombie_basic");
    int ours = 0;
    for (const auto& m : L::kMaterials) if (T.item_defs.count(m.id)) ++ours;
    int parts = 0;
    for (const auto& p : L::kParts) if (T.part_defs.count(p.id)) ++parts;
    T.defs_scanned = true;
    log(ours && parts ? 0 : 2, "APOC_DEFS items=%d parts=%d recipes=%d our_materials=%d/%d our_parts=%d/%d part_item=%d zombie_basic=%d",
        int(T.item_defs.size()), int(T.part_defs.size()), int(T.recipes.size()), ours, L::kMaterialCount, parts, L::kPartCount,
        T.part_item_def ? 1 : 0, T.zombie_basic ? 1 : 0);
}

// Loot weights: overhaul mode scales them (logic::loot_factor), vanilla mode puts the game's own back.
void apply_loot_weights() {
    int changed = 0;
    for (const auto& [def, stock] : T.stock_spawn) {
        bool part = T.def_is_part[def];
        L::Entry e = entry_of(def, part);
        double want = stock * L::loot_factor(e, T.world.overhaul);
        double* at = reinterpret_cast<double*>(const_cast<uint8_t*>(def) + (part ? off::part_spawn_probability : off::item_spawn_probability));
        if (*at != want) { *at = want; ++changed; }
    }
    log(0, "APOC_LOOT mode=%s weights_changed=%d", T.world.overhaul ? "overhaul" : "vanilla", changed);
}
// The game's cold, heat and infection rates (host side): lower max seconds = the bar fills faster.
void apply_body_rates() {
    L::BodyProfile b = L::body_profile(T.world.overhaul);
    const double f[3] = {b.infection, b.cold, b.hot};
    for (int i = 0; i < 3; ++i) {
        double* g = g_rate_globals[i];
        if (!g || !anymaker::readable(g, 8)) continue;
        if (g_rate_stock[i] <= 0) g_rate_stock[i] = *g;
        if (g_rate_stock[i] > 0) *g = g_rate_stock[i] * f[i];
    }
    log(0, "APOC_BODY infection=%.0f cold=%.0f hot=%.0f (stock %.0f %.0f %.0f)", g_rate_globals[0] ? *g_rate_globals[0] : -1,
        g_rate_globals[1] ? *g_rate_globals[1] : -1, g_rate_globals[2] ? *g_rate_globals[2] : -1, g_rate_stock[0], g_rate_stock[1], g_rate_stock[2]);
}

void load_world(uint8_t* scene) {
    T = Host{};
    T.scene = scene;
    T.seed = rd<int32_t>(scene, off::server_world_seed);
    std::string text = read_text(world_file());
    T.world = text.empty() ? L::WorldState{} : L::load_text(text);
    T.clock.days = T.world.day;
    T.loaded = true;
    { std::lock_guard lock(g_felled_mutex); set_felled_locked(L::felled_spots(T.world, T.clock.days)); }
    log(0, "APOC_WORLD seed=%d saved=%d known=%d day=%lld mode=%s", T.seed, text.empty() ? 0 : 1, int(T.world.knowledge.known.size()),
        (long long)T.world.day, T.world.overhaul ? "overhaul" : "vanilla");
}

// ------------------------------------------------------------------ players, items
uint8_t* peer_of(uint8_t* scene, int32_t peer_id) {
    uint8_t* peer = nullptr;
    if (peer_id < 0) { for (int32_t id = 0; id < 64 && !peer; ++id) peer_by_id(&peer, scene + off::server_peers, &id); }
    else { int32_t id = peer_id; peer_by_id(&peer, scene + off::server_peers, &id); }
    return peer && anymaker::readable(peer + off::peer_position, 24) && anymaker::readable(peer + off::peer_actor, 8) ? peer : nullptr;
}
Vec3 peer_pos(uint8_t* peer) { return rd<Vec3>(peer, off::peer_position); }
uint8_t* peer_inventory(uint8_t* peer) {
    uint8_t* actor = rd<uint8_t*>(peer, off::peer_actor);
    return actor && anymaker::readable(actor + off::actor_inventory, 248) ? actor + off::actor_inventory : nullptr;
}
// The peer whose character this is (the host's own peer gets -1, as its requests do).
int32_t peer_id_of_actor(uint8_t* scene, uint8_t* actor) {
    int32_t first = -2;
    for (int32_t id = 0; id < 64; ++id) {
        uint8_t* peer = nullptr;
        int32_t i = id;
        peer_by_id(&peer, scene + off::server_peers, &i);
        if (!peer || !anymaker::readable(peer + off::peer_actor, 8)) continue;
        if (first == -2) first = id;
        if (rd<uint8_t*>(peer, off::peer_actor) == actor) return id == first ? -1 : id;
    }
    return -1;
}
int32_t first_peer(uint8_t* scene) {
    for (int32_t id = 0; id < 64; ++id) { uint8_t* peer = nullptr; int32_t i = id; peer_by_id(&peer, scene + off::server_peers, &i); if (peer) return id; }
    return -1;
}
double dist2(const Vec3& a, const Vec3& b) { double dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z; return dx * dx + dy * dy + dz * dz; }

bool set_count(uint8_t* item, ptrdiff_t property_offset, int32_t value) {
    uint8_t* property = item + property_offset;
    void* set = anymaker::typeinfo_of(property).method(kPropertySetSlot);
    if (!route::executable(set)) return false;
    reinterpret_cast<property_set_s32_t>(set)(property, &value);
    return rd<int32_t>(item, property_offset + off::property_value) == value;
}

struct Carried { uint8_t* item; int32_t id; const uint8_t* def; std::string def_id, cls; int count; bool part; double litres = -1; };   // litres: water in a liquid container (APOC_WATER)
// The steam glue's liquid_content.modify_content, set by the water glue: a liquid container's water is drawn by the
// litre when a recipe or a planter takes "water" from it (it was used up whole before).
using item_liquid_modify_t = void (*)(void* content, const int32_t* type, const double* amount);
item_liquid_modify_t g_item_liquid_modify = nullptr;
constexpr ptrdiff_t kItemLiquidContent = 296;   // server_scene.item_world.liquid_container.m_liquid_content (0.2.0 types.json)
double item_water_litres(const uint8_t* item) {
    const uint8_t* lc = item + kItemLiquidContent;
    if (!anymaker::readable(lc, 56)) return 0;
    const double* a = rd<const double*>(lc, 0);
    int32_t n = rd<int32_t>(lc, 8);
    if (!a || n < 1 || n > 8 || !anymaker::readable(a, sizeof(double))) return 0;
    return std::isfinite(a[0]) ? std::max(0.0, a[0]) : 0;
}
std::vector<Carried> carried(uint8_t* inventory) {
    std::vector<Carried> out;
    if (!inventory) return out;
    anymaker::gc_vector_raw v{};
    item_vector_ctor(&v);
    get_items(inventory, &v);
    if (v.element_size == 8 && v.count >= 0 && v.count <= 4096 && v.capacity >= v.count && (!v.count || anymaker::readable(v.buffer, size_t(v.capacity) * 8)))
        for (int32_t i = 0; i < v.count; ++i) {
            uint8_t** slot = v.at<uint8_t*>(i);
            uint8_t* item = slot ? *slot : nullptr;
            if (!item || !anymaker::readable(item, off::part_definition + 8)) continue;
            Carried c{item, rd<int32_t>(item, off::item_world_id), rd<const uint8_t*>(item, off::item_world_definition), {}, {}, 1, false};
            if (!c.def) continue;
            if (c.def == T.part_item_def) {
                const uint8_t* part = rd<const uint8_t*>(item, off::part_definition);
                auto it = part ? T.def_ids.find(part) : T.def_ids.end();
                if (it == T.def_ids.end()) continue;
                c.def_id = it->second; c.part = true; c.cls = "part";
                c.count = std::max(1, rd<int32_t>(item, off::part_stack_count + off::property_value));
            } else {
                auto it = T.def_ids.find(c.def);
                if (it == T.def_ids.end()) continue;
                c.def_id = it->second;
                c.cls = read_string(c.def + off::item_class);
                if (c.cls == "ammo_box") c.count = std::max(0, rd<int32_t>(item, off::ammo_count + off::property_value));
                if (anyapocalypse::water::is_liquid_container(c.cls) && g_item_liquid_modify) c.litres = item_water_litres(item);
            }
            out.push_back(std::move(c));
        }
    item_vector_dtor(&v);
    return out;
}
std::vector<L::Have> haves_of(const std::vector<Carried>& c) {
    std::vector<L::Have> h;
    for (const auto& x : c) h.push_back({x.def_id, x.cls, x.litres >= 0 ? int(std::floor(x.litres + 1e-6)) : x.count, x.id});   // a water container counts its litres
    return h;
}
// Takes the planned amounts out of the carried stacks. False if any step failed (logged).
constexpr int32_t kWaterType = 0;   // e_vehicle_liquid_type water
bool take_items(uint8_t* inventory, const std::vector<Carried>& have, const std::vector<L::Take>& take) {
    bool ok = true;
    for (const auto& t : take) {
        const Carried* c = nullptr;
        for (const auto& x : have) if (x.id == t.item_id) c = &x;
        if (!c) { ok = false; continue; }
        if (c->litres >= 0) {   // a liquid container: draw the litres, keep the container
            double l = -std::min(double(t.count), c->litres);
            APOC_TRY { if (l < 0) g_item_liquid_modify(c->item + kItemLiquidContent, &kWaterType, &l); } APOC_EXCEPT { ok = false; }
            continue;
        }
        if (t.count >= c->count) {
            Ref gone{};
            int32_t id = c->id;
            destroy_item(&gone, inventory, &id);
            if (gone.ptr) ref_dtor(&gone); else ok = false;
        } else {
            ok = set_count(c->item, c->part ? off::part_stack_count : off::ammo_count, c->count - t.count) && ok;
        }
    }
    if (!ok) log(1, "APOC_TAKE ok=0 (some stacks did not change)");
    return ok;
}

void drop_at(uint8_t* scene, const Vec3& at, const Ref& item) {
    Mat34 m{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {at.x, at.y, at.z}};
    Vec3 still{0, 0, 0};
    uint8_t* floor_item = nullptr;
    floor_create(&floor_item, scene + off::server_floor_items, scene + off::server_physics, &m, &still, &item);
}
// ------------------------------------------------------------------ APOC_CRAFT: straight into a player's inventory
// Stores a made item in this player's inventory the way a pickup does: server_scene.inventory.try_store_item (merges
// into stacks it carries, fills an empty wearable slot, then any pocket or pack with room) on an item_world_ref
// holding it, as the game's own try_give_item does (ctor, reset, try_store_item; the ref comes back empty when
// stored), then the pickup's follow-up handle_on_item_pickup, which unlocks a found part for building. A part only
// goes in when that follow-up can run (else it stays on the floor, where picking it up unlocks it). False: not
// stored (no room, or only part of a stack merged): the caller drops what is left of it. The peer is the one who
// asked (joiners' characters live on the host too). Proven static (0.2.0 prologues, 0.1.27 callers); unproven in game.
bool store_carried(uint8_t* scene, uint8_t* peer, const Ref& item, bool part) {
    if (!store_item || !item_ref_ctor || g_store_off || !peer || !item.ptr) return false;
    uint8_t* actor = rd<uint8_t*>(peer, off::peer_actor);
    if (!actor || !anymaker::readable(actor + off::actor_inventory, 248) || !anymaker::readable(actor + off::actor_hotbar, 104)) return false;
    uint8_t* inventory = actor + off::actor_inventory;
    uint8_t* hotbar = actor + off::actor_hotbar;
    // Called through the inventory's own method slot 28, which must be the function found by its code (or another
    // mod's hook sitting on that slot).
    void* slot = anymaker::typeinfo_of(inventory).method(28);
    if (slot != reinterpret_cast<void*>(store_item) && !route::in_other_module(slot)) {
        g_store_off = true;
        log(1, "APOC_CRAFT store=off reason=inventory_slot_28_is_not_try_store_item");
        return false;
    }
    auto store = reinterpret_cast<store_item_t>(slot);
    uint8_t* server = g_tick_server;
    uint8_t* data = anymaker::readable(peer + off::peer_data, 8) ? rd<uint8_t*>(peer, off::peer_data) : nullptr;
    bool follow = on_pickup && server && anymaker::readable(server + off::server_scene_ref, 16) && rd<uint8_t*>(server, off::server_scene_ref + 8) == scene &&
                  data && anymaker::readable(data, off::peer_data_scene_peer + 8) && rd<uint8_t*>(data, off::peer_data_scene_peer) == peer;
    if (part && !follow) return false;
    alignas(16) uint8_t ref[64]{};
    bool stored = false;
    APOC_TRY {
        item_ref_ctor(ref);
        auto reset = reinterpret_cast<item_ref_reset_t>(anymaker::typeinfo_of(ref).method(4));
        if (!route::executable(reinterpret_cast<void*>(reset))) { g_store_off = true; log(1, "APOC_CRAFT store=off reason=no_reset"); return false; }
        reset(ref, &item);
        if (rd<uint8_t*>(ref, off::item_ref_element + 8) != item.ptr) {   // layout check: leave it rather than guess
            g_store_off = true;
            log(1, "APOC_CRAFT store=off reason=item_ref_layout");
            return false;
        }
        Vec3 at = peer_pos(peer), still{0, 0, 0};
        Mat34 m{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {at.x, at.y + 0.5, at.z}};
        int32_t stored_id = -1;
        store(inventory, ref, &stored_id, scene + off::server_physics, scene + off::server_floor_items, hotbar, &m, &still);
        stored = rd<uint8_t*>(ref, off::item_ref_element + 8) == nullptr;
        if (!stored) ref_dtor(reinterpret_cast<Ref*>(ref + off::item_ref_element));   // the item_world_ref's dtor: its element ref
        if (stored && follow) { uint8_t* p = item.ptr; on_pickup(inventory, server, data, scene, &p); }
    } APOC_EXCEPT { g_store_off = true; log(2, "APOC_CRAFT store=off reason=native_exception"); return false; }
    static int logs = 12;
    if (logs-- > 0) log(0, "APOC_CRAFT stored=%d part=%d unlock=%d", stored ? 1 : 0, part ? 1 : 0, stored && follow ? 1 : 0);
    return stored;
}

// Makes `count` of an item or part (stackables in full stacks). With a peer each goes into that player's inventory
// when it has room (store_carried); the rest drops at `at`.
struct Given { int made = 0, carried = 0, dropped = 0; };
Given give_to(uint8_t* scene, const std::string& id, int count, Vec3 at, uint8_t* peer) {
    Given g;
    auto pi = T.part_defs.find(id);
    auto ii = T.item_defs.find(id);
    for (int guard = 0; g.made < count && guard < 64; ++guard) {
        Ref item{};
        int n = 1;
        bool part = false;
        if (pi != T.part_defs.end() && T.part_item_def) {
            create_item(&item, T.part_item_def, scene);
            if (!item.ptr) break;
            n = count - g.made;
            component_set(item.ptr, pi->second, &n);
            // Mark it as found loot (item_world.m_is_loot +128): the host only unlocks a part for building when a
            // loot item is picked up (server_peer.unlocked_item.container.process_item_unlock), so a crafted bench
            // stayed locked (Nate 2026-12-09, Forge). Likely; proven when a crafted bench places.
            if (anymaker::readable(item.ptr + off::item_is_loot, 1)) item.ptr[off::item_is_loot] = 1;
            part = true;
        } else if (ii != T.item_defs.end()) {
            create_item(&item, ii->second, scene);
            if (!item.ptr) break;
            if (read_string(ii->second + off::item_class) == "ammo_box") {
                const L::Material* m = L::material(id);
                n = std::min(count - g.made, m ? m->stack : 50);
                set_count(item.ptr, off::ammo_count, n);
            }
        } else { log(1, "APOC_GIVE ok=0 id=%s reason=unknown_definition", id.c_str()); break; }
        g.made += n;
        if (peer && store_carried(scene, peer, item, part)) { g.carried += n; ref_dtor(&item); continue; }   // the inventory holds it now
        drop_at(scene, at, item);
        g.dropped += n;
        at.y += 0.15;
    }
    return g;
}
// Makes `count` of an item or part and drops them at `at`. Returns how many were made.
int give(uint8_t* scene, const std::string& id, int count, Vec3 at) { return give_to(scene, id, count, at, nullptr).made; }
Vec3 in_front(uint8_t* peer, double yaw) {
    Vec3 p = peer_pos(peer);
    return {p.x + 0.7 * std::sin(yaw), p.y + 0.6, p.z + 0.7 * std::cos(yaw)};
}

// ------------------------------------------------------------------ zombies
const uint8_t* zombie_kind(uint8_t* scene, uint64_t r) {
    // Mostly stock walkers, now and then one of ours.
    if (L::unit(r) < 0.35) {
        const auto& z = L::kZombies[L::mix(r) % L::kZombieCount];
        if (const uint8_t* d = find_zombie_def(scene + off::server_zombie_defs, z.id)) return d;
    }
    return T.zombie_basic;
}
void noise_spawn(uint8_t* scene, const Vec3& at, int count, const char* why);   // anyapocalypse_threat.inc

// ------------------------------------------------------------------ the world scan (once a second)
std::string key_of(int32_t vehicle, int32_t component) { return "v" + std::to_string(vehicle) + "/c" + std::to_string(component); }
Vec3 world_of(const Mat34& v, const Mat34& c) {
    return {v.t[0] + v.v0[0] * c.t[0] + v.v1[0] * c.t[1] + v.v2[0] * c.t[2], v.t[1] + v.v0[1] * c.t[0] + v.v1[1] * c.t[1] + v.v2[1] * c.t[2],
            v.t[2] + v.v0[2] * c.t[0] + v.v1[2] * c.t[1] + v.v2[2] * c.t[2]};
}
template <class F> void for_each_component(uint8_t* vehicle, F&& f) {
    vehicle_reads::for_each_ref(vehicle + off::vehicle_grids, 4096, [&](uint8_t* grid) {
        vehicle_reads::for_each_ref(grid + off::grid_components, 65536, [&](uint8_t* c) {
            if (anymaker::readable(c, off::component_definition + 8)) f(c);
            return true;
        });
        return true;
    });
}

// ------------------------------------------------------------------ APOC_POWER: reading the game's electric islands
// server_scene.vehicle.m_nodes_electric (+1848) holds every electric node of a vehicle (a vector<ptr<node>> at +8);
// a stock electric port (class electric_port, 552 B) owns one at +480 and keeps the part its port face mates with at
// +544 (m_mated_component, set in electric_port.add_mating_component: 0.1.27 decompile, 0.2.0 reference layout).
// The node's m_island (+48) is the island the game flooded it into; the island's m_group (+8, a ref) joins islands.
// Read only, on the server thread inside the tick, like the rest of the scan. Proven statically; unproven in game.
namespace eoff {
constexpr ptrdiff_t vehicle_nodes = 1848 + 8;       // m_nodes_electric.m_nodes
constexpr ptrdiff_t node_component = 8, node_flood = 16, node_island = 48, node_size = 64;
constexpr ptrdiff_t island_group = 8;
constexpr ptrdiff_t port_mated = 544, port_size = 552;
constexpr ptrdiff_t battery_content = 480;          // battery.m_electric_content {m_energy, m_capacity} (AnyBattery's)
}
double fuel_left(const Placed& p);
constexpr double kNoFuelSeconds = 1e9;              // fuel_left of a generator that needs none (the Compact Reactor)
struct PortSeen { uint8_t* mated; uintptr_t net; Vec3 at; };
struct StoreSeen { uintptr_t net; double* content; };
// 1 electric port, 2 battery holder (stock or AnyBattery pack), 0 anything else; cached per definition.
int def_kind_of(const uint8_t* def) {
    auto it = T.def_kind.find(def);
    if (it != T.def_kind.end()) return it->second;
    std::string cls = anymaker::readable(def + off::part_class, 16) ? read_string(def + off::part_class) : std::string();
    int k = cls == "electric_port" ? 1 : cls == "battery" ? 2 : 0;
    T.def_kind[def] = k;
    return k;
}
// The electric ports of one vehicle: what each mates with and which island it is on. False when the node vector
// does not look like one (a layout change): the caller then falls back to the radius rule.
bool read_ports(uint8_t* vehicle, const Mat34& vt, std::vector<PortSeen>& ports, std::vector<StoreSeen>& stores) {
    const uint8_t* vec = vehicle + eoff::vehicle_nodes;
    if (!anymaker::readable(vec, sizeof(anymaker::gc_vector_raw))) return false;
    anymaker::gc_vector_raw v;
    std::memcpy(&v, vec, sizeof v);
    if (v.count == 0) return true;
    if (v.element_size != 8 || v.count < 0 || v.count > 65536 || v.capacity < v.count || v.offset < 0 || v.offset >= v.capacity || !v.buffer ||
        !anymaker::readable(v.buffer, size_t(v.capacity) * 8)) return false;
    for (int32_t i = 0; i < v.count; ++i) {
        uint8_t** slot = v.at<uint8_t*>(i);
        uint8_t* node = slot ? *slot : nullptr;
        if (!node || !anymaker::readable(node, eoff::node_size)) continue;
        uint8_t* comp = rd<uint8_t*>(node, eoff::node_component);
        if (!comp || !anymaker::readable(comp, eoff::port_size)) continue;
        const uint8_t* def = rd<const uint8_t*>(comp, off::component_definition);
        if (!def || def_kind_of(def) != 1) continue;
        uint8_t* mated = rd<uint8_t*>(comp, eoff::port_mated);
        if (!mated) mated = rd<uint8_t*>(node, eoff::node_flood);
        uint8_t* island = rd<uint8_t*>(node, eoff::node_island);
        uint8_t* group = island && anymaker::readable(island, 24) ? rd<uint8_t*>(island, eoff::island_group) : nullptr;
        uintptr_t net = reinterpret_cast<uintptr_t>(group ? group : island ? island : node);
        Mat34 ct{};
        if (component_transform) component_transform(&ct, comp);
        ports.push_back({mated, net, world_of(vt, ct)});
        if (mated && anymaker::readable(mated, eoff::battery_content + 16)) {
            const uint8_t* md = rd<const uint8_t*>(mated, off::component_definition);
            if (md && def_kind_of(md) == 2) stores.push_back({net, reinterpret_cast<double*>(mated + eoff::battery_content)});
        }
    }
    return true;
}

// Once a second after the scan: which network each powered part is on, the sums per network, the batteries
// charged or drained (the game's own battery content, so stock lights on the same cable see it), each part's state.
void power_tick(const std::vector<PortSeen>& ports, const std::vector<StoreSeen>& stores, bool read_ok, double dt) {
    static int logs = 24;
    static int last_ports = -1, last_cabled = -1;
    if (T.cable_mode != read_ok) {
        T.cable_mode = read_ok;
        log(read_ok ? 0 : 1, "APOC_POWER mode=%s%s", read_ok ? "cable" : "radius", read_ok ? "" : " reason=electric_nodes_unreadable (25 m rule until it reads)");
    }
    std::map<std::string, PowerInfo> out;
    if (!read_ok) { T.power.swap(out); return; }
    std::unordered_map<const uint8_t*, uintptr_t> net_of;    // mated part -> its network
    for (const auto& p : ports) if (p.mated) net_of.emplace(p.mated, p.net);
    std::map<uintptr_t, L::Network> nets;
    std::map<std::string, uintptr_t> on;                     // placed key -> network
    for (const auto& p : T.placed) {
        if (!p.comp) continue;
        auto it = net_of.find(p.comp);
        if (it != net_of.end()) on[p.key] = it->second;
    }
    // Generators feed their network.
    for (const auto& g : T.placed) {
        auto it = on.find(g.key);
        if (g.def->kind != L::PartKind::Generator || it == on.end()) continue;
        L::Network& n = nets[it->second];
        ++n.generators;
        if (fuel_left(g) > 0) { ++n.running; n.supply += L::generator_watts(g.def->fuel); }
    }
    std::set<double*> seen;
    for (const auto& st : stores) {
        if (!seen.insert(st.content).second) continue;
        double e = st.content[0], c = st.content[1];
        if (!(c > 0) || !(e >= 0) || c > 1e12) continue;
        L::Network& n = nets[st.net];
        n.stored += std::min(e, c); n.capacity += c;
    }
    // Town machines (APOC_PORTS): on their network through the port bolted on their own face, like our benches (the
    // mate above). Only when their stock definitions could not be given that face: an electric port within kPlugRange
    // is the plug (the best-fed network wins), the 0.1.5 rule.
    for (const auto& f : T.placed) {
        if (g_furn_ports || !f.furn || L::power_need(*f.def, f.furn) != L::Power::Electric) continue;
        uintptr_t best = 0; double best_supply = -1;
        for (const auto& p : ports) {
            if (dist2(p.at, f.at) > L::kPlugRange * L::kPlugRange) continue;
            auto n = nets.find(p.net);
            double sup = n == nets.end() ? 0 : n->second.supply + n->second.stored;
            if (sup > best_supply) { best_supply = sup; best = p.net; }
        }
        if (best) on[f.key] = best;
    }
    // Consumers: a bench draws while a job runs at it, a fridge always.
    for (const auto& p : T.placed) {
        if (L::power_need(*p.def, p.furn) != L::Power::Electric) continue;
        PowerInfo& pi = out[p.key];
        pi.watts = L::part_watts(*p.def);
        pi.plug = p.furn != nullptr && !g_furn_ports;
        pi.drawing = p.def->kind == L::PartKind::Fridge;
        for (const auto& j : T.jobs) if (j.bench_key == p.key) pi.drawing = true;
        auto it = on.find(p.key);
        pi.cabled = it != on.end();
        if (!pi.cabled) continue;
        L::Network& n = nets[it->second];
        ++n.consumers;
        if (pi.drawing) n.demand += pi.watts;
    }
    // A second of each network: batteries charge or drain, a dry network browns out.
    std::set<uintptr_t> brown;
    for (auto& [id, n] : nets) {
        L::NetTick t = L::tick_network(n, dt);
        if (t.brownout) brown.insert(id);
        if (t.battery_delta == 0 || n.capacity <= 0) continue;
        std::set<double*> done;
        for (const auto& st : stores) {
            if (st.net != id || !done.insert(st.content).second) continue;
            double& e = st.content[0];
            double c = st.content[1];
            if (!(c > 0) || !(e >= 0) || c > 1e12) continue;
            double share = t.battery_delta > 0 ? (n.capacity - n.stored > 0 ? (c - std::min(e, c)) / (n.capacity - n.stored) : 0)
                                               : (n.stored > 0 ? std::min(e, c) / n.stored : 0);
            e = std::max(0.0, std::min(c, e + t.battery_delta * share));
        }
        n.stored = std::max(0.0, std::min(n.capacity, n.stored + t.battery_delta));
    }
    int cabled = 0;
    for (auto& [key, pi] : out) {
        if (!pi.cabled) { pi.state = L::PowerState::NoCable; continue; }
        ++cabled;
        uintptr_t id = on[key];
        pi.net = nets[id]; pi.net_id = id;
        pi.state = brown.count(id) ? (pi.net.running ? L::PowerState::Short : L::PowerState::NoGenerator) : L::power_state(true, pi.net, pi.watts, pi.drawing);
    }
    // Generators get a row too (their network, for their own menu).
    for (const auto& g : T.placed) {
        if (g.def->kind != L::PartKind::Generator) continue;
        PowerInfo& pi = out[g.key];
        auto it = on.find(g.key);
        pi.cabled = it != on.end();
        if (pi.cabled) { pi.net = nets[it->second]; pi.net_id = it->second; pi.state = L::PowerState::Connected; }
    }
    if ((int(ports.size()) != last_ports || cabled != last_cabled) && logs > 0) {
        --logs;
        log(0, "APOC_POWER mode=cable ports=%d networks=%d batteries=%d cabled_consumers=%d", int(ports.size()), int(nets.size()), int(seen.size()), cabled);
        last_ports = int(ports.size()); last_cabled = cabled;
    }
    T.power.swap(out);
}

// ------------------------------------------------------------------ APOC_WEAR: wear on stock mechanical parts (host)
// The once-a-second scan (scan_world) wears each stock part that runs and writes this table: component -> what its
// wear does now (L::wear_fx). The stock ticks below read it and scale the game's own per-tick outputs, chained onto
// whatever already sits in their cells (AVO's Dyno, Turbo and AnyCVT hook the engine and gearbox ticks too):
//   engine.tick      the drive it hands its gearboxes and engine wheels (the pending rev/s apply_torque adds on their
//                    torque node 0, engine.gc lines 359-376), scaled by power; nothing during a misfire or a stall
//   gearbox.tick     its torque node's clutch factor (set_clutch_factor, gearbox.gc 191-210) times (1 - slip)
//   alternator.tick  the charge it made this tick (m_electric_content.m_energy) times power
// Batteries need no hook: the scan trims their charge to the worn capacity. Every hook is optional and logged.
namespace wearglue {
namespace wo {
constexpr ptrdiff_t engine_gearboxes = 1136, engine_gearboxes_b = 1176, engine_wheels = 1216;   // engine: vector<ptr<..>>
constexpr ptrdiff_t engine_throttle = 1472;          // m_display_throttle (0..1, as Dyno reads it)
constexpr ptrdiff_t driven_torque = 0x1e0;           // gearbox, gearbox_b, engine_wheel: m_torque_data.m_nodes (node 0)
constexpr ptrdiff_t node_component = 0, node_rps = 16, node_clutch = 56, node_delta = 80;   // vehicle_torque_node
constexpr int32_t node_size = 104;
constexpr ptrdiff_t alternator_content = 592, battery_content = 480;   // vehicle_electric_content: m_energy +0, m_capacity +8
}  // namespace wo
using tick3_t = void (*)(void* self, void* vehicle, void* scene);
struct Live { L::WearFx fx; double misfire_until = 0, seen = 0; std::string key; bool stalled = false; };
std::mutex mu;
std::unordered_map<const void*, Live> live;      // component -> its effects (scan writes, the server ticks read)
std::vector<std::string> stalls;                 // stall events for the scan to tell the driver about
anymaker::cell_hook h_engine, h_gearbox, h_alternator;
const double* delta_time = nullptr;
uint64_t rng = 0x9e3779b97f4a7c15ull;
int misfires = 0, slips = 0, trims = 0;
double tick_dt() { return delta_time && std::isfinite(*delta_time) && *delta_time > 0 && *delta_time < 0.5 ? *delta_time : 1.0 / 60; }
double next_unit() { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return L::unit(rng); }
double get(const uint8_t* p, ptrdiff_t o) { return *reinterpret_cast<const double*>(p + o); }
void put(uint8_t* p, ptrdiff_t o, double v) { *reinterpret_cast<double*>(p + o) = v; }
// Torque node 0 of a component's m_torque_data array at `at` (buffer, count, element size), checked to be its own.
uint8_t* node0(uint8_t* comp, ptrdiff_t at) {
    if (!comp || !anymaker::readable(comp + at, 16)) return nullptr;
    uint8_t* buf = rd<uint8_t*>(comp + at, 0);
    int32_t count = rd<int32_t>(comp + at, 8), size = rd<int32_t>(comp + at, 12);
    if (!buf || count < 1 || count > 16 || size != wo::node_size || !anymaker::readable(buf, size_t(wo::node_size))) return nullptr;
    return rd<uint8_t*>(buf, wo::node_component) == comp ? buf : nullptr;
}
// The effects for a component this tick, if it has a fresh entry (the scan runs every second; 3 s old = gone).
bool effects(const void* self, L::WearFx& fx, Live** out) {
    auto it = live.find(self);
    if (it == live.end() || seconds_now() - it->second.seen > 3) return false;
    fx = it->second.fx; *out = &it->second;
    return true;
}

void hk_engine_tick(void* self, void* vehicle, void* scene) {
    auto original = reinterpret_cast<tick3_t>(h_engine.original);
    L::WearFx fx; bool misfiring = false;
    {
        std::lock_guard lock(mu);
        Live* l = nullptr;
        if (self && effects(self, fx, &l)) {   // a misfire or stall starts at random, then lasts its time
            double now = seconds_now(), dt = tick_dt();
            if (now < l->misfire_until) misfiring = true;
            else if (fx.stall_rate > 0 && next_unit() < fx.stall_rate * dt) { l->misfire_until = now + L::kStallSeconds; misfiring = true; stalls.push_back(l->key); }
            else if (fx.misfire_rate > 0 && next_unit() < fx.misfire_rate * dt) { l->misfire_until = now + L::kMisfireSeconds; misfiring = true; ++misfires; }
        }
    }
    if (!misfiring && std::fabs(fx.power - 1.0) < 1e-3) return original(self, vehicle, scene);
    auto* e = static_cast<uint8_t*>(self);
    struct Snap { uint8_t* node; double delta, spin; };
    Snap snaps[24];
    int n = 0;
    bool ok = anymaker::readable(e + off::engine_rps, 8) && anymaker::readable(e + wo::engine_gearboxes, size_t(wo::engine_wheels + 40 - wo::engine_gearboxes));
    if (ok) {
        for (ptrdiff_t vo : {wo::engine_gearboxes, wo::engine_gearboxes_b, wo::engine_wheels}) {
            auto* v = reinterpret_cast<anymaker::gc_vector_raw*>(e + vo);
            if (v->count < 0 || v->count > 16 || !v->buffer || !anymaker::readable(v->buffer, size_t(std::max(1, v->capacity)) * 8)) continue;
            for (int32_t i = 0; i < v->count && n < 24; ++i) {
                uint8_t** pc = v->at<uint8_t*>(i);
                uint8_t* node = pc ? node0(*pc, wo::driven_torque) : nullptr;
                if (node && anymaker::readable(node, size_t(wo::node_size))) snaps[n++] = {node, get(node, wo::node_delta), get(node, wo::node_rps)};
            }
        }
    }
    double rps0 = ok ? get(e, off::engine_rps) : 0;
    original(self, vehicle, scene);
    if (!ok) return;
    for (int i = 0; i < n; ++i) put(snaps[i].node, wo::node_delta, L::scale_gain(snaps[i].delta, get(snaps[i].node, wo::node_delta), snaps[i].spin, fx.power, misfiring));
    // An engine driving nothing makes its own speed (no drivetrain to read it back from): scale that instead.
    if (n == 0) put(e, off::engine_rps, L::scale_gain(rps0, get(e, off::engine_rps), rps0, fx.power, misfiring));
}
void hk_gearbox_tick(void* self, void* vehicle, void* scene) {
    reinterpret_cast<tick3_t>(h_gearbox.original)(self, vehicle, scene);
    if (!self) return;
    L::WearFx fx;
    { std::lock_guard lock(mu); Live* l = nullptr; if (!effects(self, fx, &l)) return; }
    if (!(fx.slip > 0)) return;
    uint8_t* node = node0(static_cast<uint8_t*>(self), wo::driven_torque);
    if (!node) return;
    put(node, wo::node_clutch, L::slipped_clutch(get(node, wo::node_clutch), fx.slip));
    ++slips;
}
void hk_alternator_tick(void* self, void* vehicle, void* scene) {
    auto original = reinterpret_cast<tick3_t>(h_alternator.original);
    L::WearFx fx; bool have = false;
    { std::lock_guard lock(mu); Live* l = nullptr; have = self && effects(self, fx, &l); }
    auto* a = static_cast<uint8_t*>(self);
    if (!have || !(fx.power < 0.999) || !anymaker::readable(a + wo::alternator_content, 16)) return original(self, vehicle, scene);
    double before = get(a, wo::alternator_content);
    original(self, vehicle, scene);
    double after = get(a, wo::alternator_content);
    if (std::isfinite(before) && std::isfinite(after) && after > before) { put(a, wo::alternator_content, before + (after - before) * std::max(0.0, fx.power)); ++trims; }
}

// A stock tick's cell: hooked if it holds the stock code or another mod's hook on it. 1 hooked, 0 no route,
// 2 not writable, 3 something else there.
int hook(const anymaker::func_desc& d, anymaker::cell_hook& h, void* fn) {
    void** c = route::cell(d);
    void* now = c && anymaker::readable(c, 8) ? *c : nullptr;
    void* entry = route::function(d);
    bool right = now && ((entry && now == entry) || route::code_is(now, d.code_sig) || route::in_other_module(now));
    return right && h.install(c, fn) ? 1 : c ? (right ? 2 : 3) : 0;
}
void install() {
    delta_time = static_cast<const double*>(anymaker::experimental::global(bind::server_delta_time));
    int e = hook(bind::engine_tick, h_engine, (void*)&hk_engine_tick);
    int g = hook(bind::gearbox_tick, h_gearbox, (void*)&hk_gearbox_tick);
    int a = hook(bind::alternator_tick, h_alternator, (void*)&hk_alternator_tick);
    log(e == 1 && g == 1 && a == 1 ? 0 : 1, "APOC_HOOK wear=%d (engine=%d gearbox=%d alternator=%d dt=%d; 0 no route, 2 not writable, 3 wrong function): %s",
        e == 1 ? 1 : 0, e, g, a, !!delta_time, e == 1 ? "worn engines lose power and misfire" : "wear is tracked and shown, engines keep full power");
}
void remove() {
    h_alternator.remove((void*)&hk_alternator_tick);
    h_gearbox.remove((void*)&hk_gearbox_tick);
    h_engine.remove((void*)&hk_engine_tick);
}
}  // namespace wearglue

// How a stock definition wears (0.2.0 types.json offsets: the class's m_rps or m_torque_data, its temperature).
WearDef wear_def(const uint8_t* def) {
    WearDef w;
    if (!def || !anymaker::readable(def, size_t(off::part_tech_tier + 4))) return w;
    std::string cls = read_string(def + off::part_class);
    w.kind = L::wear_kind(cls);
    w.tier = rd<int32_t>(def, off::part_tech_tier);
    struct Row { const char* cls; ptrdiff_t rps, torque, temperature; double full; };
    static const Row rows[] = {
        {"engine", off::engine_rps, 0, off::engine_temperature, 8000.0 / 60}, {"jet_engine_combustion", 1112, 0, 0, 20000.0 / 60},
        {"gearbox", 0, 480, 0, 120}, {"gearbox_b", 0, 480, 0, 120}, {"gearbox_c", 0, 480, 0, 120}, {"gearbox_fixed_ratio", 0, 480, 0, 120},
        {"pivot_gearbox", 0, 568, 0, 120}, {"jet_engine_gearbox", 0, 496, 0, 330}, {"jet_engine_gearbox_nose", 0, 488, 0, 330}, {"clutch", 0, 512, 0, 120},
        {"differential_gearbox", 0, 512, 0, 60}, {"wheel", 0, 1368, 0, 15}, {"wheel_hydraulic", 0, 2040, 0, 15},
        {"alternator", 0, 528, 0, 120}, {"motor", 0, 528, 0, 100}, {"gas_pump_centrifugal", 0, 808, 0, 300}, {"gas_pump", 0, 672, 0, 100},
        {"liquid_pump", 0, 1024, 0, 100},
    };
    for (const auto& r : rows) if (cls == r.cls) { w.rps = r.rps; w.torque = r.torque; w.temperature = r.temperature; w.full_rps = r.full; return w; }
    if (cls.rfind("roller_wheel_", 0) == 0) { w.torque = 528; w.full_rps = 15; return w; }
    if (w.kind != L::WearKind::Battery) w.kind = L::WearKind::None;   // a class we can't read the speed of: no wear
    return w;
}
// A part's first record: a crafted grade waiting for its part id, else a found roll, pre-worn by its tier.
L::Wear fresh_wear(const std::string& key, const std::string& id, int tier) {
    L::Wear fresh;
    auto& pend = T.pending_quality[id];
    bool found = pend.empty();
    fresh.quality = found ? L::roll_found(L::hash_str(key, uint64_t(T.seed)), tier >= 4) : pend.back();
    if (!found) pend.pop_back();
    fresh.top = L::quality_stats(fresh.quality).top_condition;
    fresh.condition = found ? L::found_condition(fresh.quality, L::hash_str(key, 7), tier) : fresh.top;
    log(0, "APOC_WEAR new=%s part=%s quality=%s condition=%.0f found=%d tier=%d", key.c_str(), id.c_str(), L::quality_name(fresh.quality), fresh.condition, found ? 1 : 0, tier);
    return fresh;
}
// The player closest to a spot (-1 for the host's own player), for a part's toast.
int32_t nearest_player(uint8_t* scene, const Vec3& at) {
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

void scan_world(uint8_t* scene, double dt) {
    std::vector<Vec3> players;
    for (int32_t id = 0; id < 64; ++id) {
        uint8_t* peer = nullptr; int32_t i = id;
        peer_by_id(&peer, scene + off::server_peers, &i);
        if (peer && anymaker::readable(peer + off::peer_position, 24)) players.push_back(peer_pos(peer));
    }
    if (players.empty()) return;
    std::vector<Placed> placed;
    std::vector<EngineSeen> engines;
    std::vector<PortSeen> ports;
    std::vector<StoreSeen> stores;
    std::vector<WornSeen> worn;
    std::unordered_map<const void*, wearglue::Live> fxs;
    bool electric_ok = true;
    double now = seconds_now();
    vehicle_reads::for_each_ref(scene + off::server_vehicles, 65536, [&](uint8_t* vehicle) {
        if (!anymaker::readable(vehicle, off::vehicle_transform + 96)) return true;
        Mat34 vt = rd<Mat34>(vehicle, off::vehicle_transform);
        Vec3 vp{vt.t[0], vt.t[1], vt.t[2]};
        bool close = false;
        for (const auto& p : players) if (dist2(p, vp) < kScanRange * kScanRange) close = true;
        if (!close) return true;
        int32_t vid = rd<int32_t>(vehicle, off::vehicle_id);
        APOC_TRY { if (!read_ports(vehicle, vt, ports, stores)) electric_ok = false; } APOC_EXCEPT { electric_ok = false; }
        for_each_component(vehicle, [&](uint8_t* c) {
            const uint8_t* def = rd<const uint8_t*>(c, off::component_definition);
            auto it = def ? T.def_ids.find(def) : T.def_ids.end();
            if (it == T.def_ids.end()) return;
            const std::string& id = it->second;
            int32_t cid = rd<int32_t>(c, off::component_id);
            if (id.rfind("apoc_", 0) == 0) {
                const L::PartDef* pd = L::part_def(id);
                if (!pd) return;
                Mat34 ct{};
                component_transform(&ct, c);
                placed.push_back({pd, key_of(vid, cid), vid, cid, world_of(vt, ct), now, nullptr, c});
                return;
            }
            auto fi = T.furn_of.find(def);
            if (fi == T.furn_of.end()) fi = T.furn_of.emplace(def, L::furniture(id)).first;
            if (const L::FurnitureDef* f = fi->second) {   // APOC_FURN: a town machine working as one of our parts
                const L::PartDef* pd = L::part_def(f->as_part);
                if (!pd) return;
                Mat34 ct{};
                component_transform(&ct, c);
                placed.push_back({pd, key_of(vid, cid), vid, cid, world_of(vt, ct), now, f, c});
                return;
            }
            // APOC_WEAR: a stock part that wears (engines, gearboxes, wheels, alternators, pumps, turbos, batteries).
            auto wi = T.def_wear.find(def);
            if (wi == T.def_wear.end()) wi = T.def_wear.emplace(def, wear_def(def)).first;
            const WearDef& wd = wi->second;
            if (wd.kind == L::WearKind::None) return;
            std::string key = key_of(vid, cid);
            bool close_by = false;
            for (const auto& p : players) if (dist2(p, vp) < 60.0 * 60.0) close_by = true;
            Vec3 at = vp;
            if (close_by) { Mat34 ct{}; component_transform(&ct, c); at = world_of(vt, ct); }
            if (wd.kind == L::WearKind::Engine) engines.push_back({key, T.names[id], at, now});
            if (close_by) worn.push_back({key, id, T.names[id], wd.kind, at, vid, cid, wd.tier});
            // How hard it works: its speed over full load, an engine's throttle and heat on top.
            double rps = 0, heat = 0, load = 0, energy = NAN, capacity = NAN;
            if (wd.rps && anymaker::readable(c + wd.rps, 8)) rps = rd<double>(c, wd.rps);
            else if (wd.torque) { if (uint8_t* node = wearglue::node0(c, wd.torque)) rps = rd<double>(node, wearglue::wo::node_rps); }
            if (!std::isfinite(rps)) rps = 0;
            bool running = std::fabs(rps) >= 1;
            if (wd.kind == L::WearKind::Battery && anymaker::readable(c + wearglue::wo::battery_content, 16)) {
                energy = rd<double>(c, wearglue::wo::battery_content); capacity = rd<double>(c, wearglue::wo::battery_content + 8);
                running = std::isfinite(energy) && std::isfinite(capacity) && capacity > 0;
            }
            auto w = T.world.wear.find(key);
            if (w == T.world.wear.end()) {
                if (!running) return;   // only parts that get used get a record (look + E makes one too)
                w = T.world.wear.emplace(key, fresh_wear(key, id, wd.tier)).first;
            }
            L::Wear& rec = w->second;
            L::WearFx fx = L::wear_fx(rec, wd.kind);
            if (wd.kind == L::WearKind::Battery) {
                if (!running) return;
                auto prev = T.battery_prev.find(key);
                if (prev != T.battery_prev.end()) L::battery_wear(rec, std::fabs(energy - prev->second) / capacity, dt);
                double trimmed = L::battery_cap(energy, capacity, fx.capacity);
                if (trimmed < energy) { *reinterpret_cast<double*>(c + wearglue::wo::battery_content) = trimmed; energy = trimmed; }
                T.battery_prev[key] = energy;
                T.dirty = true;
                return;
            }
            fxs[c] = {fx, 0, now, key, false};
            if (!running) return;
            double frac = std::fabs(rps) / wd.full_rps;
            load = std::min(1.0, frac);
            if (wd.kind == L::WearKind::Engine) {
                double throttle = anymaker::readable(c + wearglue::wo::engine_throttle, 8) ? rd<double>(c, wearglue::wo::engine_throttle) : load;
                if (std::isfinite(throttle)) load = std::min(1.0, 0.6 * load + 0.4 * std::max(0.0, std::min(1.0, throttle)));
                double temp = wd.temperature && anymaker::readable(c + wd.temperature, 8) ? rd<double>(c, wd.temperature) : 20;
                if (std::isfinite(temp)) heat = std::max(0.0, std::min(1.0, (temp - 100.0) / 30.0));
                if (frac > 0.95) heat = std::min(1.0, heat + 0.5);   // on the limiter
                engines.back().running = true; engines.back().load = load;   // APOC_NOISE: this engine (pushed above)
            }
            L::wear_tick(rec, dt * L::wear_rate(wd.kind), load, heat);
            T.dirty = true;
        });
        return true;
    });
    {   // the new effects table for the ticks (misfires in progress carry over), and the stalls since last time
        std::vector<std::string> stalled;
        {
            std::lock_guard lock(wearglue::mu);
            for (auto& [c, l] : fxs) { auto old = wearglue::live.find(c); if (old != wearglue::live.end() && old->second.key == l.key) l.misfire_until = old->second.misfire_until; }
            wearglue::live.swap(fxs);
            stalled.swap(wearglue::stalls);
        }
        for (const auto& key : stalled) {
            for (const auto& x : worn) {
                if (x.key != key) continue;
                auto w = T.world.wear.find(key);
                char b[200];
                std::snprintf(b, sizeof b, "Your %s coughs and stalls (%.0f%% worn). Restart it, and get it to a bench.", x.name.c_str(), w == T.world.wear.end() ? 0.0 : 100 * L::wear_fraction(w->second));
                toast(nearest_player(scene, x.at), b);
                log(0, "APOC_WEAR stall=%s part=%s", key.c_str(), x.id.c_str());
                break;
            }
        }
        static double logged = 0;
        if (now - logged > 120 && !worn.empty()) {
            logged = now;
            log(0, "APOC_WEAR parts=%d records=%d effects=%d misfires=%d slips=%d trims=%d", int(worn.size()), int(T.world.wear.size()), int(wearglue::live.size()),
                wearglue::misfires, wearglue::slips, wearglue::trims);
        }
    }
    T.placed.swap(placed);
    T.engines.swap(engines);
    T.worn.swap(worn);
    power_tick(ports, stores, electric_ok, dt);
    for (auto& p : T.placed) p.comp = nullptr;   // component pointers are only good for this scan
}

// ------------------------------------------------------------------ benches, power, fuel
const Placed* placed_by(int32_t vehicle, int32_t component) {
    for (const auto& p : T.placed) if (p.vehicle == vehicle && p.component == component) return &p;
    return nullptr;
}
double fuel_left(const Placed& p) {
    if (p.def && p.def->kind == L::PartKind::Generator && L::needs_no_fuel(p.def->fuel)) return kNoFuelSeconds;   // APOC_VAULT: the Compact Reactor
    auto it = T.world.fuel.find(p.key);
    return it == T.world.fuel.end() ? 0 : it->second;
}
L::Power need_of(const Placed& p) { return L::power_need(*p.def, p.furn); }
// A generator with fuel within 25 m: the 0.1.4 rule, kept for when the electric read fails (mode=radius).
bool radius_powered(const Placed& p) {
    for (const auto& g : T.placed)
        if (g.def->kind == L::PartKind::Generator && fuel_left(g) > 0 && dist2(g.at, p.at) < L::kPowerRange * L::kPowerRange) return true;
    return false;
}
const PowerInfo* power_of(const Placed& p) { auto it = T.power.find(p.key); return it == T.power.end() ? nullptr : &it->second; }
bool powered(const Placed& bench) {
    L::Power need = need_of(bench);
    if (need == L::Power::None) return true;
    if (need == L::Power::Fuel) return fuel_left(bench) > 0;
    if (!T.cable_mode) return radius_powered(bench);
    const PowerInfo* pi = power_of(bench);
    return pi && pi->state == L::PowerState::Connected;
}
// The power row of a part's menu (APOC_POWER): connected / no cable / no generator running, and the watts.
std::pair<std::string, std::string> power_row(const Placed& p) {
    if (!T.cable_mode) {
        bool on = radius_powered(p);
        return {on ? "Power: connected" : "Power: no generator running", on ? "A running generator is within 25 m (cable read off: see the log)." : "Needs a running generator within 25 m (cable read off: see the log)."};
    }
    const PowerInfo* pi = power_of(p);
    std::string where = L::electric_face_where(p.furn ? p.furn->id : p.def->id);
    if (!pi) return L::power_text(L::PowerState::NoCable, L::Network{}, L::part_watts(*p.def), p.furn != nullptr && !g_furn_ports, where);
    return L::power_text(pi->state, pi->net, pi->watts, pi->plug, where);
}
// What a player sees a thing called: a town piece by its own name, with the part it works as.
std::string shown(const Placed& p) {
    if (!p.furn) return p.def->name;
    auto it = T.names.find(p.furn->id);
    std::string own = it == T.names.end() || it->second.empty() ? std::string(p.furn->id) : it->second;
    if (p.def->kind == L::PartKind::RainCatcher) return own + " (water)";
    return own + " (" + (p.def->kind == L::PartKind::Bench ? L::kBenchNames[int(p.def->bench)] : p.def->name) + ")";
}
// The benches this player stands at (the Hand is always there). Powered ones only, unless `any`.
std::vector<const Placed*> benches_near(const Vec3& at, bool any) {
    std::vector<const Placed*> out;
    for (const auto& p : T.placed)
        if (L::is_bench(p.def) && dist2(p.at, at) < L::kBenchRange * L::kBenchRange && (any || powered(p))) out.push_back(&p);
    return out;
}
const Placed* bench_for(const Vec3& at, L::Bench b, bool need_power) {
    for (const Placed* p : benches_near(at, true)) if (p->def->bench == b && (!need_power || powered(*p))) return p;
    return nullptr;
}
std::string minutes(double s) {
    char b[32];
    if (s >= 60) std::snprintf(b, sizeof b, "%.0f min", s / 60); else std::snprintf(b, sizeof b, "%.0f s", s);
    return b;
}


// ------------------------------------------------------------------ bench menus: what a player looks at, a part's own menu
// The placed part (bench, generator, planter, fridge, rack, beacon: not walls) this player looks at: the view ray
// from the character's eyes (get_view_transform, as gathering uses) or, without it, the facing `yaw` on the ground plane.
// `worn`: also pick among worn stock parts (APOC_WEAR); set when the pick is one of those (and nullptr returned).
const Placed* target_of(uint8_t* peer, double yaw, const WornSeen** worn = nullptr) {
    if (worn) *worn = nullptr;
    if (!peer || (T.placed.empty() && (!worn || T.worn.empty()))) return nullptr;
    Vec3 p = peer_pos(peer);
    double eye[3] = {p.x, p.y + 1.5, p.z}, dir[3] = {std::sin(yaw), 0, std::cos(yaw)};
    bool flat = true;
    uint8_t* actor = rd<uint8_t*>(peer, off::peer_actor);
    if (view_transform && actor && anymaker::readable(actor, 400)) {
        Mat34 v{};
        view_transform(&v, actor);
        double len = std::sqrt(v.v2[0] * v.v2[0] + v.v2[1] * v.v2[1] + v.v2[2] * v.v2[2]);
        double dx = v.t[0] - p.x, dz = v.t[2] - p.z;
        if (len > 0.5 && len < 2 && dx * dx + dz * dz < 4) {
            for (int i = 0; i < 3; ++i) { eye[i] = v.t[i]; dir[i] = v.v2[i] / len; }
            flat = false;
        }
    }
    std::vector<L::Target> t;
    std::vector<const Placed*> who;
    for (const auto& x : T.placed) {
        // Base pieces have no menu; an Ore Bin is the game's own storage (its use key opens the grid).
        if (x.def->kind == L::PartKind::Base || x.def->kind == L::PartKind::Bin || dist2(x.at, p) > 6 * 6 || (x.furn && !x.furn->use_key)) continue;
        t.push_back({x.at.x, flat ? eye[1] : x.at.y, x.at.z, x.furn ? x.furn->radius : L::part_radius(*x.def)});
        who.push_back(&x);
    }
    int i = L::pick_target(t, eye, dir);
    if (i >= 0) return who[size_t(i)];
    if (!worn) return nullptr;
    // Nothing of ours: a worn stock part you look at closely (2.5 m, a tight aim, so the use key mostly stays the
    // game's own near seats and doors).
    std::vector<L::Target> wt;
    std::vector<const WornSeen*> wwho;
    for (const auto& x : T.worn) {
        if (dist2(x.at, p) > 4 * 4) continue;
        wt.push_back({x.at.x, flat ? eye[1] : x.at.y, x.at.z, 0.45});
        wwho.push_back(&x);
    }
    int k = L::pick_target(wt, eye, dir, 2.5);
    if (k >= 0) *worn = wwho[size_t(k)];
    return nullptr;
}
L::BenchStore& store_of(const Placed& p) { return T.world.stores[p.key]; }
// The open part menu a request names, if that part still stands and the player is close enough.
const Placed* panel_part(uint8_t* peer, const L::Request& q) {
    if (!q.panel) return nullptr;
    const Placed* p = placed_by(q.pa, q.pb);
    return p && dist2(p->at, peer_pos(peer)) < 6.5 * 6.5 ? p : nullptr;
}
std::string slot_text(const L::Stack& st) { return std::to_string(st.count) + " " + name_of(st.id); }

void burn_fuel(uint8_t* scene, double dt) {
    double now = seconds_now();
    for (const auto& p : T.placed) {
        auto it = T.world.fuel.find(p.key);
        if (it == T.world.fuel.end() || it->second <= 0) continue;
        bool burns = p.def->kind == L::PartKind::Generator;
        if (!burns && L::is_bench(p.def))   // forges and stoves burn while a job runs at them
            for (const auto& j : T.jobs) if (dist2(j.at, p.at) < 4 && need_of(p) == L::Power::Fuel) burns = true;
        if (!burns) continue;
        it->second = std::max(0.0, it->second - dt);
        T.dirty = true;   // a running generator's noise: threatglue::steady_noise (APOC_NOISE)
    }
}

// ------------------------------------------------------------------ modular steam (firebox, boiler, engine)
#include "anyapocalypse_steam.inc"
// ------------------------------------------------------------------ water (rain catcher, well, town water points)
#include "anyapocalypse_water.inc"
// ------------------------------------------------------------------ threats: noise, hordes, raiders (APOC_NOISE, APOC_HORDE, APOC_RAID)
#include "anyapocalypse_threat.inc"
// ------------------------------------------------------------------ vehicle drills, ore bins, the carried load
#include "anyapocalypse_drill.inc"

// ------------------------------------------------------------------ the Workshop screen (built for one player)
std::string inputs_text(const L::Recipe& r, const std::vector<L::Have>& have) {
    std::string s;
    for (const auto& in : r.inputs) {
        if (!s.empty()) s += ", ";
        s += std::to_string(std::min(in.count, L::count_of(have, in.id))) + "/" + std::to_string(in.count) + " " + name_of(in.id);
    }
    return s;
}

L::Screen build_panel(uint8_t* scene, uint8_t* peer, int32_t peer_id, const Placed& p);
// ------------------------------------------------------------------ APOC_WEAR: a worn stock part's menu and repair
std::string pct_worn(const L::Wear& w) { char b[16]; std::snprintf(b, sizeof b, "%.0f%%", 100 * L::wear_fraction(w)); return b; }
const WornSeen* worn_by(int32_t vehicle, int32_t component) {
    for (const auto& w : T.worn) if (w.vehicle == vehicle && w.component == component) return &w;
    return nullptr;
}
const WornSeen* worn_panel_part(uint8_t* peer, const L::Request& q) {
    if (!q.panel) return nullptr;
    const WornSeen* w = worn_by(q.pa, q.pb);
    return w && dist2(w->at, peer_pos(peer)) < 6.5 * 6.5 ? w : nullptr;
}
// What its wear does now, in words.
std::string effect_text(const L::Wear& w, L::WearKind k) {
    L::WearFx fx = L::wear_fx(w, k);
    char b[200];
    switch (k) {
        case L::WearKind::Engine:
            std::snprintf(b, sizeof b, "Power %.0f%%%s%s", fx.power * 100, fx.misfire_rate > 0 ? (", misfires " + std::to_string(int(std::lround(fx.misfire_rate * L::kMisfireSeconds * 100))) + "% of the time").c_str() : "",
                          fx.stall_rate > 0 ? ", can stall" : "");
            return b;
        case L::WearKind::Gearbox: std::snprintf(b, sizeof b, fx.slip > 0 ? "Slips %.0f%%" : "Holds its drive", fx.slip * 100); return b;
        case L::WearKind::Battery: std::snprintf(b, sizeof b, "Holds %.0f%% of its charge", fx.capacity * 100); return b;
        case L::WearKind::Alternator: std::snprintf(b, sizeof b, "Charges at %.0f%%", std::min(1.0, fx.power) * 100); return b;
        default: return "Wears with use; no effect on how it runs yet";
    }
}
// One repair row: grade, condition, what it does now, the cost (scaled to the wear) and whether a bench is close.
L::Row repair_row(const WornSeen& e, const L::Wear& w, Vec3 at, const std::vector<L::Have>& have) {
    bool bench = bench_for(at, L::Bench::MachineShop, true) || bench_for(at, L::Bench::Workbench, true);
    std::vector<L::Stack> cost = L::repair_cost_for(w, e.kind);
    std::string c;
    bool ok = !cost.empty() && bench;
    for (const auto& st : cost) { c += (c.empty() ? "" : ", ") + std::to_string(st.count) + " " + name_of(st.id); if (L::count_of(have, st.id) < st.count) ok = false; }
    char b[320];
    std::snprintf(b, sizeof b, "%s, %.0f%% condition (repairs to %.0f%%). %s. %s%s", L::quality_name(w.quality), w.condition, w.top, effect_text(w, e.kind).c_str(),
                  cost.empty() ? "Good as it gets." : ("Costs " + c + ".").c_str(), bench || cost.empty() ? "" : " Needs a Workbench or Machine Shop here.");
    return {e.name, b, "Repair", L::Act::Repair, e.vehicle, e.component, ok, ""};
}
// Look + E at a worn stock part: its condition, grade and the repair.
L::Screen worn_panel(uint8_t* peer, const WornSeen& e) {
    L::Screen s;
    s.panel = true; s.any = true; s.title = e.name;
    auto w = T.world.wear.find(e.key);
    if (w == T.world.wear.end()) { w = T.world.wear.emplace(e.key, fresh_wear(e.key, e.id, e.tier)).first; T.dirty = true; }   // looked at before it ever ran
    const L::Wear& x = w->second;
    L::QualityStats q = L::quality_stats(x.quality);
    L::Tab main{L::wear_kind_name(e.kind), {}};
    auto info = [&](const std::string& label, const std::string& detail) { main.rows.push_back({label, detail, "", L::Act::None, 0, 0, false, ""}); };
    char b[200];
    std::snprintf(b, sizeof b, "%.0f%% condition, %s worn", x.condition, pct_worn(x).c_str());
    info(std::string(L::quality_name(x.quality)) + " " + L::wear_kind_name(e.kind), b);
    std::snprintf(b, sizeof b, "Grade: power x%.2f, wears %s, repairs back to %.0f%% (%d repair%s so far)", q.power,
                  L::reliability(x.quality) < 1 ? "slower" : L::reliability(x.quality) > 1 ? "faster" : "normally", x.top, x.repairs, x.repairs == 1 ? "" : "s");
    info("Now: " + effect_text(x, e.kind), b);
    std::snprintf(b, sizeof b, "%.1f hours of use", x.hours);
    info("Used", b);
    std::vector<L::Have> have = haves_of(carried(peer_inventory(peer)));
    main.rows.push_back(repair_row(e, x, peer_pos(peer), have));
    s.tabs.push_back(std::move(main));
    s.footer = "Wear: engines lose power and misfire, gearboxes slip, batteries hold less. Repair at a Workbench or Machine Shop.";
    return s;
}

// `look`: the player's facing (for the look target without the view binding); `menu`: the part menu he has open.
L::Screen build_screen_rows(uint8_t* scene, uint8_t* peer, int32_t peer_id, bool open, double look, const L::Request* menu) {
    L::Screen s;
    const WornSeen* worn_target = nullptr;
    const Placed* target = target_of(peer, look, &worn_target);
    if (open && menu && menu->panel) {
        if (const Placed* p = panel_part(peer, *menu)) s = build_panel(scene, peer, peer_id, *p);
        else if (const WornSeen* w = worn_panel_part(peer, *menu)) s = worn_panel(peer, *w);
        else { s.panel = true; s.title = "Too far away"; s.tabs.push_back({"Menu", {{"You moved away from it", "Walk back, look at it and press the use key again.", "", L::Act::None, 0, 0, false, ""}}}); }
    }
    if (target) { s.target = shown(*target); s.ta = target->vehicle; s.tb = target->component; }
    else if (worn_target) {
        auto w = T.world.wear.find(worn_target->key);
        s.target = worn_target->name + (w == T.world.wear.end() ? std::string(" (condition)") : " (" + std::string(L::quality_name(w->second.quality)) + ", " + pct_worn(w->second) + " worn)");
        s.ta = worn_target->vehicle; s.tb = worn_target->component;
    }
    auto t = T.toasts.find(peer_id);
    if (t != T.toasts.end() && t->second.until > seconds_now()) s.status = t->second.text;
    if (s.panel) return s;
    Vec3 at = peer_pos(peer);
    std::vector<const Placed*> near_all = benches_near(at, true);
    std::string here;
    for (const Placed* p : near_all) here += (here.empty() ? "" : ", ") + shown(*p) + (powered(*p) ? "" : " (no power)");
    for (const auto& p : T.placed)
        if (!L::is_bench(p.def) && !p.furn && dist2(p.at, at) < 5 * 5) here += (here.empty() ? "" : ", ") + std::string(p.def->name);
    s.title = here.empty() ? "Workshop (by hand)" : "Workshop: " + here;
    s.any = !here.empty();
    if (!open) return s;
    std::vector<Carried> carry = carried(peer_inventory(peer));
    std::vector<L::Have> have = haves_of(carry);
    bool benches[L::kBenchCount]{};
    benches[int(L::Bench::Hand)] = true;
    for (const Placed* p : near_all) if (powered(*p)) benches[int(p->def->bench)] = true;

    // Craft: what can be made here, makeable first.
    L::Tab craft{"Craft", {}};
    int locked = 0, elsewhere = 0;
    std::vector<L::Row> can, cant;
    for (int i = 0; i < int(T.recipes.size()); ++i) {
        const L::Recipe& r = T.recipes[size_t(i)];
        if (!T.world.knowledge.knows(r)) { ++locked; continue; }
        if (!benches[int(r.bench)]) { ++elsewhere; continue; }
        if (!T.part_defs.count(r.output) && !T.item_defs.count(r.output)) continue;   // its item didn't load
        std::vector<L::Take> take; std::vector<L::Stack> missing;
        bool ok = L::plan_craft(r, have, take, missing);
        L::Row row;
        row.label = r.name + (r.count > 1 ? " x" + std::to_string(r.count) : "");
        row.detail = inputs_text(r, have) + (r.seconds > 0 ? "  (" + minutes(r.seconds) + ")" : "") + (r.bench != L::Bench::Hand ? "  [" + std::string(L::kBenchNames[int(r.bench)]) + "]" : "");
        row.button = "Craft"; row.act = L::Act::Craft; row.a = i; row.enabled = ok; row.id = r.output;
        (ok ? can : cant).push_back(std::move(row));
    }
    for (auto& r : can) craft.rows.push_back(std::move(r));
    for (auto& r : cant) { if (craft.rows.size() >= 240) break; craft.rows.push_back(std::move(r)); }
    s.tabs.push_back(std::move(craft));

    // Learn: study blueprints, scrap carried things.
    L::Tab learn{"Learn", {}};
    int blueprints = L::count_of(have, "apoc_blueprint"), total_bp = 0;
    for (const auto& r : T.recipes) if (r.blueprint) ++total_bp;
    learn.rows.push_back({"Study a Blueprint", "The crew knows " + std::to_string(T.world.knowledge.known.size()) + " of " + std::to_string(total_bp) +
                          " blueprints. You carry " + std::to_string(blueprints) + ".", "Study", L::Act::Study, 0, 0, blueprints > 0, "apoc_blueprint"});
    bool scrap_bench = !near_all.empty();
    for (const auto& c : carry) {
        auto it = T.recipe_of.find(c.def_id);
        if (it == T.recipe_of.end() || c.def_id == "apoc_blueprint") continue;
        const L::Recipe& r = T.recipes[size_t(it->second)];
        if (L::material(c.def_id) || c.cls == "ammo_box") continue;   // materials and stacks (ammo) aren't scrapped
        learn.rows.push_back({"Scrap " + name_of(c.def_id), scrap_bench ? "About half its materials back" + std::string(r.blueprint && !T.world.knowledge.knows(r) ? ", and a chance to learn it" : "")
                                                                          : "Needs any bench nearby", "Scrap", L::Act::Scrap, c.id, 0, scrap_bench, c.def_id});
        if (learn.rows.size() > 80) break;
    }
    s.tabs.push_back(std::move(learn));

    // APOC_VAULT: a carried strongbox opens here with its key.
    L::Tab vault{"Vault", {}};
    for (const auto& c : carry) {
        int b = L::vault_of_case(c.def_id);
        if (b < 0) continue;
        bool key = L::count_of(have, L::kVaultKeys[b]) > 0;
        auto it = T.world.vaults.find(b);
        bool opened = it != T.world.vaults.end() && it->second.state == L::kVaultOpened;
        vault.rows.push_back({"Open " + name_of(c.def_id), opened ? std::string("This bunker's vault was opened already: the box is empty.")
                                                                  : key ? "Uses the strongbox and its key: the vault loot goes into your inventory."
                                                                        : "Needs the " + name_of(L::kVaultKeys[b]) + " (its bunker's guardian carries it).",
                              "Open", L::Act::OpenVault, c.id, 0, key && !opened, c.def_id});
    }
    if (!vault.rows.empty()) s.tabs.push_back(std::move(vault));

    // Jobs: timed crafts in progress for this player.
    L::Tab jobs{"Jobs", {}};
    for (const auto& j : T.jobs) {
        if (j.peer_id != peer_id) continue;
        const L::Recipe& r = T.recipes[size_t(j.recipe)];
        jobs.rows.push_back({r.name, minutes(std::max(0.0, j.done_at - seconds_now())) + (j.bench_key.empty() ? " left, goes to your inventory" : " left, goes to the bench's output slots"), "Cancel", L::Act::Cancel, j.id, 0, true, r.output});
    }
    if (jobs.rows.empty()) jobs.rows.push_back({"Nothing cooking", "Timed crafts show here while they run.", "", L::Act::None, 0, 0, false, ""});
    s.tabs.push_back(std::move(jobs));

    // Power and fuel: generators, forges and stoves near you.
    L::Tab power{"Fuel", {}};
    for (const auto& p : T.placed) {
        bool fuels = (p.def->kind == L::PartKind::Generator && !L::needs_no_fuel(p.def->fuel)) || (L::is_bench(p.def) && need_of(p) == L::Power::Fuel);
        if (!fuels || dist2(p.at, at) > 6 * 6) continue;
        std::string fuel_id;
        for (const auto& h : have) {
            double sec = p.def->kind == L::PartKind::Generator ? L::fuel_seconds(h.id, p.def->fuel) : L::bench_fuel_seconds(h.id);
            if (sec > 0 && h.count > 0) { fuel_id = h.id; break; }
        }
        double left = fuel_left(p);
        power.rows.push_back({std::string(p.def->name), (left > 0 ? minutes(left) + " of fuel left" : std::string("Out of fuel")) +
                              (fuel_id.empty() ? "  (carry fuel to add it)" : "  (adds 1 " + name_of(fuel_id) + ")"), "Add fuel", L::Act::Fuel, p.vehicle, p.component,
                              !fuel_id.empty(), fuel_id});
    }
    if (power.rows.empty()) power.rows.push_back({"No generator, forge or stove here", "Machine shops, electronics benches, refineries and fab labs need a cable (electric port) to a running generator.", "", L::Act::None, 0, 0, false, ""});
    s.tabs.push_back(std::move(power));

    // Farm: planters near you.
    L::Tab farm{"Farm", {}};
    double day = T.clock.now();
    for (const auto& p : T.placed) {
        if (p.def->kind != L::PartKind::Planter || dist2(p.at, at) > 5 * 5) continue;
        auto it = T.world.plots.find(p.key);
        const L::Plot* plot = it == T.world.plots.end() ? nullptr : &it->second;
        if (!plot || plot->crop.empty()) {
            int ci = 0;
            for (const auto& c : L::kCrops) {
                int n = L::count_of(have, c.id);
                farm.rows.push_back({"Plant " + name_of(c.id), n > 0 ? "Uses 1 " + name_of(c.id) + ". Ready in about " + std::to_string(int(c.days + 0.5)) + " days." : "Carry one to plant it",
                                     "Plant", L::Act::Plant, p.vehicle, p.component * 16 + ci, n > 0, c.id});
                ++ci;
            }
            continue;
        }
        char b[160];
        std::snprintf(b, sizeof b, "%s%.0f%% grown, water %.1f day(s)", plot->dead ? "Dead. " : "", plot->grown * 100, std::max(0.0, plot->water));
        bool water = L::count_of(have, "apoc_clean_water") + L::count_of(have, "water") > 0;
        farm.rows.push_back({name_of(plot->crop) + " bed", b, "Water", L::Act::Water, p.vehicle, p.component, water && !plot->dead, plot->crop});
        farm.rows.push_back({"Harvest " + name_of(plot->crop), plot->dead ? "Clears the dead crop" : plot->grown >= 1 ? "Ready" : "Not ready yet", plot->dead ? "Clear" : "Harvest",
                             L::Act::Harvest, p.vehicle, p.component, plot->dead || plot->grown >= 1, plot->crop});
    }
    (void)day;
    if (farm.rows.empty()) farm.rows.push_back({"No planter here", "Place a Planter Bed and stand next to it.", "", L::Act::None, 0, 0, false, ""});
    s.tabs.push_back(std::move(farm));

    // Repair: worn stock parts near you (APOC_WEAR).
    L::Tab fix{"Repair", {}};
    for (const auto& e : T.worn) {
        if (dist2(e.at, at) > 8 * 8) continue;
        auto w = T.world.wear.find(e.key);
        if (w == T.world.wear.end()) continue;
        fix.rows.push_back(repair_row(e, w->second, at, have));
        if (fix.rows.size() > 40) break;
    }
    if (fix.rows.empty()) fix.rows.push_back({"No worn parts near you", "Engines, gearboxes, wheels, alternators, pumps and batteries get a condition once they're used. Stand by the vehicle.", "", L::Act::None, 0, 0, false, ""});
    s.tabs.push_back(std::move(fix));

    // World: settings and facts.
    L::Tab world{"World", {}};
    world.rows.push_back({std::string("Loot: ") + (T.world.overhaul ? "Overhaul" : "Vanilla"), T.world.overhaul ? "Fewer finished parts and guns, materials and blueprints in loot, harsher cold and sickness."
                                                                                                                : "The game's own loot weights and survival rates.",
                          T.world.overhaul ? "Use vanilla" : "Use overhaul", L::Act::ToggleLoot, 0, 0, peer_id < 0, ""});
    world.rows.push_back({"Day " + std::to_string(T.clock.days + 1) + ", loot level " + std::to_string(rd<int32_t>(scene, off::server_loot_level)),
                          std::to_string(locked) + " recipes still need a blueprint, " + std::to_string(elsewhere) + " need a bench that isn't here.", "", L::Act::None, 0, 0, false, ""});
    s.tabs.push_back(std::move(world));
    s.footer = std::to_string(T.recipes.size()) + " recipes. Benches work within 4 m. AnyApocalypse " + L::kVersion;
    return s;
}
// The screen plus the player's carried load (APOC_WEIGHT): every message carries it, so every PC slows its own player.
L::Screen build_screen(uint8_t* scene, uint8_t* peer, int32_t peer_id, bool open, double look = 0, const L::Request* menu = nullptr) {
    L::Screen s = build_screen_rows(scene, peer, peer_id, open, look, menu);
    s.load_kg = haulglue::carried_kg(carried(peer_inventory(peer)));
    return s;
}


// One part's own menu (opened by looking at it and pressing the use key): its state, fuel slot, input and output
// slots and its recipes (benches), fuel and run time (generators), the bed (planters). Same rows as the Workshop.
L::Screen build_panel(uint8_t* scene, uint8_t* peer, int32_t peer_id, const Placed& p) {
    (void)scene;
    L::Screen s;
    s.panel = true; s.any = true;
    s.title = shown(p);
    std::vector<Carried> carry = carried(peer_inventory(peer));
    std::vector<L::Have> have = haves_of(carry);
    if (steam::is_steam(p.def->kind)) return steamglue::panel(p, have);
    if (anyapocalypse::water::is_water(p.def->kind)) return waterglue::panel(p, carry);
    if (anyapocalypse::drill::is_drill(p.def->kind)) return drillglue::panel(p, have);
    double left = fuel_left(p);
    L::Tab main{p.furn ? std::string(L::kBenchNames[int(p.def->bench)]) : std::string(p.def->name), {}};
    if (p.def->kind != L::PartKind::Bench) main.name = p.def->name;
    auto info = [&](const std::string& label, const std::string& detail) { main.rows.push_back({label, detail, "", L::Act::None, 0, 0, false, ""}); };
    // A fuel slot row (generators, forges, stoves): what is in it, and the first thing you carry that burns here.
    auto fuel_row = [&](bool generator) {
        std::string fuel_id;
        for (const auto& h : have) {
            double sec = generator ? L::fuel_seconds(h.id, p.def->fuel) : L::bench_fuel_seconds(h.id);
            if (sec > 0 && h.count > 0) { fuel_id = h.id; break; }
        }
        main.rows.push_back({"Fuel slot: " + (left > 0 ? minutes(left) + " of burn time" : std::string("empty")),
                             fuel_id.empty() ? (generator ? std::string(p.def->fuel == L::Fuel::Diesel ? "Burns diesel or biofuel." : p.def->fuel == L::Fuel::Coal ? "Burns coal or charcoal." : "Burns logs, planks or charcoal.")
                                                          : std::string("Burns logs, planks, charcoal or coal.")) + " You carry none."
                                             : "Adds 1 " + name_of(fuel_id) + " (" + minutes(generator ? L::fuel_seconds(fuel_id, p.def->fuel) : L::bench_fuel_seconds(fuel_id)) + ")",
                             "Add fuel", L::Act::Fuel, p.vehicle, p.component, !fuel_id.empty(), fuel_id});
    };
    if (L::is_bench(p.def)) {
        L::Bench b = p.def->bench;
        L::Power need = need_of(p);
        bool on = powered(p);
        int running = 0;
        for (const auto& j : T.jobs) if (j.bench_key == p.key || dist2(j.at, p.at) < 4) ++running;
        if (need == L::Power::Fuel) info(left > 0 ? (running ? "Burning: " + minutes(left) + " of fuel left" : "Lit, idle: " + minutes(left) + " of fuel") : std::string("Cold: no fuel"),
                                         "It burns fuel only while a job runs here.");
        else if (need == L::Power::Electric) { auto r = power_row(p); info(r.first, r.second); }
        else info("Ready", p.furn ? std::string("A town ") + L::kBenchNames[int(b)] + ": works by hand, no power needed." : std::string(p.def->text));
        if (need == L::Power::Fuel) fuel_row(false);
        for (const auto& j : T.jobs) {
            if (j.bench_key != p.key) continue;
            const L::Recipe& r = T.recipes[size_t(j.recipe)];
            main.rows.push_back({"Working: " + r.name, minutes(std::max(0.0, j.done_at - seconds_now())) + " left, goes to an output slot", j.peer_id == peer_id ? "Cancel" : "",
                                 L::Act::Cancel, j.id, 0, j.peer_id == peer_id, r.output});
        }
        L::BenchStore& st = store_of(p);
        for (int i = 0; i < L::kBenchSlots; ++i) {
            if (i < int(st.in.size())) main.rows.push_back({"Input " + std::to_string(i + 1) + ": " + slot_text(st.in[size_t(i)]), "Crafting here uses these first", "Take back", L::Act::TakeOut, i, 0, true, st.in[size_t(i)].id});
            else main.rows.push_back({"Input " + std::to_string(i + 1) + ": empty", "Put materials in from your inventory (below)", "", L::Act::None, 0, 0, false, ""});
        }
        for (int i = 0; i < L::kBenchSlots; ++i) {
            if (i < int(st.out.size())) main.rows.push_back({"Output " + std::to_string(i + 1) + ": " + slot_text(st.out[size_t(i)]), "Made here", "Take", L::Act::TakeOut, i, 1, true, st.out[size_t(i)].id});
            else main.rows.push_back({"Output " + std::to_string(i + 1) + ": empty", "Timed jobs here finish into these", "", L::Act::None, 0, 0, false, ""});
        }
        bool room = int(st.in.size()) < L::kBenchSlots;
        auto knows = [&](const L::Recipe& r) { return T.world.knowledge.knows(r); };
        for (const auto& c : carry) {
            if (c.part || c.count <= 0 || c.litres >= 0 || !L::bench_accepts(T.recipes, b, c.def_id, knows)) continue;
            bool fits = room;
            for (const auto& x : st.in) if (x.id == c.def_id) fits = true;
            main.rows.push_back({"Put in " + name_of(c.def_id), "You carry " + std::to_string(c.count) + (fits ? "" : ". The input slots are full."), "Put in", L::Act::PutIn, c.id, 0, fits, c.def_id});
            if (main.rows.size() > 60) break;
        }
        s.tabs.push_back(std::move(main));
        // Recipes made at this bench, from its input slots and your inventory.
        std::vector<L::Have> both = L::slot_haves(st.in);
        both.insert(both.end(), have.begin(), have.end());
        L::Tab rec{"Recipes", {}};
        std::vector<L::Row> can, cant;
        int locked = 0;
        for (int i = 0; i < int(T.recipes.size()); ++i) {
            const L::Recipe& r = T.recipes[size_t(i)];
            if (r.bench != b) continue;
            if (!T.world.knowledge.knows(r)) { ++locked; continue; }
            if (!T.part_defs.count(r.output) && !T.item_defs.count(r.output)) continue;
            std::vector<L::Take> take; std::vector<L::Stack> missing;
            bool ok = on && L::plan_craft(r, both, take, missing);
            L::Row row;
            row.label = r.name + (r.count > 1 ? " x" + std::to_string(r.count) : "");
            row.detail = inputs_text(r, both) + (r.seconds > 0 ? "  (" + minutes(r.seconds) + ", to an output slot)" : "") + (on ? "" : "  [no power or fuel]");
            row.button = "Craft"; row.act = L::Act::Craft; row.a = i; row.enabled = ok; row.id = r.output;
            (ok ? can : cant).push_back(std::move(row));
        }
        for (auto& r : can) rec.rows.push_back(std::move(r));
        for (auto& r : cant) { if (rec.rows.size() >= 200) break; rec.rows.push_back(std::move(r)); }
        if (rec.rows.empty()) rec.rows.push_back({"Nothing to make here yet", std::to_string(locked) + " recipes for this bench still need a blueprint.", "", L::Act::None, 0, 0, false, ""});
        s.tabs.push_back(std::move(rec));
        s.footer = std::string(L::kBenchNames[int(b)]) + ": " + std::to_string(locked) + " recipes still locked. Use key or Esc closes, K opens the Workshop.";
    } else if (p.def->kind == L::PartKind::Generator) {
        if (L::needs_no_fuel(p.def->fuel)) info("Running: the core needs no fuel", std::string(p.def->text) + " Heard from about " + std::to_string(int(L::generator_noise(p.def->fuel))) + " m.");
        else {
            info(left > 0 ? "Running: " + minutes(left) + " of run time left" : std::string("Stopped: out of fuel"),
                 std::string(p.def->text) + " Heard from about " + std::to_string(int(L::generator_noise(p.def->fuel))) + " m.");
            fuel_row(true);
        }
        std::string fed;
        const PowerInfo* mine = power_of(p);
        bool cabled = T.cable_mode && mine && mine->cabled;
        for (const auto& x : T.placed) {
            if (&x == &p || need_of(x) != L::Power::Electric) continue;
            bool feeds = false;
            if (!T.cable_mode) feeds = dist2(x.at, p.at) < L::kPowerRange * L::kPowerRange;
            else if (cabled) { const PowerInfo* pi = power_of(x); feeds = pi && pi->cabled && pi->net_id == mine->net_id; }
            if (feeds) fed += (fed.empty() ? "" : ", ") + shown(x);
        }
        if (!T.cable_mode) info(fed.empty() ? "Powers nothing yet" : "Powers: " + fed, "Cable read off (see the log): benches within 25 m run while it has fuel.");
        else if (!cabled) info("Power: no cable", "Makes " + L::watts_text(L::generator_watts(p.def->fuel)) + " running. Bolt a stock electric port on it and run the electric cable to the port on a bench.");
        else info(fed.empty() ? "Powers nothing on its cable yet" : "Powers: " + fed, "Makes " + L::watts_text(L::generator_watts(p.def->fuel)) + " running. " + L::network_text(mine->net));
        s.tabs.push_back(std::move(main));
        s.footer = "Generators burn fuel all the time they have it.";
    } else if (p.def->kind == L::PartKind::Planter) {
        auto it = T.world.plots.find(p.key);
        const L::Plot* plot = it == T.world.plots.end() ? nullptr : &it->second;
        if (!plot || plot->crop.empty()) {
            info("Empty bed", "Plant a crop you carry.");
            int ci = 0;
            for (const auto& c : L::kCrops) {
                int n = L::count_of(have, c.id);
                main.rows.push_back({"Plant " + name_of(c.id), n > 0 ? "Uses 1 " + name_of(c.id) + ". Ready in about " + std::to_string(int(c.days + 0.5)) + " days." : "Carry one to plant it",
                                     "Plant", L::Act::Plant, p.vehicle, p.component * 16 + ci, n > 0, c.id});
                ++ci;
            }
        } else {
            char b[160];
            std::snprintf(b, sizeof b, "%s%.0f%% grown, water for %.1f day(s)", plot->dead ? "Dead. " : "", plot->grown * 100, std::max(0.0, plot->water));
            info("Crop: " + name_of(plot->crop), b);
            bool water = L::count_of(have, "apoc_clean_water") + L::count_of(have, "water") > 0;
            main.rows.push_back({"Water it", water ? "Uses 1 Clean Water or a drink of water" : "Carry Clean Water or a drink of water", "Water", L::Act::Water, p.vehicle, p.component, water && !plot->dead, plot->crop});
            main.rows.push_back({"Harvest " + name_of(plot->crop), plot->dead ? "Clears the dead crop" : plot->grown >= 1 ? "Ready" : "Not ready yet", plot->dead ? "Clear" : "Harvest",
                                 L::Act::Harvest, p.vehicle, p.component, plot->dead || plot->grown >= 1, plot->crop});
        }
        s.tabs.push_back(std::move(main));
        s.footer = "Beds dry out: water them about once a day.";
    } else {
        info(shown(p), p.furn && p.def->kind == L::PartKind::Rack ? std::string("A town shelf: a marker for your stockpile, like the Material Rack.") : std::string(p.def->text));
        if (p.def->kind == L::PartKind::Beacon) { auto r = threatglue::beacon_rows(p); info(r.first, r.second); }
        if (p.def->kind == L::PartKind::Fridge) {
            bool cold = powered(p);
            auto r = power_row(p);
            info(cold ? "Cold" : "Warm", r.first + ". " + r.second);
        }
        s.tabs.push_back(std::move(main));
        s.footer = "AnyApocalypse " + std::string(L::kVersion);
    }
    return s;
}

// ------------------------------------------------------------------ doing what a button asked
bool can_make(const std::string& id) {
    if (T.part_defs.count(id)) return T.part_item_def != nullptr;
    return T.item_defs.count(id) > 0;
}
void craft(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    if (q.a < 0 || q.a >= int(T.recipes.size())) return;
    const L::Recipe& r = T.recipes[size_t(q.a)];
    Vec3 at = peer_pos(peer);
    if (!T.world.knowledge.knows(r)) { toast(peer_id, "Your crew needs the blueprint for " + r.name + " first."); return; }
    const Placed* bench = nullptr;
    const Placed* menu = panel_part(peer, q);   // crafting from a bench's own menu uses its slots
    if (menu && (menu->def->bench != r.bench || !L::is_bench(menu->def))) menu = nullptr;
    if (r.bench != L::Bench::Hand) {
        bench = menu && powered(*menu) ? menu : bench_for(at, r.bench, true);
        if (!bench) { toast(peer_id, r.name + " needs a working " + L::kBenchNames[int(r.bench)] + " (with power or fuel) within 4 m."); return; }
        if (bench != menu) menu = nullptr;
    }
    if (!can_make(r.output)) { toast(peer_id, r.name + " can't be made in this build (nothing was taken)."); log(1, "APOC_CRAFT ok=0 recipe=%s reason=no_definition", r.id.c_str()); return; }
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    std::vector<L::Take> take; std::vector<L::Stack> missing;
    std::vector<L::Have> have = haves_of(carry);
    if (menu) { std::vector<L::Have> both = L::slot_haves(store_of(*menu).in); both.insert(both.end(), have.begin(), have.end()); have.swap(both); }
    if (!L::plan_craft(r, have, take, missing)) { toast(peer_id, "Missing " + std::to_string(missing[0].count) + " " + name_of(missing[0].id) + "."); return; }
    std::vector<L::Take> from_inventory, from_slots;
    for (const auto& t : take) (L::slot_of_item_id(t.item_id) >= 0 ? from_slots : from_inventory).push_back(t);
    std::sort(from_slots.begin(), from_slots.end(), [](const L::Take& x, const L::Take& y) { return L::slot_of_item_id(x.item_id) > L::slot_of_item_id(y.item_id); });
    if (menu) for (const auto& t : from_slots) L::slots_take(store_of(*menu).in, L::slot_of_item_id(t.item_id), t.count);   // highest slot first: indices stay valid
    take_items(inventory, carry, from_inventory);
    int& mastery = T.world.knowledge.crafted[r.id];
    if (r.quality) T.pending_quality[r.output].push_back(L::roll_crafted(roll(), r.bench, mastery));
    ++mastery;
    T.dirty = true;
    std::string grade = r.quality ? std::string(" (") + L::quality_name(T.pending_quality[r.output].back()) + ")" : "";
    // Where it goes (Nate): made at a bench, that bench's output slots (from its own menu or the K Workshop, stock
    // furniture benches too), dropping by the bench only what the slots can't take; made by hand, the crafter's
    // inventory, dropping at his feet only when it is full.
    if (r.seconds > 0) {
        Vec3 drop = bench ? Vec3{bench->at.x, bench->at.y + 1.0, bench->at.z} : in_front(peer, q.yaw);
        T.jobs.push_back({T.next_job++, peer_id, q.a, seconds_now() + r.seconds, drop, q.yaw, bench ? bench->key : std::string()});
        toast(peer_id, "Started " + r.name + grade + ": ready in " + minutes(r.seconds) +
                           (bench ? " (it goes to the " + std::string(bench->def->name) + "'s output slots)." : " (it goes to your inventory)."));
    } else if (bench) {
        int slotted = L::slots_add(store_of(*bench).out, r.output, r.count);
        int dropped = slotted < r.count ? give(scene, r.output, r.count - slotted, Vec3{bench->at.x, bench->at.y + 1.0, bench->at.z}) : 0;
        std::string where = std::string(bench->def->name) + "'s output slots";
        if (!slotted) toast(peer_id, "Made " + std::to_string(dropped) + " " + r.name + grade + ": the " + where + " are full, dropped by the bench.");
        else toast(peer_id, "Made " + std::to_string(slotted + dropped) + " " + r.name + grade + ": in the " + where +
                                (dropped ? " (full: " + std::to_string(dropped) + " dropped by the bench)." : "."));
        log(0, "APOC_CRAFT bench=%s slotted=%d dropped=%d", bench->key.c_str(), slotted, dropped);
    } else {
        Given g = give_to(scene, r.output, r.count, in_front(peer, q.yaw), peer);
        if (!g.dropped) toast(peer_id, "Made " + std::to_string(g.made) + " " + r.name + grade + ": in your inventory.");
        else if (!g.carried) toast(peer_id, "Made " + std::to_string(g.made) + " " + r.name + grade + ": inventory full, dropped at your feet.");
        else toast(peer_id, "Made " + std::to_string(g.made) + " " + r.name + grade + ": " + std::to_string(g.carried) + " in your inventory, " +
                                std::to_string(g.dropped) + " dropped at your feet (inventory full).");
        log(0, "APOC_CRAFT hand carried=%d dropped=%d", g.carried, g.dropped);
    }
    log(0, "APOC_CRAFT peer=%d recipe=%s count=%d timed=%d mastery=%d menu=%d bench=%d slot_takes=%d", peer_id, r.id.c_str(), r.count, r.seconds > 0 ? 1 : 0, mastery,
        menu ? 1 : 0, bench ? 1 : 0, int(from_slots.size()));
}

// APOC_VAULT: opens a carried strongbox with its key (both used up); the vault loot goes into the inventory (the
// rest drops in front). Once per bunker: the world file's vault line says opened from then on.
void open_vault(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    const Carried* box = nullptr;
    for (const auto& x : carry) if (x.id == q.a && L::vault_of_case(x.def_id) >= 0) box = &x;
    if (!box) return;
    int b = L::vault_of_case(box->def_id);
    L::VaultState& v = T.world.vaults[b];
    if (v.state == L::kVaultOpened) { toast(peer_id, "This bunker's vault was opened already: the strongbox is empty."); return; }
    const Carried* key = nullptr;
    for (const auto& x : carry) if (x.def_id == L::kVaultKeys[b]) key = &x;
    if (!key) { toast(peer_id, "You need the " + name_of(L::kVaultKeys[b]) + "."); return; }
    if (!take_items(inventory, carry, {{box->id, 1}, {key->id, 1}})) { toast(peer_id, "Couldn't open the strongbox."); return; }
    v.state = L::kVaultOpened;
    T.dirty = true;
    save_world();
    int completed = std::max(0, rd<int32_t>(scene + off::server_dungeons, off::dungeons_completed));
    std::string got;
    for (const auto& st : L::vault_loot(b, roll(), completed)) {
        Given g = give_to(scene, st.id, st.count, in_front(peer, q.yaw), peer);
        if (g.made > 0) got += (got.empty() ? "" : ", ") + std::to_string(g.made) + " " + name_of(st.id);
    }
    toast(peer_id, std::string(L::kBunkerThemes[b]) + " vault opened: " + got);
    log(0, "APOC_VAULT opened bunker=%d peer=%d loot=%s", b, peer_id, got.c_str());
}

void study(uint8_t* scene, uint8_t* peer, int32_t peer_id) {
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    L::Recipe bp; bp.inputs = {{"apoc_blueprint", 1}};
    std::vector<L::Take> take; std::vector<L::Stack> missing;
    if (!L::plan_craft(bp, haves_of(carry), take, missing)) { toast(peer_id, "You carry no Blueprint."); return; }
    int pick = L::study_pick(T.recipes, T.world.knowledge, rd<int32_t>(scene, off::server_loot_level), roll());
    if (pick < 0) { toast(peer_id, "Your crew already knows every blueprint."); return; }
    take_items(inventory, carry, take);
    T.world.knowledge.known.insert(T.recipes[size_t(pick)].id);
    T.dirty = true;
    toast(peer_id, "The crew learned: " + T.recipes[size_t(pick)].name + " (" + L::kBenchNames[int(T.recipes[size_t(pick)].bench)] + ").");
    log(0, "APOC_STUDY peer=%d learned=%s", peer_id, T.recipes[size_t(pick)].id.c_str());
}

void scrap(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    if (benches_near(peer_pos(peer), true).empty()) { toast(peer_id, "Scrapping needs a bench nearby."); return; }
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    const Carried* c = nullptr;
    for (const auto& x : carry) if (x.id == q.a) c = &x;
    if (!c || c->cls == "ammo_box" || L::material(c->def_id) || c->litres >= 0) return;   // water containers are kept (take_items drains them)
    auto it = T.recipe_of.find(c->def_id);
    if (it == T.recipe_of.end()) return;
    const L::Recipe& r = T.recipes[size_t(it->second)];
    std::string name = name_of(c->def_id);
    take_items(inventory, carry, {{c->id, 1}});
    std::string got;
    for (const auto& st : L::scrap_yield(r, roll())) { give(scene, st.id, st.count, in_front(peer, q.yaw)); got += (got.empty() ? "" : ", ") + std::to_string(st.count) + " " + name_of(st.id); }
    if (r.blueprint && !T.world.knowledge.knows(r) && L::unit(roll()) < L::kScrapLearnChance) {
        T.world.knowledge.known.insert(r.id);
        got += ". The crew worked out how to make it!";
    }
    T.dirty = true;
    toast(peer_id, "Scrapped " + name + ": " + got);
}

void fuel(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    (void)scene;
    const Placed* p = placed_by(q.a, q.b);
    if (!p || dist2(p->at, peer_pos(peer)) > 6.5 * 6.5) return;
    if (steamglue::add_fuel(peer, peer_id, *p)) return;
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    for (const auto& c : carry) {
        double sec = p->def->kind == L::PartKind::Generator ? L::fuel_seconds(c.def_id, p->def->fuel) : L::bench_fuel_seconds(c.def_id);
        if (sec <= 0 || c.count <= 0) continue;
        take_items(inventory, carry, {{c.id, 1}});
        T.world.fuel[p->key] += sec;
        T.dirty = true;
        toast(peer_id, std::string(p->def->name) + ": " + minutes(T.world.fuel[p->key]) + " of fuel.");
        return;
    }
    toast(peer_id, "Nothing you carry burns in the " + std::string(p->def->name) + ".");
}

// The open bench's input slots take a carried stack (all of it that fits).
void put_in(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    (void)scene;
    const Placed* p = panel_part(peer, q);
    if (!p || !L::is_bench(p->def)) { toast(peer_id, "Look at a bench and press the use key to fill its slots."); return; }
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    const Carried* c = nullptr;
    for (const auto& x : carry) if (x.id == q.a) c = &x;
    auto knows = [&](const L::Recipe& r) { return T.world.knowledge.knows(r); };
    if (!c || c->part || c->count <= 0 || !L::bench_accepts(T.recipes, p->def->bench, c->def_id, knows)) return;
    if (c->litres >= 0) { toast(peer_id, "Keep the " + name_of(c->def_id) + ": crafting here draws its water by the litre."); return; }   // APOC_WATER
    L::BenchStore& st = store_of(*p);
    std::vector<L::Stack> trial = st.in;
    int n = L::slots_add(trial, c->def_id, c->count);
    if (n <= 0) { toast(peer_id, "The " + std::string(p->def->name) + "'s input slots are full."); return; }
    if (!take_items(inventory, carry, {{c->id, n}})) { toast(peer_id, "That didn't come out of your inventory (nothing moved)."); return; }
    st.in.swap(trial);
    T.dirty = true;
    toast(peer_id, "Put " + std::to_string(n) + " " + name_of(c->def_id) + " in the " + p->def->name + ".");
    log(0, "APOC_BENCH put_in peer=%d bench=%s item=%s count=%d", peer_id, p->key.c_str(), c->def_id.c_str(), n);
}
// A slot's contents back to the player: into his inventory while it has room, the rest dropped in front of him.
void take_out(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    const Placed* p = panel_part(peer, q);
    if (!p || !L::is_bench(p->def)) return;
    L::BenchStore& st = store_of(*p);
    std::vector<L::Stack>& slots = q.b ? st.out : st.in;
    if (q.a < 0 || q.a >= int(slots.size())) return;
    L::Stack what = slots[size_t(q.a)];
    Given g = give_to(scene, what.id, what.count, in_front(peer, q.yaw), peer);
    int made = g.made;
    L::slots_take(slots, q.a, made);
    T.dirty = true;
    std::string took = "Took " + std::to_string(made) + " " + name_of(what.id);
    if (made <= 0) toast(peer_id, name_of(what.id) + " can't be made in this build (it stays in the slot).");
    else if (!g.dropped) toast(peer_id, took + ": in your inventory.");
    else if (!g.carried) toast(peer_id, took + ": inventory full, dropped at your feet.");
    else toast(peer_id, took + ": " + std::to_string(g.carried) + " in your inventory, " + std::to_string(g.dropped) + " dropped at your feet (inventory full).");
    log(made > 0 ? 0 : 1, "APOC_BENCH take_out peer=%d bench=%s slot=%s%d item=%s count=%d/%d", peer_id, p->key.c_str(), q.b ? "out" : "in", q.a, what.id.c_str(), made, what.count);
}

const Carried* carried_water(const std::vector<Carried>& carry) {
    for (const auto& c : carry) if (c.def_id == "apoc_clean_water" && c.count > 0) return &c;
    for (const auto& c : carry) if (L::input_matches("water", c.def_id, c.cls) && c.count > 0 && (c.litres < 0 || c.litres >= 1)) return &c;
    return nullptr;
}

void plant(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    (void)scene;
    int32_t component = q.b / 16, ci = q.b % 16;
    const Placed* p = placed_by(q.a, component);
    if (!p || p->def->kind != L::PartKind::Planter || ci < 0 || ci >= int(sizeof(L::kCrops) / sizeof(L::kCrops[0]))) return;
    if (dist2(p->at, peer_pos(peer)) > 5.5 * 5.5) return;
    L::Plot& plot = T.world.plots[p->key];
    if (!plot.crop.empty()) { toast(peer_id, "This bed already has a crop."); return; }
    const char* crop = L::kCrops[ci].id;
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    L::Recipe seed; seed.inputs = {{crop, 1}};
    std::vector<L::Take> take; std::vector<L::Stack> missing;
    if (!L::plan_craft(seed, haves_of(carry), take, missing)) { toast(peer_id, "You need a " + name_of(crop) + " to plant."); return; }
    take_items(inventory, carry, take);
    plot = L::Plot{};
    plot.crop = crop; plot.planted_day = T.clock.now(); plot.water = 1;
    T.dirty = true;
    toast(peer_id, "Planted " + name_of(crop) + ". Keep it watered.");
}

void water(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    (void)scene;
    const Placed* p = placed_by(q.a, q.b);
    if (!p) return;
    auto it = T.world.plots.find(p->key);
    if (it == T.world.plots.end() || it->second.crop.empty()) return;
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    const Carried* w = carried_water(carry);
    if (!w) { toast(peer_id, "You need Clean Water or a drink of water."); return; }
    take_items(inventory, carry, {{w->id, 1}});
    it->second.water = std::min(3.0, it->second.water + 1.5);
    T.dirty = true;
    toast(peer_id, "Watered the " + name_of(it->second.crop) + ".");
}

void harvest(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    const Placed* p = placed_by(q.a, q.b);
    if (!p) return;
    auto it = T.world.plots.find(p->key);
    if (it == T.world.plots.end() || it->second.crop.empty()) return;
    int n = L::harvest(it->second);
    std::string crop = it->second.crop;
    if (n <= 0 && !it->second.dead) { toast(peer_id, "Not ready yet."); return; }
    it->second = L::Plot{};
    T.dirty = true;
    if (n > 0) { give(scene, crop, n, in_front(peer, q.yaw)); toast(peer_id, "Harvested " + std::to_string(n) + " " + name_of(crop) + "."); }
    else toast(peer_id, "Cleared the dead crop.");
}

void repair_part(uint8_t* scene, uint8_t* peer, int32_t peer_id, const L::Request& q) {
    (void)scene;
    Vec3 at = peer_pos(peer);
    if (!bench_for(at, L::Bench::MachineShop, true) && !bench_for(at, L::Bench::Workbench, true)) { toast(peer_id, "Repairs need a Workbench or a powered Machine Shop here."); return; }
    auto w = T.world.wear.find(key_of(q.a, q.b));
    if (w == T.world.wear.end()) return;
    const WornSeen* seen = worn_by(q.a, q.b);
    if (seen && dist2(seen->at, at) > 9 * 9) { toast(peer_id, "Get closer to it to repair it."); return; }
    L::WearKind kind = seen ? seen->kind : L::WearKind::Engine;
    if (const Placed* drill = seen ? nullptr : placed_by(q.a, q.b); drill && anyapocalypse::drill::is_drill(drill->def->kind)) {   // APOC_DRILL: a drill's bit
        if (dist2(drill->at, at) > 9 * 9) { toast(peer_id, "Get closer to it to repair it."); return; }
        kind = L::WearKind::Pump;
    }
    std::vector<L::Stack> cost = L::repair_cost_for(w->second, kind);
    if (cost.empty()) return;
    uint8_t* inventory = peer_inventory(peer);
    std::vector<Carried> carry = carried(inventory);
    L::Recipe r; r.inputs = cost;
    std::vector<L::Take> take; std::vector<L::Stack> missing;
    if (!L::plan_craft(r, haves_of(carry), take, missing)) { toast(peer_id, "Missing " + std::to_string(missing[0].count) + " " + name_of(missing[0].id) + "."); return; }
    take_items(inventory, carry, take);
    L::repair(w->second);
    T.dirty = true;
    log(0, "APOC_WEAR repair=%s kind=%s condition=%.0f top=%.0f peer=%d", w->first.c_str(), L::wear_kind_name(kind), w->second.condition, w->second.top, peer_id);
    char b[120];
    std::snprintf(b, sizeof b, "Repaired to %.0f%%. Next time it only goes to %.0f%%.", w->second.condition, w->second.top);
    toast(peer_id, b);
}

void toggle_loot(int32_t peer_id) {
    if (peer_id >= 0) { toast(peer_id, "Only the host can change the loot mode."); return; }
    T.world.overhaul = !T.world.overhaul;
    apply_loot_weights();
    apply_body_rates();
    T.dirty = true;
    toast(peer_id, T.world.overhaul ? "Overhaul loot on (new loot spawns use it)." : "Vanilla loot on (new loot spawns use it).");
}

void cancel(int32_t peer_id, const L::Request& q) {
    for (auto it = T.jobs.begin(); it != T.jobs.end(); ++it) {
        if (it->id != q.a || it->peer_id != peer_id) continue;
        // Half the materials come back.
        const L::Recipe& r = T.recipes[size_t(it->recipe)];
        for (const auto& in : r.inputs) if (in.id != "meat" && in.id != "water" && in.count / 2 > 0) give(T.scene, in.id, in.count / 2, it->at);
        T.jobs.erase(it);
        toast(peer_id, "Cancelled " + r.name + ". Half the materials dropped at the bench.");
        return;
    }
}

void run_request(uint8_t* scene, int32_t peer_id, const L::Request& q) {
    uint8_t* peer = peer_of(scene, peer_id);
    if (!peer || !peer_inventory(peer)) return;
    switch (q.act) {
        case L::Act::Craft: craft(scene, peer, peer_id, q); break;
        case L::Act::Study: study(scene, peer, peer_id); break;
        case L::Act::OpenVault: open_vault(scene, peer, peer_id, q); break;
        case L::Act::Scrap: scrap(scene, peer, peer_id, q); break;
        case L::Act::Fuel: fuel(scene, peer, peer_id, q); break;
        case L::Act::Plant: plant(scene, peer, peer_id, q); break;
        case L::Act::Water: water(scene, peer, peer_id, q); break;
        case L::Act::Harvest: harvest(scene, peer, peer_id, q); break;
        case L::Act::Repair: repair_part(scene, peer, peer_id, q); break;
        case L::Act::ToggleLoot: toggle_loot(peer_id); break;
        case L::Act::Cancel: cancel(peer_id, q); break;
        case L::Act::PutIn: put_in(scene, peer, peer_id, q); break;
        case L::Act::TakeOut: take_out(scene, peer, peer_id, q); break;
        case L::Act::Steam: if (const Placed* p = panel_part(peer, q); p && steam::is_steam(p->def->kind)) steamglue::setting(peer, peer_id, *p, q); break;
        case L::Act::WaterSource: if (const Placed* p = panel_part(peer, q); p && anyapocalypse::water::is_water(p->def->kind)) waterglue::act(scene, peer, peer_id, *p, q); break;
        default: break;
    }
}

void finish_jobs(uint8_t* scene) {
    double now = seconds_now();
    for (size_t i = 0; i < T.jobs.size();) {
        Job& j = T.jobs[i];
        if (j.done_at > now) { ++i; continue; }
        const L::Recipe& r = T.recipes[size_t(j.recipe)];
        int slotted = 0;
        const Placed* bench = nullptr;
        for (const auto& p : T.placed) if (p.key == j.bench_key) bench = &p;
        if (bench) { slotted = L::slots_add(store_of(*bench).out, r.output, r.count); T.dirty = true; }
        if (!j.bench_key.empty()) {   // made at a bench: its output slots, the overflow by it (or where it stood, if it's gone)
            int made = slotted < r.count ? give(scene, r.output, r.count - slotted, j.at) : 0;
            if (!bench) toast(j.peer_id, r.name + " is ready: its bench is gone, dropped where it stood.");
            else if (!slotted) toast(j.peer_id, r.name + " is ready: the " + bench->def->name + "'s output slots are full, dropped by the bench.");
            else toast(j.peer_id, r.name + " is ready in the " + bench->def->name + "'s output slots" + (made ? " (full: the rest dropped by the bench)." : "."));
            log(0, "APOC_BENCH job_done bench=%s found=%d slotted=%d dropped=%d", j.bench_key.c_str(), bench ? 1 : 0, slotted, made);
        } else {                      // made by hand: the crafter's inventory, the rest at his feet
            uint8_t* peer = peer_of(scene, j.peer_id);
            Vec3 at = peer ? in_front(peer, j.yaw) : j.at;
            Given g = give_to(scene, r.output, r.count, at, peer);
            if (!g.dropped) toast(j.peer_id, r.name + " is ready: in your inventory.");
            else if (!g.carried) toast(j.peer_id, r.name + " is ready: inventory full, dropped at your feet.");
            else toast(j.peer_id, r.name + " is ready: " + std::to_string(g.carried) + " in your inventory, " + std::to_string(g.dropped) + " dropped at your feet.");
            log(0, "APOC_CRAFT job_done hand carried=%d dropped=%d", g.carried, g.dropped);
        }
        T.jobs.erase(T.jobs.begin() + ptrdiff_t(i));
    }
}

// ================================================================== gathering and salvage (melee hook, host)
std::vector<Carried> no_carry;

// ------------------------------------------------------------------ props: the one behind a hit, breaking it
// The server_scene.prop behind a raycast hit: the hit's physics.object carries the application user data the prop
// set on it (server_scene.prop.create -> set_physics_user_data(m_physics, &m_physics_user_data)), whose
// m_prop_server points back at the prop. Checked both ways (the prop's own user data and physics object must be
// the ones we came through), so anything else in the prop group is left alone.
uint8_t* prop_of_hit(const uint8_t* hit) {
    if (!anymaker::readable(hit, 16)) return nullptr;
    uint8_t* data = rd<uint8_t*>(hit, off::physics_object_data);
    if (!data || !anymaker::readable(data, off::physics_data_user + 8)) return nullptr;
    uint8_t* user = rd<uint8_t*>(data, off::physics_data_user);
    if (!user || !anymaker::readable(user, 96)) return nullptr;
    uint8_t* prop = rd<uint8_t*>(user, off::user_data_prop);
    if (!prop || !anymaker::readable(prop, off::prop_size)) return nullptr;
    if (prop + off::prop_user_data != user || rd<uint8_t*>(prop, off::prop_physics + off::physics_object_data) != data) return nullptr;
    return prop;
}
// A prop in the server's prop container by id (nullptr when its tile unloaded or it is gone).
uint8_t* prop_by_id(uint8_t* scene, int32_t id) {
    uint8_t* found = nullptr;
    vehicle_reads::for_each_ref(scene + off::server_props + 24, 262144, [&](uint8_t* p) {
        if (anymaker::readable(p, off::prop_size) && rd<int32_t>(p, off::prop_id) == id) { found = p; return false; }
        return true;
    });
    return found;
}
// Stripped props: knocked loose first (server_scene.prop.damage breaks its constraint and pushes it), then removed
// a moment later (server_scene.prop.container.destroy_prop, as the game does when a tile unloads), both on the
// server thread after the game's own tick. The prop container replicates the removal to every client.
void doom_props(uint8_t* scene) {
    if (T.doomed.empty()) return;
    double now = seconds_now();
    for (size_t i = 0; i < T.doomed.size();) {
        PropDoom& d = T.doomed[i];
        uint8_t* prop = prop_by_id(scene, d.id);
        if (!prop) { log(1, "APOC_PROP gone_before_removal id=%d", d.id); T.doomed.erase(T.doomed.begin() + ptrdiff_t(i)); continue; }
        if (!d.damaged) {
            d.damaged = true;
            if (prop_damage) {
                APOC_TRY { prop_damage(prop, scene + off::server_physics, &d.push, &d.at); } APOC_EXCEPT { log(2, "APOC_PROP damage ok=0 reason=native_exception"); }
            }
        }
        if (now < d.destroy_at) { ++i; continue; }
        int32_t id = d.id;
        bool ok = true;
        APOC_TRY { destroy_prop(scene + off::server_props, &id, scene + off::server_physics, scene + off::server_tiles); } APOC_EXCEPT { ok = false; }
        bool gone = ok && !prop_by_id(scene, id);
        if (gone && !d.salvage_key.empty()) { T.world.salvage_used.erase(d.salvage_key); T.dirty = true; }
        static int logs = 30;
        if (logs-- > 0 || !gone) log(gone ? 0 : 1, "APOC_PROP removed=%d id=%d at=(%.0f, %.0f, %.0f) damaged_first=%d", gone ? 1 : 0, id, d.at.x, d.at.y, d.at.z, prop_damage ? 1 : 0);
        T.doomed.erase(T.doomed.begin() + ptrdiff_t(i));
    }
}

// ------------------------------------------------------------------ instant tree removal (APOC_TREE)
// A tile's vegetation physics bodies (vector<physics.object>, 16 B handles): visit(body) for each, false stops.
template <class F> bool for_each_body(const uint8_t* vector_address, F&& visit) {
    if (!anymaker::readable(vector_address, sizeof(anymaker::gc_vector_raw))) return false;
    anymaker::gc_vector_raw v;
    std::memcpy(&v, vector_address, sizeof v);
    if (v.count == 0) return true;
    if (v.element_size != 16 || v.count < 0 || v.count > (1 << 18) || v.capacity < v.count || v.offset < 0 || v.offset >= v.capacity || !v.buffer ||
        !anymaker::readable(v.buffer, size_t(v.capacity) * 16))
        return false;
    struct Handle { uint8_t bytes[16]; };
    for (int32_t i = 0; i < v.count; ++i) {
        auto* body = reinterpret_cast<uint8_t*>(v.at<Handle>(i));
        if (body && !visit(body)) break;
    }
    return true;
}
bool body_in_scene(const uint8_t* body) {
    if (!body_added || !anymaker::readable(body, 16) || !rd<const void*>(body, off::physics_object_data)) return false;
    bool added = false;
    body_added(&added, body);
    return added;
}
bool body_foot(const uint8_t* body, Vec3& at) {
    if (!body_transform || !anymaker::readable(body, 16) || !rd<const void*>(body, off::physics_object_data)) return false;
    Mat34 m{};
    body_transform(&m, body);
    if (!std::isfinite(m.t[0]) || !std::isfinite(m.t[1]) || !std::isfinite(m.t[2])) return false;
    at = {m.t[0], m.t[1], m.t[2]};
    return true;
}
// Host (server thread, from the swing): the felled tree's own body in the server's loaded tiles, the one the swing
// hit (the same Jolt body: same handle data) or else the nearest within kTreeHideRadius of the hit, taken out of the
// server scene. `foot` is where the tree stands (the body's origin, the tile's vegetation position).
bool server_remove_tree(uint8_t* scene, const void* hit_body, const Vec3& hit, Vec3& foot) {
    if (!kTreeInstantRemove || !remove_body || !body_added || !body_transform) return false;
    uint8_t* exact = nullptr; uint8_t* nearest = nullptr; Vec3 nearest_at{}, exact_at = hit;
    double best = L::kTreeHideRadius * L::kTreeHideRadius;
    int tiles = 0, bodies = 0;
    vehicle_reads::for_each_ref(scene + off::server_tiles + off::server_tiles_loaded, 4096, [&](uint8_t* tile) {
        if (!anymaker::readable(tile, off::stile_physics_vegetation + 40)) return true;
        ++tiles;
        for_each_body(tile + off::stile_physics_vegetation, [&](uint8_t* body) {
            ++bodies;
            if (hit_body && rd<const void*>(body, off::physics_object_data) == hit_body) { exact = body; if (!body_foot(body, exact_at)) exact_at = hit; return false; }
            Vec3 p{};
            if (!body_foot(body, p)) return true;
            double dx = p.x - hit.x, dz = p.z - hit.z, d = dx * dx + dz * dz;
            if (d < best) { best = d; nearest = body; nearest_at = p; }
            return true;
        });
        return !exact;
    });
    uint8_t* body = exact ? exact : nearest;
    bool was_in = body && body_in_scene(body);
    if (was_in) remove_body(scene + off::server_physics, body);
    bool gone = was_in && !body_in_scene(body);
    if (body) foot = exact ? exact_at : nearest_at;
    static int logs = 20;
    if (logs-- > 0)
        log(gone ? 0 : 1, "APOC_TREE removed=%d side=server exact=%d tiles=%d bodies=%d foot=(%.1f, %.1f, %.1f)", gone ? 1 : 0, exact ? 1 : 0, tiles, bodies,
            body ? foot.x : 0.0, body ? foot.y : 0.0, body ? foot.z : 0.0);
    return gone;
}

// A felled tree's log: one log dropped standing up at the trunk, pushed away from the cutter so it tips over.
void falling_log(uint8_t* scene, const Vec3& at, const double dir[3]) {
    auto it = T.item_defs.find("apoc_log");
    if (it == T.item_defs.end()) return;
    double h = std::sqrt(dir[0] * dir[0] + dir[2] * dir[2]);
    double fx = h > 1e-3 ? dir[0] / h : 0, fz = h > 1e-3 ? dir[2] / h : 1;
    Ref item{};
    create_item(&item, it->second, scene);
    if (!item.ptr) return;
    if (read_string(it->second + off::item_class) == "ammo_box") set_count(item.ptr, off::ammo_count, 1);
    // The log model lies along its x axis: x up, y against the fall, z sideways (right-handed).
    Mat34 m{{0, 1, 0}, {-fx, 0, -fz}, {-fz, 0, fx}, {at.x - fx * 0.3, at.y + 1.0, at.z - fz * 0.3}};
    Vec3 push{fx * 2.5, 0.5, fz * 2.5};
    uint8_t* floor_item = nullptr;
    floor_create(&floor_item, scene + off::server_floor_items, scene + off::server_physics, &m, &push, &item);
    static int logs = 8;
    if (logs-- > 0) log(floor_item ? 0 : 1, "APOC_TREE falling_log=%d at=(%.1f, %.1f, %.1f)", floor_item ? 1 : 0, at.x, at.y, at.z);
}
void gather(uint8_t* self, uint8_t* scene, uint8_t* actor) {
    if (!anymaker::readable(self, off::item_world_definition + 8) || !anymaker::readable(actor, 400)) return;
    const uint8_t* def = rd<const uint8_t*>(self, off::item_world_definition);
    auto it = def ? T.def_ids.find(def) : T.def_ids.end();
    if (it == T.def_ids.end()) return;
    L::Tool tool = L::tool_of(it->second);
    if (tool == L::Tool::None) return;
    Mat34 v{};
    view_transform(&v, actor);
    double len = std::sqrt(v.v2[0] * v.v2[0] + v.v2[1] * v.v2[1] + v.v2[2] * v.v2[2]);
    if (!(len > 0.5 && len < 2)) return;
    Ray ray{{v.t[0], v.t[1], v.t[2]}, {v.v2[0] / len, v.v2[1] / len, v.v2[2] / len}};
    double reach = kReach;
    anymaker::gc_vector_raw hits{};
    hit_vector_ctor(&hits);
    bool any = false;
    raycast(&any, scene + off::server_physics, &ray, &reach, &hits);
    double best = 1e9; Vec3 at{}; uint32_t group = 0; const uint8_t* best_hit = nullptr; const void* hit_body = nullptr;
    if (any && hits.element_size == 72 && hits.count > 0 && hits.count < 256 && anymaker::readable(hits.buffer, size_t(hits.capacity) * 72))
        for (int32_t i = 0; i < hits.count; ++i) {
            const uint8_t* h = reinterpret_cast<const uint8_t*>(hits.at<RaycastHit>(i));
            if (!h) continue;
            int32_t g = 0;
            get_group(&g, h);
            double d = rd<double>(h, 16);
            if ((uint32_t(g) & (1u << 2)) || d < 0.05 || d >= best) continue;   // skip characters (the swinger)
            best = d; group = uint32_t(g); at = rd<Vec3>(h, 24); best_hit = h;
        }
    uint8_t* hit_prop = best_hit && (group & kGroupProp) && destroy_prop ? prop_of_hit(best_hit) : nullptr;   // while the hits live
    if (best_hit) hit_body = rd<const void*>(best_hit, off::physics_object_data);   // the body's identity (compared, never used)
    int32_t hit_count = hits.count;
    hit_vector_dtor(&hits);
    static int logs = 12;
    if (logs-- > 0)
        log(0, "APOC_SWING tool=%s view=(%.2f, %.2f, %.2f) from=(%.1f, %.1f, %.1f) hits=%d nearest=%.2f group=0x%x", L::tool_name(tool), ray.normal[0], ray.normal[1],
            ray.normal[2], v.t[0], v.t[1], v.t[2], int(hit_count), best < 1e9 ? best : -1.0, group);
    if (best >= 1e9) return;
    int32_t peer_id = peer_id_of_actor(scene, actor);
    Vec3 drop{at.x - ray.normal[0] * 0.4, at.y + 0.3, at.z - ray.normal[2] * 0.4};
    int64_t today = T.clock.days;
    if (group & kGroupTree) {
        int power = L::chop_power(tool);
        if (!power) return;
        uint64_t key = L::tree_key(T.seed, at.x, at.z);
        L::TreeState& t = T.world.trees[key];
        t.key = key;
        if (t.felled_day > 0 && today < t.felled_day + L::kTreeRegrowDays) { toast(peer_id, "This tree is cut down (it grows back in a few days)."); return; }
        if (t.felled_day > 0) { t.chops = 0; t.felled_day = 0; }
        L::TreeYield y = L::tree_size(key);
        if (tool == L::Tool::Chainsaw) threatglue::noise_of_tool(scene, tool, at, anyapocalypse::threat::kChainsawNoise);
        t.chops += power;
        T.dirty = true;
        if (t.chops >= y.chops) {
            t.felled_day = std::max<int64_t>(1, today);
            // Gone at once: its body out of the server scene (host), then every PC's client pass (draw) sinks its
            // render element and takes its client body out; tiles loaded later leave it out (vegetation hooks).
            Vec3 foot = at;
            bool removed = server_remove_tree(scene, hit_body, at, foot);
            t.x = foot.x; t.z = foot.z; t.spot = true;   // where it stood
            T.felled_shared = -100;                      // the host's own list on the next tick, the joiners' right after
            g_felled_push = true;
            Vec3 log_at{foot.x, at.y, foot.z};           // the log stands where the trunk was (it is gone now)
            std::string got;
            bool log_fell = false;
            for (const auto& st : y.felled) {
                int n = st.count;
                if (st.id == "apoc_log" && !log_fell) { falling_log(scene, removed ? log_at : at, ray.normal); log_fell = true; --n; }
                if (n > 0) give(scene, st.id, n, drop);
                got += (got.empty() ? "" : ", ") + std::to_string(st.count) + " " + name_of(st.id);
            }
            toast(peer_id, "Timber! " + got + ".");
            log(0, "APOC_TREE felled key=%llu at=(%.1f, %.1f) foot=(%.1f, %.1f) instant=%d falling_log=%d", (unsigned long long)key, at.x, at.z, foot.x, foot.z,
                removed ? 1 : 0, log_fell ? 1 : 0);
        } else if (t.chops == power) toast(peer_id, "Chopping (" + std::to_string(y.chops) + " chops for this one).");
        return;
    }
    if (group & kGroupTerrain) {
        L::Deposit d = L::deposit_at(T.seed, at.x, at.z);
        auto got = L::mine_swing(tool, d, roll());
        if (tool == L::Tool::Sledge) threatglue::noise_of_tool(scene, tool, at, anyapocalypse::threat::kSledgeNoise);
        for (const auto& st : got) give(scene, st.id, st.count, drop);
        if (d.quarry && d.ore != L::Ore::None) {
            std::string q = std::to_string(d.cell_x) + "," + std::to_string(d.cell_z);
            if (!T.world.quarries_guarded.count(q)) {
                T.world.quarries_guarded.insert(q);
                T.dirty = true;
                toast(peer_id, std::string("A rich ") + L::kOreNames[int(d.ore)] + " quarry... and something heard you.");
                noise_spawn(scene, at, 6, "quarry");
            }
        } else if (!got.empty() && d.ore != L::Ore::None && L::unit(roll()) < 0.05) {
            toast(peer_id, std::string("There's ") + L::kOreNames[int(d.ore)] + " here.");
        }
        return;
    }
    const bool salvage_tool = tool == L::Tool::Wrench || tool == L::Tool::Grinder || tool == L::Tool::Torch || tool == L::Tool::PryBar;
    if ((group & kGroupProp) && salvage_tool) {
        // Map props (fences, signs, bins, ...): each spot on a 2 m grid has a small budget (Nate 2026-12-09: the map
        // has no wrecks, so props are what salvage works on for now).
        // The prop itself when the hit resolves to one: its budget is keyed by where it stands (its rest transform).
        Vec3 spot = at;
        int32_t prop_id = -1;
        if (hit_prop) { Mat34 pt = rd<Mat34>(hit_prop, off::prop_transform); spot = {pt.t[0], pt.t[1], pt.t[2]}; prop_id = rd<int32_t>(hit_prop, off::prop_id); }
        std::string pkey = "p" + std::to_string(int64_t(std::floor(spot.x / 2))) + "," + std::to_string(int64_t(std::floor(spot.z / 2)));
        int& used = T.world.salvage_used[pkey];
        const int budget = 6;
        bool doomed = false;
        for (const auto& d : T.doomed) if (d.id == prop_id) doomed = true;
        if (budget - used <= 0 || doomed) {
            toast(peer_id, "Nothing left on this one worth taking.");
            if (hit_prop && !doomed) T.doomed.push_back({prop_id, at, seconds_now() + 1.5, pkey, false, {ray.normal[0], ray.normal[1], ray.normal[2]}});   // an old spent one: break it now
            return;
        }
        L::SalvageHit s = L::salvage_swing(tool, roll(), budget - used);
        used += s.cost;
        T.dirty = true;
        for (const auto& st : s.got) give(scene, st.id, st.count, drop);
        threatglue::noise_of_tool(scene, tool, at, s.noise);   // heats a base, or wild noise
        if (used >= budget && hit_prop) {
            T.doomed.push_back({prop_id, at, seconds_now() + 1.5, pkey, false, {ray.normal[0], ray.normal[1], ray.normal[2]}});
            toast(peer_id, "That's the last of it: it breaks apart.");
        }
        static int logs = 6;
        if (logs-- > 0) log(0, "APOC_SALVAGE prop at=(%.0f, %.0f) used=%d/%d got=%d", at.x, at.z, used, budget, int(s.got.size()));
        static int prop_logs = 6;
        if (prop_logs-- > 0) log(hit_prop || !destroy_prop ? 0 : 1, "APOC_PROP hit resolved=%d id=%d spot=(%.1f, %.1f, %.1f) hit=(%.1f, %.1f, %.1f)", hit_prop ? 1 : 0, prop_id, spot.x, spot.y,
                                 spot.z, at.x, at.y, at.z);
        return;
    }
    if (group & kGroupVehicle) {
        // Vehicle salvage waits for spawned wrecks: the map has none, so it would only strip players' own builds.
        if (salvage_tool) toast(peer_id, "Salvage works on props for now. Wrecks to strip come in a later build.");
        return;
        if (tool != L::Tool::Wrench && tool != L::Tool::Grinder && tool != L::Tool::Torch && tool != L::Tool::PryBar) return;
        // The vehicle hit: the nearest one whose parts are near the hit.
        uint8_t* hit_vehicle = nullptr; double nearest = 12 * 12;
        vehicle_reads::for_each_ref(scene + off::server_vehicles, 65536, [&](uint8_t* vehicle) {
            if (!anymaker::readable(vehicle, off::vehicle_transform + 96)) return true;
            Mat34 vt = rd<Mat34>(vehicle, off::vehicle_transform);
            double d = dist2({vt.t[0], vt.t[1], vt.t[2]}, at);
            if (d < nearest) { nearest = d; hit_vehicle = vehicle; }
            return true;
        });
        if (!hit_vehicle) return;
        int32_t vid = rd<int32_t>(hit_vehicle, off::vehicle_id);
        std::vector<const uint8_t*> defs;
        bool ours = false;
        for_each_component(hit_vehicle, [&](uint8_t* c) {
            const uint8_t* cd = rd<const uint8_t*>(c, off::component_definition);
            auto di = cd ? T.def_ids.find(cd) : T.def_ids.end();
            if (di == T.def_ids.end()) return;
            if (di->second.rfind("apoc_", 0) == 0) ours = true;
            defs.push_back(cd);
        });
        if (ours) { toast(peer_id, "That's part of a base (it has AnyApocalypse pieces on it). Salvage leaves it alone."); return; }
        std::string vkey = "v" + std::to_string(vid);
        int budget = L::salvage_budget(int(defs.size()));
        int& used = T.world.salvage_used[vkey];
        L::SalvageHit s = L::salvage_swing(tool, roll(), budget - used);
        if (budget - used <= 0) { toast(peer_id, "Stripped bare. Nothing left worth taking."); return; }
        used += s.cost;
        T.dirty = true;
        for (const auto& st : s.got) give(scene, st.id, st.count, drop);
        if (s.part_back && !defs.empty() && T.part_item_def) {
            const uint8_t* pd = defs[size_t(roll() % defs.size())];
            std::string pid = T.def_ids[pd];
            if (pid != "vehicle_editor_add_component" && !T.def_is_part.empty()) {
                give(scene, pid, 1, drop);   // no crafted grade: it rolls a found grade and comes pre-worn once fitted
                toast(peer_id, "Pulled a " + name_of(pid) + " loose (well used).");
            }
        }
        threatglue::noise_of_tool(scene, tool, at, s.noise);   // heats a base, or wild noise
        if (used >= budget) toast(peer_id, "That's the last of it: this wreck is stripped.");
    }
}

void hk_melee(uint8_t* self, uint8_t* server, uint8_t* scene, uint8_t* actor, const int32_t* arg, bool* out) {
    reinterpret_cast<melee_t>(h_melee.original)(self, server, scene, actor, arg, out);
    if (!g_ready || g_stop || !T.loaded || !T.defs_scanned || scene != T.scene || !actor || !self || !raycast || !get_group || !view_transform) return;
    APOC_TRY { gather(self, scene, actor); } APOC_EXCEPT { log(2, "APOC_SWING ok=0 reason=native_exception"); }
}

// Found material stacks are small (Nate: grindy, hauled). The ammo box fill would be the stack size.
void hk_ammo_init(uint8_t* item) {
    reinterpret_cast<ammo_box_init_t>(h_ammo_init.original)(item);
    if (!g_ready || g_stop || !item || !anymaker::readable(item, off::ammo_count + 32)) return;
    const uint8_t* def = rd<const uint8_t*>(item, off::item_world_definition);
    if (!def || !anymaker::readable(def, 64)) return;
    std::string id = read_string(def + off::item_id);
    if (id.rfind("apoc_", 0) != 0) return;
    const L::Material* m = L::material(id);
    if (!m) return;
    int32_t n = 1 + int32_t(L::mix(uintptr_t(item) ^ GetTickCount64()) % uint64_t(std::max(1, m->stack / 4)));
    set_count(item, off::ammo_count, n);
}

// Bunker rooms: extra loot on top of the game's (bunker-only materials and blueprints), about 1 in 15 a richer cache.
void hk_loot(uint8_t* tile, uint8_t* scene, const Mat34* at, const int32_t* level) {
    reinterpret_cast<generate_loot_t>(h_loot.original)(tile, scene, at, level);
    if (!g_ready || g_stop || !T.loaded || !T.defs_scanned || scene != T.scene || !at || !T.world.overhaul) return;
    APOC_TRY {
        uint64_t r = roll();
        int depth = level ? std::max(0, *level) : 0;
        bool cache = L::unit(L::mix(r ^ 11)) < 1.0 / 15;   // a rare richer spot (the real vaults: APOC_VAULT, hk_populate)
        Vec3 p{at->t[0], at->t[1] + 0.6, at->t[2]};
        int n = 0;
        for (const auto& st : L::bunker_bonus(r, depth, cache)) n += give(scene, st.id, st.count, p);
        static int logs = 10;
        if (logs-- > 0 && n) log(0, "APOC_BUNKER depth=%d cache=%d items=%d at=(%.0f, %.0f, %.0f)", depth, cache ? 1 : 0, n, p.x, p.y, p.z);
    } APOC_EXCEPT { log(2, "APOC_BUNKER ok=0 reason=native_exception"); }
}


// Bunker layers (APOC_VAULT, APOC_BOSSES). After the game fills a bunker layer (server_scene.dungeon.populate, once
// per layer as it first streams in): extra zombies (harder layers), the end layer's vault, and, only while
// L::kBossesEnabled (no boss zombie definitions exist before that), this layer's bosses from L::boss_plan: the final
// boss in the room whose tile has the button_destruct entity, the minis in random other rooms with creature spots.
// Layers already populated in a save are not populated again, so a bunker already visited keeps no bosses (likely).
// Abilities (plating, summon, enrage...) are phase 2, after approval.
Mat34 compose(const Mat34& a, const Mat34& b) {
    auto rot = [&](const double v[3], double out[3]) { for (int i = 0; i < 3; ++i) out[i] = a.v0[i] * v[0] + a.v1[i] * v[1] + a.v2[i] * v[2]; };
    Mat34 r{};
    rot(b.v0, r.v0); rot(b.v1, r.v1); rot(b.v2, r.v2); rot(b.t, r.t);
    for (int i = 0; i < 3; ++i) r.t[i] += a.t[i];
    return r;
}
struct BossRoom { uint8_t* tile = nullptr; const uint8_t* def = nullptr; bool button = false; };
bool tiledef_has_entity(const uint8_t* def, const char* type) {
    if (!anymaker::readable(def + off::tiledef_entities, sizeof(anymaker::gc_vector_raw))) return false;
    anymaker::gc_vector_raw v; std::memcpy(&v, def + off::tiledef_entities, sizeof v);
    if (v.count <= 0 || v.count > 256 || v.element_size != 144 || !v.buffer || v.capacity < v.count || !anymaker::readable(v.buffer, size_t(v.capacity) * 144)) return false;
    for (int32_t i = 0; i < v.count; ++i) {
        const uint8_t* e = v.buffer + size_t((int64_t(v.offset) + i) % v.capacity) * 144;
        if (read_string(e + off::tiledef_entity_type) == type) return true;
    }
    return false;
}
// The world transform of a room's creature spot `k` (round robin over the tile definition's spots; the tile's own
// origin, 1 m up, when it has none).
Mat34 room_spot(uint8_t* dungeon, const BossRoom& room, int k) {
    anymaker::gc_vector_raw spots; std::memcpy(&spots, room.def + off::tiledef_creatures, sizeof spots);
    Mat34 local{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0, 1, 0}};
    if (spots.count > 0 && spots.element_size == 96 && spots.buffer && spots.capacity >= spots.count && anymaker::readable(spots.buffer, size_t(spots.capacity) * 96)) {
        int i = ((k % spots.count) + spots.count) % spots.count;
        std::memcpy(&local, spots.buffer + size_t((int64_t(spots.offset) + i) % spots.capacity) * 96, sizeof local);
    }
    Mat34 d, t;
    std::memcpy(&d, dungeon + off::dungeon_transform, sizeof d);
    std::memcpy(&t, room.tile + off::tile_transform, sizeof t);
    Mat34 at = compose(compose(d, t), local);
    at.t[1] += 0.3;
    return at;
}
int room_spot_count(const BossRoom& room) {
    anymaker::gc_vector_raw spots; std::memcpy(&spots, room.def + off::tiledef_creatures, sizeof spots);
    return spots.count > 0 && spots.count < 4096 ? spots.count : 0;
}
uint8_t* spawn_kind(uint8_t* scene, uint8_t* dungeon, const BossRoom& room, int spot, const char* id) {
    const uint8_t* def = find_zombie_def(scene + off::server_zombie_defs, id);
    if (!def || !create_zombie || !room.tile || !room.def) return nullptr;
    Mat34 at = room_spot(dungeon, room, spot);
    uint8_t* z = nullptr;
    create_zombie(&z, scene + off::server_actors, scene, def, &at);
    return z;
}
bool boss_spawn(uint8_t* scene, uint8_t* dungeon, const BossRoom& room, const L::BossDef& b, int completed) {
    uint8_t* z = spawn_kind(scene, dungeon, room, 0, b.id);
    Mat34 at = room.tile && room.def ? room_spot(dungeon, room, 0) : Mat34{};
    log(z ? 0 : 1, "APOC_BOSS spawned=%d id=%s progress=%.2f at=(%.0f, %.0f, %.0f)", z ? 1 : 0, b.id, L::boss_progress(completed), at.t[0], at.t[1], at.t[2]);
    return z != nullptr;
}
// The rooms of one layer that have creature spots (or the self-destruct button); `button` its index or -1.
std::vector<BossRoom> layer_rooms(uint8_t* dungeon, int layer, int& button) {
    std::vector<BossRoom> rooms;
    button = -1;
    vehicle_reads::for_each_ref(dungeon + off::dungeon_tiles, 4096, [&](uint8_t* tile) {
        if (!anymaker::readable(tile, 320) || rd<int32_t>(tile, off::tile_layer) != layer) return true;
        const uint8_t* def = rd<const uint8_t*>(tile, off::tile_definition);
        if (!def || !anymaker::readable(def, 592)) return true;
        BossRoom r{tile, def, tiledef_has_entity(def, "button_destruct")};
        anymaker::gc_vector_raw spots; std::memcpy(&spots, def + off::tiledef_creatures, sizeof spots);
        if (r.button) button = int(rooms.size());
        if (r.button || spots.count > 0) rooms.push_back(r);
        return true;
    });
    return rooms;
}
void boss_populate(uint8_t* dungeon, uint8_t* scene, int bunker, int layer, int layer_count, int completed, uint64_t seed,
                   const std::vector<BossRoom>& rooms, int button) {
    L::BossPlan plan = L::boss_plan(seed, layer_count);
    if (layer != plan.final_layer && layer != plan.mini_a_layer && layer != plan.mini_b_layer) return;
    int final_room = -1, a_room = -1;
    if (layer == plan.final_layer) {
        final_room = button >= 0 ? button : int(rooms.size()) - 1;
        if (const L::BossDef* f = L::bunker_boss(bunker, L::BossRole::Final)) boss_spawn(scene, dungeon, rooms[final_room], *f, completed);
    }
    if (layer == plan.mini_a_layer) {
        a_room = L::boss_pick_room(seed ^ 0xA, int(rooms.size()), std::max(final_room, button));
        if (const L::BossDef* m = L::bunker_boss(bunker, L::BossRole::MiniA); m && a_room >= 0) boss_spawn(scene, dungeon, rooms[a_room], *m, completed);
    }
    if (layer == plan.mini_b_layer) {
        int room = L::boss_pick_room(seed ^ 0xB, int(rooms.size()), std::max(final_room, button), a_room);
        if (const L::BossDef* m = L::bunker_boss(bunker, L::BossRole::MiniB); m && room >= 0) boss_spawn(scene, dungeon, rooms[room], *m, completed);
    }
    log(0, "APOC_BOSS bunker=%d layer=%d/%d rooms=%d button_room=%d plan=(a=%d b=%d final=%d)", bunker, layer, layer_count, int(rooms.size()), button,
        plan.mini_a_layer, plan.mini_b_layer, plan.final_layer);
}
// APOC_VAULT harder layers: extra zombies from kZombies, spread over the layer's rooms' creature spots.
void layer_extras(uint8_t* dungeon, uint8_t* scene, int bunker, int layer, int layer_count, int completed, uint64_t seed, const std::vector<BossRoom>& rooms) {
    int want = L::layer_extra_zombies(layer, layer_count, bunker, completed), made = 0;
    for (int i = 0; i < want && !rooms.empty(); ++i) {
        uint64_t r = L::mix(seed ^ (uint64_t(layer) << 32) ^ uint64_t(i + 1));
        const BossRoom& room = rooms[size_t(r % rooms.size())];
        const auto& z = L::kZombies[L::layer_zombie_pick(r, layer, layer_count, bunker)];
        if (spawn_kind(scene, dungeon, room, int((r >> 20) % 64) + 1, z.id)) ++made;
    }
    log(made == want ? 0 : 1, "APOC_VAULT harder bunker=%d layer=%d/%d extra=%d/%d rooms=%d", bunker, layer, layer_count, made, want, int(rooms.size()));
}
// APOC_VAULT: the end layer gets its vault once per bunker: the strongbox on a creature spot of a seeded room
// other than the self-destruct room, and its sentry beside it. Recorded in the world file first (once only).
void vault_place(uint8_t* dungeon, uint8_t* scene, int bunker, uint64_t seed, const std::vector<BossRoom>& rooms, int button) {
    L::VaultState& v = T.world.vaults[bunker];
    if (v.state != L::kVaultNone) { log(0, "APOC_VAULT bunker=%d already state=%d key=%d", bunker, v.state, v.key ? 1 : 0); return; }
    int r = L::vault_pick_room(seed, int(rooms.size()), button);
    if (r < 0) { log(1, "APOC_VAULT bunker=%d placed=0 reason=no_rooms", bunker); return; }
    const BossRoom& room = rooms[size_t(r)];
    int spots = room_spot_count(room);
    Mat34 at = room_spot(dungeon, room, spots > 1 ? spots - 1 : 0);
    Vec3 p{at.t[0], at.t[1] + 0.3, at.t[2]};
    int n = give(scene, L::kVaultCases[bunker], 1, p);
    if (n <= 0) { log(1, "APOC_VAULT bunker=%d placed=0 reason=no_strongbox_item", bunker); return; }
    v.state = L::kVaultSealed; v.x = p.x; v.y = p.y; v.z = p.z;
    T.dirty = true;
    uint8_t* guard = spawn_kind(scene, dungeon, room, 0, L::kVaultGuards[bunker].id);
    log(0, "APOC_VAULT bunker=%d placed=1 room=%d/%d button_room=%d sentry=%d key_from=%s at=(%.0f, %.0f, %.0f)", bunker, r, int(rooms.size()), button, guard ? 1 : 0,
        L::vault_key_carrier(bunker, L::kBossesEnabled), p.x, p.y, p.z);
}
void bunker_populate(uint8_t* dungeon, uint8_t* scene, int dungeon_id, int layer) {
    anymaker::gc_vector_raw layers; std::memcpy(&layers, dungeon + off::dungeon_layers, sizeof layers);
    if (layers.count <= 0 || layers.count > 64 || layer < 0 || layer >= layers.count) return;
    int bunker = L::bunker_index(dungeon_id);
    int completed = std::max(0, rd<int32_t>(scene + off::server_dungeons, off::dungeons_completed));
    uint64_t seed = L::mix(uint64_t(uint32_t(rd<int32_t>(scene, off::server_world_seed))) * 31 + uint64_t(bunker) + 1);
    int button = -1;
    std::vector<BossRoom> rooms = layer_rooms(dungeon, layer, button);
    if (rooms.empty()) { log(1, "APOC_VAULT bunker=%d layer=%d rooms=0", bunker, layer); return; }
    layer_extras(dungeon, scene, bunker, layer, layers.count, completed, seed, rooms);
    if (layer == layers.count - 1) vault_place(dungeon, scene, bunker, seed, rooms, button);
    if (L::kBossesEnabled) boss_populate(dungeon, scene, bunker, layer, layers.count, completed, seed, rooms, button);
}
// Bunker layers (APOC_VAULT, and APOC_BOSSES while L::kBossesEnabled): after the game fills a layer
// (server_scene.dungeon.populate, once per layer as it first streams in) add the harder layer's extra zombies, the
// end layer's vault, and the bosses. Layers already populated in a save are not populated again (likely), so a
// bunker whose end layer was visited before this build gets no vault.
void hk_populate(uint8_t* dungeon, uint8_t* scene, const int32_t* dungeon_id, const int32_t* layer) {
    reinterpret_cast<dungeon_populate_t>(h_populate.original)(dungeon, scene, dungeon_id, layer);
    if (!g_ready || g_stop || !T.loaded || !T.defs_scanned || scene != T.scene || !dungeon || !layer || !T.world.overhaul) return;
    APOC_TRY { bunker_populate(dungeon, scene, dungeon_id ? *dungeon_id : 0, *layer); } APOC_EXCEPT { log(2, "APOC_VAULT ok=0 reason=native_exception"); }
}

// APOC_VAULT deaths: server_scene.actor_zombie.damage (AnyCareer hooks the same call; the hooks chain), a death when
// a hit takes the zombie's blood from above zero to zero (AnyCareer's kill test). The key carrier drops its bunker's
// vault key (once), a boss its kBosses drops (APOC_BOSSES, while L::kBossesEnabled).
double zombie_blood(const uint8_t* z) { return z && anymaker::readable(z + off::actor_blood, 8) ? rd<double>(z, off::actor_blood) : 0; }
void on_zombie_death(uint8_t* zombie, uint8_t* scene) {
    if (!anymaker::readable(zombie, off::zombie_definition + 8) || !anymaker::readable(zombie + off::server_actor_position, sizeof(Vec3))) return;
    const uint8_t* def = rd<const uint8_t*>(zombie, off::zombie_definition);
    if (!def || !anymaker::readable(def, 32)) return;
    std::string id = read_string(def);
    if (id.rfind("apoc_", 0) != 0) return;
    Vec3 at = rd<Vec3>(zombie, off::server_actor_position);
    at.y += 0.6;
    int b = L::vault_key_of_death(id, L::kBossesEnabled);
    if (b >= 0) {
        L::VaultState& v = T.world.vaults[b];
        if (!v.key && v.state != L::kVaultOpened) {
            int n = give(scene, L::kVaultKeys[b], 1, at);
            if (n > 0) { v.key = true; T.dirty = true; }
            log(n > 0 ? 0 : 1, "APOC_VAULT key bunker=%d from=%s dropped=%d at=(%.0f, %.0f, %.0f)", b, id.c_str(), n, at.x, at.y, at.z);
        }
    }
    if (L::kBossesEnabled)
        if (const L::BossDef* bd = L::boss(id)) {
            int n = 0;
            for (const auto& d : bd->drops) if (d.id) n += give(scene, d.id, L::boss_drop_count(d, roll()), at);
            log(0, "APOC_BOSS died id=%s drops=%d at=(%.0f, %.0f, %.0f)", id.c_str(), n, at.x, at.y, at.z);
        }
}
void hk_zombie_damage(uint8_t* zombie, uint8_t* scene, const double* amount, const double* extra, const uint8_t* src) {
    bool watch = zombie && scene && !g_stop && g_ready && T.loaded && T.defs_scanned && scene == T.scene;
    double before = watch ? zombie_blood(zombie) : 0;
    reinterpret_cast<zombie_damage_t>(h_zombie_damage.original)(zombie, scene, amount, extra, src);
    if (!watch || before <= 0) return;
    APOC_TRY { if (zombie_blood(zombie) <= 0) on_zombie_death(zombie, scene); } APOC_EXCEPT { log(2, "APOC_VAULT death ok=0 reason=native_exception"); }
}

// ================================================================== felled trees (vegetation hooks, every PC)
// Trees are not replicated: the server and every client read a tile's vegetation positions from the game's own
// data/tiles/vegetation files (environment_tile.load_vegetation) and build each tree from that list (the server
// a physics object per position, clients the same plus the render instances). After the game fills the list we
// sink each felled tree's position 500 m underground, so it is built out of sight and out of reach; the list is
// re-read every time the tile loads, so a regrown tree comes back by itself. A tree standing in a tile already
// loaded is taken out at once by the instant removal (server_remove_tree on the host, treefx on every PC).
void hide_felled(uint8_t* tile, bool server) {
    if (!survival_mode()) return;   // creative and sandbox worlds keep every tree
    std::vector<L::Spot> felled;
    { std::lock_guard lock(g_felled_mutex); if (!g_felled_known || g_felled.empty()) return; felled = g_felled; }
    if (!anymaker::readable(tile, off::tile_grid_position + 12)) return;
    auto* v = reinterpret_cast<anymaker::gc_vector_raw*>(tile + off::tile_vegetation_positions);
    if (v->element_size != sizeof(Vec3) || v->count <= 0 || v->count > 500000 || v->capacity < v->count || !v->buffer ||
        !anymaker::readable(v->buffer, size_t(v->capacity) * sizeof(Vec3)))
        return;
    std::vector<L::Spot> pos;
    pos.reserve(size_t(v->count));
    double lo_x = 1e300, lo_z = 1e300, hi_x = -1e300, hi_z = -1e300;
    for (int32_t i = 0; i < v->count; ++i) {
        Vec3* p = v->at<Vec3>(i);
        pos.push_back({p ? p->x : 1e300, p ? p->z : 1e300});
        if (p) { lo_x = std::min(lo_x, p->x); hi_x = std::max(hi_x, p->x); lo_z = std::min(lo_z, p->z); hi_z = std::max(hi_z, p->z); }
    }
    std::vector<L::Spot> here;
    for (const auto& f : felled) if (f.x > lo_x - 3 && f.x < hi_x + 3 && f.z > lo_z - 3 && f.z < hi_z + 3) here.push_back(f);
    std::vector<int> hits = here.empty() ? std::vector<int>{} : L::felled_hits(pos, here);
    for (int i : hits) if (Vec3* p = v->at<Vec3>(i)) p->y -= 500;
    static std::atomic<int> logs{0};
    int n = logs++;
    if (n < 8 || (!hits.empty() && n < 200)) {
        int32_t gx = rd<int32_t>(tile, off::tile_grid_position), gz = rd<int32_t>(tile, off::tile_grid_position + 8);
        log(0, "APOC_TREE tile=%s grid=(%d, %d) positions=%d span=(%.0f..%.0f, %.0f..%.0f) felled_near=%d hidden=%d", server ? "server" : "client", gx, gz, int(v->count), lo_x,
            hi_x, lo_z, hi_z, int(here.size()), int(hits.size()));
    }
}
void hk_veg_server(uint8_t* tile) {
    reinterpret_cast<load_vegetation_t>(h_veg_server.original)(tile);
    if (!g_ready || g_stop || !tile) return;
    APOC_TRY { hide_felled(tile, true); } APOC_EXCEPT { log(2, "APOC_TREE ok=0 side=server reason=native_exception"); }
}
void hk_veg_client(uint8_t* tile) {
    reinterpret_cast<load_vegetation_t>(h_veg_client.original)(tile);
    if (!g_ready || g_stop || !tile) return;
    APOC_TRY { hide_felled(tile, false); } APOC_EXCEPT { log(2, "APOC_TREE ok=0 side=client reason=native_exception"); }
}

// ================================================================== co-op (host side)
steam_messages::Line g_line;
std::mutex g_net_mutex;
struct RosterEntry { int32_t peer_id; uint64_t steam; };
std::vector<RosterEntry> remote_players() {
    static AnySessionPlayersV1 buffer;   // about 21 KB
    std::vector<RosterEntry> out;
    buffer = AnySessionPlayersV1{};
    uint32_t flags = 0;
    if (!host.copy_players || !host.copy_players(&buffer, &flags)) return out;
    for (uint32_t i = 0; i < buffer.count && i < ANYAPI_PLAYERS_CAPACITY; ++i) {
        const auto& p = buffer.players[i];
        if ((p.valid_fields & PLAYER_LOCAL) || !(p.valid_fields & PLAYER_STEAM_ID)) continue;
        char id[33]{};
        std::memcpy(id, p.steam_id, std::min(sizeof id - 1, sizeof p.steam_id));
        uint64_t steam = std::strtoull(id, nullptr, 10);
        if (steam) out.push_back({p.peer_id, steam});
    }
    return out;
}
struct Joiner { uint64_t steam = 0; int32_t peer_id = -1; bool open = false; double last = 0, sent = 0; int asked = 0; double window = 0; L::Request menu; double felled_at = -100; };
std::vector<Joiner> g_joiners;

void net_host_tick(uint8_t* scene) {
    double now = seconds_now();
    static std::vector<RosterEntry> roster;
    static double roster_at = 0;
    if (now - roster_at >= 0.5) { roster_at = now; roster = remote_players(); }
    if (roster.empty()) { g_joiners.clear(); return; }
    static std::vector<uint8_t> in(L::kMaxMessage);
    std::vector<std::pair<int32_t, L::Request>> asked;
    {
        std::lock_guard lock(g_net_mutex);
        if (!g_line.ready(L::kChannel)) return;
        for (int i = 0; i < 32; ++i) {
            uint32_t size = 0; uint64_t sender = 0;
            int got = g_line.receive(in.data(), uint32_t(in.size()), size, sender);
            if (got <= 0) break;
            const RosterEntry* from = nullptr;
            for (const auto& r : roster) if (sender && r.steam == sender) from = &r;
            L::Request q;
            if (!from || size > in.size() || !L::decode_request(std::string(reinterpret_cast<char*>(in.data()), size), q)) continue;
            Joiner* j = nullptr;
            for (auto& x : g_joiners) if (x.steam == sender) j = &x;
            if (!j) { g_joiners.push_back({}); j = &g_joiners.back(); j->steam = sender; log(0, "APOC_COOP joiner peer=%d", from->peer_id); }
            if (now - j->window > 1) { j->window = now; j->asked = 0; }
            if (++j->asked > 12) continue;   // a flood: drop it
            j->peer_id = from->peer_id; j->open = q.open; j->last = now; j->menu = q;
            if (q.act != L::Act::None) { asked.push_back({from->peer_id, q}); j->sent = 0; }
        }
    }
    std::erase_if(g_joiners, [&](const Joiner& j) { return now - j.last > 5; });
    for (const auto& [peer_id, q] : asked) { log(0, "APOC_COOP act=%d peer=%d a=%d b=%d", int(q.act), peer_id, q.a, q.b); run_request(scene, peer_id, q); }
    if (g_felled_push.exchange(false)) for (auto& j : g_joiners) j.felled_at = -100;   // a tree just fell: tell everyone now
    for (auto& j : g_joiners) {
        if (now - j.sent < 0.5) continue;
        uint8_t* peer = peer_of(scene, j.peer_id);
        if (!peer) continue;
        L::Screen sc = build_screen(scene, peer, j.peer_id, j.open, j.menu.yaw, &j.menu);
        if (now - j.felled_at > 10) {   // felled trees near him, for his vegetation hook (tiles he loads later)
            j.felled_at = now;
            Vec3 at = peer_pos(peer);
            sc.has_felled = true;
            sc.felled = L::nearest_spots(L::felled_spots(T.world, T.clock.days), at.x, at.z, 600);
        }
        std::string bytes = L::encode_screen(sc);
        j.sent = now;
        if (bytes.size() > L::kMaxMessage) continue;
        std::lock_guard lock(g_net_mutex);
        g_line.send(j.steam, bytes.data(), uint32_t(bytes.size()));
    }
}

// ================================================================== the server tick (host)
void host_tick(uint8_t* scene) {
    if (scene != T.scene || !T.loaded) { if (T.loaded && T.dirty) save_world(); load_world(scene); }
    if (!T.defs_scanned) {
        scan_definitions(scene);
        apply_loot_weights();
        apply_body_rates();
        T.last_second = seconds_now();
    }
    double now = seconds_now();
    std::deque<Pending> work;
    { std::lock_guard lock(g_queue_mutex); work.swap(g_queue); }
    for (const auto& w : work) if (now - w.posted < 3) run_request(scene, w.peer_id, w.req);
    if (now - T.last_second >= 1.0) {
        double dt = std::min(5.0, now - T.last_second);
        T.last_second = now;
        AnyWorldTimeSnapshotV1 time;
        bool timed = world_time && world_time->copy(&time);
        if (timed) T.clock.step(time.cycle_factor);
        double day_now = T.clock.now();
        double days = T.last_day_now >= 0 && day_now > T.last_day_now ? day_now - T.last_day_now : 0;
        waterglue::second(scene, dt, days, timed ? time.cycle_factor : -1);   // APOC_WATER: rain at catchers and planters
        if (days > 0) {
            for (auto& [key, plot] : T.world.plots) L::plot_tick(plot, days, waterglue::raining_at_key(key));
            T.dirty = true;
        }
        T.last_day_now = day_now;
        scan_world(scene, dt);
        burn_fuel(scene, dt);
        threatglue::second(scene, dt);   // noise heat per base, hordes, raiders
        finish_jobs(scene);
        if (T.dirty && now - T.last_save > 30) { T.last_save = now; save_world(); }
    }
    if (now - T.felled_shared > 2) {   // the host's own vegetation hooks (server and client tiles)
        T.felled_shared = now;
        std::lock_guard lock(g_felled_mutex);
        set_felled_locked(L::felled_spots(T.world, T.clock.days));
    }
    steamglue::tick(scene);   // every tick: the steam parts' contents and crankshafts
    waterglue::tick(scene);   // every tick: rain into the catchers, the wells' pumps and shafts
    drillglue::tick(scene);   // every tick: the drill heads' shafts, cuts and deliveries (APOC_DRILL)
    doom_props(scene);
    static double built = 0;
    if (now - built >= (g_host_open ? 0.25 : 0.3)) {
        built = now;
        if (uint8_t* peer = peer_of(scene, -1)) {
            L::Request menu; menu.panel = g_host_panel; menu.pa = g_host_pa; menu.pb = g_host_pb;
            L::Screen s = build_screen(scene, peer, -1, g_host_open, g_host_yaw, &menu);
            std::lock_guard lock(g_screen_mutex);
            g_host_screen = std::move(s);
        }
    }
    net_host_tick(scene);
}
void run_host_tick(uint8_t* scene) {
    APOC_TRY { host_tick(scene); } APOC_EXCEPT { log(2, "APOC_TICK ok=0 reason=native_exception"); }
}
void hk_tick(uint8_t* scene, uint8_t* server) {
    // A new world: read our world file before the game's tick loads its first tiles (felled trees to hide).
    if (scene && g_ready && !g_stop && survival_mode() && (scene != T.scene || !T.loaded)) {
        APOC_TRY { if (T.loaded && T.dirty) save_world(); load_world(scene); } APOC_EXCEPT { log(2, "APOC_TICK ok=0 reason=native_exception_loading"); }
    }
    reinterpret_cast<tick_t>(h_tick.original)(scene, server);
    if (scene && g_ready && !g_stop && survival_mode()) { g_last_tick = GetTickCount64(); g_tick_server = server; run_host_tick(scene); }
}

// ================================================================== the Workshop screen (render and input threads)
std::mutex g_ui_mutex;
bool g_open = false;
int g_tab = 0, g_cursor = 0, g_first = 0;
float g_mouse_x = 0, g_mouse_y = 0, g_frame_w = 1920, g_frame_h = 1080;
enum class Hit { tab, row, button, close };
struct Area { float x, y, w, h; Hit kind; int index; bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; } };
std::vector<Area> g_areas;
L::Screen g_remote;
double g_remote_at = 0;
uint64_t g_host_steam = 0;
float g_yaw = 0;
bool g_have_pos = false;
double g_pos_x = 0, g_pos_z = 0;
std::string g_last_status;
double g_status_until = 0;
bool g_panel_on = false;                 // the open screen is a part's own menu (g_pa, g_pb), not the Workshop
int32_t g_pa = 0, g_pb = 0;
std::string g_panel_name;

bool hosting() { return GetTickCount64() - g_last_tick < 2000; }
bool remote_fresh() { return g_remote_at > 0 && seconds_now() - g_remote_at < 3; }
L::Screen screen_now() {
    if (hosting()) { std::lock_guard lock(g_screen_mutex); return g_host_screen; }
    if (remote_fresh()) return g_remote;
    return L::Screen{};
}
// What the open screen shows: until the host's next screen matches what was opened (menu or Workshop), a blank one.
L::Screen shown_screen() {
    L::Screen s = screen_now();
    if (!g_open || s.panel == g_panel_on) return s;
    L::Screen w;
    w.title = g_panel_on ? g_panel_name : "Workshop";
    w.status = s.status; w.target = s.target; w.ta = s.ta; w.tb = s.tb;
    return w;
}
uint32_t use_key() {
    uint32_t k = controls && use_action ? controls->key(use_action) : uint32_t('E');
    return k;
}
std::wstring use_key_name() {
    char name[32]{};
    if (controls && use_action && controls->key_name && controls->key_name(use_action, name, sizeof name) && name[0]) return wide(name);
    return L"E";
}

void joiner_send(const L::Request& r) {
    std::string bytes = L::encode_request(r);
    std::lock_guard lock(g_net_mutex);
    if (g_host_steam && g_line.ready(L::kChannel)) g_line.send(g_host_steam, bytes.data(), uint32_t(bytes.size()));
}
void net_joiner_tick() {
    double now = seconds_now();
    static double roster_at = 0, polled = 0;
    if (now - roster_at >= 0.5) {
        roster_at = now;
        uint64_t best = 0; int32_t lowest = INT32_MAX;
        for (const auto& r : remote_players()) if (r.peer_id < lowest) { lowest = r.peer_id; best = r.steam; }
        if (best != g_host_steam) {
            g_host_steam = best; g_remote_at = 0; log(0, "APOC_COOP host_found=%d", best ? 1 : 0);
            std::lock_guard lock(g_felled_mutex);
            g_felled.clear(); g_felled_known = false; ++g_felled_gen;
        }
    }
    if (!g_host_steam) return;
    if (now - polled >= 0.5) {
        polled = now;
        L::Request poll; poll.open = g_open; poll.yaw = g_yaw; poll.panel = g_open && g_panel_on; poll.pa = poll.panel ? g_pa : 0; poll.pb = poll.panel ? g_pb : 0;
        joiner_send(poll);
    }
    static std::vector<uint8_t> buffer(L::kMaxMessage);
    std::lock_guard lock(g_net_mutex);
    for (int i = 0; i < 8; ++i) {
        uint32_t size = 0; uint64_t sender = 0;
        int got = g_line.receive(buffer.data(), uint32_t(buffer.size()), size, sender);
        if (got <= 0) break;
        L::Screen s;
        if (sender != g_host_steam || size > buffer.size() || !L::decode_screen(std::string(reinterpret_cast<char*>(buffer.data()), size), s)) continue;
        if (!g_remote_at) log(0, "APOC_COOP host_screen=1 bytes=%u", size);
        if (s.has_felled) {
            static int logs = 3;
            if (logs-- > 0) log(0, "APOC_TREE felled_from_host=%d", int(s.felled.size()));
            std::lock_guard felled_lock(g_felled_mutex);
            set_felled_locked(s.felled);
        }
        g_remote = std::move(s);
        g_remote_at = now;
    }
}

void post(const L::Row& r) {
    if (!r.enabled || r.act == L::Act::None) return;
    L::Request q; q.act = r.act; q.a = r.a; q.b = r.b; q.open = true; q.yaw = g_yaw; q.panel = g_panel_on; q.pa = g_panel_on ? g_pa : 0; q.pb = g_panel_on ? g_pb : 0;
    if (!hosting()) { joiner_send(q); return; }
    std::lock_guard lock(g_queue_mutex);
    if (g_queue.size() < 8) g_queue.push_back({q, -1, seconds_now()});
}

void close_screen() { g_open = false; g_host_open = false; g_panel_on = false; g_host_panel = false; g_areas.clear(); host.capture_input(0); }
void centre_pointer();
// Opens a part's own menu (the use key while looking at it) or the Workshop.
void open_screen(bool panel, const L::Screen& s) {
    g_open = true; g_host_open = hosting(); g_cursor = 0; g_first = 0; g_tab = 0;
    g_panel_on = panel; g_pa = panel ? s.ta : 0; g_pb = panel ? s.tb : 0; g_panel_name = panel ? s.target : "";
    g_host_pa = g_pa; g_host_pb = g_pb; g_host_panel = panel;
    host.capture_input(1);
    centre_pointer();
    static int logs = 10;
    if (logs-- > 0) log(0, "APOC_BENCH open=%s part=%s v=%d c=%d host=%d", panel ? "menu" : "workshop", g_panel_name.c_str(), g_pa, g_pb, g_host_open ? 1 : 0);
}
void mouse_to_frame(int32_t cx, int32_t cy) {
    RECT r{}; HWND window = GetForegroundWindow(); DWORD pid = 0;
    if (window) GetWindowThreadProcessId(window, &pid);
    if (pid == GetCurrentProcessId() && GetClientRect(window, &r) && r.right > 0 && r.bottom > 0) {
        g_mouse_x = float(cx) * g_frame_w / float(r.right); g_mouse_y = float(cy) * g_frame_h / float(r.bottom);
    } else { g_mouse_x = float(cx); g_mouse_y = float(cy); }
}
void centre_pointer() {
    RECT r{}; POINT p{}; HWND window = GetForegroundWindow(); DWORD pid = 0;
    if (window) GetWindowThreadProcessId(window, &pid);
    if (pid == GetCurrentProcessId() && GetClientRect(window, &r)) { p.x = r.right / 2; p.y = r.bottom / 2; if (ClientToScreen(window, &p)) SetCursorPos(p.x, p.y); }
    g_mouse_x = g_frame_w / 2; g_mouse_y = g_frame_h / 2;
}
void box(float x, float y, float w, float h, uint32_t color, float radius = 0) {
    AnyGpuCommandV1 c; c.kind = ANY_GPU_ROUND_RECT; c.rect[0] = x; c.rect[1] = y; c.rect[2] = w; c.rect[3] = h; c.color = color; c.radius = radius;
    gpu->emit(&c);
}
void text(float x, float y, float w, float h, const std::wstring& s, float size, uint32_t color, uint32_t flags = ANY_GPU_NOWRAP | ANY_GPU_VCENTER) {
    if (s.empty()) return;
    AnyGpuCommandV1 c; c.kind = ANY_GPU_TEXT; c.rect[0] = x; c.rect[1] = y; c.rect[2] = w; c.rect[3] = h; c.font_size = size; c.color = color; c.flags = flags;
    c.text = s.c_str(); c.text_length = uint32_t(s.size());
    gpu->emit(&c);
}
std::wstring key_name() {
    char name[32]{};
    if (controls && workshop_action && controls->key_name && controls->key_name(workshop_action, name, sizeof name) && name[0]) return wide(name);
    return L"K";
}
const std::vector<L::Row>* rows_of(const L::Screen& s) { return g_tab >= 0 && g_tab < int(s.tabs.size()) ? &s.tabs[size_t(g_tab)].rows : nullptr; }

void draw_screen(const AnyFrameV1* f, const L::Screen& s) {
    float w = std::min(820.f, float(f->width) - 32), h = std::min(660.f, float(f->height) - 32);
    float x = (float(f->width) - w) / 2, y = (float(f->height) - h) / 2;
    g_areas.clear();
    box(x, y, w, h, 0xf0161a1d, 8);
    float cx = x + w - 44, cy = y + 14;
    box(cx, cy, 30, 30, Area{cx, cy, 30, 30, Hit::close, 0}.contains(g_mouse_x, g_mouse_y) ? 0xffa54040 : 0xff2a2e35, 5);
    text(cx, cy, 30, 30, L"X", 15, 0xfff5f7fa, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_CENTER | ANY_GPU_BOLD);
    g_areas.push_back({cx, cy, 30, 30, Hit::close, 0});
    text(x + 20, y + 14, w - 80, 30, wide(s.title.empty() ? "Workshop" : s.title), 20, 0xffe8c66a, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_BOLD);
    g_tab = s.tabs.empty() ? 0 : std::clamp(g_tab, 0, int(s.tabs.size()) - 1);
    float tw = std::min(110.f, (w - 40) / float(std::max<size_t>(1, s.tabs.size())) - 6);
    for (int i = 0; i < int(s.tabs.size()); ++i) {
        float tx = x + 20 + float(i) * (tw + 6);
        bool hover = Area{tx, y + 56, tw, 30, Hit::tab, i}.contains(g_mouse_x, g_mouse_y);
        box(tx, y + 56, tw, 30, g_tab == i ? 0xff8a5a24 : hover ? 0xff3a3f48 : 0xff2a2e35, 5);
        g_areas.push_back({tx, y + 56, tw, 30, Hit::tab, i});
        text(tx, y + 56, tw, 30, wide(s.tabs[size_t(i)].name), 15, 0xfff5f7fa, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_CENTER);
    }
    const auto* rows = rows_of(s);
    float list_y = y + 100, row_h = 50;
    int visible = std::max(1, int((h - 100 - 84) / row_h));
    int n = rows ? int(rows->size()) : 0;
    g_cursor = n ? std::clamp(g_cursor, 0, n - 1) : 0;
    if (g_cursor < g_first) g_first = g_cursor;
    if (g_cursor >= g_first + visible) g_first = g_cursor - visible + 1;
    g_first = std::clamp(g_first, 0, std::max(0, n - visible));
    if (!rows) text(x + 20, list_y, w - 40, row_h, hosting() || remote_fresh() ? L"..." : L"Waiting for the host's AnyApocalypse...", 15, 0xffaeb7c2);
    for (int i = g_first; rows && i < n && i < g_first + visible; ++i) {
        const L::Row& r = (*rows)[size_t(i)];
        float ry = list_y + float(i - g_first) * row_h;
        if (i == g_cursor) box(x + 14, ry, w - 28, row_h - 3, 0xff3b3226, 4);
        g_areas.push_back({x + 14, ry, w - 170, row_h - 3, Hit::row, i});
        uint32_t ink = r.enabled || r.act == L::Act::None ? 0xfff5f7fa : 0xff8d949c;
        text(x + 24, ry + 2, w - 200, 24, wide(r.label), 15, ink, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_BOLD);
        text(x + 24, ry + 24, w - 200, 22, wide(r.detail), 12, 0xffaeb7c2, ANY_GPU_NOWRAP | ANY_GPU_VCENTER);
        if (r.button.empty()) continue;
        Area b{x + w - 150, ry + 6, 132, row_h - 15, Hit::button, i};
        bool hover = r.enabled && b.contains(g_mouse_x, g_mouse_y);
        box(b.x, b.y, b.w, b.h, !r.enabled ? 0xff2a2e35 : hover ? 0xff9a6a2c : 0xff7a5222, 4);
        text(b.x, b.y, b.w, b.h, wide(r.button), 14, r.enabled ? 0xfffff3c4 : 0xff7d848c, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_CENTER);
        if (r.enabled) g_areas.push_back(b);
    }
    text(x + 20, y + h - 80, w - 40, 22, wide(s.status), 15, 0xff9fd39a);
    text(x + 20, y + h - 56, w - 40, 20, wide(s.footer), 12, 0xffaeb7c2);
    text(x + 20, y + h - 34, w - 40, 20, g_panel_on ? L"Click a button (or Up/Down and Enter)   Left/Right or Tab: tabs   Wheel scrolls   " + use_key_name() + L" or Esc closes   " + key_name() + L": Workshop"
                                                   : L"Click a button (or Up/Down and Enter)   Left/Right or Tab: tabs   Wheel scrolls   Esc closes", 12, 0xffaeb7c2);
    AnyGpuPointV1 arrow[3] = {{g_mouse_x, g_mouse_y}, {g_mouse_x, g_mouse_y + 18}, {g_mouse_x + 12, g_mouse_y + 13}};
    AnyGpuCommandV1 c; c.kind = ANY_GPU_POLYGON; c.points = arrow; c.point_count = 3; c.color = 0xfff5f7fa;
    gpu->emit(&c);
    c.flags = ANY_GPU_STROKE; c.color = 0xff101214; c.stroke = 1.5f;
    gpu->emit(&c);
}

// ------------------------------------------------------------------ quarry pins on AnyMap (every PC, render thread)
// The ore field comes from the world seed, so every player works out the same quarries locally: the seed from the
// local client scene (as AnyMap's map_actors.h reads it), pins for quarries within 2 km, redone as you travel.
namespace pins {
constexpr ptrdiff_t client_scene = 0xfb0, scene_world_seed = 0x10 + 8;
std::atomic<uint8_t**> client_ref{};
const AnyMapPinsV1* api;
double looked = 0;
int32_t seed = 0;
std::vector<std::string> shown;
void clear() {
    if (api) for (const auto& id : shown) api->remove(kModId, id.c_str());
    shown.clear();
}
int32_t local_seed() {
    uint8_t** ref = client_ref.load();
    uint8_t* client = ref && anymaker::readable(ref, 16) ? ref[1] : nullptr;
    uint8_t* scene = client && anymaker::readable(client + client_scene, scene_world_seed + 4) ? client + client_scene : nullptr;
    return scene ? rd<int32_t>(scene, scene_world_seed) : 0;
}
void update(bool live, bool have_pos, double x, double z) {
    double now = seconds_now();
    if (!api && services_api && now - looked > 3) {
        looked = now;
        auto p = static_cast<const AnyMapPinsV1*>(services_api->query("anymap.pins", 1));
        if (p && p->struct_size == sizeof(*p) && p->version == 1 && p->set && p->remove) { api = p; log(0, "APOC_MAP pins=1"); }
    }
    if (!api) return;
    threatglue::apply_pins(api);   // hordes and raiders (host)
    if (!live) { if (!shown.empty()) { clear(); seed = 0; } return; }
    (void)have_pos; (void)x; (void)z;
    int32_t s = local_seed();
    if (!s || !L::land().loaded) return;
    if (s == seed) return;
    clear();
    seed = s;
    for (const auto& d : L::all_quarries(seed)) {
        AnyMapPinV1 pin;
        pin.x = d.cx; pin.z = d.cz; pin.color = 0xffd2553c;
        std::snprintf(pin.owner, sizeof pin.owner, "%s", kModId);
        std::snprintf(pin.id, sizeof pin.id, "q%lld_%lld", (long long)d.cell_x, (long long)d.cell_z);
        char ore[16];
        std::snprintf(ore, sizeof ore, "%s", L::kOreNames[int(d.ore)]);
        ore[0] = char(std::toupper((unsigned char)ore[0]));
        std::snprintf(pin.label, sizeof pin.label, "%s quarry (guarded)", ore);
        if (api->set(&pin)) shown.push_back(pin.id);
    }
    static int logs = 4;
    if (logs-- > 0) log(0, "APOC_MAP seed=%d quarry_pins=%d (whole map)", seed, int(shown.size()));
}
}  // namespace pins

// ------------------------------------------------------------------ instant tree removal, client side (every PC)
// Main thread (the draw callback, where the client scene lives): every felled spot's tree in the loaded client tiles
// is taken out at once. Its render element (the nearest within kTreeHideRadius over all loaded tiles) goes
// kTreeSunkY down, its client physics body (the nearest the same way) leaves the client physics scene, so the local
// player neither sees nor bumps into it. Runs when the felled list changes and every 3 s (tiles that finished
// building meanwhile). Trees past the imposter distance (about 200 m) are drawn from the tile's GPU instance buffer,
// which this leaves as it is: a felled tree far off can still show as a distant imposter until its tile reloads.
namespace treefx {
uint32_t done_gen = ~0u;
double done_at = 0;
bool off_for_layout = false;
struct Pick { uint8_t* p = nullptr; double d2 = 0; };
void pass(const std::vector<L::Spot>& felled) {
    uint8_t** ref = pins::client_ref.load();
    uint8_t* client = ref && anymaker::readable(ref, 16) ? ref[1] : nullptr;
    uint8_t* cs = client && anymaker::readable(client + pins::client_scene, off::client_scene_tiles + off::client_tiles_loaded + 40) ? client + pins::client_scene : nullptr;
    if (!cs || felled.empty()) return;
    const double r2 = L::kTreeHideRadius * L::kTreeHideRadius;
    std::vector<Pick> element(felled.size(), Pick{nullptr, r2}), body(felled.size(), Pick{nullptr, r2});
    int tiles = 0, near_tiles = 0, layers = 0;
    bool bad = false;
    vehicle_reads::for_each_ref(cs + off::client_scene_tiles + off::client_tiles_loaded, 4096, [&](uint8_t* tile) {
        if (!anymaker::readable(tile, off::ctile_vegetation_layers + 40)) return true;
        ++tiles;
        anymaker::gc_vector_raw lv;
        std::memcpy(&lv, tile + off::ctile_vegetation_layers, sizeof lv);
        if (lv.count == 0) return true;
        if (lv.element_size != off::veg_layer_size || lv.count < 0 || lv.count > 4096 || lv.capacity < lv.count || !lv.buffer ||
            !anymaker::readable(lv.buffer, size_t(lv.capacity) * off::veg_layer_size)) { bad = true; return false; }
        struct Layer { uint8_t bytes[112]; };
        struct Element { double x, y, z, phase, scale; int32_t rotation, pad; };
        static_assert(sizeof(Layer) == off::veg_layer_size && sizeof(Element) == off::veg_element_size, "vegetation layouts");
        std::vector<int> held;   // the spots this tile's layers could hold
        for (int32_t i = 0; i < lv.count; ++i) {
            auto* layer = reinterpret_cast<uint8_t*>(lv.at<Layer>(i));
            if (!layer) continue;
            ++layers;
            const double* b = reinterpret_cast<const double*>(layer + off::veg_layer_bounds);   // aab: min x y z, max x y z
            std::vector<int> in = L::spots_in_box(felled, b[0], b[2], b[3], b[5], L::kTreeHideRadius);
            if (in.empty()) continue;
            anymaker::gc_vector_raw ev;
            std::memcpy(&ev, layer + off::veg_layer_elements, sizeof ev);
            if (ev.count == 0) continue;
            if (ev.element_size != off::veg_element_size || ev.count < 0 || ev.count > (1 << 18) || ev.capacity < ev.count || !ev.buffer ||
                !anymaker::readable(ev.buffer, size_t(ev.capacity) * off::veg_element_size)) { bad = true; return false; }
            held.insert(held.end(), in.begin(), in.end());
            for (int32_t k = 0; k < ev.count; ++k) {
                Element* e = ev.at<Element>(k);
                if (!e) continue;
                for (int si : in) {
                    double dx = e->x - felled[size_t(si)].x, dz = e->z - felled[size_t(si)].z, d = dx * dx + dz * dz;
                    if (d < element[size_t(si)].d2) element[size_t(si)] = {reinterpret_cast<uint8_t*>(e), d};
                }
            }
        }
        if (held.empty()) return true;
        std::sort(held.begin(), held.end());
        held.erase(std::unique(held.begin(), held.end()), held.end());
        ++near_tiles;
        if (!body_transform || !body_added || !remove_body) return true;
        for_each_body(tile + off::ctile_physics_vegetation, [&](uint8_t* bd) {   // removed ones count too: they keep their spot
            Vec3 p{};
            if (!body_foot(bd, p)) return true;
            for (int si : held) {
                double dx = p.x - felled[size_t(si)].x, dz = p.z - felled[size_t(si)].z, d = dx * dx + dz * dz;
                if (d < body[size_t(si)].d2) body[size_t(si)] = {bd, d};
            }
            return true;
        });
        return true;
    });
    if (bad) {
        off_for_layout = true;
        log(1, "APOC_TREE client_pass=0 reason=layout (a vegetation vector is not the size the 0.2.0 reference gives): felled trees go when their tile reloads");
        return;
    }
    int sunk = 0, taken = 0;
    for (auto& e : element)
        if (e.p) {
            double& y = reinterpret_cast<double*>(e.p)[1];
            if (!L::tree_sunk(y)) { y = L::kTreeSunkY; ++sunk; }
        }
    for (auto& b : body)
        if (b.p && body_in_scene(b.p)) {
            remove_body(cs + off::client_scene_physics, b.p);
            if (!body_in_scene(b.p)) ++taken;
        }
    static int logs = 40;
    if ((sunk || taken) && logs-- > 0)
        log(0, "APOC_TREE removed=1 side=client spots=%d tiles=%d near_tiles=%d layers=%d sunk=%d bodies=%d", int(felled.size()), tiles, near_tiles, layers, sunk, taken);
}
void tick(bool live) {
    if (!kTreeInstantRemove || off_for_layout || !live) return;
    double now = seconds_now();
    uint32_t gen = g_felled_gen.load();
    if (gen == done_gen && now - done_at < 3) return;
    std::vector<L::Spot> felled;
    { std::lock_guard lock(g_felled_mutex); if (!g_felled_known) return; felled = g_felled; }
    done_gen = gen; done_at = now;
    APOC_TRY { pass(felled); } APOC_EXCEPT { off_for_layout = true; log(2, "APOC_TREE client_pass=0 reason=native_exception"); }
}
}  // namespace treefx

void draw(const AnyFrameV1* f, void*) {
    if (!f || !gpu) return;
    if (session) { AnySessionStateV1 st; if (session->copy(&st)) g_mode = st.mode; }
    std::lock_guard lock(g_ui_mutex);
    g_frame_w = float(f->width); g_frame_h = float(f->height);
    bool host_here = hosting();
    if (!host_here && g_ready && gameplay() && survival_mode()) net_joiner_tick();
    bool live = g_ready && f->focused && gameplay() && survival_mode() && (host_here || remote_fresh());
    {
        static double map_at = 0;
        if (seconds_now() - map_at > 1) { map_at = seconds_now(); pins::update(g_ready && gameplay() && survival_mode(), g_have_pos, g_pos_x, g_pos_z); }
    }
    treefx::tick(g_ready && gameplay() && survival_mode());   // felled trees out of the loaded client tiles, at once
    if (!live) { haulglue::set_load(-1); if (g_open) close_screen(); return; }
    {   // the local player's facing, for where made things drop
        static AnySessionPlayersV1 players;
        static double at = 0;
        if (seconds_now() - at > 0.2 && host.copy_players) {
            at = seconds_now();
            players = AnySessionPlayersV1{};
            uint32_t flags = 0;
            if (host.copy_players(&players, &flags))
                for (uint32_t i = 0; i < players.count && i < ANYAPI_PLAYERS_CAPACITY; ++i)
                    if (players.players[i].valid_fields & PLAYER_LOCAL) {
                        if (players.players[i].valid_fields & PLAYER_FACING) g_yaw = players.players[i].yaw_radians;
                        if (players.players[i].valid_fields & PLAYER_POSITION) { g_have_pos = true; g_pos_x = players.players[i].position[0]; g_pos_z = players.players[i].position[2]; }
                    }
        }
    }
    g_host_yaw = g_yaw;
    L::Screen s = shown_screen();
    {   // APOC_WEIGHT: the load from the latest screen (the host's own, or the host's message), and its HUD line
        L::Screen now = screen_now();
        haulglue::set_load(now.load_kg);
        std::string line = anyapocalypse::haul::hud_text(now.load_kg);
        if (!line.empty() && !g_open) {
            float lw = 360, lx = float(f->width) - lw - 24, ly = float(f->height) * 0.86f;
            bool heavy = now.load_kg > anyapocalypse::haul::kComfortKg;
            box(lx, ly, lw, 28, 0xc0161a1d, 6);
            text(lx, ly, lw, 28, wide(line), 14, heavy ? (now.load_kg > anyapocalypse::haul::kMaxKg ? 0xff6a6ae8 : 0xff6ac6e8) : 0xffd0d4d8, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_CENTER);
        }
    }
    if (!s.status.empty() && s.status != g_last_status) { g_last_status = s.status; g_status_until = seconds_now() + 6; }
    if (g_open) { host.capture_input(1); draw_screen(f, s); return; }
    float w = 560, x = (float(f->width) - w) / 2;
    if (seconds_now() < g_status_until) {
        float y = float(f->height) * 0.2f;
        box(x - 60, y, w + 120, 34, 0xd0161a1d, 6);
        text(x - 60, y, w + 120, 34, wide(g_last_status), 15, 0xffe8c66a, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_CENTER);
    }
    if (!s.target.empty()) {
        float y = float(f->height) * 0.64f;
        box(x, y, w, 32, 0xd0161a1d, 6);
        text(x, y, w, 32, L"Press " + use_key_name() + L": " + wide(s.target) + L"      " + key_name() + L": Workshop", 15, 0xfff5f7fa, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_CENTER);
    } else if (s.any) {
        float y = float(f->height) * 0.64f;
        box(x, y, w, 32, 0xd0161a1d, 6);
        text(x, y, w, 32, L"Press " + key_name() + L": " + wide(s.title), 15, 0xfff5f7fa, ANY_GPU_NOWRAP | ANY_GPU_VCENTER | ANY_GPU_CENTER);
    }
}


uint32_t on_input(const AnyInputV1* e, void*) {
    if (!e) return 0;
    std::lock_guard lock(g_ui_mutex);
    static bool held[256];
    if (e->kind == ANY_FOCUS_LOST) { std::fill(std::begin(held), std::end(held), false); if (g_open) close_screen(); return 0; }
    uint32_t key = controls && workshop_action ? controls->key(workshop_action) : uint32_t('K');
    uint32_t use = use_key();
    if (use == key) use = 0;   // rebound onto the Workshop key: the Workshop wins
    if (g_open) {
        L::Screen s = shown_screen();
        const auto* rows = rows_of(s);
        int n = rows ? int(rows->size()) : 0;
        if (e->kind == ANY_MOUSE_MOVE) { mouse_to_frame(e->x, e->y); return 1; }
        if (e->kind == ANY_MOUSE_WHEEL) { int step = e->wheel > 0 ? -1 : 1; g_first = std::max(0, g_first + step); g_cursor = std::clamp(g_cursor + step, 0, std::max(0, n - 1)); return 1; }
        if (e->kind == ANY_MOUSE_DOWN) {
            if (e->button == 2) { close_screen(); return 1; }
            if (e->button != 1) return 1;
            mouse_to_frame(e->x, e->y);
            for (const Area& a : g_areas) {
                if (!a.contains(g_mouse_x, g_mouse_y)) continue;
                if (a.kind == Hit::close) close_screen();
                else if (a.kind == Hit::tab) { if (g_tab != a.index) { g_tab = a.index; g_cursor = 0; g_first = 0; } }
                else if (a.kind == Hit::row) g_cursor = a.index;
                else if (rows && a.index < n) { g_cursor = a.index; post((*rows)[size_t(a.index)]); }
                break;
            }
            return 1;
        }
        if (e->key < 256 && e->kind == ANY_KEY_UP) held[e->key] = false;
        if (e->kind != ANY_KEY_DOWN || e->key >= 256) return 1;
        uint32_t k = e->key;
        bool repeat = held[k];
        held[k] = true;
        int tabs = std::max(1, int(s.tabs.size()));
        if (k == VK_ESCAPE || (k == key && !repeat && !g_panel_on) || (g_panel_on && use && k == use && !repeat)) close_screen();
        else if (k == key && !repeat && g_panel_on) { g_panel_on = false; g_host_panel = false; g_tab = 0; g_cursor = 0; g_first = 0; }   // menu -> Workshop
        else if (k == VK_UP || k == 'W') g_cursor = std::max(0, g_cursor - 1);
        else if (k == VK_DOWN || k == 'S') g_cursor = std::min(std::max(0, n - 1), g_cursor + 1);
        else if ((k == VK_LEFT || k == VK_RIGHT || k == 'A' || k == 'D' || k == VK_TAB) && !repeat) {
            g_tab = (g_tab + (k == VK_LEFT || k == 'A' ? tabs - 1 : 1)) % tabs; g_cursor = 0; g_first = 0;
        } else if ((k == VK_RETURN || k == VK_SPACE || (k == 'E' && !g_panel_on)) && !repeat && rows && g_cursor < n) post((*rows)[size_t(g_cursor)]);
        return 1;
    }
    if ((e->kind != ANY_KEY_DOWN && e->kind != ANY_KEY_UP) || e->key >= 256 || (e->key != key && (!use || e->key != use))) return 0;
    bool& was = held[e->key];
    if (e->kind == ANY_KEY_UP) { bool consume = was; was = false; return consume ? 1 : 0; }
    if (!g_ready || !gameplay() || !survival_mode() || !(hosting() || remote_fresh())) return 0;
    if (was) return 1;
    if (e->key == key) { was = true; open_screen(false, L::Screen{}); return 1; }
    // The use key opens the menu of the part you look at; looking at nothing it stays the game's (E: interact).
    L::Screen s = screen_now();
    if (s.target.empty()) return 0;
    was = true;
    open_screen(true, s);
    return 1;
}

// ================================================================== melee feel (client hooks, every PC)
// Player melee is decided on the swinging player's own client (atlas: the host applies the reported damage
// unchecked), so these hooks run on every PC, host included, on the client's main thread. Our items are found by
// the id of the client item's definition (read each time: the client's definition container is not the host's).
//  - tick_active (melee slot 8, every frame for a held melee item): installs the class hooks below, lazily, from
//    the live item's own method table (the knife and machete classes have no unique code to be found by).
//  - get_damage (slot 84) and the swing speed (slot 88), one hook per class cell: the class's number scaled to ours.
//  - the stab (slot 89, stripped): it loads its reach, interaction_range = 1.8, from one constant in its own code
//    blob (0.2.0: movsd at +0x5f, verified by pattern and value); for one of our items the constant holds our reach
//    for the length of the call (ray length, nearest-hit distance and raycast all read that one local).
namespace melee {
constexpr ptrdiff_t client_item_definition = 40;   // client_scene.item_world.m_definition (0.2.0 types.json)
using stab_t = void (*)(void*, void*, void*, void*, void*, void*, void*);
using tick_active_t = void (*)(void*, void*, void*, void*, void*, void*, void*, void*);
using getter_t = void (*)(double* ret, uint8_t* self);

anymaker::cell_hook h_tick_active, h_stab;
struct Getter { std::atomic<void**> cell{nullptr}; anymaker::cell_hook hook; };
constexpr int kMaxCells = 8;
Getter g_damage[kMaxCells], g_speed[kMaxCells];
std::mutex g_install_mutex;
double* g_reach = nullptr;                          // the stab's 1.8 constant, writable, or nullptr (reach off)
std::atomic<int> g_logs{40};

struct Ours { const L::MeleeDef* def = nullptr; std::string id, cls; };
Ours identify(const uint8_t* self) {
    Ours o;
    if (!anymaker::readable(self, size_t(client_item_definition + 8))) return o;
    const uint8_t* def = rd<const uint8_t*>(self, client_item_definition);
    if (!anymaker::readable(def, size_t(off::item_class + 16))) return o;
    o.id = read_string(def + off::item_id);
    if (o.id.rfind("apoc_", 0) != 0 || !(o.def = L::melee_def(o.id))) { o.def = nullptr; return o; }
    o.cls = read_string(def + off::item_class);
    return o;
}
// The call cell at `slot` of a live object's method table (object +0: typeinfo, typeinfo +0x80: the table).
void** method_cell(const uint8_t* self, int slot) {
    if (!anymaker::readable(self, 8)) return nullptr;
    const uint8_t* ti = rd<const uint8_t*>(self, 0);
    if (!anymaker::readable(ti, 0x88)) return nullptr;
    void* const* table = rd<void* const*>(ti, 0x80);
    if (!anymaker::readable(table, size_t(8 * (slot + 1)))) return nullptr;
    auto** cell = static_cast<void**>(table[slot]);
    return anymaker::readable(cell, 8) && route::executable(*cell) ? cell : nullptr;
}
// The original behind the cell this object reached us through (or any hooked class's, as the getters share a shape).
getter_t original_of(Getter* hooks, const uint8_t* self, int slot) {
    void** c = method_cell(self, slot);
    getter_t any = nullptr;
    for (int i = 0; i < kMaxCells; ++i) {
        void** hc = hooks[i].cell.load();
        auto* orig = reinterpret_cast<getter_t>(hooks[i].hook.original);
        if (!hc || !orig) continue;
        if (hc == c) return orig;
        if (!any) any = orig;
    }
    return any;
}
// The helpers hold the strings; the hooks around them hold only plain values (MSVC: __try can't unwind objects).
void adjust_damage(double* ret, const uint8_t* self) {
    Ours o = identify(self);
    if (!o.def) return;
    double game = *ret;
    *ret = L::melee_damage(*o.def, o.cls, game);
    if (g_logs.fetch_sub(1) > 0) log(0, "APOC_MELEE damage id=%s class=%s game=%.3f ours=%.3f", o.id.c_str(), o.cls.c_str(), game, *ret);
}
void adjust_speed(double* ret, const uint8_t* self) {
    Ours o = identify(self);
    if (o.def) *ret = L::melee_speed(*o.def, *ret);
}
void hk_damage(double* ret, uint8_t* self) {
    getter_t orig = original_of(g_damage, self, bind::melee_slot_get_damage);
    if (!orig) { if (ret) *ret = 0.35; return; }
    orig(ret, self);
    if (g_stop || !ret) return;
    APOC_TRY { adjust_damage(ret, self); } APOC_EXCEPT {}
}
void hk_speed(double* ret, uint8_t* self) {
    getter_t orig = original_of(g_speed, self, bind::melee_slot_get_speed);
    if (!orig) { if (ret) *ret = 1.0; return; }
    orig(ret, self);
    if (g_stop || !ret) return;
    APOC_TRY { adjust_speed(ret, self); } APOC_EXCEPT {}
}
bool hooked(Getter* hooks, void** c) {
    for (int i = 0; i < kMaxCells; ++i) if (hooks[i].cell.load() == c) return true;
    return false;
}
void ensure_class_hooks(const uint8_t* self, const Ours& o) {
    struct { Getter* hooks; int slot; void* fn; const char* what; } kinds[] = {
        {g_damage, bind::melee_slot_get_damage, (void*)&hk_damage, "get_damage"},
        {g_speed, bind::melee_slot_get_speed, (void*)&hk_speed, "get_speed"},
    };
    for (auto& k : kinds) {
        void** c = method_cell(self, k.slot);
        if (!c || hooked(k.hooks, c)) continue;
        std::lock_guard<std::mutex> lock(g_install_mutex);
        if (hooked(k.hooks, c) || g_stop) continue;
        int free = -1;
        for (int i = 0; i < kMaxCells && free < 0; ++i) if (!k.hooks[i].cell.load()) free = i;
        if (free < 0) { if (g_logs.fetch_sub(1) > 0) log(1, "APOC_MELEE %s class=%s no room for another class hook", k.what, o.cls.c_str()); continue; }
        Getter& g = k.hooks[free];
        // Published first: the hook skips an entry until its `original` is set. A failed install leaves the entry
        // with no original (never called through), so that class is not tried again every frame.
        g.cell = c;
        bool ok = g.hook.install(c, k.fn);
        log(ok ? 0 : 1, "APOC_HOOK melee_%s=%d class=%s (from %s)", k.what, ok ? 1 : 0, o.cls.c_str(), o.id.c_str());
    }
}
void tick_check(const uint8_t* self) {
    Ours o = identify(self);
    if (o.def) ensure_class_hooks(self, o);
}
// Our item: class hooks in place, the reach constant set to ours (true: the caller puts it back).
bool stab_prepare(const uint8_t* self) {
    Ours o = identify(self);
    if (!o.def) return false;
    ensure_class_hooks(self, o);
    *g_reach = L::melee_reach(*o.def);
    if (g_logs.fetch_sub(1) > 0) log(0, "APOC_MELEE swing id=%s class=%s reach=%.2f", o.id.c_str(), o.cls.c_str(), *g_reach);
    return true;
}
void hk_tick_active(void* self, void* a, void* b, void* c, void* d, void* e, void* f, void* g) {
    if (!g_stop) { APOC_TRY { tick_check(static_cast<const uint8_t*>(self)); } APOC_EXCEPT {} }
    reinterpret_cast<tick_active_t>(h_tick_active.original)(self, a, b, c, d, e, f, g);
}
void hk_stab(void* ret, void* self, void* a, void* b, void* c, void* d, void* e) {
    bool set = false;
    if (!g_stop && g_reach) { APOC_TRY { set = stab_prepare(static_cast<const uint8_t*>(self)); } APOC_EXCEPT { set = true; } }
    reinterpret_cast<stab_t>(h_stab.original)(ret, self, a, b, c, d, e);
    if (set) *g_reach = L::kStockReach;
}
// The stab's reach constant: `movsd xmm0, [rip+d]` then `movsd [rsp+x], xmm0` near the top, the constant 1.8 and
// inside the function's blob. Exactly one such load, or nothing.
double* find_reach(uint8_t* entry) {
    constexpr int kScan = 0x140, kBlob = 0x4000;
    if (!anymaker::readable(entry, kScan + 16)) return nullptr;
    double* found = nullptr;
    int n = 0;
    for (int k = 0; k < kScan; ++k) {
        const uint8_t* p = entry + k;
        if (!(p[0] == 0xf2 && p[1] == 0x0f && p[2] == 0x10 && p[3] == 0x05 && p[8] == 0xf2 && p[9] == 0x0f && p[10] == 0x11 && p[11] == 0x84 && p[12] == 0x24)) continue;
        int32_t disp; std::memcpy(&disp, p + 4, 4);
        uint8_t* at = const_cast<uint8_t*>(p) + 8 + disp;
        if (at < entry || at + 8 > entry + kBlob || !anymaker::readable(at, 8)) continue;
        double v; std::memcpy(&v, at, 8);
        if (v == L::kStockReach) { found = reinterpret_cast<double*>(at); ++n; }
    }
    if (n != 1 || (uintptr_t(found) % 8)) return nullptr;
    MEMORY_BASIC_INFORMATION r{};
    if (!VirtualQuery(found, &r, sizeof r)) return nullptr;
    const DWORD writable = PAGE_READWRITE | PAGE_EXECUTE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_WRITECOPY;
    DWORD old = 0;
    if (!(r.Protect & writable) && !VirtualProtect(found, 8, PAGE_EXECUTE_READWRITE, &old)) return nullptr;
    return found;
}
bool cell_holds(void** cell, const void* entry) {
    return cell && anymaker::readable(cell, 8) && (*cell == entry || route::in_other_module(*cell));
}
void install() {
    void* tick_fn = route::function(bind::melee_tick_active);
    void** tick_cell = route::cell(bind::melee_tick_active);
    bool tick_ok = tick_fn && cell_holds(tick_cell, tick_fn) && h_tick_active.install(tick_cell, (void*)&hk_tick_active);
    auto* stab_fn = static_cast<uint8_t*>(route::function(bind::melee_stab));
    void** stab_cell = route::cell(bind::melee_stab);
    g_reach = stab_fn ? find_reach(stab_fn) : nullptr;
    bool stab_ok = stab_fn && cell_holds(stab_cell, stab_fn) && h_stab.install(stab_cell, (void*)&hk_stab);
    if (!stab_ok) g_reach = nullptr;
    log(tick_ok ? 0 : 1, "APOC_HOOK melee_tick=%d (fn=%d cell=%d) melee_damage=%d melee_speed=%d (lazy, per class, on first sight)", tick_ok ? 1 : 0,
        !!tick_fn, !!tick_cell, tick_ok ? 1 : 0, tick_ok ? 1 : 0);
    log(stab_ok && g_reach ? 0 : 1, "APOC_HOOK melee_reach=%d (stab fn=%d cell=%d hooked=%d constant=%d)", stab_ok && g_reach ? 1 : 0, !!stab_fn, !!stab_cell,
        stab_ok ? 1 : 0, g_reach ? 1 : 0);
    if (stab_ok || tick_ok) {
        std::string table;
        for (const auto& m : L::kMelee) {
            char b[96]; std::snprintf(b, sizeof b, " %s=%.2f/%.1fm/x%.2f", m.id + 5, m.damage, m.reach, m.speed);
            table += b;
        }
        log(0, "APOC_MELEE table (damage/reach/speed):%s", table.c_str());
    }
}
void remove() {
    h_stab.remove((void*)&hk_stab);
    h_tick_active.remove((void*)&hk_tick_active);
    for (int i = 0; i < kMaxCells; ++i) {
        g_damage[i].hook.remove((void*)&hk_damage);
        g_speed[i].hook.remove((void*)&hk_speed);
    }
    if (g_reach) *g_reach = L::kStockReach;
}
}  // namespace melee

// ================================================================== held poses and swings (client, every PC)
// Each tool and weapon its own hold and swing (Nate 2026-12-09: "we need animations for each new item", "held
// wrong"). The game poses a held melee item in code: get_item_pose returns a deferred_transform, here always a
// model_space node whose matrix (+24) is where the item mesh sits in the character's model space, and the hands
// are put at that node times the definition's hand poses (the frame and the proof: the pose section of
// anyapocalypse_logic.h). For our items the hook asks the stock code for its rest pose (a copy of the item with the
// swing state at idle), then replaces the matrix with ours for the live swing state (logic::held_pose). Anything
// that doesn't look right leaves the stock pose, and an item that ever fails stays stock.
namespace pose {
constexpr ptrdiff_t melee_state = 0x38, melee_factor = 0x40, melee_size = 136;   // client_scene.item_world.melee
constexpr ptrdiff_t def_mesh_transform = 0x1f8 + 8, def_poses_primary = 0x1f8 + 104;   // m_handheld (0x1f8)
constexpr ptrdiff_t hand_pose_transform = 16;                                            // hand_pose (120 bytes)
constexpr ptrdiff_t dt_type = 0, dt_transform = 24, dt_size = 152;                   // deferred_transform
constexpr int32_t dt_model_space = 3;
static_assert(sizeof(L::PoseMat) == 96 && sizeof(Mat34) == 96, "mat34");
using pose_t = void* (*)(void* ret, const uint8_t* self, const void* ads);

anymaker::cell_hook h_melee, h_axe;
std::atomic<bool> g_look_turned[L::kSwingCount];   // set at item build: the look went through fit_to_stock
std::atomic<uint32_t> g_logged{0}, g_failed{0};     // bits by swing index
std::atomic<int> g_fail_logs{12};

void mark_turned(const std::string& id) {
    int i = L::swing_index(id);
    if (i >= 0) g_look_turned[i] = true;
}
// Which of ours a live melee item is (swing index), or -1. Cached per thread on the definition pointer.
int swing_of(const uint8_t* self, const uint8_t** def_out) {
    if (!anymaker::readable(self, size_t(melee_size))) return -1;
    const uint8_t* def = rd<const uint8_t*>(self, melee::client_item_definition);
    *def_out = def;
    thread_local const uint8_t* t_def = nullptr;
    thread_local int t_idx = -1;
    if (def && def == t_def) return t_idx;
    int idx = -1;
    if (def && anymaker::readable(def, size_t(def_poses_primary + sizeof(anymaker::gc_vector_raw)))) {
        std::string id = read_string(def + off::item_id);
        if (id.rfind("apoc_", 0) == 0) idx = L::swing_index(id);
    }
    t_def = def; t_idx = idx;
    return idx;
}
double seconds_now() {
    static LARGE_INTEGER freq{};
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER c{}; QueryPerformanceCounter(&c);
    return freq.QuadPart ? double(c.QuadPart % (freq.QuadPart * 100000)) / double(freq.QuadPart) : 0;
}
void fail(int idx, const char* cls, const char* why) {
    if (idx >= 0) g_failed.fetch_or(1u << idx);
    if (g_fail_logs.fetch_sub(1) > 0) log(1, "APOC_POSE id=%s class=%s left stock: %s", idx >= 0 ? L::kSwings[idx].id : "?", cls, why);
}
// Before the stock call: ours, allowed, and a copy of the item at rest to ask the stock code with.
struct Call { int idx = -1; int state = 0; double factor = 0; const uint8_t* def = nullptr; };
bool prepare(const uint8_t* self, uint8_t* copy, Call& c) {
    int idx = swing_of(self, &c.def);
    if (idx < 0 || !g_look_turned[idx] || (g_failed.load() & (1u << idx))) return false;
    c.idx = idx;
    std::memcpy(copy, self, size_t(melee_size));
    c.state = rd<int32_t>(self, melee_state);
    c.factor = rd<double>(self, melee_factor);
    int32_t idle = 0; double zero = 0;
    std::memcpy(copy + melee_state, &idle, 4);
    std::memcpy(copy + melee_factor, &zero, 8);
    return true;
}
// After it: `ret` holds the stock rest pose; make it ours.
bool finish(uint8_t* ret, const Call& c, const char* cls) {
    const L::SwingDef& s = L::kSwings[c.idx];
    if (!anymaker::readable(ret, size_t(dt_size))) { fail(c.idx, cls, "result unreadable"); return false; }
    if (rd<int32_t>(ret, dt_type) != dt_model_space) { fail(c.idx, cls, "rest pose not a model_space node"); return false; }
    L::PoseMat rest; std::memcpy(&rest, ret + dt_transform, sizeof rest);
    L::PoseMat mesh; bool have_mesh = false;
    double grip[3] = {0, 0, 0};
    if (c.def && anymaker::readable(c.def, size_t(def_poses_primary + sizeof(anymaker::gc_vector_raw)))) {
        std::memcpy(&mesh, c.def + def_mesh_transform, sizeof mesh);
        have_mesh = L::pose_finite(mesh);
        anymaker::gc_vector_raw v; std::memcpy(&v, c.def + def_poses_primary, sizeof v);
        struct HandPose { uint8_t b[120]; };
        if (v.element_size == sizeof(HandPose) && v.count > 0 && v.count <= 64 && anymaker::readable(v.buffer, size_t(v.capacity) * sizeof(HandPose)))
            if (const HandPose* p = v.at<HandPose>(0)) {
                L::PoseMat hp; std::memcpy(&hp, p->b + hand_pose_transform, sizeof hp);
                if (L::pose_finite(hp)) for (int i = 0; i < 3; ++i) grip[i] = hp.t[i];
            }
    }
    double phase = L::swing_phase(c.state, c.factor);
    if (phase < 0) return true;   // an unknown state: the stock rest pose this frame
    L::SwingKey k = L::swing_key(s, phase, seconds_now());
    L::PoseMat out;
    if (!L::held_pose(rest, have_mesh ? &mesh : nullptr, grip, k, out)) { fail(c.idx, cls, "rest pose not rigid"); return false; }
    std::memcpy(ret + dt_transform, &out, sizeof out);
    if (!(g_logged.fetch_or(1u << c.idx) & (1u << c.idx))) {
        L::PoseMat grip_frame = rest, inv;
        if (have_mesh && L::pose_inverse(mesh, inv)) grip_frame = L::pose_mul(rest, inv);
        L::PoseFrame f = L::body_frame(grip_frame);
        double q[3]; L::pose_apply(rest, grip, q);
        log(0, "APOC_POSE id=%s class=%s swing=%s hands=%s rest grip=(%.2f %.2f %.2f) forward=(%.2f %.2f %.2f) stock head=(%.2f %.2f %.2f) mesh=%d",
            s.id, cls, s.name, s.left_hand > 0 || std::string(cls) == "axe" ? "two" : "one", q[0], q[1], q[2], f.fwd[0], f.fwd[1], f.fwd[2],
            -rest.c[2][0], -rest.c[2][1], -rest.c[2][2], have_mesh ? 1 : 0);
    }
    return true;
}
void* run(anymaker::cell_hook& h, void* ret, uint8_t* self, const void* ads, const char* cls) {
    auto orig = reinterpret_cast<pose_t>(h.original);
    if (!orig) return ret;
    alignas(16) uint8_t copy[melee_size];
    Call c;
    bool ours = false;
    if (!g_stop && ret && self) { APOC_TRY { ours = prepare(self, copy, c); } APOC_EXCEPT { ours = false; } }
    void* r = orig(ret, ours ? copy : self, ads);
    if (ours && !g_stop) { APOC_TRY { finish(static_cast<uint8_t*>(ret), c, cls); } APOC_EXCEPT { fail(c.idx, cls, "fault"); } }
    return r;
}
void* hk_melee(void* ret, uint8_t* self, const void* ads) { return run(h_melee, ret, self, ads, "melee"); }
void* hk_axe(void* ret, uint8_t* self, const void* ads) { return run(h_axe, ret, self, ads, "axe"); }
void install() {
    struct { const anymaker::func_desc& d; anymaker::cell_hook& h; void* fn; const char* what; } hooks[] = {
        {bind::melee_get_item_pose, h_melee, (void*)&hk_melee, "melee"},
        {bind::axe_get_item_pose, h_axe, (void*)&hk_axe, "melee_axe"},
    };
    std::string line;
    for (auto& k : hooks) {
        void* fn = route::function(k.d);
        void** cell = route::cell(k.d);
        bool ok = fn && melee::cell_holds(cell, fn) && k.h.install(cell, k.fn);
        line += std::string(" ") + k.what + "=" + (ok ? "1" : "0");
    }
    std::string table;
    for (const auto& s : L::kSwings) table += std::string(" ") + (s.id + 5) + "=" + s.name;
    log(h_melee.cell || h_axe.cell ? 0 : 1, "APOC_HOOK item_pose%s (our items only; swings:%s)", line.c_str(), table.c_str());
}
void remove() {
    h_melee.remove((void*)&hk_melee);
    h_axe.remove((void*)&hk_axe);
}
}  // namespace pose

// ================================================================== install (background thread)
void remove_hooks() {
    threatglue::remove();
    haulglue::remove();
    steamglue::remove();
    melee::remove();
    pose::remove();
    h_veg_client.remove((void*)&hk_veg_client);
    h_veg_server.remove((void*)&hk_veg_server);
    h_loot.remove((void*)&hk_loot);
    h_populate.remove((void*)&hk_populate);
    h_zombie_damage.remove((void*)&hk_zombie_damage);
    h_melee.remove((void*)&hk_melee);
    h_ammo_init.remove((void*)&hk_ammo_init);
    h_zombie_add.remove((void*)&hk_zombie_add);
    h_part_add.remove((void*)&hk_part_add);
    h_inv_add.remove((void*)&hk_inv_add);
    h_tick.remove((void*)&hk_tick);
    wearglue::remove();
}

void install() {
    using namespace anymaker::experimental;
    for (int attempt = 0; attempt < 180 && !g_stop; ++attempt) {
        if (attempt) Sleep(1000);
        if (!matching_build()) { if (!attempt) log(1, "APOC_OFF reason=game_build_mismatch"); return; }
        auto f = [](const anymaker::func_desc& d) { return route::function(d); };
        // Must-haves: definitions, items, the tick.
        void* need[] = {f(bind::peer_container_get_peer_by_id), f(bind::inv_file_ctor), f(bind::inv_file_dtor), f(bind::inv_file_load),
                        f(bind::inv_get_definition_by_id), f(bind::item_world_create_item), f(bind::floor_create_item), f(bind::item_vector_ctor),
                        f(bind::item_vector_dtor), f(bind::inventory_get_items), f(bind::inventory_destroy_item), f(bind::add_component_set),
                        f(bind::definition_file_ctor), f(bind::definition_file_dtor), f(bind::definition_file_load), f(bind::definitions_get_by_id),
                        f(bind::server_component_get_transform)};
        void** tick = route::cell(bind::server_scene_tick);
        void** inv_add = route::cell(bind::inv_add_definitions);
        void** part_add = route::cell(bind::definitions_add_definitions);
        auto sc = reinterpret_cast<string_ctor_t>(native(anymaker::sym::string_ctor_cstr_rva));
        auto release = reinterpret_cast<ref_dtor_t>(native(kRefDtorRva));
        bool all = tick && inv_add && part_add && sc && release;
        std::string found;
        for (void* p : need) { all = all && p; found += p ? "1" : "0"; }
        bool inv_ok = inv_add && anymaker::readable(inv_add, 8) && (route::code_is(*inv_add, bind::inv_add_definitions.code_sig) || route::in_other_module(*inv_add));
        bool part_ok = part_add && route::add_cell_ok(part_add);
        if (!all || !inv_ok || !part_ok) {
            if (attempt == 20 || attempt == 179)
                log(attempt == 179 ? 2 : 1, "APOC_LOOKUP functions=%s tick=%d inv_add=%d/%d part_add=%d/%d natives=%d", found.c_str(), !!tick, !!inv_add, inv_ok ? 1 : 0,
                    !!part_add, part_ok ? 1 : 0, sc && release ? 1 : 0);
            continue;
        }
        peer_by_id = (get_by_id_t)need[0]; inv_file_ctor = (file_ctor_t)need[1]; inv_file_dtor = (file_ctor_t)need[2]; inv_file_load = (file_load_t)need[3];
        inv_get = (get_definition_t)need[4]; create_item = (create_item_t)need[5]; floor_create = (floor_create_t)need[6];
        item_vector_ctor = (vector_life_t)need[7]; item_vector_dtor = (vector_life_t)need[8]; get_items = (get_items_t)need[9];
        destroy_item = (destroy_item_t)need[10]; component_set = (component_set_t)need[11];
        part_file_ctor = (file_ctor_t)need[12]; part_file_dtor = (file_ctor_t)need[13]; part_file_load = (file_load_t)need[14];
        part_get = (get_definition_t)need[15]; component_transform = (transform_t)need[16];
        string_ctor = sc; ref_dtor = release;

        std::filesystem::path game(host.game_directory ? host.game_directory : L".");
        std::error_code ec;
        std::filesystem::create_directories(g_data_dir, ec);
        if (!write_items(game) || !write_parts(game)) { log(2, "APOC_OFF reason=could_not_write_definitions"); return; }
        write_stock_ports(game);   // APOC_PORTS (optional: logged, the 2 m plug rule stays without it)
        load_land(game);
        if (!h_tick.install(tick, (void*)&hk_tick) || !h_inv_add.install(inv_add, (void*)&hk_inv_add) || !h_part_add.install(part_add, (void*)&hk_part_add)) {
            remove_hooks();
            log(2, "APOC_OFF reason=hook_cell_not_writable");
            return;
        }
        // Nice-to-haves, each logged: zombies, loot amounts, gathering, bunkers, body rates.
        {
            auto zc = (file_ctor_t)f(bind::zombie_file_ctor), zd = (file_ctor_t)f(bind::zombie_file_dtor);
            auto zl = (file_load_t)f(bind::zombie_file_load);
            void** zadd = route::cell(bind::zombie_add_definitions);
            bool ok = zc && zd && zl && zadd && zc != zd && write_zombies(game);
            if (ok) { zombie_file_ctor = zc; zombie_file_dtor = zd; zombie_file_load = zl; ok = h_zombie_add.install(zadd, (void*)&hk_zombie_add); }
            log(ok ? 0 : 1, "APOC_HOOK zombies=%d", ok ? 1 : 0);
        }
        {
            void** c = route::cell(bind::ammo_box_init);
            bool ok = c && h_ammo_init.install(c, (void*)&hk_ammo_init);
            log(ok ? 0 : 1, "APOC_HOOK loot_amounts=%d", ok ? 1 : 0);
        }
        {
            raycast = (raycast_t)f(bind::physics_raycast);
            hit_vector_ctor = (vector_life_t)f(bind::hit_vector_ctor); hit_vector_dtor = (vector_life_t)f(bind::hit_vector_dtor);
            get_group = (get_group_t)f(bind::object_get_group);
            view_transform = (transform_t)f(bind::character_view_transform);
            void** c = route::cell(bind::melee_on_use_self);
            bool ok = raycast && hit_vector_ctor && hit_vector_dtor && hit_vector_ctor != hit_vector_dtor && get_group && view_transform && c &&
                      h_melee.install(c, (void*)&hk_melee);
            log(ok ? 0 : 1, "APOC_HOOK gathering=%d (raycast=%d hits=%d group=%d view=%d melee=%d)", ok ? 1 : 0, !!raycast, hit_vector_ctor && hit_vector_dtor ? 1 : 0,
                !!get_group, !!view_transform, !!c);
            create_zombie_investigate = (create_zombie_t)f(bind::create_zombie_investigate);
            create_zombie = (create_zombie_plain_t)f(bind::create_zombie);
            log(create_zombie_investigate || create_zombie ? 0 : 1, "APOC_HOOK noise_zombies=%d", create_zombie_investigate || create_zombie ? 1 : 0);
        }
        {   // APOC_CRAFT: hand-made and taken-out things straight into the player's inventory (else they drop, as before)
            auto st = (store_item_t)f(bind::inventory_try_store_item);
            auto rc = (item_ref_ctor_t)f(bind::item_world_ref_ctor);
            auto pu = (on_pickup_t)f(bind::handle_on_item_pickup);
            // The item_world_ref ctor has no unique code of its own: check the one its caller's cell reached.
            bool rc_ok = rc && route::code_is((void*)rc, "48 83 ec 38 48 89 4c 24 20 48 8d 01 48 8b 15 25 00 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b 05 1c 00 00 00 48 8b 4c 24 28 48 89 01 48 83 c4 38 c3");
            bool ok = st && rc_ok;
            if (ok) { store_item = st; item_ref_ctor = rc; on_pickup = pu; }
            log(ok ? 0 : 1, "APOC_HOOK store_item=%d (store=%d ref=%d/%d pickup=%d)", ok ? 1 : 0, !!st, !!rc, rc_ok ? 1 : 0, !!pu);
        }
        {
            void** c = route::cell(bind::dungeon_generate_loot);
            bool ok = c && h_loot.install(c, (void*)&hk_loot);
            log(ok ? 0 : 1, "APOC_HOOK bunker_loot=%d", ok ? 1 : 0);
        }
        {   // APOC_VAULT: harder layers and the vaults (and the bosses while L::kBossesEnabled), each layer once
            void** c = route::cell(bind::dungeon_populate);
            bool ok = c && create_zombie && h_populate.install(c, (void*)&hk_populate);
            log(ok ? 0 : 1, "APOC_HOOK bunker_layers=%d bosses=%d", ok ? 1 : 0, L::kBossesEnabled ? 1 : 0);
        }
        {   // APOC_VAULT: zombie deaths (vault keys; boss drops while L::kBossesEnabled). Optional: without it no key drops.
            void** c = route::cell(bind::zombie_damage);
            bool ok = c && h_zombie_damage.install(c, (void*)&hk_zombie_damage);
            log(ok ? 0 : 1, "APOC_HOOK zombie_deaths=%d", ok ? 1 : 0);
        }
        melee::install();   // client melee feel: per-item damage, reach and swing speed (every PC)
        pose::install();    // client held poses: each tool and weapon its own hold and swing (every PC)
        wearglue::install();    // APOC_WEAR: worn engines, gearboxes and alternators scale their own outputs (host)
        steamglue::install();   // modular steam: contents and shaft functions, the impeller tick (host)
        waterglue::install();   // water: the weather read, on the steam glue's content and shaft functions (host)
        threatglue::install();  // raiders, spawn checks, gunshot noise (host; each logged APOC_HOOK threat_*)
        drillglue::install();   // APOC_DRILL: drill heads on the steam glue's shaft functions and gathering's raycast (host)
        haulglue::install();    // APOC_WEIGHT: a heavy load slows the local player (every PC)
        {   // Stripped props break and go (needs gathering's raycast); damage first is optional.
            auto d = (destroy_prop_t)f(bind::destroy_prop);
            auto g = (prop_damage_t)f(bind::prop_damage);
            bool ok = d && raycast && get_group && view_transform;
            destroy_prop = ok ? d : nullptr;
            prop_damage = ok ? g : nullptr;
            log(ok ? 0 : 1, "APOC_HOOK prop_remove=%d (destroy=%d damage=%d)", ok ? 1 : 0, !!d, !!g);
        }
        {   // APOC_TREE instant removal: the vegetation bodies' natives (optional: without them trees go on tile reload)
            body_transform = (body_transform_t)f(bind::object_get_transform);
            body_added = (body_added_t)f(bind::object_is_added);
            remove_body = (remove_body_t)f(bind::scene_remove_object);
            bool ok = kTreeInstantRemove && body_transform && body_added && remove_body;
            log(ok ? 0 : 1, "APOC_HOOK tree_instant=%d (transform=%d added=%d remove=%d)", ok ? 1 : 0, !!body_transform, !!body_added, !!remove_body);
        }
        {   // Felled trees left out when their tile loads (server and client side), checked to be load_vegetation.
            auto hook = [&](const anymaker::func_desc& d, anymaker::cell_hook& h, void* fn) {
                void** c = route::cell(d);
                void* now = c && anymaker::readable(c, 8) ? *c : nullptr;
                bool right = now && (route::code_is(now, d.code_sig) || route::in_other_module(now));
                return right && h.install(c, fn) ? 1 : c ? (right ? 2 : 3) : 0;   // 1 hooked, 0 no route, 2 not writable, 3 wrong function
            };
            int sv = hook(bind::server_load_vegetation, h_veg_server, (void*)&hk_veg_server);
            int cv = hook(bind::client_load_vegetation, h_veg_client, (void*)&hk_veg_client);
            log(sv == 1 && cv == 1 ? 0 : 1, "APOC_HOOK tree_hide=%d (server=%d client=%d; 0 no route, 2 not writable, 3 wrong function)", sv == 1 && cv == 1 ? 1 : 0, sv, cv);
        }
        log(0, "APOC_HOOK bench_menus=1 (use_key=%u controls=%d look=%s)", use_key(), controls ? 1 : 0, view_transform ? "view" : "facing");
        {
            int ported = 0;
            for (const auto& p : L::kParts) if (L::port_types(p) & L::kPortElectric) ++ported;
            log(component_transform ? 0 : 1, "APOC_HOOK power_cables=%d (no hook: reads each vehicle's electric nodes once a second; %d parts take a stock electric port)",
                component_transform ? 1 : 0, ported);
            log(0, "APOC_HOOK furniture_benches=1 (%d stock furniture ids work as benches, racks and fridges; %d powered ones get a port face: %s)", L::kFurnitureCount,
                L::kFurniturePortCount, g_stock_parts_json.empty() ? "not written, 2 m plug rule" : "on the next definitions load");
        }
        pins::client_ref = static_cast<uint8_t**>(global(bind::g_client));
        g_rate_globals[0] = static_cast<double*>(global(bind::g_infection_max_seconds));
        g_rate_globals[1] = static_cast<double*>(global(bind::g_temp_cold_max_seconds));
        g_rate_globals[2] = static_cast<double*>(global(bind::g_temp_hot_max_seconds));
        log(0, "APOC_HOOK body_rates=%d%d%d", !!g_rate_globals[0], !!g_rate_globals[1], !!g_rate_globals[2]);
        g_ready = true;
        log(0, "APOC_READY version=%s after_s=%d draw=%d: survival worlds get the overhaul; look at a bench and press E, or K for the Workshop", L::kVersion, attempt, gpu ? 1 : 0);
        return;
    }
}
}  // namespace
}  // namespace anyapocalypse

using namespace anyapocalypse;
extern "C" __declspec(dllexport) bool AnyAPI_ModInit(const AnyModHostV1* h, AnyModCallbacksV1* out) {
    if (!h || !out || h->struct_size != sizeof(*h) || h->abi != ANYAPI_MOD_ABI || out->struct_size != sizeof(*out)) return false;
    host = *h; out->id = kModId; out->input = on_input;
    if (host.plugin_directory) g_data_dir = std::filesystem::path(host.plugin_directory) / L"AnyApocalypse";
    out->shutdown = [](void*) {
        g_stop = true;
        remove_hooks();
        if (T.loaded && T.dirty) save_world();
    };
    return true;
}
extern "C" __declspec(dllexport) void AnyAPI_ModReady() {
    auto services = AnyAPI_Services(); if (!services) return;
    ui = static_cast<const AnyUiStateV1*>(services->query("anyapi.ui_state", 1));
    if (!ui || ui->struct_size != sizeof(*ui) || ui->version != 1 || !ui->copy) { ui = nullptr; log(2, "APOC_OFF reason=no_ui_state"); return; }
    gpu = static_cast<const AnyGpuDrawV1*>(services->query("anyapi.gpu_draw", 1));
    if (gpu && (gpu->struct_size != sizeof(*gpu) || gpu->version != 1 || !gpu->emit || !gpu->register_renderer)) gpu = nullptr;
    world_time = static_cast<const AnyWorldTimeV1*>(services->query("anyapi.world_time", 1));
    if (world_time && (world_time->struct_size != sizeof(*world_time) || world_time->version != 1 || !world_time->copy)) world_time = nullptr;
    session = static_cast<const AnySessionV1*>(services->query("anyapi.session", 1));
    if (session && (session->struct_size != sizeof(*session) || session->version != 1 || !session->copy)) session = nullptr;
    services_api = services;
    controls = static_cast<const ModControlsV1*>(services->query("anyhelpers.controls", 1));
    if (controls && controls->struct_size == sizeof(*controls) && controls->version == 1 && controls->register_action && controls->key) {
        ModControlActionV1 d; d.mod_id = kModId; d.mod_name = "AnyApocalypse"; d.action_id = "workshop"; d.label = "Open the Workshop"; d.default_key = 'K';
        workshop_action = controls->register_action(&d);
        ModControlActionV1 u; u.mod_id = kModId; u.mod_name = "AnyApocalypse"; u.action_id = "use_bench"; u.label = "Use the bench you look at"; u.default_key = 'E';
        use_action = controls->register_action(&u);
    } else controls = nullptr;
    if (gpu && !gpu->register_renderer(draw, nullptr)) gpu = nullptr;
    if (!gpu) log(2, "APOC_SCREEN draw=0 reason=no_gpu_draw");
    std::thread(install).detach();
}
