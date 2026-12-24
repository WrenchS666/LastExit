"""LAST EXIT - renders one floor of a house without Unreal: view_interior.py <house> <floor> <out.png> ex ey ez tx ty tz [fov samples w]"""
import json, math, os, sys  # noqa: E401
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import interior as I, layout as L, kit, to_blender as TB, interior_slots as IS  # noqa: E401,E402
import bpy  # noqa: E402
import build_interiors as BI  # noqa: E402
name, f, out = sys.argv[1], int(sys.argv[2]), sys.argv[3]; v = list(map(float, sys.argv[4:])); eye, tgt = v[:3], v[3:6]; fov, spp, rx = (v[6:] + [80, 24, 1000][len(v) - 6:])[:3]
bpy.ops.wm.read_factory_settings(use_empty=True)
spec = L.HOUSES["SM_FC_" + name]; IS.patch(TB)
m = L.all_meshes()['SM_FC_' + name](); TB.to_object("shell", m.polys, "/home/claude/work/fc/tex")
q, things, lamps = I.interior(spec, f); import furn; print('no', furn.furnish(q, things, spec['seed'] * 10 + f)); things = []; TB.to_object("in", q.polys, "/home/claude/work/fc/tex"); BI.place(things, q, True)
def light(x, y, z, e, c, r=.2):
    d = bpy.data.lights.new("l", "POINT"); d.energy, d.color, d.shadow_soft_size = e, c, r; o = bpy.data.objects.new("l", d); o.location = (x / 100, -y / 100, z / 100); bpy.context.scene.collection.objects.link(o)
for x, y, z in lamps: light(x, y, z, 90, (1, .72, .42), .06)
light(eye[0], eye[1], eye[2] + 25, 60, (.85, .92, 1), .3)
bpy.context.scene.view_settings.view_transform = "AgX"; bpy.context.scene.view_settings.exposure = .7
TB.camera_render(out, eye, tgt, fov=fov, res=(int(rx), int(rx * 9 / 16)), samples=int(spp), sun=.4, sky=(.35, .45, .6), sky_power=1.4)
