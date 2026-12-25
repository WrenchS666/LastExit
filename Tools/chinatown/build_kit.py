"""LAST EXIT - exports every Chinatown mesh (and its collision mesh) as FBX: python3 build_kit.py <out_dir> [name parts, comma separated]"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import layout as CT  # noqa: E402
import bpy  # noqa: E402
import to_blender as TB  # noqa: E402

out, only = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else ""
os.makedirs(out, exist_ok=True)
L = CT.build_level(); used = {i["mesh"] for i in L.items} | {g["mesh"] for g in L.gates}
for name, fn in sorted(CT.all_meshes(L).items()):
    if name not in used or not any(o in name for o in only.split(",")): continue
    bpy.ops.wm.read_factory_settings(use_empty=True); m = fn()
    o = TB.to_object(name, m.polys)
    if len(m.polys) < 9000 and not name.endswith(("Ground", "Pavements")): TB.soften(o)
    TB.export(o, os.path.join(out, name + ".fbx"))
    if m.col:
        bpy.ops.wm.read_factory_settings(use_empty=True); TB.export(TB.to_object(name + "_COL", [(v, "Wall", None) for v in m.col]), os.path.join(out, name + "_COL.fbx"))
    print("CT", name, len(m.polys), len(m.col), flush=True)
