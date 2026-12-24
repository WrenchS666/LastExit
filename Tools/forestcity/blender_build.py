"""
LAST EXIT - makes the game's own models with Blender and keeps them in one .blend file.

    blender.exe -b --factory-startup -P Tools/forestcity/blender_build.py -- <fbx folder> <library.blend> [meshes,chinatown,library] [chinatown fbx folder]

meshes:Heli builds only the parts with that in their name.

meshes:  every building, room set, prop and machine -> FBX (what build_map.py imports into Unreal)
chinatown: the same for the second map (needs models.json of the first)
library: LastExit_Models.blend with two scenes: "Models" (one of each, sorted in rows) and "Grayhollow" (the whole map, linked)
"""
import json
import os
import re
import runpy
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); GEN = os.path.join(ROOT, "SourceArt", "Generated", "ForestCity")
OUT, LIB = sys.argv[sys.argv.index("--") + 1:][:2]; STAGES = (sys.argv[sys.argv.index("--") + 3:] or ["meshes,chinatown,library"])[0].split(",")
if os.path.isdir(os.path.join(ROOT, "SourceArt", "Downloaded")): os.environ.setdefault("LE_SCANS", os.path.join(ROOT, "SourceArt", "Downloaded")); [os.environ.setdefault(k, os.path.join(GEN, "tex")) for k in ("LE_TEX", "LE_INTTEX")]
CT = (sys.argv[sys.argv.index("--") + 4:] or [os.path.join(ROOT, "SourceArt", "Generated", "Chinatown", "fbx")])[0]
TEX = os.environ.get("LE_TEX", "/home/claude/work/fc/tex"); sys.path.insert(0, HERE); sys.dont_write_bytecode = True
import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

T0 = time.time()
def log(*a): print("OQ [%4d s]" % (time.time() - T0), *a, flush=True)


def meshes():
    part = next(s for s in STAGES if s.startswith("meshes"))[7:]; sys.argv = ["build_kit.py", OUT] + [part] * bool(part); runpy.run_path(os.path.join(HERE, "build_kit.py"), run_name="build_kit_run"); log("kit done")
    if part: return
    import build_interiors
    build_interiors.main(OUT); log("interiors done")


def chinatown():
    """In its own process part: the two plans share module names."""
    for n in [n for n, q in sys.modules.items() if str(getattr(q, "__file__", "") or "").startswith(HERE)]: del sys.modules[n]
    d = os.path.join(os.path.dirname(HERE), "chinatown"); os.environ["LE_MODELS"] = os.path.join(OUT, "models.json"); sys.path.insert(0, d); sys.argv = ["build_kit.py", CT]
    runpy.run_path(os.path.join(d, "build_kit.py"), run_name="build_kit_run"); sys.path.remove(d); log("chinatown done")
    for n in [n for n, q in sys.modules.items() if str(getattr(q, "__file__", "") or "").startswith(os.path.dirname(HERE))]: del sys.modules[n]


GROUPS = (("Machines", r"Heli|Power(Box|Lever)|RoofRack|Genset|PortableGen|Repeater|ClockMovement|SawLine"), ("Interiors", r"_I\d$"), ("Houses", r"House|Farm"), ("Landmarks", r"Church|Hospital|Factory|MarketHall|ClockTower"),
          ("Street blocks", r"Brick|Plaster|Modern|Siding|Plank|Passage"), ("Ground", r"Ground|Pavements"), ("Nature", r"Fir|Bare|Fern|Rock|Cliff|Boulder|Stump|Log|Snag|Shrub|Grass|Nettles|Periwinkle|Roots|Twigs|BarkBits"), ("Props", r"."))


def dress(m, s, files):
    """A scan's or a tree's own picture, or a plain colour."""
    m.use_nodes = True; nt = m.node_tree; nt.nodes.clear(); o, b = nt.nodes.new("ShaderNodeOutputMaterial"), nt.nodes.new("ShaderNodeBsdfPrincipled"); nt.links.new(b.outputs[0], o.inputs[0]); b.inputs["Roughness"].default_value = .8
    n = s[2:] if s.startswith("P_") else {"Bark": "bark_brown_02", "BarkBare": "bark_brown_02"}.get(s, s); pic = os.path.join(TEX, "T_FC_FirCards_BC.png") if s == "FirCards" else next((f for f in files if os.path.basename(f).startswith(n + "_diff")), None) or next((f for f in files if os.path.basename(os.path.dirname(f)) == n and os.path.basename(f).lower().startswith("diffuse")), None)
    if not pic: c = {"GroundMix": (.10, .085, .06)}.get(s, (.3, .29, .27)); b.inputs["Base Color"].default_value = m.diffuse_color = (*c, 1); return
    def img(f): t = nt.nodes.new("ShaderNodeTexImage"); t.image = bpy.data.images.load(f, check_existing=True); return t
    t = img(pic); nt.links.new(t.outputs[0], b.inputs["Base Color"]); a = next((f for f in files if os.path.basename(f).startswith(n + "_alpha")), None)
    if a: q = img(a); q.image.colorspace_settings.name = "Non-Color"; nt.links.new(q.outputs[0], b.inputs["Alpha"])
    elif pic.endswith(".png"): nt.links.new(t.outputs[1], b.inputs["Alpha"])


