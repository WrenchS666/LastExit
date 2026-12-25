"""LAST EXIT - Chinatown preview with Blender: python3 preview.py <work_dir> <out.png> ex ey ez tx ty tz [fov samples width]"""
import json, math, os, sys  # noqa: E401
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import layout as CT, slots as SL  # noqa: E401,E402
import bpy, to_blender as TB  # noqa: E401,E402
from mathutils import Matrix, Euler  # noqa: E402
W, OUT = sys.argv[1:3]; eye, tgt = [float(v) for v in sys.argv[3:6]], [float(v) for v in sys.argv[6:9]]; fov, spp, rx = (list(map(float, sys.argv[9:12])) + [85, 40, 1280][len(sys.argv) - 9 if len(sys.argv) > 9 else 0:])[:3]
MOD = json.load(open("/home/claude/work/fc/fbx/models.json"))
TB.surfaces = lambda: SL.SURFACES
_m = TB.material
def wet(m):
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]; n = nt.nodes.new("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = .55; g = nt.nodes.new("ShaderNodeNewGeometry"); nt.links.new(g.outputs["Position"], n.inputs["Vector"])
    r = nt.nodes.new("ShaderNodeMapRange"); r.inputs[1].default_value, r.inputs[2].default_value, r.inputs[3].default_value, r.inputs[4].default_value = .44, .56, .30, .03; nt.links.new(n.outputs[0], r.inputs[0])
    for l in list(b.inputs["Roughness"].links): nt.links.remove(l)
    nt.links.new(r.outputs[0], b.inputs["Roughness"])
def mat(slot, tex=None):
    slot = slot.split(".")[0]; m = bpy.data.materials.get(slot)
    if m: return m
    if slot in SL.SURFACES:
        m = _m(slot, os.path.join("/home/claude/work/fc", "tex")); 
        if slot in ("Asphalt", "Pavement", "RoadPaint", "Concrete"): wet(m)
        return m
    m = bpy.data.materials.new(slot); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]; b.inputs["Roughness"].default_value = .5
    def img(p, cs="sRGB"): n = nt.nodes.new("ShaderNodeTexImage"); n.image = bpy.data.images.load(p, check_existing=True); n.image.colorspace_settings.name = cs; return n
    if slot in SL.PICTURES:
        t, base, power = SL.PICTURES[slot]; n = img(os.path.join(W, "tex", t + ".png")); s = nt.nodes.new("ShaderNodeVectorMath"); s.operation = "SCALE"; s.inputs["Scale"].default_value = base; nt.links.new(n.outputs[0], s.inputs[0]); nt.links.new(s.outputs[0], b.inputs["Base Color"])
        if power: nt.links.new(n.outputs[0], b.inputs["Emission Color"]); b.inputs["Emission Strength"].default_value = power * .55
    elif slot in SL.LIGHTS: c, p = SL.LIGHTS[slot]; b.inputs["Base Color"].default_value = (*c, 1); b.inputs["Emission Color"].default_value = (*c, 1); b.inputs["Emission Strength"].default_value = p * .5
    elif slot == "Bars": n = img(os.path.join(W, "tex", "T_CT_Bars.png")); nt.links.new(n.outputs[0], b.inputs["Base Color"]); nt.links.new(n.outputs[1], b.inputs["Alpha"])
    elif slot in SL.STRIPES:
        uv, sp, mt, gt, mx = (nt.nodes.new("ShaderNode" + k) for k in ("UVMap", "SeparateXYZ", "Math", "Math", "MixRGB")); mt.operation, gt.operation = "FRACT", "GREATER_THAN"; mu = nt.nodes.new("ShaderNodeMath"); mu.operation = "MULTIPLY"; mu.inputs[1].default_value = 2.5; gt.inputs[1].default_value = .5
        nt.links.new(uv.outputs[0], sp.inputs[0]); nt.links.new(sp.outputs[0], mu.inputs[0]); nt.links.new(mu.outputs[0], mt.inputs[0]); nt.links.new(mt.outputs[0], gt.inputs[0]); nt.links.new(gt.outputs[0], mx.inputs[0]); mx.inputs[1].default_value = (*SL.STRIPES[slot], 1); mx.inputs[2].default_value = (.62, .60, .55, 1); nt.links.new(mx.outputs[0], b.inputs["Base Color"])
    elif slot.startswith("P_") and slot[2:] in MOD["textures"] and "BC" in MOD["textures"][slot[2:]]: n = img(os.path.join(TB.DL, MOD["textures"][slot[2:]]["BC"])); nt.links.new(n.outputs[0], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = .35
    elif slot.startswith("Glass"): b.inputs["Base Color"].default_value = (.02, .025, .03, 1); b.inputs["Roughness"].default_value = .05
    else: b.inputs["Base Color"].default_value = (*SL.COLOURS.get(slot, (.3, .3, .3)), 1)
    if slot == "Net": b.inputs["Alpha"].default_value = .55
    return m
TB.material = mat
SL.COLOURS.update(Canvas=(.50, .50, .46), Sack=(.27, .215, .13), Cloth=(.2, .2, .2))
bpy.ops.wm.read_factory_settings(use_empty=True)
D = json.load(open(os.path.join(W, "ct_level.json"))); fns = CT.all_meshes(); cache = {}; import numpy as np  # noqa: E401
f = np.array(tgt[:2]) - np.array(eye[:2]); f = f / np.linalg.norm(f)
def near(x, y, size):
    if os.environ.get("VIEWS"): return any(np.hypot(x - v[1], y - v[2]) < 6500 and (x - v[1]) * (v[4] - v[1]) + (y - v[2]) * (v[5] - v[2]) > -2e6 for v in json.loads(os.environ["VIEWS"]))
    d = np.array([x, y]) - np.array(eye[:2]); return np.hypot(*d) < 9000 and d @ f > -1500 - size
for it in D["items"]:
    n = it["mesh"]
    if not n.endswith(("Ground", "Pavements", "RoadPaint", "Hotel")) and not near(it["x"], it["y"], 1300): continue
    if n not in cache:
        if n in fns: o = TB.to_object(n, fns[n]().polys, W); cache[n] = [o.data]; bpy.data.objects.remove(o)
        else:
            p = "/home/claude/work/fc/fbx/%s.fbx" % n; had = set(bpy.data.objects); bpy.ops.import_scene.fbx(filepath=p); new = [o for o in bpy.data.objects if o not in had]; cache[n] = []
            for o in new:
                if o.type == "MESH":
                    o.data.transform(o.matrix_world)
                    for i, s in enumerate(o.material_slots): q = mat(s.material.name.split(".")[0] if not s.material.name.startswith("P_") or True else "", W) if False else None
                    cache[n].append(o.data)
            for me in cache[n]:
                for i, m in enumerate(list(me.materials)):
                    nm = m.name.split(".")[0]; m.name = "old_" + nm if not m.use_nodes or "Image Texture" not in m.node_tree.nodes else m.name; me.materials[i] = mat(nm, W)
            for o in new: bpy.data.objects.remove(o)
    for me in cache[n]:
        o = bpy.data.objects.new(n, me); s = it["scale"]
        o.matrix_world = Matrix.Translation((it["x"] / 100, -it["y"] / 100, it["z"] / 100)) @ Euler((math.radians(it["roll"]), -math.radians(it["pitch"]), -math.radians(it["yaw"])), "XYZ").to_matrix().to_4x4() @ Matrix.Diagonal((s, s, s, 1)); bpy.context.scene.collection.objects.link(o)
VIEWS = json.loads(os.environ.get("VIEWS", "[]"))
for l in D["neon"] + [dict(x=l["x"], y=l["y"], z=l["z"], rgb=(255, 190, 120) if l["warm"] else (210, 230, 255), big=True) for l in D["lamps"]]:
    if not near(l["x"], l["y"], 0): continue
    d = bpy.data.lights.new("n", "POINT"); d.energy = 190 if l["big"] else 110; d.color = [(v / 255) ** 2.2 for v in l["rgb"]]; d.shadow_soft_size = .25; o = bpy.data.objects.new("n", d); o.location = (l["x"] / 100, -l["y"] / 100, l["z"] / 100); o.visible_camera = False; bpy.context.scene.collection.objects.link(o)
sc = bpy.context.scene; sc.view_settings.view_transform = "AgX"; sc.view_settings.exposure = .9
sc.cycles.use_light_tree = True
for OUT, eye, tgt, fov in [(v[0], v[1:4], v[4:7], v[7]) for v in VIEWS] or [(OUT, eye, tgt, fov)]: TB.camera_render(OUT, eye, tgt, fov=fov, res=(int(rx), int(rx * 9 / 16)), samples=int(spp), sun=.05, sky=(.10, .12, .20), sky_power=float(os.environ.get("SKY", .10)))
