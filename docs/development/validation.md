# Compatibility and validation

All current packages target Windows x64, Anymaker **0.3.1** / Steam build
**27292238**. [`BUILD_MANIFEST.json`](../../native/BUILD_MANIFEST.json) records the
exact `game.exe` and `bin/game.gcl` hashes. The loader refuses to enable native
hooks on any other build.

## Stable release

The stable catalog ([`catalog.json`](../../catalog.json)) currently ships AnyAPI 0.43.0
for Anymaker 0.3.1, published as v0.43.0 ([release record](../releases/release-0.43.0/release.json)) with
every catalog mod rebuilt for that game build. The [mod library](../mods/overview.md) lists each
mod's version. The 0.3.1 port was published before an in-game check; each release's notes say
what the author confirmed in game and what is still pending.

Open across the stable release:

- **In-game check of the 0.3.1 port** for every mod.
- **Co-op** for AnyCareer joiner trading and for mods marked single player / host.
- **Controlled FPS measurements** for graphics, lighting and map rendering. No
  release claims a measured frame-rate cost or saving.

The sections below are the history of earlier releases.

## AnyAPI 0.34.0 and AnyBalance 1.1.0

Tank fluid mass passed native fixtures (server sampling, scene check, weighted centre,
stale-sample rejection) and the author confirmed in game that filling and draining a
tank changes the mass and moves the marker as expected.

## AnyAPI 0.33.0 and AnyBalance 1.0.0

The release build passed **51 native checks** on Windows and the eight experimental
SDK examples compile. The author confirmed in a locally hosted world that the
AnyBalance marker stays anchored, targets a bare chassis, plate edge, door handle and
tyre, hides when looking away or switching tools, leaves Properties actions working
and does not slow the simulation. Keep untested development builds out of
`catalog.json`.

## Multiplayer coverage

Almost all gameplay acceptance so far was done while **hosting a world locally**.
Local-host success does not establish joining-client or dedicated-server behavior.

| Area | Local host | Joining client | Dedicated server |
| --- | --- | --- | --- |
| Inventory actions (AnyInventory Add) | Confirmed | Permissions and rejection not verified | Not tested |
| Storage transfers and sorting (AnyStorage) | Confirmed | Not verified | Not tested |
| Session mode | Confirmed | Not asserted | Not tested |
| Equipment wheel (AnyQuickWheel) | Confirmed | Not verified | Not tested |
| Creation balance (AnyBalance) | Connected bodies merged | Targeted body only; topology not exposed to clients | Not tested |
| Rendering, menus, map, clock | Confirmed | Client-side; not separately tested | Not applicable |
| Experimental SDK probes | Hosted-world probe done | Pending ([known gaps](../../sdk/experimental/known-gaps.md)) | Not tested |

Requests that go through native replicated events (inventory, storage, hotbar)
report "submitted", not "server confirmed". Treat a missing confirmation as unknown.

## Published resources

Manager 1.4.0 bundles the API 0.34.1 archive and a matching offline guide with 35
headers and 127 guide articles; newer API and mod versions come from the catalog.
Its fixture suite passes 94 checks.
The manager fixture suite (`--self-test`) covers installation rollback, local mod
discovery, launch modes and verified EXE self-updates. Public download checks
compare each archive and DLL checksum.

## Rechecking a build

Use the commands in [Building](building.md). Inspect failures before packaging.
Do not change a game fingerprint without reviewing the corresponding native
bodies, dependencies and layouts. Validate joining-client and server operations
separately, and measure graphics cost in a fixed scene with effects on and off.

The repository also runs a Linux check on every push and pull request
(`.github/scripts/check_repo.py`). It validates Markdown links, text encoding,
`catalog.json` and `manager-update.json`. It does not build or test native code;
that still needs Windows and the installed game.

## History

Older acceptance records, test reports and evidence JSON are kept under
[releases](../releases/README.md). Highlights:

- **October 6, 2026 (0.27.0):** local gameplay acceptance for the first five mods
  and the manager. Runtime logs confirmed the build guard, plugin initialization,
  storage moves, map routes and graphics settings. The 0.1.23 profile audit
  reviewed 112 patterns and refreshed 17.
- **October 7, 2026 (0.29.0):** the author confirmed visible volumetric fog, sun
  shafts and local-light scattering and authorized publication. All 39 native
  checks passed at the time, including 54 synthetic D3D12 lighting cases.
  Spotlights use matching native shadows; point lights without shadow maps stay
  unshadowed. No temporal AA or temporal volumetric accumulation is advertised.
