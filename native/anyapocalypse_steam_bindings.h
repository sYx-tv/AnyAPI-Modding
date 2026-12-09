#pragma once
// AnyApocalypse steam bindings (Anymaker 0.2.0 / Steam build 26328453), copied from Turbo's (turbo_bindings.h, where
// they run in the game: contents, shaft torque, the impeller tick) so the mods stay independent. Generated with
//   python tools/bind.py --reference . --signature "<signature>" --out <file>.hpp
// run from the 0.2.0 SDK reference. Experimental: located by code signature. Regenerate after any game update.
#include "anymaker_sdk_runtime.hpp"
namespace anyapocalypse::bind {
using anymaker::func_desc;
using anymaker::global_desc;
// () server_scene.vehicle_gas_content.modify_content (server_scene.vehicle_gas_content, const server_scene.e_vehicle_gas_type, const f64, const f64) | side: server
inline constexpr func_desc gas_content_modify{"() server_scene.vehicle_gas_content.modify_content (server_scene.vehicle_gas_content, const server_scene.e_vehicle_gas_type, const f64, const f64)","53 55 56 48 81 ec a0 00 00 00 48 89 4c 24 40 48 89 54 24 48 4c 89 44 24 50 4c 89 4c 24 58 8b 02",{"53 55 56 57 41 54 41 55 41 56 41 57 48 81 ec c8 07 00 00 48 89 8c 24 78 05 00 00 48 89 94 24 80", {12232u}, 1},"",0u,-1};
// () server_scene.vehicle_gas_content.move_content (server_scene.vehicle_gas_content, server_scene.vehicle_gas_content, const f64) | side: server
inline constexpr func_desc gas_content_move{"() server_scene.vehicle_gas_content.move_content (server_scene.vehicle_gas_content, server_scene.vehicle_gas_content, const f64)","53 55 56 57 48 81 ec 88 00 00 00 48 89 4c 24 20 48 89 54 24 28 4c 89 44 24 30 48 8d 44 24 38 49",{"53 55 48 81 ec f8 00 00 00 48 89 4c 24 58 48 89 54 24 60 4c 89 44 24 68 f2 0f 10 05 90 04 00 00", {1328u}, 1},"",0u,-1};
// () server_scene.vehicle_liquid_content.modify_content (server_scene.vehicle_liquid_content, const server_scene.e_vehicle_liquid_type, const f64) | side: server
inline constexpr func_desc liquid_content_modify{"() server_scene.vehicle_liquid_content.modify_content (server_scene.vehicle_liquid_content, const server_scene.e_vehicle_liquid_type, const f64)","53 55 56 48 81 ec 80 00 00 00 48 89 4c 24 20 48 89 54 24 28 4c 89 44 24 30 8b 02 48 8d 5c 24 38",{"48 83 ec 38 48 89 4c 24 20 48 8d 01 48 8b 15 45 00 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b 4c 24 28 48 8b 81 90 00 00 00 48 8d 89 28 01 00 00 48 8d 15 19 00 00 00 4c 8d 80 20 04 00 00 48 8b 05 1b 00 00 00 ff 10 48 83 c4 38 c3 00 00 00 00 01", {96u}, 1},"",0u,-1};
// (f64) server_scene.vehicle_torque_node.get_rps (const server_scene.vehicle_torque_node) | side: server
inline constexpr func_desc torque_node_get_rps{"(f64) server_scene.vehicle_torque_node.get_rps (const server_scene.vehicle_torque_node)","",{"53 48 83 ec 40 48 89 4c 24 20 48 89 54 24 28 8a 82 f0 02 00 00 3c 00 0f 84 42 00 00 00 48 8d 44", {136u}, 1},"",0u,-1};
// () server_scene.vehicle_torque_node.apply_torque (server_scene.vehicle_torque_node, const f64) | side: server
inline constexpr func_desc torque_node_apply_torque{"() server_scene.vehicle_torque_node.apply_torque (server_scene.vehicle_torque_node, const f64)","48 83 ec 18 48 89 0c 24 48 89 54 24 08 f2 0f 10 0a f2 0f 5e 49 18 f2 0f 10 41 50 f2 0f 58 c1 f2",{"53 55 56 48 83 ec 60 48 89 4c 24 20 48 89 54 24 28 4c 89 44 24 30 8a 81 f0 02 00 00 3c 00 0f 84", {248u}, 1},"",0u,-1};
// () server_scene.vehicle_component.gas_pump_centrifugal.tick (server_scene.vehicle_component.gas_pump_centrifugal, server_scene.vehicle, server_scene) | side: server
inline constexpr func_desc centrifugal_tick{"() server_scene.vehicle_component.gas_pump_centrifugal.tick (server_scene.vehicle_component.gas_pump_centrifugal, server_scene.vehicle, server_scene)","53 55 48 81 ec f8 00 00 00 48 89 4c 24 58 48 89 54 24 60 4c 89 44 24 68 f2 0f 10 05 90 04 00 00",{"", {}, 0},"53 48 83 ec 30 48 89 4c 24 20 48 8d 01 48 8b 15 3c 01 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b 05 33 01 00 00 48 8b 4c 24 28 48 89 01 48 8d 81 e0 01 00 00 48 8d",344u,20};
// f64 g_torque_system_newtons_per_joule | anchored on motor.create's relocation slot
inline constexpr global_desc torque_newtons_per_joule{"g_torque_system_newtons_per_joule","53 55 48 81 ec 98 00 00 00 48 89 4c 24 50 48 89 54 24 58 48 8d 01 48 8d 1a 48 8b 2d 38 01 00 00",352u};
// f64 g_server_delta_time (server tick length, seconds) | anchored on a creature tick's relocation slot
inline constexpr global_desc server_delta_time{"g_server_delta_time","53 55 48 83 ec 68 48 8b 84 24 a0 00 00 00 48 89 4c 24 20 48 89 54 24 28 4c 89 44 24 30 4c 89 4c 24 38 48 89 44 24 40 48 8d 00",136u};
}  // namespace anyapocalypse::bind
