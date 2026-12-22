"""
LAST EXIT - weapon light that clamps on the pistol's rail (Blender as a Python module or `blender -b -P`).

    python Tools/blender/build_pistol_light.py [out_dir]

Same weapon space as build_pistol.py (X muzzle, Y right, Z up, cm). Three material slots: 0 dark polymer, 1 bare aluminium of
the reflector, 2 the lens (glows when the light is on). Lens centre: see LEPistol::Lamp in LEPistolComponent.cpp.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
from mathutils import Matrix
from build_pistol import boolean, box, clean, cyl, finish, join, mat, paint, prism, triangulate

Z = -2.72          # axis of the lamp
X0, X1 = 9.7, 16.3  # back of the housing, front of the bezel


def build():
    # Housing: a rounded box behind, a round head in front.
    r = 1.28
    prof = [(-1.02, -0.98), (1.02, -0.98), (1.28, -1.7), (1.28, -3.2), (0.86, -3.98), (-0.86, -3.98), (-1.28, -3.2), (-1.28, -1.7)]
    body = prism("Body", prof, "x", X0, 13.4)
    head = cyl("Head", (12.6, 0, Z), (X1, 0, Z), r + 0.16, r + 0.24)
    body = boolean(body, head, "UNION")
    # Clamp around the rail, with a cross bolt.
    clamp = boolean(prism("Clamp", [(-1.42, -1.5), (1.42, -1.5), (1.5, -0.45), (1.42, 0.06), (1.1, 0.06), (1.1, -0.52), (-1.1, -0.52), (-1.1, 0.06), (-1.42, 0.06), (-1.5, -0.45)],
                          "x", 10.4, 13.0), box("c", 11.3, 12.1, -2, 2, -0.2, 0.3))
    body = boolean(body, clamp, "UNION")
    # Cooling grooves round the head, hollow front.
    grooves = []
    for x in (14.0, 14.5, 15.0):
        ring = cyl("g", (x, 0, Z), (x + 0.22, 0, Z), 2.2)
        grooves.append(boolean(ring, cyl("h", (x - 1, 0, Z), (x + 1, 0, Z), r + 0.06)))
    body = boolean(body, grooves)
    body = boolean(body, cyl("c", (15.35, 0, Z), (17.5, 0, Z), r - 0.02, r + 0.1))
    finish(body, 0.06, 2, 34)
    paint(body, "Body")
    parts = [body]
    bolt = cyl("Bolt", (11.7, -1.78, -0.95), (11.7, 1.78, -0.95), 0.36, seg=20)
    bolt = boolean(bolt, box("c", 11.62, 11.78, 1.62, 2.2, -1.6, -0.3))
    parts.append(paint(finish(bolt, 0.03, 1), "Metal"))
    # Switch paddles at the back, on both sides of the trigger guard.
    for s in (-1, 1):
        lever = prism("Lever", [(9.75, -2.1), (9.05, -2.0), (8.85, -2.75), (9.2, -3.25), (9.75, -3.3)], "y", min(s * 0.86, s * 1.22), max(s * 0.86, s * 1.22))
        parts.append(paint(finish(lever, 0.07, 2), "Body"))
    # Reflector ring and lens.
    refl = boolean(cyl("Ring", (15.42, 0, Z), (15.95, 0, Z), r - 0.02), cyl("c", (15.3, 0, Z), (16.2, 0, Z), r - 0.30, r - 0.05))
    parts.append(paint(finish(refl, 0.02, 1), "Metal"))
    parts.append(paint(cyl("Lens", (15.40, 0, Z), (15.56, 0, Z), r - 0.10, seg=36), "Lens"))
    return join("SM_Pistol_Light", parts)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-") and not a.endswith(".py")]
    out = args[0] if args else os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "SourceArt", "Generated", "Pistol")
    os.makedirs(out, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    ob = build()
    triangulate(ob)
    order = [m.name for m in ob.data.materials]
    print(ob.name, len(ob.data.polygons), "tris, slots", order, [round(v, 2) for v in ob.dimensions])
    bpy.ops.object.select_all(action="SELECT")
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=1.1, island_margin=0.02); bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.wm.save_as_mainfile(filepath="/tmp/PistolLight.blend")
    ob.data.transform(Matrix.Scale(0.01, 4))
    bpy.ops.export_scene.fbx(filepath=os.path.join(out, "SM_Pistol_Light.fbx"), use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=False, use_tspace=False)


if __name__ == "__main__":
    main()
