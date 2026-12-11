#pragma once
// AnyBattery game bindings, generated for Anymaker 0.3.1 / Steam build 27292238 with
//   python tools/bind.py --reference <reference-0.1.27> --signature "<signature>" --out <file>.hpp
// run from sdk/experimental, one --signature per binding below. The definition-file five are the same as GpsPart's
// and AnyMoto's. Experimental: located by code signature, call-cell route or typeinfo slot, not reviewed as an AnyAPI
// service. Regenerate and re-test after any game update.
#include "anymaker_sdk_runtime.hpp"
namespace anybattery::bind {
using anymaker::func_desc;
// () ctor (vehicle_component_definition_file) | side: shared
inline constexpr func_desc definition_file_ctor{"() ctor (vehicle_component_definition_file)","",{"53 48 81 ec e0 00 00 00 48 89 4c 24 60 48 89 54 24 68 48 8d 44 24 70 48 8b 1d 8a 01 00 00 48 89", {424u}, 1},"",0u,-1};
// () dtor (vehicle_component_definition_file) | side: shared
inline constexpr func_desc definition_file_dtor{"() dtor (vehicle_component_definition_file)","",{"53 48 81 ec e0 00 00 00 48 89 4c 24 60 48 89 54 24 68 48 8d 44 24 70 48 8b 1d 8a 01 00 00 48 89", {496u}, 1},"",0u,-1};
// () vehicle_component_definition_container._add_definitions (vehicle_component_definition_container, const vehicle_component_definition_file) | side: shared
inline constexpr func_desc definitions_add_definitions{"() vehicle_component_definition_container._add_definitions (vehicle_component_definition_container, const vehicle_component_definition_file)","",{"53 55 56 57 41 54 41 55 41 56 41 57 48 81 ec d8 03 00 00 48 89 8c 24 50 03 00 00 48 8d 81 28 2a", {5184u,248u}, 2},"",0u,-1};
// (bool) vehicle_component_definition_file.load (vehicle_component_definition_file, const file.path) | side: shared
inline constexpr func_desc definition_file_load{"(bool) vehicle_component_definition_file.load (vehicle_component_definition_file, const file.path)","",{"53 55 56 57 41 54 41 55 41 56 41 57 48 81 ec d8 03 00 00 48 89 8c 24 50 03 00 00 48 8d 81 28 2a", {5184u,240u}, 2},"",0u,-1};
// (ptr<const vehicle_component_definition>) vehicle_component_definition_container.get_definition_by_id_const (const vehicle_component_definition_container, const string) | side: shared
inline constexpr func_desc definitions_get_by_id{"(ptr<const vehicle_component_definition>) vehicle_component_definition_container.get_definition_by_id_const (const vehicle_component_definition_container, const string)","",{"53 48 81 ec a0 00 00 00 48 89 4c 24 50 48 89 54 24 58 48 8d 41 28 48 8b 1d 2b 01 00 00 48 89 4c", {368u}, 1},"",0u,-1};
// () server_scene.vehicle_component.battery.tick (server_scene.vehicle_component.battery, server_scene.vehicle, server_scene) | server, method slot 20: mirrors the item's charge, drains it on pending damage
inline constexpr func_desc battery_tick{"() server_scene.vehicle_component.battery.tick (server_scene.vehicle_component.battery, server_scene.vehicle, server_scene)","53 55 56 48 83 ec 70 48 89 4c 24 20 48 89 54 24 28 4c 89 44 24 30 8a 81 08 03 00 00 3c 00 0f 84",{"", {}, 0},"53 48 83 ec 30 48 89 4c 24 20 48 8d 01 48 8b 15 dc 00 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b 05 d3 00 00 00 48 8b 4c 24 28 48 89 01 48 8d 81 e0 01 00 00 48 8b 15 c5 00 00 00 48 89 c1 ff 12 48 8b 4c 24 28 48 8d 81 f8",248u,20};
// (ptr<f64>) server_scene.vehicle_component.battery.get_data_f64 (server_scene.vehicle_component.battery, const string) | server, method slot 61 (0.3.1; 60 in 0.2.0): energy_capacity, energy_store, electric_consumption
inline constexpr func_desc battery_get_data_f64{"(ptr<f64>) server_scene.vehicle_component.battery.get_data_f64 (server_scene.vehicle_component.battery, const string)","53 55 48 81 ec 08 01 00 00 48 89 8c 24 b0 00 00 00 48 89 94 24 b8 00 00 00 4c 89 84 24 c0 00 00 00 48 8d 84 24 c8 00 00 00 48 8d 1d 88 02 00 00 48 8b 2d b9",{"", {}, 0},"53 48 83 ec 30 48 89 4c 24 20 48 8d 01 48 8b 15 dc 00 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b 05 d3 00 00 00 48 8b 4c 24 28 48 89 01 48 8d 81 e0 01 00 00 48 8b 15 c5 00 00 00 48 89 c1 ff 12 48 8b 4c 24 28 48 8d 81 f8",248u,61};
}  // namespace anybattery::bind
