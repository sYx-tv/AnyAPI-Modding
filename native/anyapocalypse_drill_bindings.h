#pragma once
// AnyApocalypse vehicle mining and hauling bindings (Anymaker 0.2.0 / Steam build 26328453): a vehicle storage part's
// try_store_item (APOC_DRILL: the drills fill a storage part on their own vehicle), and the local character's
// client tick and physics tick (APOC_WEIGHT: the movement input scaled by the carried load). Generated with
//   python tools/bind.py --reference . --signature "<signature>" --out <file>.hpp
// run from the 0.2.0 SDK reference. Experimental: located by code signature. Regenerate after any game update.
#include "anymaker_sdk_runtime.hpp"
namespace anyapocalypse::bind {
using anymaker::func_desc;
// () server_scene.vehicle_component.inventory.try_store_item (server_scene.vehicle_component.inventory, server_scene.item_world_ref, s32) | side: server
inline constexpr func_desc vehicle_inventory_try_store{"() server_scene.vehicle_component.inventory.try_store_item (server_scene.vehicle_component.inventory, server_scene.item_world_ref, s32)","53 55 56 57 48 81 ec 98 01 00 00 48 89 8c 24 38 01 00 00 48 89 94 24 40 01 00 00 4c 89 84 24 48",{"", {}, 0},"48 83 ec 38 48 89 4c 24 20 48 8d 01 48 8b 15 35 00 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b 05 2c 00 00 00 48 8b 4c 24 28 48 89 01 48 8d 89 68",80u,66};
// () physics.actor_character.tick (physics.actor_character, application.graphics.debug, physics.scene, physics_actor.tick_data, const f64, const bool, const ocean_data, const environment_data, const f64, const f64, const bool) | side: shared
inline constexpr func_desc physics_character_tick{"() physics.actor_character.tick (physics.actor_character, application.graphics.debug, physics.scene, physics_actor.tick_data, const f64, const bool, const ocean_data, const environment_data, const f64, const f64, const bool)","53 55 56 57 41 54 41 55 48 81 ec d8 10 00 00 4c 8b a4 24 30 11 00 00 48 8b 84 24 38 11 00 00 4c",{"", {}, 0},"48 83 ec 38 48 89 4c 24 20 48 8d 01 48 8b 15 dd 00 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b 05 d4 00 00 00 48 8b 4c 24 28 48 89 01 48 8d 41",248u,32};
// () client_scene.actor_character.tick (client_scene.actor_character, client, client_scene, const f64, const f64, const vec3) | side: client
inline constexpr func_desc client_character_tick{"() client_scene.actor_character.tick (client_scene.actor_character, client, client_scene, const f64, const f64, const vec3)","53 55 56 57 41 54 41 55 41 56 41 57 48 81 ec 68 11 00 00 4c 8b ac 24 d0 11 00 00 4c 8b 9c 24 d8",{"", {}, 0},"53 48 83 ec 30 48 89 4c 24 20 48 8d 01 48 8b 15 dc 05 00 00 48 89 4c 24 28 48 89 c1 ff 12 48 8b",1528u,4};
}  // namespace anyapocalypse::bind
