# AnyAPI for Anymaker

AnyAPI loads C++ DLL mods inside Anymaker. AnyAPI Manager installs the framework,
browses the mod library, manages local mods and launches the game with or without mods.

[Download the manager](https://github.com/sYx-tv/AnyAPI-Modding/releases/latest/download/AnyAPI.Manager.exe) · [Documentation](docs/README.md) · [Developer SDK](sdk/README.md) · [Build from source](docs/development/building.md)

## For players

1. Download and open **AnyAPI Manager.exe**.
2. Close Anymaker, select its Steam folder, then choose **Install API**.
3. Open **Mods**, install the mods you want, then choose **Play with mods**.

The manager includes the API; optional mods download separately. It does not need
to remain open during gameplay. **Play without mods** pauses the API loader and
retains installed mods and saved settings. Local AnyAPI DLLs can be imported or
discovered from the game's mods folder.

## Included projects

| Project | Purpose | Source |
| --- | --- | --- |
| AnyAPI | DLL loading, versioned services and native integration | [native](native/) |
| AnyAPI Manager | Installation, updates, mod discovery and launch modes | [manager](manager/) |
| AnyHelpers | Mod Controls, Mod Settings, admin tab, mirrored building, centre of mass and microcontroller Code view | [Guide](docs/mods/helpers.md) |
| AnyStorage | Storage transfers, matching stacks and sorting | [Guide](docs/mods/storage.md) |
| AnyMap | World map, minimap, markers and road guidance | [Guide](docs/mods/map.md) |
| AnyGraphics | Graphics presets, scene AA, volumetric lighting, photo mode and third-person camera | [Guide](docs/mods/graphics.md) |
| AnyQuickWheel | Automatic inventory construction-tool wheel | [Guide](docs/mods/quick-wheel.md) |
| AnyClock | Configurable temporary game-time HUD | [Guide](docs/mods/clock.md) |
| AnyCombat | Hit markers and damage numbers | [Guide](docs/mods/combat.md) |
| AnyPerformance | Smoother play, solo and co-op | [Guide](docs/mods/performance.md) |
| CustomGame | Custom Game page with per-world settings | [Guide](docs/mods/custom-game.md) |
| AnyCareer | Survival career: Cash, traders and jobs | [Guide](docs/mods/career.md) |
| AnyLights | One paint tool for every colour; lights glow their paint | [Guide](docs/mods/lights.md) |
| AnyBattery | Stretchable Battery Pack | [Guide](docs/mods/battery.md) |
| AnyVehicleOverhaul | Turbos, superchargers, rotary, engine sound, GPS, motorcycle parts, CVTs and race wheels | [Guide](docs/mods/vehicle-overhaul.md) |
| AnyLaser | Laser Block and Laser Sensor | [Guide](docs/mods/laser.md) |
| AnyAeronautics | Jet thrust nozzles and landing gear | [Guide](docs/mods/aeronautics.md) |

## Source and downloads

This repository contains the API and all project sources listed above,
public SDK headers, examples, tests and documentation. Game executables, models,
textures and the generated road cache are excluded. A compatible Anymaker
installation is needed to build and test game-dependent features.

### Current versions

| Package | Stable download | Requires |
| --- | --- | --- |
| AnyAPI | **0.43.0** | Anymaker 0.3.1 (Steam build 27292238) |
| AnyHelpers | 1.1.4 | API 0.43.0 |
| AnyStorage | 0.27.0 | API 0.27.0 or newer |
| AnyMap | 1.0.5 | API 0.43.0 |
| AnyGraphics | 1.1.3 | API 0.43.0 |
| AnyClock | 1.0.0 | API 0.30.0 or newer |
| AnyQuickWheel | 1.1.0 | API 0.31.0 or newer |
| AnyCombat | 0.1.4 | API 0.43.0 |
| AnyPerformance | 1.0.1 | API 0.43.0 |
| CustomGame | 0.1.4 | API 0.43.0 |
| AnyCareer | 0.0.11 | API 0.43.0 |
| AnyLights | 0.2.4 | API 0.43.0 |
| AnyBattery | 0.0.3 | API 0.43.0 |
| AnyVehicleOverhaul | 2.1.2 | API 0.43.0 |
| AnyLaser | 0.1.1 | API 0.43.0 |
| AnyAeronautics | 1.0.2 | API 0.43.0 |
| AnyAPI Manager | 1.5.1 | Windows x64 |

[`catalog.json`](catalog.json) is the source of truth for these numbers. The manager
downloads the API and each mod from the catalog. See the [mod library](docs/mods/overview.md)
and the [release notes](docs/releases/README.md).

## Compatibility

The current native profile (API 0.43.0) targets **Anymaker 0.3.1**, Steam build **27292238**,
on **Windows x64**. Older game builds are no longer offered in the catalog. Exact executable and game-data fingerprints are recorded in
[the build manifest](native/BUILD_MANIFEST.json). API ABI/service version numbers
are compatibility contracts and remain part of SDK names.

After a game update, use **Check for updates**. Native integration must be reviewed
and validated before a matching API build is published. Changing a version or hash
alone does not establish compatibility. The [game update runbook](docs/development/game-updates.md)
lists the scripted steps.

## For developers

- [Build the API and mods](docs/development/building.md)
- [Start a DLL mod](docs/development/first-mod.md)
- [Tutorial: a complete mod from start to finish](docs/development/mod-tutorial.md)
- [API service reference](docs/api/README.md)
- [Register settings and controls](docs/mods/helpers.md)
- [Publish a mod](docs/development/publishing.md)
- [Validation and release status](docs/development/validation.md)
- [Contributing](CONTRIBUTING.md)

Mods implement behavior; AnyAPI exposes reusable mechanisms. AnyHelpers is an
optional provider of settings and keybind registries. Mods must explicitly register
their editable options and use the returned values in their implementation.

## Expanded modding SDK

Use the [experimental SDK](sdk/experimental/README.md) for discovered game types,
functions, globals and hook pathways beyond the supported API services. Download
the [complete SDK and reference](https://github.com/sYx-tv/AnyAPI-Modding/releases/tag/mods-2026.10.08.1)
for the generated bindings and machine-readable database.

### Complete research reference downloads

Both supplied reference bundles, including analysis tools and validation reports, are available from [Complete supplied SDK references](docs/sdk-reference/README.md).

### Continuing development in another workspace

See [Workspace handoff](docs/development/workspace-handoff.md) for requirements, SDK downloads, build commands and the current development status.

## License

AnyAPI, its mods, the manager and the SDK are released under the [MIT License](LICENSE).
Third-party code keeps its own license, for example [SMAA](native/third_party/smaa/LICENSE.txt).
The license covers this project's code only. It grants no rights to Anymaker, its
executables or its assets, which are not included in this repository.
