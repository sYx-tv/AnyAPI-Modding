// AnyAeronautics bundle (AnyAeronautics.dll): the flying parts in one DLL (Nate 2026-11-29: "combine the gear test into
// the nautics"). See bundle_parts.h.
//
// Parts, in load order:
//   anyaeronautics  Cone and Fighter thrust nozzles for the stock jet engine (anyaeronautics_mod.cpp)
//   avogear         Trailing Link Gear, small / medium / large: steerable landing gear with a built-in wheel
//                   (avo_gear_mod.cpp; was the AvoGear.dll test build)
//
// COMPATIBILITY: never rename a part id below; each is also the mod id its source registers with (Mod Settings,
// on/off switch). Game part ids, mesh names and data folders live in the part sources.
// legacy_file: while AvoGear.dll is still in the mods folder AnyAPI runs it instead of the bundled gear, so nothing is
// hooked twice.
#include "bundle_parts.h"
ANYAPI_BUNDLE_DECLARE(anyaeronautics)
ANYAPI_BUNDLE_DECLARE(avogear)
static const AnyBundlePartV1 parts[]={
 ANYAPI_BUNDLE_PART(anyaeronautics,"AnyAeronautics",nullptr,0),
 ANYAPI_BUNDLE_PART(avogear,"Trailing Link Gear",L"AvoGear.dll",0),
};
ANYAPI_BUNDLE_EXPORTS("anyaeronautics","AnyAeronautics",parts)
