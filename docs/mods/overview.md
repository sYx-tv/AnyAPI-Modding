# Mod library

**Bundles.** Several mods ship inside bundles, so the library lists fewer entries:
**AnyVehicleOverhaul** (AnyEngineParts, EngineSound, GpsPart, AnyMoto and AnyCVT),
**AnyHelpers** (with AnyMirror, AnyBalance and MCCode), **AnyGraphics** (with ThirdPerson),
**AnyMap** and **AnyAeronautics** (nozzles and landing gear). Every bundled mod keeps its settings,
keybinds, saved vehicles and worlds. Each one has an **Enabled** row at the top of its group in
Mod Settings (applies the next time you start the game). See [Bundles](../api/bundles.md).
AnyInventory is retired: the game has its own item browser since 0.2.0.

Every mod is an independent DLL. AnyAPI supplies shared integration services;
each mod owns its interface, behavior and settings policy. No mod requires another
mod: AnyHelpers adds settings and keybind tabs when present, and every other mod
keeps working defaults when it is absent.

| Mod | Stable version | Requires | Features | Optional integration |
| --- | --- | --- | --- | --- |
| [AnyHelpers](helpers.md) | 1.1.4 | API 0.43.0 | Bundle: Mod Controls and Mod Settings tabs, Duplicate tool favourites and a host ADMIN tab, plus [AnyMirror](mirror.md), [AnyBalance](balance.md) and [MCCode](mccode.md) | Hosts other mods' registered options |
| [AnyStorage](storage.md) | 0.27.0 | API 0.27.0 or newer | Deposit, withdraw, matching transfer and sorting | AnyHelpers settings |
| [AnyMap](map.md) | 1.0.5 | API 0.43.0 | Bundle: full map, movable minimap, markers and route guidance; vehicles, zombies and creatures with a map key | AnyHelpers settings and controls; pins for other mods (`anymap.pins`) |
| [AnyGraphics](graphics.md) | 1.1.3 | API 0.43.0 | Bundle: graphics presets, scene AA, volumetric fog and light beams, ocean reflections, photo mode, and [ThirdPerson](third-person.md) | None; lives in Settings → Graphics |
| [AnyClock](clock.md) | 1.0.0 | API 0.30.0 or newer | Temporary game-time popup | AnyHelpers settings and controls |
| [AnyQuickWheel](quick-wheel.md) | 1.1.0 | API 0.31.0 or newer | Hold-to-open construction-tool wheel | AnyHelpers settings and controls |
| [AnyCombat](combat.md) | 0.1.4 | API 0.43.0 | Hit markers and floating damage numbers for the hits you deal, red on a kill | AnyHelpers settings |
| [AnyPerformance](performance.md) | 1.0.1 | API 0.43.0 | Smooths slow-motion and catch-up, spreads out town loading, faster wreck loot, host hitch ride-out, stutter logging | Settings → AnyPerformance |
| [CustomGame](custom-game.md) | 0.1.4 | API 0.43.0 | A Custom Game page on the New Game screen: mode, day cycle, starting tier, up to 20 players, survival, enemy, loot and world settings saved per world | Map packs from CustomMap |
| [AnyCareer](career.md) | 0.0.11 | API 0.43.0 | Survival career: Cash, nine traders across the map, delivery and kill jobs; co-op joiners trade through the host | Trader pins on AnyMap 1.0.1+ |
| [AnyLights](lights.md) | 0.2.4 | API 0.43.0 | One paint tool for every colour (palette panel, modes, Ctrl+Z undo); lights glow their paint colour | AnyHelpers settings |
| [AnyBattery](battery.md) | 0.0.3 | API 0.43.0 | The Battery Pack: a battery you place and stretch like a fuel tank, charged from an alternator, charge saved per world | AnyHelpers settings |
| [AnyVehicleOverhaul](vehicle-overhaul.md) | 2.1.2 | API 0.43.0 | Bundle: AnyEngineParts ([turbos and superchargers](turbo.md), [rotary engine](rotary.md), [Dyno](dyno.md)), [EngineSound](engine-sound.md), [GpsPart](gps.md), [AnyMoto](moto.md) and [AnyCVT](cvt.md); race wheels, drag slicks and front runners | AnyHelpers settings and controls |
| [AnyLaser](laser.md) | 0.1.1 | API 0.43.0 | A Laser Block (hit and distance outputs, off input) and a Laser Sensor (lit, broken and distance outputs) for the data port and microcontroller | None |
| [AnyAeronautics](aeronautics.md) | 1.0.2 | API 0.43.0 | Cone and Fighter thrust nozzles for the stock Jet Engine, and the Trailing Link Gear (Small, Medium, Large) | None |

Every mod above is in the published catalog ([`catalog.json`](../../catalog.json)), which is the
source of truth for these numbers. All of them target Anymaker 0.3.1 / Steam build
27292238 with AnyAPI 0.43.0. Mods built on the experimental SDK switch
themselves off on any other game build. Older game builds are no longer offered in the catalog.

## Not in the catalog

Built from source only. They use the experimental SDK.

| Mod | State |
| --- | --- |
| [AnyInventory](inventory.md) | Retired (the game has its own item browser) |
| AnyAlternator, AnyLoot, CameraTablet, CustomMap | Not ported to Anymaker 0.3.1 yet |

See [validation status](../development/validation.md) for tested behavior and limits,
including what has and has not been checked in multiplayer.
