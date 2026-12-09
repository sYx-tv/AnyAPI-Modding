# AnyApocalypse

The survival overhaul, one DLL (`AnyApocalypse.dll`, a bundle): AnyCareer's traders and jobs plus the new
AnyApocalypse part. Survival worlds only. Experimental (game 0.2.0 / Steam build 26328453).

## What 0.1.x has (rough first pass of every system)

- **Materials** (41 `apoc_` items, small stacks): logs, stone, ores, coal, sand, crude oil, scrap, planks, steel,
  copper, glass, rubber, plastic, wiring, electronics, gunpowder, fuels, concrete; bunker-only military alloy,
  circuit core, power cell, mutagen gland, composite plate, servo actuator, reactor core; blueprints; crops and meals. Found in loot in small amounts.
- **Tools and weapons**: pickaxe, sledgehammer, chainsaw, wrench set, angle grinder, cutting torch, pry bar, pipe
  club, spear, cleaver; pipe shotgun, zip pistol, scrap rifle (clones of stock classes).
- **Parts** (placeholder looks, real looks in phase 2): 9 benches (Sawmill, Workbench, Forge, Machine Shop,
  Electronics, Refinery, Gunsmith, Camp Stove, Fab Lab), wood/coal/diesel generators, planter, fridge, material
  rack, base beacon, walls, gates, floors, spikes.
- **Workshop screen (K)**: Craft, Learn (study blueprints, scrap things), Jobs (timed crafts), Fuel, Farm, Repair,
  World (vanilla loot toggle, host only). Benches work within 4 m; Machine Shop, Electronics, Refinery and Fab Lab
  need a fuelled generator within 25 m; Forge and Stove burn their own fuel.
- **Recipes**: 62 own rows plus one made for most stock parts and items (by category and class).
- **Gathering** (melee hook): axes and chainsaws chop trees (logs or planks when felled, regrow in 3 days; a
  felled tree goes at once on every PC, a big one leaving a log that tips over: APOC_TREE, untested in game),
  pickaxes and sledges mine rock (stone, plus ore inside random deposits; quarries are richer and guarded).
- **Salvage**: wrench, grinder, torch and pry bar on map props (fences, signs, bins...); each spot has a small
  budget; noise pulls zombies. The map has no wrecks, so vehicle salvage is off until spawned wrecks land (Nate
  picked "props now, wrecks later", 2026-12-09).
- **Quality and wear** (APOC_WEAR in the log): every stock mechanical part (engines, gearboxes, differentials,
  wheels, alternators, motors, pumps, turbos, batteries) gets a grade and a condition once it's used, and wears with
  use: speed, an engine's throttle, heat and the rev limiter; batteries by charge cycles. Wear is real: a worn engine
  makes less drive (100% worn = 60%) and misfires (about 5% of the time at 100%, a stall now and then past 85%), a
  worn gearbox slips (up to 25%), a worn battery holds less (down to 60%), a worn alternator charges less. Wheels,
  pumps, turbos and motors wear and show it, with no effect yet. Grades (Junk, Worn, Standard, Fine, Military) move
  power a few percent and how often a worn part misbehaves. Found parts come pre-worn (better at higher tiers);
  crafted ones start new. Look at a part close up and press E for its condition, or use the Workshop's Repair tab;
  repairs need a Workbench or Machine Shop, cost materials scaled to the wear, and lower the top each time. Host
  only (co-op: the host's wear applies to everyone's vehicles).
- **Zombies**: Armoured, Screamer, Crawler, Bloater, Brute (clones of stock kinds).
- **Noise and base attacks** (APOC_NOISE, APOC_HORDE; `native/anyapocalypse_threat.h`, untested in game): no timer
  and no day scaling. Generators, lit fireboxes, steam engines, running vehicle engines (by revs), jobs at powered or
  fuelled benches, chainsaw, sledge and salvage tool hits and gunshots are heard. Within 120 m of a Base Beacon the
  noise heats that base; heat fades (half-life 8 min). At 150 heat a few wanderers come for the noise (4 min
  cooldown); at 400 a horde of 6-14 (by heat) appears 80-150 m out, out of sight, on land, and walks to the loudest
  noise, with a warning ("You hear groaning from the north...") and an AnyMap pin on the host (20 min cooldown, uses
  up 300 heat). A wood generator alone brings wanderers in a few minutes and a horde in about 18; a diesel one never
  a horde on its own. Noise away from any beacon can still pull a walker or two. The beacon's E menu shows its noise.
  Zombie AI has no vehicle attack, so they don't break walls (they come for you).
- **Raiders** (APOC_RAID, untested in game): the game's hostile survivors (team 2, its own outfits and loot, never the
  military tiers). Rare roaming groups of 2-4 near players out of base (more likely in town), and raids on bases
  worth it (benches 3, machines 2, other pieces 1; 12 or more), announced 25 s ahead with a direction and a pin.
  At most 8 alive; raids at most every 90 min per base. They keep their gear when they fall.
