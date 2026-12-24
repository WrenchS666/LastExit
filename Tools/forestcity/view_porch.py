"""LAST EXIT - picture of the veranda house without Unreal: view_porch.py <out.png> ex ey ez tx ty tz [fov samples w]"""
import os, sys  # noqa: E401
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy  # noqa: E402
import interior_slots as IS, layout as L, porch, to_blender as TB  # noqa: E401,E402
v = list(map(float, sys.argv[2:])); eye, tgt = v[:3], v[3:6]; fov, spp, rx = (v[6:] + [80, 24, 1200][len(v) - 6:])[:3]
bpy.ops.wm.read_factory_settings(use_empty=True); IS.patch(TB); tex = "/home/claude/work/fc/tex"
spec = L.HOUSES["SM_FC_Farm11W"]; s = 1
m = porch.farmhouse(spec); print("polys", len(m.polys), "tris", sum(len(p[0]) - 2 for p in m.polys), "col", len(m.col))
import interior  # noqa: E402
TB.to_object("h", m.polys, tex)
for f in (0, 1): TB.to_object("i%d" % f, interior.interior(spec, f)[0].polys, tex)
from kit import Mesh  # noqa: E402
g = Mesh(); g.poly([(-4000, -4000, -46), (6000, -4000, -46), (6000, 5000, -46), (-4000, 5000, -46)], "Gravel"); g.merge(porch.tarp_fence(1), 250, -430, -46); g.merge(porch.tarp_fence(2), 1500, -520, -46); g.merge(porch.lumber(), 1900, -760, -46, 8); g.merge(porch.slabs(1), 420, -760, -46); TB.to_object("g", g.polys, tex)
bpy.context.scene.view_settings.view_transform = "AgX"; bpy.context.scene.view_settings.exposure = .4
TB.camera_render(sys.argv[1], eye, tgt, fov=fov, res=(int(rx), int(rx * 9 / 16)), samples=int(spp), sun=.6, sky=(.72, .80, .90), sky_power=1.0)
