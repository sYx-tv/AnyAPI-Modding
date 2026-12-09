#pragma once
// AnyApocalypse water bindings (Anymaker 0.2.0 / Steam build 26328453): the weather at a point, for the Rain Catcher
// and the planters. Generated with
//   python tools/bind.py --reference . --signature "<signature>" --out <file>.hpp
// run from the 0.2.0 SDK reference. Experimental: located by code signature. Regenerate after any game update.
// The content, torque and impeller bindings the water parts also use are the steam ones (anyapocalypse_steam_bindings.h).
#include "anymaker_sdk_runtime.hpp"
namespace anyapocalypse::bind {
using anymaker::func_desc;
// (weather_data) weather_manager.get_weather_data (const weather_manager, const vec3, const f64) | side: shared
inline constexpr func_desc weather_get_data{"(weather_data) weather_manager.get_weather_data (const weather_manager, const vec3, const f64)","53 55 56 48 81 ec a0 01 00 00 48 89 8c 24 90 00 00 00 48 89 94 24 98 00 00 00 4c 89 84 24 a0 00",{"53 55 56 57 48 81 ec d8 00 00 00 48 8b ac 24 20 01 00 00 48 89 4c 24 48 48 89 54 24 50 4c 89 44", {424u}, 1},"",0u,-1};
// (f64) weather_data.rain_factor (const weather_data) | side: shared
inline constexpr func_desc weather_rain_factor{"(f64) weather_data.rain_factor (const weather_data)","53 55 48 83 ec 68 48 89 4c 24 20 48 89 54 24 28 48 8d 44 24 30 48 8d 1a 48 8b 2d 79 00 00 00 48",{"53 55 48 81 ec 48 01 00 00 48 8b 9c 24 80 01 00 00 48 89 8c 24 b0 00 00 00 48 89 94 24 b8 00 00 00 4c 89 84 24 c0 00 00 00 4c 89 8c 24 c8 00 00 00 48 89 9c 24 d0 00 00 00 48 8d 84 24 d8 00 00 00 48", {768u}, 1},"",0u,-1};
}  // namespace anyapocalypse::bind
