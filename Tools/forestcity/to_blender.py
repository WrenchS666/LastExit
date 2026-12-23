"""LAST EXIT - turns kit meshes into Blender objects / FBX files, and renders previews."""
import math
import os

import bpy

# slot: (texture, tile metres, tint, emission)
LOOK = {
    "Siding": ("Siding", 2.0, (1, 1, 1), 0), "Panel": ("Concrete", 3.0, (1, 1, 1), 0), "FloorWood": ("FloorWood", 2.0, (1, 1, 1), 0),
    "Wall": ("Plaster", 3.0, (0.78, 0.62, 0.42), 0), "Brick": ("Brick", 2.1, (1, 1, 1), 0), "Stone": ("Stone", 2.0, (0.9, 0.9, 0.9), 0),
    "Concrete": ("Concrete", 3.0, (0.9, 0.9, 0.9), 0), "Trim": ("Concrete", 2.0, (1.15, 1.1, 1.0), 0), "RoofTile": ("RoofTile", 2.0, (1, 1, 1), 0),
    "Metal": ("PaintedMetal", 2.0, (0.32, 0.4, 0.42), 0), "Rust": ("Rust", 1.5, (1, 1, 1), 0), "Wood": ("Wood", 1.6, (1, 1, 1), 0),
    "Paint": ("PaintedMetal", 2.4, (0.62, 0.62, 0.58), 0), "FloorTile": ("FloorTile", 1.6, (1, 1, 1), 0), "InteriorWall": ("InteriorWall", 3.0, (1, 1, 1), 0),
    "Pavement": ("Pavement", 2.4, (1, 1, 1), 0), "Cobble": ("Cobble", 2.0, (1, 1, 1), 0), "Asphalt": ("Asphalt", 4.0, (1, 1, 1), 0),
    "Glass": (None, 1, (0.02, 0.025, 0.03), 0), "GlassLit": (None, 1, (1.0, 0.55, 0.2), 3.0), "Dark": (None, 1, (0.02, 0.02, 0.02), 0),
    "Fabric": (None, 1, (0.35, 0.1, 0.08), 0), "Lamp": (None, 1, (1.0, 0.62, 0.3), 12), "Sign": ("SignAtlas", 0, (1, 1, 1), 0), "SignLit": ("SignAtlas", 0, (1, 1, 1), 2.0)}


def material(slot, tex=None):
    m = bpy.data.materials.get(slot)
    if m:
        return m
    m = bpy.data.materials.new(slot)
    if not tex:
        return m
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    name, tile, tint, em = LOOK[slot]
    b.inputs["Base Color"].default_value = (*tint, 1)
    b.inputs["Roughness"].default_value = 0.08 if slot.startswith("Glass") else 0.8
    if name:
        uv = nt.nodes.new("ShaderNodeUVMap")
        mp = nt.nodes.new("ShaderNodeMapping")
        k = 1 / tile if tile else 1
        mp.inputs["Scale"].default_value = (k, k, 1)
        nt.links.new(uv.outputs[0], mp.inputs[0])

        def img(s, cs):
            n = nt.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(os.path.join(tex, "T_FC_%s_%s.png" % (name, s)), check_existing=True)
            n.image.colorspace_settings.name = cs
            nt.links.new(mp.outputs[0], n.inputs[0])
            return n
        c = img("BC", "sRGB")
        mul = nt.nodes.new("ShaderNodeVectorMath")
        mul.operation = "MULTIPLY"
        mul.inputs[1].default_value = tint
        nt.links.new(c.outputs[0], mul.inputs[0])
        nt.links.new(mul.outputs[0], b.inputs["Base Color"])
        if em:
            nt.links.new(mul.outputs[0], b.inputs["Emission Color"])
        if tile:
            nm = nt.nodes.new("ShaderNodeNormalMap")
            sep = nt.nodes.new("ShaderNodeSeparateColor")
            o = img("ORH", "Non-Color")
            nt.links.new(o.outputs[0], sep.inputs[0])
            nt.links.new(sep.outputs[1], b.inputs["Roughness"])
            nm.inputs[0].default_value = 0.8
            nt.links.new(img("N", "Non-Color").outputs[0], nm.inputs[1])
            nt.links.new(nm.outputs[0], b.inputs["Normal"])
    elif em:
        b.inputs["Emission Color"].default_value = (*tint, 1)
    b.inputs["Emission Strength"].default_value = em
    return m


def to_object(name, polys, tex=None):
    """polys: (verts cm, slot, uvs). Y is negated for Blender; the FBX importer negates it back."""
    vs, fs, mi, uvs, slots, index = [], [], [], [], [], {}
    for (pts, slot, uv) in polys:
        f = []
        for p in reversed(pts):
            k = (round(p[0], 2), round(p[1], 2), round(p[2], 2))
            i = index.get(k)
            if i is None:
                i = index[k] = len(vs)
                vs.append((k[0] / 100, -k[1] / 100, k[2] / 100))
            f.append(i)
        if len(set(f)) < 3:
            continue
        if slot not in slots:
            slots.append(slot)
        fs.append(f)
        mi.append(slots.index(slot))
        uvs += list(reversed(uv)) if uv else [(0, 0)] * len(f)
    me = bpy.data.meshes.new(name)
    me.from_pydata(vs, [], fs)
    for s in slots:
        me.materials.append(material(s, tex))
    me.polygons.foreach_set("material_index", mi)
    lay = me.uv_layers.new(name="UVMap")
    lay.data.foreach_set("uv", [c for u in uvs for c in u])
    me.update()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def export(o, path):
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=False)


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