def library():
    import interior_slots as IS, to_blender as TB  # noqa: E401
    bpy.ops.wm.read_factory_settings(use_empty=True); TB.MARK = False; IS.patch(TB); sc = bpy.context.scene; sc.name = "Models"; have = {}
    names = sorted(f[:-4] for f in os.listdir(OUT) if f.endswith(".fbx") and not re.search(r"_COL$|_LOD\d$|Cards$|Flame", f[:-4])); cols = {}
    for g, _ in GROUPS: cols[g] = bpy.data.collections.new(g); sc.collection.children.link(cols[g])
    def slot(n): return re.sub(r"\.\d{3}$", "", n)
    known = set(IS.PICTURES) | set(IS.PLAIN) | set(TB.surfaces()) | set(TB.PLAIN) | {"Graffiti", "WindowGlow"}; files = [os.path.join(d, f) for d, _, fs in os.walk(TB.DL) for f in fs if re.search(r"diff|alpha", f, re.I) and f.lower().endswith((".jpg", ".png"))]
    for n in names:
        old = set(bpy.data.objects); bpy.ops.import_scene.fbx(filepath=os.path.join(OUT, n + ".fbx")); new = [o for o in bpy.data.objects if o not in old]; o = next((q for q in new if q.type == "MESH"), None)
        if o is None: continue
        me = o.data; me.transform(o.matrix_world)
        for i, m in enumerate(me.materials):
            if m is None: continue
            s = slot(m.name)
            if s in known:
                if slot(m.name) == m.name and not m.get("le"): m.name = "imported"
                k = TB.material(s, TEX); k["le"] = 1; me.materials[i] = k
            else:                                              # scans and trees
                k = bpy.data.materials.get("S_" + s) or m; k.name = "S_" + s
                if not k.get("le"): k["le"] = 1; dress(k, s, files)
                me.materials[i] = k
        for q in new: bpy.data.objects.remove(q)
        me.name = n; have[n] = me
    y = 0.0
    for g, pat in GROUPS:
        mine = [n for n in names if n in have and next(a for a, p in GROUPS if re.search(p, n)) == g]; x = 0.0; deep = 0.0
        for n in mine:
            b = [Vector(v.co) for v in have[n].vertices]; lo, hi = (Vector(f(v[i] for v in b) for i in range(3)) for f in (min, max)); wide, dy = hi.x - lo.x, hi.y - lo.y
            if x > 160: x = 0.0; y += deep + 3; deep = 0.0
            o = bpy.data.objects.new(n, have[n]); cols[g].objects.link(o); o.location = (x - lo.x, y - lo.y, 0); x += wide + 2; deep = max(deep, dy); o.asset_mark() if g != "Ground" else None
        y += deep + 12; log(g, len(mine))
    # the map, made of the same meshes
    p = next((q for q in (os.path.join(GEN, "fc_level.json"), "/home/claude/work/fc/fc_level.json") if os.path.exists(q)), None); D = json.load(open(p)); town = bpy.data.scenes.new("Grayhollow"); c = bpy.data.collections.new("Town"); town.collection.children.link(c); k = 0
    for i in D["items"] + D["gates"]:
        if i["mesh"] not in have: continue
        o = bpy.data.objects.new(i["mesh"], have[i["mesh"]]); c.objects.link(o); s = i.get("s", i.get("scale", 1)) or 1; s = s if isinstance(s, (int, float)) else 1; k += 1
        o.matrix_world = Matrix.Translation((i["x"] / 100, -i["y"] / 100, i.get("z", 0) / 100)) @ Matrix.Rotation(-0.017453292519943295 * i.get("yaw", 0), 4, "Z") @ Matrix.Scale(s, 4)
    wood = bpy.data.collections.new("Forest"); town.collection.children.link(wood)
    for n, at in D["forest"].items():
        for x, y1, z, yaw, _, _, s in at if n in have else ():
            o = bpy.data.objects.new(n, have[n]); wood.objects.link(o); k += 1; o.matrix_world = Matrix.Translation((x / 100, -y1 / 100, z / 100)) @ Matrix.Rotation(-0.017453292519943295 * yaw, 4, "Z") @ Matrix.Scale(s, 4)
    for n in names:
        if re.search("Ground_", n) and n in have: c.objects.link(bpy.data.objects.new(n + "_map", have[n]))
    for s in (sc, town):
        s.world = bpy.data.worlds.get("Dusk") or bpy.data.worlds.new("Dusk"); s.world.use_nodes = True; b = s.world.node_tree.nodes.get("Background"); b.inputs[0].default_value, b.inputs[1].default_value = (.50, .55, .62, 1), 1.0
        l = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN")); l.data.energy, l.rotation_euler = 1.5, (.8, .15, 2.6); s.collection.objects.link(l); s.unit_settings.system = "METRIC"
    for m in [m for m in bpy.data.materials if not m.users]: bpy.data.materials.remove(m)
    for im in list(bpy.data.images):
        if not im.users: bpy.data.images.remove(im)
    os.makedirs(os.path.dirname(os.path.abspath(LIB)), exist_ok=True); bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(LIB), compress=True, relative_remap=True); log("library", len(have), "models,", k, "placed in the map,", os.path.getsize(LIB) // 1024, "KB")


if any(s.startswith("meshes") for s in STAGES): meshes()
if "chinatown" in STAGES: chinatown()
if "library" in STAGES: library()
log("FINISHED")
