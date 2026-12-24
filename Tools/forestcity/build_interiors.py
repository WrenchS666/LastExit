"""LAST EXIT - bakes flats and scanned furniture into one mesh per house and floor: python3 build_interiors.py <out_dir> [house part]"""
import json, math, os, re, sys  # noqa: E401
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402
import nature_props as NP  # noqa: E402
CACHE = {}


def place(things, col, missing_ok=True, into=None):
    """Puts the scans on their spots; "top": on whatever stands there already. col: kit Mesh that gets the collision boxes."""
    tops, objs = [], []
    for it in things:
        if not it: continue
        scan, x, y, z, yaw, solid = it; me, size = NP.get(scan)
        if me is None: continue
        if z == "top":
            z = next((t for (a, b, r, t) in reversed(tops) if math.hypot(a - x, b - y) < r), None)
            if z is None: continue
        o = bpy.data.objects.new(scan, me); bpy.context.scene.collection.objects.link(o)
        o.matrix_world = Matrix.Translation((x / 100, -y / 100, z / 100)) @ Matrix.Rotation(-math.radians(yaw), 4, "Z"); objs.append(o)
        sx, sy, sz = (s * 100 for s in size); tops.append((x, y, max(sx, sy) * .5, z + sz))
        if solid:
            a = abs(round(yaw / 90) % 2); hx, hy = ((sy, sx) if a else (sx, sy)); hx, hy = hx * .46, hy * .46; col.box(x - hx, y - hy, z, x + hx, y + hy, z + min(sz, 200), "Wood", True, False)
    return objs


def main(out, only=""):
    import furn, interior as I, layout as L, to_blender as TB  # noqa: E401
    os.makedirs(out, exist_ok=True); report = {}
    for name, spec in L.HOUSES.items():
        if only not in name: continue
        for f in range(spec["floors"]):
            bpy.ops.wm.read_factory_settings(use_empty=True); NP.CACHE.clear()
            m, things, lamps = I.interior(spec, f); no = furn.furnish(m, things, spec['seed'] * 10 + f); things = [t for t in things if t and t[0] in no]; o = TB.to_object("%s_I%d" % (name, f), m.polys); objs = place(things, m)
            for q in objs: q.data = q.data.copy(); q.data.transform(q.matrix_world); q.matrix_world = Matrix()
            bpy.ops.object.select_all(action="DESELECT")
            for q in objs + [o]: q.select_set(True)
            bpy.context.view_layer.objects.active = o
            if objs: bpy.ops.object.join()
            full = "%s_I%d" % (name, f); o.name = full; TB.export(o, os.path.join(out, full + ".fbx")); tris = sum(len(p.vertices) - 2 for p in o.data.polygons); slots = [s.name for s in o.data.materials]
            bpy.ops.wm.read_factory_settings(use_empty=True); TB.export(TB.to_object(full + "_COL", [(v, "Wall", None) for v in m.col]), os.path.join(out, full + "_COL.fbx"))
            report[full] = dict(lamps=lamps, tris=tris); print(full, tris, len(slots), "slots", len(m.col), "col", len(objs), "of", len(things), flush=True)
    json.dump(report, open(os.path.join(out, "interiors.json"), "w"))


if __name__ == "__main__": main(*sys.argv[1:])
