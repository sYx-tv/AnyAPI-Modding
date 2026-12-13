# Game asset export (.mesh/.anim -> .glb, .txtr -> .png)

`anymesh2glb.py` is stdlib-only Python 3.8+. It reads your own install; never commit what it writes (game-derived data).

```
python anymesh2glb.py "C:\Program Files (x86)\Steam\steamapps\common\Anymaker" out --character --held
python anymesh2glb.py --one rom\character_anim_project\character\base_torso.anim base_torso.glb rom
```

- `--character`: body, hands, hair and every wearable (`rom/character_anim_project`), outfit pattern textures
  (`rom/textures/pattern`) and `wearables.csv` (item -> male/female .glb, slot, patterns).
- `--held`: held items and weapons (`rom/meshes/inventory`, `rom/meshes/weapons`).
- Skinned files keep the skeleton as a glTF skin and every key pose as a one-frame animation (Blender: Action editor).
- The game is left-handed (Y up, facing +Z, right at +X); the export flips X so nothing is mirrored, and the
  triangle winding is set to agree with the stored normals. Vertex colours go to `COLOR_0`; a node's first texture
  slot is embedded as the base colour texture.
