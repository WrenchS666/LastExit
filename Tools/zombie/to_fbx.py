"""
LAST EXIT - puts the zombies made by make_zombies.py on the game's zombie skeleton (Blender as a Python module).

    python Tools/zombie/to_fbx.py <skeleton.fbx> <in_dir> <out_dir> [names...]

<skeleton.fbx> is the character the zombie animations were made for: only its bones are used, so every clip keeps working.
"""
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

src, inp, out = sys.argv[1:4]
for name in sys.argv[4:] or ("Civil", "Bare", "Patient", "Worker"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=src, use_anim=False)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    for o in list(bpy.data.objects):
        if o is not arm:
            bpy.data.objects.remove(o, do_unlink=True)
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    arm.animation_data_clear()
    z = np.load(os.path.join(inp, name + ".npz"))
    # File space (y up, cm) -> armature space (its object transform turns and scales it into Blender's).
    v = z["v"]
    world = np.stack([v[:, 0], -v[:, 2], v[:, 1]], 1) / 100.0
    inv = np.array(arm.matrix_world.inverted())
    local = world @ inv[:3, :3].T + inv[:3, 3]
    me = bpy.data.meshes.new("SK_Z_" + name)
    me.from_pydata(local.tolist(), [], z["t"].tolist())
    uv = me.uv_layers.new(name="UV")
    uv.data.foreach_set("uv", z["uv"].reshape(-1))
    me.polygons.foreach_set("material_index", z["m"].astype(int).tolist())
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    for m in ("Skin", "Cloth", "Bits"):
        me.materials.append(bpy.data.materials.new("M_Z_" + m))
    n = np.stack([z["n"][:, 0], -z["n"][:, 2], z["n"][:, 1]], 1) @ inv[:3, :3].T
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    me.normals_split_custom_set_from_vertices(n.tolist())
    ob = bpy.data.objects.new("SK_Z_" + name, me)
    bpy.context.scene.collection.objects.link(ob)
    ob.parent = arm
    prefix = next(b.name for b in arm.data.bones if b.name.endswith("Hips"))[:-4]
    W = z["w"].copy()
    # Four bones per vertex.
    order = np.argsort(-W, axis=1)
    for row, o in enumerate(order):
        W[row, o[4:]] = 0
    W /= np.maximum(W.sum(1, keepdims=True), 1e-6)
    for k, b in enumerate(z["names"]):
        g = ob.vertex_groups.new(name=prefix + str(b))
        idx = np.nonzero(W[:, k] > 0.004)[0]
        for i in idx:
            g.add([int(i)], float(W[i, k]), "REPLACE")
    mod = ob.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True); arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    path = os.path.join(out, "SK_Z_%s.fbx" % name)
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, bake_anim=False, mesh_smooth_type="OFF",
                             use_tspace=False, primary_bone_axis="Y", secondary_bone_axis="X", use_armature_deform_only=False)
    print(name, len(v), "verts", len(z["t"]), "tris", len(arm.data.bones), "bones", arm.name, tuple(round(s, 4) for s in arm.scale))
