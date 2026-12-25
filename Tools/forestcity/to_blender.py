"""LAST EXIT - turns kit meshes into Blender objects / FBX files, and renders previews."""
import json
import math
import os

import bpy

MARK = True      # previews: show faces seen from behind
DL = os.environ.get("LE_SCANS", "/home/claude/work/dl")
REAL = os.environ.get("LE_REAL", os.environ.get("LE_INTTEX", "/home/claude/work/fc/real"))      # real_tex.py
PLAIN = {"Dial": (0.62, 0.59, 0.48), "Glass": (0.02, 0.025, 0.03), "Dark": (0.012, 0.012, 0.012), "Fabric": (0.16, 0.045, 0.035), "Lamp": (1.0, 0.6, 0.27)}


def surfaces():
    """The table of build_map.py, so a preview shows the same materials as the game."""
    import ast
    src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "build_map.py")).read()
    return ast.literal_eval(src[src.index("SURFACES = {") + 11:src.index("NO_MOSS")])


def relief(m, mapping, nor, arm=None):
    """Normal map (DirectX) and roughness for a preview material."""
    nt = m.node_tree; b = nt.nodes["Principled BSDF"]; t, s, i, c, k = (nt.nodes.new("ShaderNode" + n) for n in ("TexImage", "SeparateColor", "Invert", "CombineColor", "NormalMap"))
    t.image = bpy.data.images.load(nor, check_existing=True); t.image.colorspace_settings.name = "Non-Color"; nt.links.new(mapping.outputs[0], t.inputs[0]); nt.links.new(t.outputs[0], s.inputs[0])
    nt.links.new(s.outputs[1], i.inputs["Color"]); nt.links.new(s.outputs[0], c.inputs[0]); nt.links.new(i.outputs[0], c.inputs[1]); nt.links.new(s.outputs[2], c.inputs[2]); nt.links.new(c.outputs[0], k.inputs["Color"]); nt.links.new(k.outputs[0], b.inputs["Normal"])
    if arm:
        a, q = nt.nodes.new("ShaderNodeTexImage"), nt.nodes.new("ShaderNodeSeparateColor"); a.image = bpy.data.images.load(arm, check_existing=True); a.image.colorspace_settings.name = "Non-Color"
        nt.links.new(mapping.outputs[0], a.inputs[0]); nt.links.new(a.outputs[0], q.inputs[0]); nt.links.new(q.outputs[1], b.inputs["Roughness"])


def material(slot, tex=None):
    """tex: folder with surfaces.json (previews only). Faces seen from behind show up magenta."""
    m = bpy.data.materials.get(slot)
    if m:
        return m
    m = bpy.data.materials.new(slot)
    if not tex:
        return m
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    s = surfaces().get(slot)
    if s:
        name, tile, tint = s[:3]
        files = {k: os.path.join(REAL, "T_FR_%s_%s.jpg" % (name[1:], k)) for k in ("BC", "ARM", "N")} if name[0] == "@" else json.load(open(os.path.join(tex, "surfaces.json"))).get(name) or {k: os.path.join(tex, "T_FC_%s_%s.png" % (name, k)) for k in ("BC", "ARM")}
        uv, mp = nt.nodes.new("ShaderNodeUVMap"), nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1 / tile, 1 / tile, 1)
        nt.links.new(uv.outputs[0], mp.inputs[0])

        def img(k, cs):
            n = nt.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(os.path.join(DL, files[k]), check_existing=True)
            n.image.colorspace_settings.name = cs
            nt.links.new(mp.outputs[0], n.inputs[0])
            return n
        mul = nt.nodes.new("ShaderNodeVectorMath")
        mul.operation, mul.inputs[1].default_value = "MULTIPLY", tint
        nt.links.new(img("BC", "sRGB").outputs[0], mul.inputs[0])
        nt.links.new(mul.outputs[0], b.inputs["Base Color"])
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(img("ARM", "Non-Color").outputs[0], sep.inputs[0])
        nt.links.new(sep.outputs[1], b.inputs["Roughness"])
        b.inputs["Metallic"].default_value = s[5]
        if "N" in files: relief(m, mp, os.path.join(DL, files["N"]))
    else:
        b.inputs["Base Color"].default_value = (*PLAIN.get(slot, (0.4, 0.4, 0.4)), 1)
        b.inputs["Roughness"].default_value = 0.08 if slot == "Glass" else 0.7
        if slot == "Lamp":
            b.inputs["Emission Color"].default_value, b.inputs["Emission Strength"].default_value = (*PLAIN[slot], 1), 12
    if not MARK: return m
    g, mix, em = nt.nodes.new("ShaderNodeNewGeometry"), nt.nodes.new("ShaderNodeMixShader"), nt.nodes.new("ShaderNodeEmission")
    em.inputs[0].default_value = (1, 0, 1, 1)
    nt.links.new(g.outputs["Backfacing"], mix.inputs[0]); nt.links.new(b.outputs[0], mix.inputs[1]); nt.links.new(em.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], nt.nodes["Material Output"].inputs[0])
    return m


