"""Builds the Blender starter file and the sample part for the part-model pipeline (docs/development/part-models.md).

Run with Blender (or the bpy module):
    blender --background --python native/tools/part_models/make_starter.py -- <out_dir>
Writes <out_dir>/AnyPartStarter.blend (cell grid, PAINT1..PAINT10 and stock grey materials, a 1-cell guide) and
<out_dir>/sample_firebox.blend + sample_firebox.glb (a 3x3x3-cell sample part with two PORT empties).
Everything here is made from scratch; nothing comes from the game.
"""
import math
import os
import sys

import bpy

CELL = 0.08
PAINT = [(153, 0, 0), (153, 38, 0), (153, 76, 0), (153, 114, 0), (153, 153, 0),
         (76, 153, 0), (0, 153, 0), (0, 153, 153), (0, 0, 153), (76, 0, 153)]
# Stock-look plain colours (part-paint-markers notes): port frames, bolt heads, mid grey, port pads.
PLAIN = {"DARK_GREY": (51, 51, 51), "LIGHT_GREY": (198, 198, 198), "MID_GREY": (113, 113, 113),
         "TEAL": (19, 102, 102), "BLACK": (24, 24, 26), "RUST": (120, 62, 34)}


def lin(c):
    s = c / 255.0
    return s / 12.92 if s <= 0.04045 else ((s + 0.055) / 1.055) ** 2.4


def material(name, rgb):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    col = (lin(rgb[0]), lin(rgb[1]), lin(rgb[2]), 1.0)
    m.diffuse_color = col                       # solid-mode viewport colour
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = col
        bsdf.inputs["Roughness"].default_value = 0.8
    m.use_fake_user = True                      # keep unused palette materials in the file
    return m


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.unit_settings.system = "METRIC"
    s.unit_settings.scale_length = 1.0
    s.unit_settings.length_unit = "CENTIMETERS"
    for i, rgb in enumerate(PAINT):
        material(f"PAINT{i + 1}", rgb)
    for n, rgb in PLAIN.items():
        material(n, rgb)


def link(obj):
    bpy.context.scene.collection.objects.link(obj)
    return obj


def box(name, lo, hi, mat, bevel=0.0):
    """Axis-aligned box in BLENDER coordinates (x right, y back, z up)."""
    import bmesh
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = lo[0] if v.co.x < 0 else hi[0]
        v.co.y = lo[1] if v.co.y < 0 else hi[1]
        v.co.z = lo[2] if v.co.z < 0 else hi[2]
    bm.to_mesh(me)
    bm.free()
    me.materials.append(bpy.data.materials[mat])
    ob = link(bpy.data.objects.new(name, me))
    if bevel > 0:
        mod = ob.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel
        mod.segments = 2
        mod.limit_method = "ANGLE"
    return ob


def cylinder(name, centre, radius, z0, z1, mat, seg=16):
    import bmesh
    me = bpy.data.meshes.new(name)
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=radius, radius2=radius, depth=z1 - z0)
    for v in bm.verts:
        v.co.x += centre[0]
        v.co.y += centre[1]
        v.co.z += (z0 + z1) / 2
    bm.to_mesh(me)
    bm.free()
    me.materials.append(bpy.data.materials[mat])
    return link(bpy.data.objects.new(name, me))


def empty(name, at):
    ob = link(bpy.data.objects.new(name, None))
    ob.empty_display_type = "SINGLE_ARROW"
    ob.empty_display_size = 0.04
    ob.location = at
    return ob


def guide(name, cells_lo, cells_hi):
    lo = [(c - 0.5) * CELL for c in cells_lo]
    hi = [(c + 0.5) * CELL for c in cells_hi]
    ob = box(name, lo, hi, "MID_GREY")
    ob.display_type = "WIRE"
    ob.hide_render = True
    return ob


def setup_views():
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                for space in area.spaces:
                    if space.type == "VIEW_3D":
                        space.overlay.grid_scale = CELL      # one grid line per cell (zoomed-in levels subdivide by 10)
                        space.overlay.grid_subdivisions = 1
                        space.clip_start = 0.001
    ts = bpy.context.scene.tool_settings
    ts.use_snap = False
    ts.snap_elements = {"INCREMENT"}


