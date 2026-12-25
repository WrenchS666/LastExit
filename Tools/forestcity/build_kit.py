"""LAST EXIT - exports every forest city mesh (and its collision mesh) as FBX: python3 build_kit.py <out_dir> [name part]"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
import layout as OL  # noqa: E402
import to_blender as TB  # noqa: E402

out = sys.argv[1]
only = sys.argv[2] if len(sys.argv) > 2 else ""
os.makedirs(out, exist_ok=True)
L = OL.build_level()
used = set(OL.MACHINES) | {i["mesh"] for i in L.items} | {g["mesh"] for g in L.gates}
for name, fn in sorted(OL.all_meshes().items()):
    if name not in used or only not in name:
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    m = fn()
    o = TB.to_object(name, m.polys)
    if len(m.polys) < 9000 and not name.endswith(("Ground", "Cards", "Flame")): TB.soften(o)
    TB.export(o, os.path.join(out, name + ".fbx"))
    if m.col:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        TB.export(TB.to_object(name + "_COL", [(v, "Wall", None) for v in m.col]), os.path.join(out, name + "_COL.fbx"))
    print("OQ", name, len(m.polys), len(m.col), flush=True)
