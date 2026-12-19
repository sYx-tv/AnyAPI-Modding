# AnyCareer

> AnyCareer hooks game functions directly through the [experimental SDK](../../sdk/experimental/README.md),
> so it only activates on Anymaker 0.3.1 / Steam build 27292238 and turns itself off on any other build.
> Stable version 0.0.11, in the catalog. Standalone mod, not part of a bundle. **Survival only.**

AnyCareer adds a survival career: earn **Cash** and spend it at traders spread over the map.

## Cash

Cash is a new inventory item (a bundle of green bills) that stacks up to 9999. You get it from jobs, from selling to
traders, and in small amounts as loot in house, office and shop furniture (mostly 3 to 25 at a time).

## Traders

One of each trader stands in the world, spread over the map and never on the top island. Each has an AnyMap pin
(AnyMap 1.0.1 or later). Walk up to a trader and press **J** (rebindable) to open the shop.

| Trader | Sells |
| --- | --- |
| Hayzeco Autoparts | Mechanical and electrical parts (at the gas station nearest the Survival start) |
| Builder | Building parts |
| Junkyard | Cheap used parts, new every day; buys anything at scrap price |
| Grocer | Food, drink and survival supplies |
| Medic | Medical supplies |
| Marine & Air | Boat and plane parts |
| Mod Shop | Parts that other mods add |
| Outfitter | Clothing |
| Gunsmith | Guns and ammo, a bit dearer |

- Shelves only hold goods that can drop at the world's loot tier. A trader whose goods start at a later tier stands
  there with an empty shelf that says which tier unlocks them.
- Shelves restock every 2 in-game days (the Junkyard every day).
- Selling pays 32% of the price.
- Mouse: click a row's Buy or Sell button, a tab or X; the wheel scrolls; right click closes. The keyboard works too.

## Jobs

Every trader except the Mod Shop has a **Jobs** tab.

- **Delivery jobs:** three a day per trader, for goods of the trader's own kind, to a town, house, gas station or other
  building 400 m to 3 km away. The drop-off shows as a blue AnyMap pin. Press J there to deliver, then pick the reward:
  the Cash, or one of three of the trader's goods worth about the same.
- **Kill jobs:** two a day on the Gunsmith's board, for a number of zombies (and later a few of one special kind).
  Go back to the Gunsmith for the reward.
- **Hard jobs:** after 3 finished jobs in a world, each board gets harder, better paid jobs.
- One job at a time per world. The job in hand is saved with the world.

## Co-op

The host runs the career. Joiners who have AnyCareer trade and take jobs through the host over the game's own Steam
session; jobs belong to the whole team, so any player can deliver or claim. Without an answer from the host (host
without AnyCareer, or a direct-IP game), joiners still see every trader's pin and a note at the counter.
Co-op trading is **unproven** in game.

## How it works (for modders)

Source: [`native/anycareer_mod.cpp`](../../native/anycareer_mod.cpp), logic in
[`native/anycareer_logic.h`](../../native/anycareer_logic.h) (tested by `native/tests/anycareer_logic_test.cpp`), co-op
messages in [`native/anycareer_net.h`](../../native/anycareer_net.h), bindings in
[`native/anycareer_bindings.h`](../../native/anycareer_bindings.h).

- The Cash item is made at start-up from the player's own copy of the game's item file (the first ammo box entry,
  copied and renamed). No game data ships with the mod.
- Trader stock lives only in the mod, so there is no box to break, steal from or duplicate. Every trade is one host-side
  step in the server tick.
- Trader spots are worked out from the map alone (`logic::layout_traders`), so every PC places them the same. Per-world
  state is in `AnyAPI and Modding/mods/AnyCareer/worlds/<world seed>.txt`; prices in `prices.tsv` beside it.
- Map pins go through AnyMap's `anymap.pins` service (`sdk/include/anymap_pins_v1.h`).
