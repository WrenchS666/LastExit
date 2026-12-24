"""LAST EXIT - scanned furniture for the flats, reduced: get(scan) -> (mesh in metres, back to +y in Blender / front to +y in the kit, size)."""
import json, os, re  # noqa: E401
import bpy
import numpy as np
from mathutils import Matrix
DL = os.environ.get("LE_SCANS", "/home/claude/work/dl"); CACHE = {}
# triangles, scale, turn (degrees) where the scan does not look the way the others do
SPEC = {}
TEXTURES = {}


def slot_of(m):
    for n in (m.node_tree.nodes if m and m.use_nodes else ()):
        if n.type == "TEX_IMAGE" and n.image:
            k = re.match(r"(.*)_(diff|nor_gl|arm|rough|metal)", os.path.basename(n.image.filepath or n.image.name))
            if k: return k.group(1)
    return None


def get(scan):
    if scan in CACHE: return CACHE[scan]
    p = os.path.join(DL, scan, scan + ".gltf")
    if not os.path.exists(p): CACHE[scan] = (None, None); return CACHE[scan]
    budget, scale, turn = (SPEC.get(scan) or (1800, 1, 0)); had = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=p); new = [o for o in bpy.data.objects if o not in had]; ms = [o for o in new if o.type == "MESH"]
    bpy.context.view_layer.update()
    for o in ms: o.data = o.data.copy(); o.data.transform(o.matrix_world); o.parent = None; o.matrix_world = Matrix()
    for o in ms:
        for i, m in enumerate(o.data.materials):
            s = slot_of(m); q = m
            if s: q = bpy.data.materials.get("P_" + s)
            if s and not q: q = m; q.name = "P_" + s
            o.data.materials[i] = q
    bpy.ops.object.select_all(action="DESELECT")
    for o in ms: o.select_set(True)
    bpy.context.view_layer.objects.active = ms[0]
    if len(ms) > 1: bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active; t = sum(len(q.vertices) - 2 for q in o.data.polygons)
    if t > budget * 1.05:
        d = o.modifiers.new("d", "DECIMATE"); d.ratio = budget / t; bpy.ops.object.modifier_apply(modifier="d")
    b = np.array([v.co for v in o.data.vertices]); lo, hi = b.min(0), b.max(0); c = (lo + hi) / 2
    o.data.transform(Matrix.Rotation(np.radians(turn), 4, "Z") @ Matrix.Scale(scale, 4) @ Matrix.Translation((-c[0], -c[1], -lo[2]))); me = o.data; me.use_fake_user = True
    b = np.array([v.co for v in me.vertices]); size = b.max(0) - b.min(0)
    for q in new:
        try: bpy.data.objects.remove(q, do_unlink=True)
        except ReferenceError: pass
    CACHE[scan] = (me, tuple(float(x) for x in size)); return CACHE[scan]
