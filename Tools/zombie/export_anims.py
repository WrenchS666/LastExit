"""
LAST EXIT - writes the clips of clips.py as FBX animations on the game's zombie skeleton, and the ground each body covers.

    python Tools/zombie/export_anims.py <skeleton.fbx> <zombie.npz> <out_dir> <LEZombieClipDrift.h>
"""
import os, sys

import bpy
import numpy as np
from mathutils import Matrix

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig import FPS, SLICES, Rig, unpack  # noqa: E402
from ground import Skin, settle  # noqa: E402
from clips import CLIPS  # noqa: E402
import recorded  # noqa: E402

src, npz, out, header = sys.argv[1:5]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=src, use_anim=False)
arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
for o in list(bpy.data.objects):
    if o is not arm: bpy.data.objects.remove(o, do_unlink=True)
for a in list(bpy.data.actions): bpy.data.actions.remove(a)
arm.animation_data_clear()
bones = list(arm.data.bones); ix = {b.name: i for i, b in enumerate(bones)}; W = np.array(arm.matrix_world); S = np.linalg.norm(W[:3, 0])
rest = []
for b in bones:
    m = W @ np.array(b.matrix_local); m[:3, :3] /= S
    rest.append((b.name.split(":")[-1], ix[b.parent.name] if b.parent else -1, m))
rig = Rig(rest); skin = Skin(rig, np.load(npz)); R0 = np.array([r[2] for r in rest]); parent = rig.parent
recorded.apply(rig, skin)
rel = [np.linalg.inv(R0[p]) @ R0[i] if p >= 0 else R0[i] for i, p in enumerate(parent)]
scene = bpy.context.scene; scene.render.fps = FPS
os.makedirs(out, exist_ok=True)
UP = np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0], [0, 0, 0, 1.0]])
drifts, report = [], []
for pb in arm.pose.bones: pb.rotation_mode = "QUATERNION"
for name, (A, info) in CLIPS.items():
    settle(rig, skin, A, info, name)
    n = len(A); h = SLICES["hip"].start
    path = np.zeros((n, 2))
    if info.get("travel"):   # the capsule covers this ground in the game, the clip itself stays on the spot
        p = A[:, h:h + 2].copy(); k = np.hanning(9) / np.hanning(9).sum()
        path = np.stack([np.convolve(np.pad(p[:, i], 4, "edge"), k, "valid") for i in (0, 1)], 1); path -= path[0]
        at = np.minimum(np.arange(0, n + 2, 3), n - 1)
        drifts.append((name, (n - 1) / FPS, path[at] * 100))
    act = bpy.data.actions.new(name); arm.animation_data_create(); arm.animation_data.action = act
    prev = {}; slide = []
    for f in range(n):
        D, X = rig.solve(unpack(A[f])); X = X - np.array([path[f, 0], -path[f, 1], 0])
        G = np.zeros((len(bones), 4, 4)); G[:, 3, 3] = 1; G[:, :3, :3] = D @ R0[:, :3, :3]; G[:, :3, 3] = X
        slide.append(X[rig.idx["LeftFoot"]])
        for i, b in enumerate(bones):
            # Unreal turns the file's y-up root node (the armature, which it then drops) and not the hips: they carry the turn.
            L = np.linalg.inv(rel[i]) @ (np.linalg.inv(G[parent[i]]) @ G[i] if parent[i] >= 0 else UP @ G[i])
            pb = arm.pose.bones[b.name]; q = Matrix(L[:3, :3].tolist()).to_quaternion()
            if b.name in prev and q.dot(prev[b.name]) < 0: q.negate()
            prev[b.name] = q; pb.rotation_quaternion = q; pb.keyframe_insert("rotation_quaternion", frame=f)
            if parent[i] < 0: pb.location = (L[:3, 3] / S).tolist(); pb.keyframe_insert("location", frame=f)
    scene.frame_start, scene.frame_end = 0, n - 1
    # Check: the armature shows what was solved.
    scene.frame_set(n // 2); D, X = rig.solve(unpack(A[n // 2])); X = X - np.array([path[n // 2, 0], -path[n // 2, 1], 0])
    err = max(np.linalg.norm(np.array((arm.matrix_world @ arm.pose.bones[b.name].matrix).translation) - UP[:3, :3] @ X[i]) for i, b in enumerate(bones))
    v = info.get("speed"); s = np.array(slide); on = s[:, 2] < np.percentile(s[:, 2], 20) + .004; sp = np.median(np.gradient(s[:, 1], 1 / FPS)[on]) if v else 0
    report.append("%-18s %5.2fs err %.4f m%s" % (name, (n - 1) / FPS, err, " speed %.2f measured %.2f" % (v, sp) if v else "")); print(report[-1])
    bpy.ops.object.select_all(action="DESELECT"); arm.select_set(True); bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(filepath=os.path.join(out, name + ".fbx"), use_selection=True, object_types={"ARMATURE"}, add_leaf_bones=False, bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False,
                             bake_anim_use_all_actions=False, bake_anim_force_startend_keying=True, bake_anim_step=1, bake_anim_simplify_factor=0, primary_bone_axis="Y", secondary_bone_axis="X", use_armature_deform_only=False)
    bpy.data.actions.remove(act)
s = open(header, encoding="utf-8").read(); a = s.index("\t\t\tAdd(TEXT("); b = s.index("\t\t\treturn M;")
rows = "".join("\t\t\tAdd(TEXT(\"%s\"), %.3ff, { %s });\n" % (n, l, ", ".join("{%.1ff, %.1ff}" % tuple(p) for p in pts)) for n, l, pts in drifts)
s = s[:a] + rows + s[b:]
c0 = s.index("#pragma once") + 14; c1 = s.index("#include")
s = s[:c0] + "// Written by Tools/zombie/export_anims.py: the smoothed horizontal hips path of each clip that moves the body (staggers,\n// falls, get-ups, deaths), in mesh space (X = the zombie's left, Y = forward, cm), every Step seconds. The clip stays on\n// the spot; the game moves the capsule along this path.\n\n" + s[c1:]
open(header, "w", encoding="utf-8").write(s)
