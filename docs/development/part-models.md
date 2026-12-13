# Part models from Blender

Make a part's look in Blender instead of in code. You export the model as a `.glb`
file, and the converter (`native/part_model.h`) turns it into the game's part mesh:
colours, paint slots and connection faces included.

- **Artists:** read [the artist guide](#artist-guide). You need Blender and the game,
  but no code.
- **Mod authors:** read [baking models into a mod](#baking-models-into-a-mod).

![The sample part in Blender and after the converter](part-models/pipeline-proof.png)

Status: the converter is tested on a real Blender 5.0 export (`native/tests/part_model_test.cpp`).
The `.mesh` format and vertex layout are **proven**, because every generated part mod writes
them. The axis mapping is **likely**: glTF's Y up, +Z front matches the game's, and the
mapping is a rotation, not a mirror. The in-game check is the sample's left-side "L", which
must read as an L and not a backwards J. Reloading a world to pick up a changed model,
without restarting the game, is **unproven**.

## Artist guide

### What you need

- [Blender](https://www.blender.org/download/) 5.0 (free). Exporting works in 4.2 and
  newer, but the starter files below are saved in 5.0.
- The game with AnyAPI and the **AnyModelLab** test mod installed.
- The starter files in [`part-models/`](part-models/): `AnyPartStarter.blend` (empty
  scene with the grid and colours set up) and `sample_firebox.blend` (a finished
  example to copy from).

### 1. Size and grid

- 1 Blender unit is 1 metre. Leave the scene scale at 1.0.
- The game builds on a grid of **cells**. One cell is **8 cm** (0.08 m). Every part
  fills a whole box of cells, such as 1x1x1, 2x1x3 or 3x3x3.
- Cell (0, 0, 0) is centred on Blender's world origin, so a 1-cell part runs from
  -4 cm to +4 cm on every axis. A 3x3x3 part runs from -12 cm to +12 cm. The
  starter file has wire boxes named `REF_...` showing 1 cell and 3x3x3 cells. They
  are guides only and are never exported.
- Keep the model inside its cells. Up to 4 mm may poke out (bolt heads, handles).
  Anything further out makes the part take another row of cells.
- The **front** of the part is what you see in Blender's **Front view** (numpad 1),
  so the front faces Blender's -Y. Top is Blender's +Z. The arrow `REF_FRONT_this_way`
  in the starter file points to the front.

### 2. Shape and detail budget

- Aim for **under 2,000 triangles** per part. Stock parts are a few hundred. The
  converter warns above 6,000 and refuses above 60,000.
- The stock look is chunky and simple: bevelled boxes, 8 to 20-sided cylinders, flat
  colours, bolt heads. A Bevel modifier with 1 to 2 segments goes a long way.
- Modifiers are fine (Bevel, Mirror, Array), as long as **Apply Modifiers** is
  ticked when you export (step 5).
- Flat or smooth shading both work. The game uses the normals Blender exports.
- Closed shapes only. The game draws one side of each face, so a single plane is
  invisible from behind.

### 3. Colours (no textures)

Parts are flat colour: no image textures and no UV unwrapping. Each face takes the
colour of its **material**:

| Material name | What it does in game |
|---|---|
| `PAINT1` | Paint slot 1: the main body. The paint tool recolours it. |
| `PAINT2` | Paint slot 2: secondary panels, painted separately |
| `PAINT3` … `PAINT10` | More paint slots, each painted on its own |
| any other name | Always that material's **Base Color** (the colour you pick in Blender) |

- The starter file already has `PAINT1`–`PAINT10` and the stock greys: `DARK_GREY`
  (port frames), `LIGHT_GREY` (bolt heads), `MID_GREY`, `TEAL` (port pads), `BLACK`
  and `RUST`. Use these first. Add your own materials for other colours.
- Paint slots look grey on a freshly placed part until it is painted. The paint tool
  fills one slot per click.
- If you used vertex painting instead, it works too, on faces whose material is not a
  `PAINT` slot.

### 4. Connection points (ports)

Where a pipe, shaft or wire should connect, add an **Empty** (Add > Empty > Single
Arrow) and name it starting with `PORT`, for example `PORT_fuel` or `PORT_flue`. Put
it on the **outside face** of the part, over the cell where the connection goes. The
converter snaps it to the nearest outside face of that cell.

If a part has no PORT empties, every side becomes a connection face. For the AnyModelLab
test part, every port is a data port. The mod author turns them into the right kind
(fuel, mechanical and so on) when the part goes into a real mod.

### 5. Export

1. **File > Export > glTF 2.0 (.glb/.gltf)**.
2. Format: **glTF Binary (.glb)**.
3. Include: leave the defaults (empties must be exported, so don't tick "Selected
   Objects" unless they are selected too).
4. Transform: **+Y Up** ticked (the default).
5. Mesh: tick **Apply Modifiers**.
6. Compression: leave it **off**.
7. Name the file after the part, for example `firebox.glb`. The file name becomes the
   part's name and id. Renaming it later loses the parts already placed in saves.

`.obj` export also works (default axes, Materials on), but OBJ cannot carry empties. To
mark a port in an OBJ, use a tiny cube named `PORT_...`.

### 6. Test it in game

1. Copy the `.glb` into `<game folder>\AnyAPI and Modding\AnyModelLab\`. The mod creates
   that folder the first time it runs.
2. Start the game and load a world. Each model is a part named after its file, in the
   **Miscellaneous** category.
3. Next to each model there is now a `<name>.report.txt` with its size in cells, paint
   slots, ports and any warnings. If the part is missing, the reason is in that report.
4. To change the model, export again over the same file and reload the world. If the
   old look stays, restart the game.

Common problems:

| Report says | Fix |
|---|---|
| "over 4 m across" | Modelled in the wrong units. 1 unit = 1 m, one cell = 0.08 |
| "far from the world origin" | Move the model to the origin, then apply its location (Ctrl+A) |
| "is compressed" | Untick Compression in the export |
| "no triangles found" | Nothing was exported: check the Include options |
| cells larger than expected | Something pokes out more than 4 mm. Check the size line |
| "PORT_x is not on the outside" | Move the empty onto the part's outer face |

## Editing an existing part

AnyModelLab also works the other way: it takes any part already in the game into Blender
and back, both stock parts and the ones our mods generate (laser, turbos and so on).

![The AnyLaser mesh, and the same mesh after a Blender edit](part-models/part-roundtrip-proof.png)

1. Start the game and load a world once. Every part mesh is now in
   `AnyAPI and Modding\AnyModelLab\export\` as `<mesh name>.glb`, for example
   `anylaser_laser_a.glb`. Paint areas come out as `PAINT1`, `PAINT2` materials, and other
   colours as `C_rrggbb` materials.
2. Open it in Blender (File > Import > glTF 2.0) and edit it with the rules above.
3. Export it as `.glb` into `AnyAPI and Modding\AnyModelLab\replace\` with the **same name**.
4. Load a world. That part now uses your mesh, and `replace\<name>.report.txt` says what
   happened. The original is kept in `replace\backup\`. Delete your `.glb` from `replace`
   to put the original back at the next world load.

A replacement changes how the part looks, not its size in cells or its connection faces.
Keep the edit inside the original's cells. Everyone in a co-op game needs the same
replacement files.

Status: the export/import round trip is tested (`part_model_test`: colours, paint slots and
winding survive), including a real Blender 5.0 edit of the AnyLaser mesh. Replacing a mesh in
game is **likely**: it writes the file before the world loads its meshes, the same timing our
part mods use. It has not been tested in game yet.

## Zombie looks

The same flow works for zombies, starting from a stock look instead of a blank file.
The tool is `native/zombie_model.h`, run in game by AnyModelLab.

![A stock zombie and a Blender edit of it, posed by the game's own poses](part-models/zombie-proof.png)

1. **Get a stock zombie.** Start the game once with AnyModelLab. Every stock look is
   written from your own install to `AnyAPI and Modding\AnyModelLab\zombies\stock\`:
   `zombie_a.glb` to `zombie_x.glb` (the 24 normal looks) and `venom_zombie.glb`.
   Nothing from the game ships with the mod.
2. **Edit it in Blender** (File > Import > glTF 2.0). Each colour is its own material,
   named `C_rrggbb`. Change a material's Base Color to recolour every face that uses it.
   You can reshape the body and add pieces (helmet, armour, growths, spikes) as new
   objects. No rigging is needed. The empties named `REF_bone_...` show where the bones
   are. Leave them, they are not exported. Keep the zombie standing where it is, in
   metres, about 1.8 m tall, facing the same way.
3. **Export** as `.glb` (same settings as parts), into
   `AnyAPI and Modding\AnyModelLab\zombies\`. The name must start with the look you
   started from, for example `zombie_c_helmet.glb` or `venom_zombie_big.glb`.
4. **Set its stats** in the `.txt` with the same name, written with defaults the first
   time:
   `kind` (basic, fast, tank, acid or ambush: which stock zombie it behaves like),
   `health`, `walk`, `run`, `damage`, and `spawn` (how often it spawns next to the basic
   zombie's 1.0; 0 = never).
5. **Load a world.** The new kind spawns with the others. The `.report.txt` beside the
   model says what happened.

How it works: every vertex of the edited model takes the bone weights of the nearest
stock vertex. So a helmet follows the head and armour follows the chest, through every
stock pose (idle, walk, run, stalk, swim, attack, jump, stun, sleeping). Pieces far from
the body (over 15 cm) still follow the nearest body part, and the report counts them.
New animations or a different skeleton are not possible with this.

Status: the `.anim` reader and writer are **proven** on all 50 stock zombie files: the
24 looks, venom, and their LODs are parsed and rewritten byte for byte. The posed
preview above uses the file's own poses. That the game draws a rewritten file the same
way is **likely**. Adding a zombie kind through `zombie_definition_container._add_definitions`
is **likely** (AnyApocalypse uses the same route), but it has not been tested in game yet.

`.anim` layout notes are at the top of `zombie_model.h`. `native/tools/part_models/zombie_cli.cpp`
exports, imports and checks files from the command line.

## Baking models into a mod

A mod can ship models inside its DLL instead of building meshes in code:

1. Put the `.glb` files in `native/models/<mod>/`.
2. In `native/CMakeLists.txt`, add the same `add_custom_command` that AnyModelLab uses.
   It runs `tools/part_models/embed_models.cmake`, which turns every model file into
   `<mod>_embedded.h`, a byte array per file, with no Python needed. Add the generated
   folder to the target's include path.
3. At start-up, convert with `partmodel::from_glb(bytes)` and write the mesh with
   `partmodel::encode_mesh(stock, model, name)`, the same way `anymodellab_mod.cpp` does.
   The header comes from a stock mesh read at run time, so no game file ships.
4. `model.cell_min` / `cell_max` give the part's zone. `model.ports` give each PORT's
   cell and face direction (0 x-, 1 x+, 2 y-, 3 y+, 4 z-, 5 z+) for the definition's
   `surfaces`. Use `partmodel::zones_json` and `surfaces_json` for the simple case.

Tools:

- `native/tools/part_models/part_model_cli.cpp` prints a model's report and the zones and
  surfaces JSON, and can write a preview `.mesh`. It builds on any OS:
  `g++ -std=c++20 -I native -I sdk/include native/tools/part_models/part_model_cli.cpp`.
- `native/tools/part_models/make_starter.py` rebuilds the starter and sample `.blend`
  files and the sample `.glb`. Run it with
  `blender --background --python native/tools/part_models/make_starter.py -- <out dir>`.
  The bpy module from PyPI works too.

Converter rules, in `part_model.h`: positions are taken as exported (glTF and Blender OBJ
are Y up and front +Z, the same as the game). Triangles are stored in the reverse winding,
as every generated mesh is. Colours are linear and go to sRGB bytes. A plain colour within
distance 2 of a paint marker is moved off it, so that it does not paint by accident.
Mirrored objects (negative scale) are handled. Objects named `REF...` are skipped.
