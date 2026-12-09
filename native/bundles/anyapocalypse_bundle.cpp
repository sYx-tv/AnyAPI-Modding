// AnyApocalypse bundle (AnyApocalypse.dll): the survival overhaul in one DLL. AnyCareer's traders and jobs fold in
// here (Nate, 2026-12-08: "Fold"). See bundle_parts.h and docs/mods/anyapocalypse.md.
//
// Parts, in load order:
//   anycareer      Cash, traders and jobs (anycareer_mod.cpp; shipped alone as AnyCareer.dll until AnyApocalypse)
//   anyapocalypse  crafting, benches, gathering, salvage, wear, farming, zombies, loot (anyapocalypse_mod.cpp)
//
// COMPATIBILITY: never rename a part id. legacy_file: while AnyCareer.dll is still in the mods folder AnyAPI runs it
// instead of the bundled part, so nothing is hooked twice.
#include "bundle_parts.h"
ANYAPI_BUNDLE_DECLARE(anycareer)
ANYAPI_BUNDLE_DECLARE(anyapocalypse)
static const AnyBundlePartV1 parts[]={
 ANYAPI_BUNDLE_PART(anycareer,"AnyCareer",L"AnyCareer.dll",0),
 ANYAPI_BUNDLE_PART(anyapocalypse,"AnyApocalypse",nullptr,0),
};
ANYAPI_BUNDLE_EXPORTS("anyapocalypse","AnyApocalypse",parts)