- **Bunkers**: extra bunker-only materials and blueprints per room, about 1 in 15 rooms a vault.
- **Bunkers**: extra bunker-only materials and blueprints per room, about 1 in 15 rooms a richer cache.
- **Bunker vaults** (APOC_VAULT): each bunker's end layer holds a sealed strongbox and its Vault Sentry; the
  sentry (or, once bosses are on, the final boss) drops the vault key. Carry both and open it from the Workshop's
  Vault tab: once per bunker, kept in the world file. Deeper layers get more and tougher zombies (later bunkers
  more). Four new bunker-only materials: Mutagen Gland (Antiviral Serum), Composite Plate (the stock Ballistic
  Vest, Composite Wall), Servo Actuator (Servo Gate), Reactor Core (Compact Reactor: 15 kW, no fuel).
- **Bunker bosses** (APOC_BOSSES, untested in game): three per bunker (two mini-bosses on random floors, the final
  in the self-destruct room), Nate's picked looks (`picked_boss` in `native/anyapocalypse_boss_mesh.h`). Each boss
  is its base kind with its own health, speed, hit and size, and drops bunker-only materials. Its look is built at
  start-up from the player's own stock zombie look (`rom/animations/...`, never shipped): our gear (fitted to that
  body, `native/anyapocalypse_boss_looks.h`) is skinned to the stock bones and written as
  `rom/animations/apoc/<id>.anim`, which the boss definition's `anim` names, so the gear animates with the body.
  The log shows `APOC_BOSS_LOOK` per boss and `APOC_BOSSES defs=9/9 own_looks=9`; a failed look keeps the stock
  body. The abilities on the sheets (plating, summons, enrage...) are designed, not wired yet.
- **Quarry pins**: with AnyMap installed, every quarry within 2 km shows as a red pin on the map (worked out from
  the world seed on each PC, so joiners see them too).
- **Body**: cold, heat and infection build faster in overhaul mode.
- **Save**: `mods/AnyApocalypse/worlds/<seed>.txt` (host).

## Item looks (0.1.3)

Every material, tool and gun has its own model, built at start-up from `native/anyapocalypse_item_mesh.h` (two
designs each; Nate picked one per item on 2026-12-09, see `picked()`). Models are written next to the stock meshes as
`meshes/components/<id>_look.mesh`; the item's floor physics box follows the model. Cloned weapons keep their
dynamic mesh entries, pointed at a tiny hidden mesh. Preview sheets: build and run
`native/tools/anyapocalypse_item_preview.cpp`, then the preview renderer. There is no Petrol item: the game's own gas
cans cover petrol.

Each tool and weapon is held and swung its own way (`kSwings` in `native/anyapocalypse_logic.h`): the spear is
thrust, the sledgehammer and pickaxe come over the head, the chainsaw is held out level and buzzes, the grinder and
torch are held at the chest, and the wrench, pry bar, pipe club and cleaver each have their own one-handed arc. The
spear, chainsaw, grinder and torch get the stock axe's left hand. The client's `get_item_pose` hook does it, only for
our items; the log shows `APOC_POSE` once per item (`left stock` if it ever gives up and falls back to the stock pose).

## Custom zombies (your own models)

Put a zombie made in Blender with the AnyModelLab workflow in `AnyAPI and Modding/AnyApocalypse/zombies/` (the
folder is made at start-up): `<look>_<name>.glb`, where `<look>` is the stock look it was edited from (`zombie_a` ..
`zombie_x`, or `venom_zombie`), plus an optional `<look>_<name>.txt` with AnyModelLab's settings lines (`kind`,
`health`, `walk`, `run`, `damage`, `spawn`). At start-up it becomes the zombie kind `apoc_custom_<name>` (shown as
the name, e.g. `zombie_x_barnaclebob.glb` -> "Barnaclebob"): each vertex takes the bones of the nearest vertex of
your own stock `<look>.anim`, the result is written to `rom/animations/apoc/apoc_custom_<name>.anim` (+ `_lod`), and
its definition (the stock definition of its `kind` with your stats) loads with AnyApocalypse's other zombie kinds.
`spawn` is the weight next to the basic zombie's 1.0; while this is being tried out it is multiplied by
`kCustomZombieSpawnBoost` = 3 (`native/anyapocalypse_custom_zombies.h`), so `spawn = 1.0` spawns about 3x as often as
a basic zombie. A `<look>_<name>.report.txt` appears beside each model (OK / FAILED, triangles, warnings) and the log
has `APOC_CUSTOM_ZOMBIE` lines. Check a model offline with `native/tools/anyapocalypse_custom_zombie_preview.cpp`.
The models and the written .anim files hold the stock body: they stay on the player's PC, never in the repository.

## Not in 0.1.0 yet

Wear effects on tyre grip, pumps and turbos, eating raw food making you sick, trees falling over, real looks, boss
rooms, encumbrance, vehicle drills.

## Checks

`native/tools/anyapocalypse_check_all.sh` runs the logic, steam, water, threat, drill and custom zombie tests, the balance check and the cloud cross-compile.