def save(path):
    bpy.ops.wm.save_as_mainfile(filepath=path, compress=True)


def export_glb(path):
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_apply=True, export_yup=True,
                              export_materials="EXPORT", export_draco_mesh_compression_enable=False)


def starter(out):
    reset()
    guide("REF_one_cell", (0, 0, 0), (0, 0, 0))
    guide("REF_3x3x3_cells", (-1, -1, -1), (1, 1, 1))
    front = empty("REF_FRONT_this_way", (0, -0.16, 0))
    front.rotation_euler = (math.radians(90), 0, 0)   # single arrow points -Y: the part's front
    setup_views()
    save(os.path.join(out, "AnyPartStarter.blend"))


def firebox(out):
    """Sample: a small wood firebox, 3 x 3 x 3 cells (0.24 m), front = Blender -Y."""
    reset()
    h = 1.5 * CELL  # 0.12, the outside of a 3x3x3 part
    box("Base", (-h, -h, -h), (h, h, -h + 0.016), "DARK_GREY", 0.002)
    box("Body", (-h + 0.008, -h + 0.016, -h + 0.016), (h - 0.008, h - 0.008, h - 0.028), "PAINT1", 0.006)
    box("Top", (-h + 0.004, -h + 0.004, h - 0.028), (h - 0.004, h - 0.004, h - 0.018), "DARK_GREY", 0.003)
    # Door on the front (-Y), hinged on the LEFT so a mirrored import shows at once.
    box("Door", (-0.075, -h + 0.008, -0.06), (0.06, -h + 0.016, 0.05), "PAINT2", 0.003)
    for i, z in enumerate((-0.045, 0.035)):
        box(f"Hinge{i}", (-0.085, -h + 0.004, z), (-0.072, -h + 0.012, z + 0.012), "BLACK")
    box("Handle", (0.04, -h - 0.003, -0.012), (0.05, -h + 0.008, 0.022), "LIGHT_GREY", 0.002)
    for i in range(3):
        z = -0.04 + i * 0.018
        box(f"Vent{i}", (-0.05, -h + 0.006, z), (0.035, -h + 0.009, z + 0.007), "BLACK")
    # Flue at the back-left of the top.
    cylinder("Flue", (-0.06, 0.06), 0.026, h - 0.018, h, "DARK_GREY", 20)
    cylinder("FlueCap", (-0.06, 0.06), 0.018, h - 0.004, h + 0.0005, "BLACK", 20)
    # Fuel hatch on the back (+Y).
    box("FuelHatch", (-0.035, h - 0.008, -0.07), (0.035, h, -0.01), "MID_GREY", 0.002)
    box("FuelPad", (-0.02, h - 0.002, -0.055), (0.02, h + 0.0005, -0.025), "TEAL")
    # Corner bolts.
    for sx in (-1, 1):
        for sy in (-1, 1):
            box(f"Bolt{sx}{sy}", (sx * 0.105 - 0.005, sy * 0.105 - 0.005, -h + 0.016), (sx * 0.105 + 0.005, sy * 0.105 + 0.005, -h + 0.022), "LIGHT_GREY")
    # An "L" on the left side (x-) to check left/right in game.
    # Seen from outside on the left, +Y (back) is on the viewer's left, so the upright sits at the back end.
    box("MarkL_a", (-h + 0.004, 0.008, -0.03), (-h + 0.0085, 0.02, 0.04), "TEAL")
    box("MarkL_b", (-h + 0.004, -0.03, -0.03), (-h + 0.0085, 0.02, -0.018), "TEAL")
    empty("PORT_flue", (-0.06, 0.06, h))       # top face
    empty("PORT_fuel", (0.0, h, -0.04))        # back face
    guide("REF_3x3x3_cells", (-1, -1, -1), (1, 1, 1))
    setup_views()
    save(os.path.join(out, "sample_firebox.blend"))
    export_glb(os.path.join(out, "sample_firebox.glb"))
    bpy.ops.wm.obj_export(filepath=os.path.join(out, "sample_firebox.obj"), export_colors=False, export_materials=True)


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out = os.path.abspath(argv[0] if argv else ".")
    os.makedirs(out, exist_ok=True)
    starter(out)
    firebox(out)
    print("wrote", out)
