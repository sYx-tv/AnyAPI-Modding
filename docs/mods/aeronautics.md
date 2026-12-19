# AnyAeronautics

> AnyAeronautics hooks game functions directly through the [experimental SDK](../../sdk/experimental/README.md),
> so it only activates on Anymaker 0.3.1 / Steam build 27292238 and turns itself off on any other build.
> **Single player and host** run the physics. Stable version 1.0.2, in the catalog. It is a [bundle](../api/bundles.md)
> of two parts: the thrust nozzles (`anyaeronautics`) and the landing gear (`avogear`, once the test DLL `AvoGear.dll`).

AnyAeronautics makes planes work: jet nozzles that really push, and landing gear with a built-in wheel.

## Thrust nozzles

The **Cone Nozzle** and the **Fighter Nozzle** bolt behind the stock **Jet Engine** in place of its exhaust. The stock
exhaust barely moves anything; these push with real thrust.

- Thrust follows the fuel the engine burns, like a real jet: the engine's own throttle input sets it, and it builds up
  as the engine spools (about 1.6 s up, 0.8 s down). There is no thrust slider: more engine and more fuel is more thrust.
- The Fighter is the more efficient of the two (more thrust for the same fuel). At full power one engine gives about
  84 kN through a Fighter and about 67 kN through a Cone. Thrust is capped at 250 kN per nozzle.
- The push is at the nozzle, toward the engine in front of it.

| Channel | Direction | Value |
| --- | --- | --- |
| `thrust` | Output | Thrust in kN |
| `spool` | Output | Engine spool, 0 to 1 (the combustion chamber's speed factor) |
| `thrust_percent` | Output | Thrust as a percent of the nozzle's full-power thrust |
| `thrust_to_weight` | Output | This nozzle's thrust divided by the vehicle's weight (1 = can lift it straight up) |

The data ports are the stock exhaust's side faces at the engine end.

## Trailing Link Gear

Landing gear with its own wheel built in (no tyre to fit), in three sizes:

| Part | Wheel | Travel | Steering |
| --- | --- | --- | --- |
| Trailing Link Gear (Small) | 34 cm | 10 cm | 40° each way |
| Trailing Link Gear (Medium) | 50 cm | 15 cm | 40° each way |
| Trailing Link Gear (Large) | 72 cm | 22 cm | 35° each way |

- Bolt the top of the mount plate to the underside of a hull or wing. The leg drops from it and the wheel trails out.
- Links on the mount plate: steering in on each side (one turns it left, the other right) and the brake on the back.
  Drive goes in through the torque face on the front.
- Spring and damping are in the **Properties tool**.
- Outputs `brake_factor` and `rps`, like a stock wheel.
- **Survival:** world loot (tech tier 3, mechanical loot, 0.1 spawn probability).

## Limits

- Co-op: thrust and gear physics run on the host. Every player needs AnyAeronautics installed, because the parts are new
  part definitions.
- Not done yet: gear height slider, steer-angle slider, parking brake and retract.

## How it works (for modders)

Sources: [`native/anyaeronautics_mod.cpp`](../../native/anyaeronautics_mod.cpp) with logic in
[`native/anyaeronautics_logic.h`](../../native/anyaeronautics_logic.h), and the gear in
[`native/avo_gear_mod.cpp`](../../native/avo_gear_mod.cpp) with logic in
[`native/avo_gear_logic.h`](../../native/avo_gear_logic.h). The bundle is
[`native/bundles/anyaeronautics_bundle.cpp`](../../native/bundles/anyaeronautics_bundle.cpp). Logic tests:
`native/tests/anyaeronautics_logic_test.cpp` and `native/tests/avo_gear_logic_test.cpp`.

- The nozzles are new definitions of the stock jet exhaust class, written to `AnyAPI and Modding/AnyAeronautics` and added
  right after the game adds its own parts (the GpsPart / AnyLaser route). Ids `anyaero_nozzle_cone` and
  `anyaero_nozzle_fighter` are saved in worlds and never change.
- A hook on the jet exhaust's server tick runs the stock tick, then reads the engine's fuel flow and applies the force
  with the exhaust's own impulse activator (`physics_util.impulse_activator.add_force`). Thrust is fuel mass per second
  divided by the nozzle's TSFC. The nozzle zeroes its thrust if it or its engine has broken off the vehicle.
- The gear sizes are wheel-class parts on the AnyMoto route: each size gets a copy of the stock wheel's code-side tuning
  with the tyre built in. Ids `avo_gear_trailing_s`, `_m` and `_l` and the `AvoGear` data folder are kept from the test
  DLL so players keep their gear.
