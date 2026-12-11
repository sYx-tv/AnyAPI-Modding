#pragma once
// AnyVehicleOverhaul wheels game bindings, generated for Anymaker 0.3.1 / Steam build 27292238 with
//   python tools/bind.py --reference . --signature "<signature>" --out <file>.hpp   (functions)
//   python tools/bind.py --reference . --match g_wheel_definition_ --out <file>.hpp    (globals)
// run from the SDK reference root. The inventory functions are AnyCareer's (anycareer_bindings.h).
// Experimental: located by code signature. Regenerate and re-test after any game update.
#include "anymaker_sdk_runtime.hpp"
namespace avowheels::bind {
using anymaker::func_desc;
using anymaker::global_desc;
// Adds a parsed item file to an inventory definition container (both scenes, at world load). Hooked: our tyres go in after the game's items.
inline constexpr func_desc inv_add_definitions{"() inventory_definition_container._add_definitions (inventory_definition_container, const inventory_definition_file, const outfit_resources)","53 55 56 48 81 ec 00 02 00 00 48 89 8c 24 28 01 00 00 48 89 94 24 30 01 00 00 4c 89 84 24 38 01",{"53 55 56 48 81 ec a0 01 00 00 48 89 8c 24 e0 00 00 00 48 89 94 24 e8 00 00 00 4c 89 84 24 f0 00 00 00 48 8d 01", {1280u}, 1},"",0u,-1};
inline constexpr func_desc inv_file_ctor{"() ctor (inventory_definition_file)","",{"53 55 56 48 81 ec a0 01 00 00 48 89 8c 24 e0 00 00 00 48 89 94 24 e8 00 00 00 4c 89 84 24 f0 00 00 00 48 8d 01", {1256u}, 1},"",0u,-1};
inline constexpr func_desc inv_file_dtor{"() dtor (inventory_definition_file)","",{"53 55 56 48 81 ec a0 01 00 00 48 89 8c 24 e0 00 00 00 48 89 94 24 e8 00 00 00 4c 89 84 24 f0 00 00 00 48 8d 01", {1416u}, 1},"",0u,-1};
inline constexpr func_desc inv_file_load{"(bool) inventory_definition_file.load (inventory_definition_file, const file.path)","",{"53 55 56 48 81 ec a0 01 00 00 48 89 8c 24 e0 00 00 00 48 89 94 24 e8 00 00 00 4c 89 84 24 f0 00 00 00 48 8d 01", {1264u}, 1},"",0u,-1};
inline constexpr func_desc inv_get_definition_by_id{"(ptr<const inventory_definition>) inventory_definition_container.get_definition_by_id_const (const inventory_definition_container, const string)","",{"53 48 83 ec 60 48 89 4c 24 20 48 89 54 24 28 4c 89 44 24 30 48 8d 44 24 38 48 8d 15 58 00 00 00 48 8b 1d 69 00 00 00 48 89 4c 24 48 48 89 c1 4c 89 44 24 50 ff 13 48 8b 4c 24 48 48 8d 09 4c 8b 44 24 50 49 8d 90 30 15 00 00 4c 8d 44 24 38 48 8b 05 42 00 00 00 ff 10 48 8d 4c 24 38 48 8b 05 3c 00 00 00 ff 10 e9 00 00 00 00 48 83 c4 60 5b c3 00 00 00 00 00 00 00 33 30", {152u}, 1},"",0u,-1};
// Server wheel physics, every tick. Hooked: a wheel wearing one of our tyres ticks with a grippier copy of its tuning.
// () server_scene.vehicle_element.wheel.tick (server_scene.vehicle_element.wheel, server_scene.vehicle, server_scene.vehicle_component, server_scene, f64, f64) | side: server
inline constexpr func_desc server_wheel_tick{"() server_scene.vehicle_element.wheel.tick (server_scene.vehicle_element.wheel, server_scene.vehicle, server_scene.vehicle_component, server_scene, f64, f64)","53 55 56 57 48 81 ec f8 19 00 00 48 8b b4 24 40 1a 00 00 48 8b bc 24 48 1a 00 00 48 89 8c 24 78",{"", {}, 0},"53 48 83 ec 30 48 89 4c 24 20 48 8d 01 48 8b 15 84 02 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b",672u,8};
// The car wheel tunings whose tyre lists take our tyres, and the tyre size table.
inline constexpr global_desc g_wheel_definition_wheel{"g_wheel_definition_wheel","53 55 48 81 ec a8 00 00 00 48 89 4c 24 58 48 8b 01 48 8b 98 38 01 00 00 48 8d 44 24 60 48 8d 15",888u};
inline constexpr global_desc g_wheel_definition_wheel_b{"g_wheel_definition_wheel_b","53 55 48 81 ec a8 00 00 00 48 89 4c 24 58 48 8b 01 48 8b 98 38 01 00 00 48 8d 44 24 60 48 8d 15",896u};
inline constexpr global_desc g_wheel_definition_wheel_c{"g_wheel_definition_wheel_c","53 55 48 81 ec a8 00 00 00 48 89 4c 24 58 48 8b 01 48 8b 98 38 01 00 00 48 8d 44 24 60 48 8d 15",912u};
inline constexpr global_desc g_wheel_definition_tyre_mount{"g_wheel_definition_tyre_mount","53 55 48 81 ec a8 00 00 00 48 89 4c 24 50 48 89 54 24 58 48 8d 01 48 8d 12 48 8b 1d 88 01 00 00",456u};
inline constexpr global_desc g_wheel_definition_tyre_mount_b{"g_wheel_definition_tyre_mount_b","53 55 48 81 ec a8 00 00 00 48 89 4c 24 50 48 89 54 24 58 48 8d 01 48 8d 12 48 8b 1d 88 01 00 00",464u};
inline constexpr global_desc g_tyre_data_container{"g_tyre_data_container","53 55 56 57 48 81 ec a8 0a 00 00 48 8b ac 24 f0 0a 00 00 48 8b b4 24 f8 0a 00 00 48 89 8c 24 00",9784u};
}  // namespace avowheels::bind
