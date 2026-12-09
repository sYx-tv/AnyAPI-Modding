#!/usr/bin/env python3
"""AnyApocalypse balance check: builds the table dumper, then checks the recipe graph.

  python native/tools/anyapocalypse_check.py

Checks: every recipe input can be obtained (gathered, found or crafted); no recipe loop makes something from
nothing (a cycle whose output beats its input); each output's raw cost (cheapest chain, in gathered units) rises
with its tier; bench unlock order works (no bench needs itself, the starter benches need no blueprint and no power
bench); crafting times are sane. Exit code 1 on any error. Warnings are printed but don't fail.
"""
import os, subprocess, sys, tempfile
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
NATIVE = os.path.dirname(HERE)
GATHERED = {"apoc_log": 1, "apoc_stone": 1, "apoc_iron_ore": 1.5, "apoc_copper_ore": 1.5, "apoc_coal": 1.2, "apoc_sand": 1,
            "apoc_crude_oil": 3, "apoc_scrap_metal": 1, "apoc_latex": 1.5, "apoc_cloth": 1, "apoc_aluminium": 4, "apoc_potato": 1,
            "apoc_corn": 1, "apoc_tomato": 1, "apoc_wheat": 1, "apoc_blueprint": 20, "apoc_military_alloy": 25, "apoc_circuit_core": 25,
            "apoc_power_cell": 25, "meat": 2, "water": 0.5, "apoc_glass": 3, "apoc_rubber": 2.5, "apoc_plastic": 2.5, "apoc_copper": 3,
            "apoc_steel": 3, "apoc_wiring": 2,
            # APOC_VAULT bunker-only materials (boss drops and vaults only)
            "apoc_mutagen_gland": 40, "apoc_composite_plate": 40, "apoc_servo_actuator": 40, "apoc_reactor_core": 150}
BENCH_OF_PART = {"apoc_bench_sawmill": "Sawmill", "apoc_bench_workbench": "Workbench", "apoc_bench_forge": "Forge",
                 "apoc_bench_machine_shop": "Machine Shop", "apoc_bench_electronics": "Electronics Bench", "apoc_bench_refinery": "Refinery",
                 "apoc_bench_gunsmith": "Gunsmith Bench", "apoc_bench_stove": "Camp Stove", "apoc_bench_fab_lab": "Fab Lab"}
POWERED = {"Machine Shop", "Electronics Bench", "Refinery", "Fab Lab"}


def dump():
    exe = os.path.join(tempfile.gettempdir(), "anyapocalypse_dump")
    cxx = os.environ.get("CXX", "g++")
    subprocess.run([cxx, "-std=c++20", "-O1", "-I", NATIVE, os.path.join(HERE, "anyapocalypse_dump.cpp"), "-o", exe], check=True)
    return subprocess.run([exe], check=True, capture_output=True, text=True).stdout


def main():
    rows = [l.split("\t") for l in dump().splitlines() if l]
    things = {}
    recipes = []
    for r in rows:
        if r[0] in ("material", "part", "tool", "gun"):
            things[r[1]] = int(r[3] if r[0] == "material" else r[-1])
        elif r[0] == "recipe":
            inputs = [(s.split(":")[0], int(s.split(":")[1])) for s in r[8].split(",") if s]
            recipes.append(dict(id=r[1], out=r[2], count=int(r[3]), bench=r[4], seconds=float(r[5]), bp=r[6] == "1", tier=int(r[7]), inputs=inputs))
    errors, warnings = [], []
    # 1. inputs obtainable
    made = {r["out"] for r in recipes}
    for r in recipes:
        for i, _ in r["inputs"]:
            if i not in made and i not in GATHERED:
                errors.append(f"{r['id']}: input {i} can't be gathered, found or crafted")
    # 2. raw cost by fixed point (cheapest recipe per unit)
    cost = dict(GATHERED)
    for _ in range(50):
        changed = False
        for r in recipes:
            if all(i in cost for i, _ in r["inputs"]):
                c = sum(cost[i] * n for i, n in r["inputs"]) / r["count"] + r["seconds"] / 60.0
                if r["out"] not in cost or c < cost[r["out"]] - 1e-9:
                    if r["out"] in GATHERED and c < GATHERED[r["out"]] * 0.5:
                        errors.append(f"{r['id']}: makes {r['out']} for {c:.2f}, under half its gathered value {GATHERED[r['out']]} (free-ish loop)")
                    cost[r["out"]] = c
                    changed = True
        if not changed:
            break
    for t in things:
        if t not in cost and t not in GATHERED:
            warnings.append(f"{t}: no recipe reaches it (loot only)")
    # 3. tier vs cost (warning only)
    by_tier = defaultdict(list)
    for r in recipes:
        if r["out"] in cost and r["out"].startswith("apoc_") and things.get(r["out"]) is not None:
            by_tier[r["tier"]].append(cost[r["out"]])
    avg = {t: sum(v) / len(v) for t, v in by_tier.items()}
    tiers = sorted(avg)
    for a, b in zip(tiers, tiers[1:]):
        if avg[b] < avg[a] * 0.8:
            warnings.append(f"tier {b} items average {avg[b]:.1f} raw, cheaper than tier {a} ({avg[a]:.1f})")
    # 4. bench unlock order
    bench_recipe = {}
    for r in recipes:
        if r["out"] in BENCH_OF_PART:
            bench_recipe.setdefault(r["out"], []).append(r)
    for part, name in BENCH_OF_PART.items():
        for r in bench_recipe.get(part, []):
            if r["bench"] == name:
                errors.append(f"{part} is made at itself")
    for starter in ("apoc_bench_workbench", "apoc_bench_sawmill", "apoc_bench_forge", "apoc_bench_stove"):
        rs = bench_recipe.get(starter, [])
        if not rs or all(r["bp"] or r["bench"] in POWERED for r in rs):
            errors.append(f"{starter}: starter bench needs a blueprint or a powered bench")
    gen = [r for r in recipes if r["out"] == "apoc_gen_wood"]
    if not gen or all(r["bench"] in POWERED for r in gen):
        errors.append("apoc_gen_wood must be makeable without power, or powered benches can never start")
    # 5. times
    for r in recipes:
        if r["seconds"] > 180:
            warnings.append(f"{r['id']}: {r['seconds']:.0f} s craft")
    print(f"anyapocalypse_check: {len(recipes)} recipes, {len(things)} things, {len(cost)} priced")
    for t in sorted(avg):
        print(f"  tier {t}: average raw cost {avg[t]:.1f}")
    for w in warnings:
        print("WARN", w)
    for e in errors:
        print("ERROR", e)
    print("anyapocalypse_check:", "FAIL" if errors else "ok")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