def to_object(name, polys, tex=None):
    """polys: (verts cm, slot, uvs). Y is negated for Blender; the FBX importer negates it back."""
    vs, fs, mi, uvs, slots, index = [], [], [], [], [], {}
    for (pts, slot, uv) in polys:
        f = []; uv = list(reversed(uv)) if uv else [(0, 0)] * len(pts)
        for p in reversed(pts):
            k = (round(p[0], 2), round(p[1], 2), round(p[2], 2))
            i = index.get(k)
            if i is None:
                i = index[k] = len(vs)
                vs.append((k[0] / 100, -k[1] / 100, k[2] / 100))
            f.append(i)
        keep = [i for i in range(len(f)) if f[i] != f[i - 1]]      # corners that fell together (the poles of a ball)
        f, uv = [f[i] for i in keep], [uv[i] for i in keep]
        if len(f) < 3 or len(set(f)) < len(f):
            continue
        if slot not in slots:
            slots.append(slot)
        fs.append(f)
        mi.append(slots.index(slot))
        uvs += uv
    me = bpy.data.meshes.new(name)
    me.from_pydata(vs, [], fs)
    for s in slots:
        me.materials.append(material(s, tex))
    me.polygons.foreach_set("material_index", mi)
    lay = me.uv_layers.new(name="UVMap")
    lay.data.foreach_set("uv", [c for u in uvs for c in u])
    me.update()
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); me.set_sharp_from_angle(angle=math.radians(41))
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def soften(o, width=.009):
    """No edge in the world is a knife: every hard edge gets a narrow bevel that catches the light (Blender's bevel, normals of the flat faces kept)."""
    bpy.context.view_layer.objects.active = o; o.select_set(True)
    b = o.modifiers.new("edges", "BEVEL"); b.width = width; b.segments = 1; b.limit_method = "ANGLE"; b.angle_limit = math.radians(50); b.harden_normals = True; b.use_clamp_overlap = True; b.loop_slide = True
    n = o.modifiers.new("normals", "WEIGHTED_NORMAL"); n.keep_sharp = True; n.weight = 100
    for k in ("edges", "normals"): bpy.ops.object.modifier_apply(modifier=k)
    return o


def export(o, path):
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="OFF", add_leaf_bones=False, bake_space_transform=False)


def camera_render(path, eye, target, fov=75, res=(960, 540), samples=16, sun=2.0, sky=(0.35, 0.42, 0.52), sky_power=0.6):
    """eye / target in kit cm."""
    from mathutils import Vector
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples, sc.cycles.use_denoising, sc.cycles.max_bounces = samples, True, 3
    sc.render.resolution_x, sc.render.resolution_y = res
    if not sc.world:
        sc.world = bpy.data.worlds.new("w")
        sc.world.use_nodes = True
        l = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
        l.data.energy, l.data.angle, l.rotation_euler = sun, 0.1, (0.8, 0.15, 2.6)
        sc.collection.objects.link(l)
        c = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
        sc.collection.objects.link(c)
        sc.camera = c
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (*sky, 1)
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = sky_power
    c = sc.camera
    c.data.angle, c.data.clip_start = math.radians(fov), 0.05
    e, t = (Vector((p[0] / 100, -p[1] / 100, p[2] / 100)) for p in (eye, target))
    c.location, c.rotation_euler = e, (t - e).to_track_quat("-Z", "Y").to_euler()
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
