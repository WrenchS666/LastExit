"""
LAST EXIT - forest and scanned props for the forest city (Blender as a Python module):

    python3 nature.py <SourceArt/Downloaded> <tex_dir> <fbx_dir> [trees|props|all]

Trees are grown here (trunk with scanned pine bark, branches as cards made of scanned fir twigs) with three detail levels
and a card for the distance. Props are Poly Haven scans (CC0) cut down to game budgets. Metres, z up, file names
SM_FC_<name>.fbx, detail levels _LOD1.., simple collision _COL. models.json lists what the Unreal builder needs to know.
"""
import json
import math
import os
import re
import sys

import bpy
import cv2
import numpy as np
from mathutils import Matrix, Vector

SRC, TEX, FBX = sys.argv[1:4]
WHAT = sys.argv[4] if len(sys.argv) > 4 else "all"
os.makedirs(FBX, exist_ok=True)
INFO = os.path.join(FBX, "models.json")
info = json.load(open(INFO)) if os.path.exists(INFO) else {}


def clean():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mesh_object(name, V, F, M, UV, slots, N=None, col=None):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in V], [], [tuple(f) for f in F])
    for s in slots:
        me.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
    me.polygons.foreach_set("material_index", M)
    me.polygons.foreach_set("use_smooth", [True] * len(F))
    uv = me.uv_layers.new(name="UV0")
    uv.data.foreach_set("uv", np.asarray(UV, float).ravel())
    if col is not None:
        c = me.color_attributes.new("Col", "BYTE_COLOR", "CORNER")
        li = np.empty(len(me.loops), int); me.loops.foreach_get("vertex_index", li)
        c.data.foreach_set("color", np.asarray(col, float)[li].ravel())
    if N is not None:
        N = np.asarray(N, float); N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-9
        me.normals_split_custom_set_from_vertices(N.tolist())
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def export(objs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.fbx(filepath=os.path.join(FBX, name + ".fbx"), use_selection=True, object_types={"MESH"}, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS", mesh_smooth_type="OFF", use_tspace=False,
                             colors_type="LINEAR", bake_space_transform=False, add_leaf_bones=False, bake_anim=False)


def box_col(name, boxes):
    """boxes: (cx, cy, z0, sx, sy, sz) or cylinders ('c', x, y, z0, r, h)"""
    V, F = [], []
    for b in boxes:
        k = len(V)
        if b[0] == "c":
            _, x, y, z, r, h = b; n = 8
            for zz in (z, z + h):
                V += [(x + r * math.cos(i * 2 * math.pi / n), y + r * math.sin(i * 2 * math.pi / n), zz) for i in range(n)]
            F += [(k + i, k + (i + 1) % n, k + n + (i + 1) % n, k + n + i) for i in range(n)] + [tuple(k + n + i for i in range(n)), tuple(k + n - 1 - i for i in range(n))]
        else:
            x, y, z, sx, sy, sz = b
            V += [(x + i * sx / 2, y + j * sy / 2, z + q * sz) for q in (0, 1) for (i, j) in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
            F += [tuple(k + i for i in f) for f in ((3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7))]
    o = mesh_object(name + "_COL", V, F, [0] * len(F), [(0, 0)] * sum(len(f) for f in F), ["Col"])
    export([o], name + "_COL")


# ------------------------------------------------------------------------------------------------ trees
class Tree:
    def __init__(self, name, seed, H, r, bare, spread, per, gap, dead=False, lean=.02):
        self.name, self.rng, self.H, self.r, self.bare, self.spread, self.per, self.gap, self.dead = name, np.random.default_rng(seed), H, r, bare, spread, per, gap, dead
        g = self.rng
        t = np.linspace(0, 1, 14)
        self.axis = np.stack([np.cumsum(g.normal(0, lean, 14)) * .12 * H / 10, np.cumsum(g.normal(0, lean, 14)) * .12 * H / 10, t * H], 1); self.axis[0, :2] = 0
        self.branches = []
        z = bare * H
        while z < H * .985:
            t0 = z / H; live = (z - bare * H) / (H - bare * H)
            L = spread * (min(1, .35 + live * 4.5)) * (1 - live) ** .8 * H * .16 + .35
            n = per if live > .02 else 2
            a0 = g.uniform(0, 360)
            for i in range(n):
                self.branches.append(dict(z=z + g.uniform(-.12, .12), yaw=a0 + i * 360 / n + g.uniform(-16, 16), L=L * g.uniform(.72, 1.12), up=(26 * live - 16) + g.uniform(-9, 9), droop=g.uniform(.16, .34) * (1 - .6 * live),
                                          sheet=3 if dead else (2 if live < .12 or g.random() < .10 else int(g.integers(0, 2))), roll=g.uniform(-14, 14)))
            z += gap * g.uniform(.75, 1.25) * (1 - .45 * live)
        # Dead stubs on the bare trunk.
        for z in np.arange(1.6, bare * H, .55 if not dead else .8):
            self.branches.append(dict(z=z + g.uniform(-.2, .2), yaw=g.uniform(0, 360), L=g.uniform(.4, 1.5), up=g.uniform(-28, 8), droop=.1, sheet=3, roll=g.uniform(-80, 80)))

    def centre(self, z):
        return np.array([np.interp(z, self.axis[:, 2], self.axis[:, i]) for i in (0, 1)] + [z])

    def build(self, name, keep=1.0, wide=1.0, segs=3, sides=9, cross=True):
        V, F, M, UV, N, C = [], [], [], [], [], []
        rad = lambda z: self.r * ((1 - z / self.H) ** .85 * .93 + .07) * (1 + .75 * math.exp(-z * 2.6)) * (0.8 if self.dead and z > self.H * .9 else 1)
        zs = np.concatenate([[-.35, 0, .3, .8], np.linspace(1.8, self.H * (.995 if not self.dead else .97), 9 if sides > 6 else 5)])
        for i, z in enumerate(zs):
            c = self.centre(max(z, 0)); c[2] = z
            for j in range(sides + 1):
                a = j / sides * 2 * math.pi; rr = rad(max(z, 0)) * (1 + (.16 * math.sin(a * 3 + 1) + .1 * math.sin(a * 5)) * math.exp(-max(z, 0) * 1.7))
                d = np.array([math.cos(a), math.sin(a), 0]); V.append(c + d * rr); N.append(d); C.append((.12 * (max(z, 0) / self.H) ** 2, 0, 1, 1))
        rep = max(1, round(2 * math.pi * self.r / .9))
        for i in range(len(zs) - 1):
            for j in range(sides):
                k = i * (sides + 1) + j
                F.append((k, k + 1, k + sides + 2, k + sides + 1)); M.append(0)
                u0, u1 = j / sides * rep, (j + 1) / sides * rep; v0, v1 = zs[i] / 1.1, zs[i + 1] / 1.1
                UV += [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
        g = np.random.default_rng(3)
        for b in self.branches:
            if g.random() > keep: continue
            o = self.centre(b["z"]); yaw, up = math.radians(b["yaw"]), math.radians(b["up"]); L = b["L"] * (1 + (wide - 1) * .35)
            h = np.array([math.cos(yaw), math.sin(yaw), 0]); s = np.array([-h[1], h[0], 0]); sheet = b["sheet"]
            v0, v1 = 1 - sheet * .25, 1 - (sheet + 1) * .25
            half = L * .25 * wide * (1.15 if sheet < 3 else .8); phase = g.random()
            for q in range(2 if cross else 1):
                roll = math.radians(b["roll"] + (62 if q else 0)); k0 = len(V); hh = half * (.72 if q else 1)
                for i in range(segs + 1):
                    t = i / segs; d = L * t
                    p = o + h * d * math.cos(up) + np.array([0, 0, d * math.sin(up) - b["droop"] * L * t * t * .9])
                    side = s * math.cos(roll) + np.array([0, 0, 1]) * math.sin(roll)
                    for e in (-1, 1):
                        w = p + side * e * hh
                        if not q: w = w - np.array([0, 0, .22 * hh])          # the sprays hang to both sides
                        V.append(w); n = (w - self.centre(b["z"] - .25 * L)); n[2] += .55 * L; N.append(n); C.append((.12 * (b["z"] / self.H) ** 2 + .30 * t, phase, .35 + .65 * min(1, t * 1.3), 1))
                for i in range(segs):
                    k = k0 + i * 2
                    F.append((k, k + 2, k + 3, k + 1)); M.append(1); u0, u1 = i / segs * .985 + .005, (i + 1) / segs * .985 + .005
                    UV += [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]
        return mesh_object(name, V, F, M, UV, ["Bark", "FirCards"], N, C)


TREES = [Tree("FirA", 1, 21.0, .27, .10, 1.0, 5, .52), Tree("FirB", 2, 15.5, .20, .07, 1.05, 5, .47), Tree("FirC", 3, 25.0, .33, .30, .88, 5, .60, lean=.035), Tree("FirD", 4, 18.5, .24, .42, .80, 4, .58, lean=.05),
         Tree("FirYoung", 5, 6.2, .085, .03, 1.25, 5, .30), Tree("Snag", 6, 13.5, .23, .22, .55, 3, .95, True, .06)]


def material_nodes():
    """Plain colour through alpha: for the pictures of the distant cards."""
    for slot, tex in (("Bark", os.path.join(SRC, "pine_bark", "Diffuse.jpg")), ("FirCards", os.path.join(TEX, "T_FC_FirCards_BC.png"))):
        m = bpy.data.materials.get(slot)
        m.use_nodes = True; nt = m.node_tree; nt.nodes.clear()
        im = nt.nodes.new("ShaderNodeTexImage"); im.image = bpy.data.images.load(tex, check_existing=True)
        out = nt.nodes.new("ShaderNodeOutputMaterial"); em = nt.nodes.new("ShaderNodeEmission")
        vc = nt.nodes.new("ShaderNodeVertexColor"); vc.layer_name = "Col"; sp = nt.nodes.new("ShaderNodeSeparateColor"); mu = nt.nodes.new("ShaderNodeVectorMath"); mu.operation = "SCALE"
        nt.links.new(vc.outputs[0], sp.inputs[0]); nt.links.new(im.outputs[0], mu.inputs[0]); nt.links.new(sp.outputs[2], mu.inputs["Scale"]); nt.links.new(mu.outputs[0], em.inputs[0])
        if slot == "FirCards":
            tr = nt.nodes.new("ShaderNodeBsdfTransparent"); mx = nt.nodes.new("ShaderNodeMixShader"); gt = nt.nodes.new("ShaderNodeMath"); gt.operation = "GREATER_THAN"; gt.inputs[1].default_value = .35
            nt.links.new(im.outputs[1], gt.inputs[0]); nt.links.new(gt.outputs[0], mx.inputs[0]); nt.links.new(tr.outputs[0], mx.inputs[1]); nt.links.new(em.outputs[0], mx.inputs[2]); nt.links.new(mx.outputs[0], out.inputs[0])
        else:
            nt.links.new(em.outputs[0], out.inputs[0])


def trees():
    sheet = np.zeros((1024, 512 * 6, 4), np.float32)
    for i, t in enumerate(TREES):
        clean(); name = "SM_FC_" + t.name; small = t.H < 8
        o = t.build(name); full = len(o.data.loop_triangles) or sum(len(p.vertices) - 2 for p in o.data.polygons)
        export([o], name)
        # picture for the last level
        material_nodes(); sc = bpy.context.scene; sc.render.engine = "CYCLES"; sc.cycles.samples = 12; sc.cycles.use_denoising = False; sc.cycles.transparent_max_bounces = 64
        sc.render.film_transparent = True; sc.view_settings.view_transform = "Standard"; sc.render.resolution_x, sc.render.resolution_y = 512, 1024
        W = max(np.abs(np.array([v.co[:2] for v in o.data.vertices])).max() * 2, t.H * .5 * 1.02)
        cam = bpy.data.cameras.new("c"); cam.type = "ORTHO"; cam.ortho_scale = W * 2; co = bpy.data.objects.new("c", cam); sc.collection.objects.link(co); sc.camera = co
        co.matrix_world = Matrix.Translation((0, -60, W)) @ Matrix.Rotation(math.radians(90), 4, "X"); cam.clip_end = 200
        p = os.path.join("/tmp", "imp_%s.png" % t.name); sc.render.filepath = p; sc.render.image_settings.file_format = "PNG"; sc.render.image_settings.color_mode = "RGBA"
        bpy.ops.render.render(write_still=True)
        sheet[:, i * 512:(i + 1) * 512] = cv2.imread(p, -1).astype(np.float32)
        clean(); a = t.build(name + "_LOD1", .62, 1.35, 2, 6, True); n1 = len(a.data.polygons) * 2; export([a], name + "_LOD1")
        clean(); b = t.build(name + "_LOD2", .34, 1.75, 1, 5, False); n2 = len(b.data.polygons) * 2; export([b], name + "_LOD2")
        clean(); V, F, UV, N, C = [], [], [], [], []
        for q in range(3):
            d = np.array([math.cos(q * math.pi / 3), math.sin(q * math.pi / 3), 0]); k = len(V)
            for (e, z) in ((-1, 0), (1, 0), (1, 1), (-1, 1)):
                V.append(d * e * W / 2 + np.array([0, 0, z * W * 2])); N.append(d * e * .8 + np.array([0, 0, .6])); C.append((.1 * z, 0, 1, 1)); UV.append(((i + (e + 1) / 2) / 6, z))
            F.append((k, k + 1, k + 2, k + 3))
        o = mesh_object(name + "_LOD3", V, F, [0] * 3, UV, ["TreeFar"], N, C); export([o], name + "_LOD3")
        clean(); box_col(name, [("c", 0, 0, -.3, t.r * 1.12, min(t.H, 9) + .3)])
        info[name] = dict(kind="tree", lods=[full, n1, n2, 6], screens=[1.0, .42, .20, .085], H=t.H)
        print(name, info[name])
    a = sheet[..., 3:] / 255; m = (a[..., 0] > .4).astype(np.float32); c = sheet[..., :3] / np.maximum(a, 1e-3) * (a > .02); f = c * m[..., None]
    for r in (4, 16, 64):
        bl, bw = cv2.GaussianBlur(f, (0, 0), r), cv2.GaussianBlur(m, (0, 0), r)
        c = np.where(m[..., None] > 0, c, bl / np.maximum(bw[..., None], 1e-3)); 
    cv2.imwrite(os.path.join(TEX, "T_FC_TreeFar_BC.png"), np.dstack([np.clip(c, 0, 255), sheet[..., 3]]).astype(np.uint8))


# ------------------------------------------------------------------------------------------------ props
# out name: (scan, objects (regex) or None, triangle budget, scale, collision, options)
B = "box"
PROPS = {
    "RockA": ("rock_moss_set_01", "rock01", 2600, 1, "hull", {}), "RockB": ("rock_moss_set_01", "rock02", 2600, 1, "hull", {}), "RockC": ("rock_moss_set_01", "rock04", 2400, 1, "hull", {}), "RockD": ("rock_moss_set_01", "rock06", 2400, 1, "hull", {}),
    "RockE": ("rock_moss_set_02", "rock10", 1600, 1, "hull", {}), "RockF": ("rock_moss_set_02", "rock11", 1600, 1, "hull", {}), "RockG": ("rock_moss_set_02", "rock13", 1600, 1, "hull", {}), "Boulder": ("boulder_01", None, 2400, 1.5, "hull", {}),
    "CliffA": ("rock_face_01", None, 5000, 1.6, "hull", {}), "CliffB": ("rock_face_02", None, 4500, 1.8, "hull", {}),
    "LogA": ("dead_tree_trunk", None, 2200, 1.7, B, {}), "LogB": ("dead_tree_trunk_02", None, 3000, 1.35, "hull", {}), "StumpA": ("tree_stump_01", None, 2200, 1, "hull", {}), "StumpB": ("tree_stump_02", None, 2200, 1, "hull", {}),
    "Roots": ("root_cluster_01", None, 5000, 1, "hull", {}), "Twigs": ("dry_branches_medium_01", None, 1500, 1.3, None, {"spread": .5}),
    "FernA": ("fern_02", "_b", 1200, 1.7, None, {"leaf": 1}), "FernB": ("fern_02", "_c", 1100, 1.5, None, {"leaf": 1}), "FernC": ("fern_02", "_d", 700, 1.5, None, {"leaf": 1}),
    "ShrubA": ("shrub_02", "_b", 3000, 1, None, {"leaf": 1}), "ShrubB": ("shrub_02", "_d", 3000, .9, None, {"leaf": 1}),
    "Car": ("covered_car", None, 5200, 1, "car", {}), "Tyre": ("old_tyre", None, 700, 1, None, {}),
    "Barrier": ("concrete_road_barrier", None, 1400, 1.25, B, {}), "BarrierB": ("concrete_road_barrier_02", None, 1400, 1.1, B, {}), "StreetLamp": ("street_lamp_01", None, 2600, 1.25, "post", {}),
    "TrashCan": ("metal_trash_can", "rust", 1500, 1, B, {}), "TrashBag": ("trashbag", None, 700, 1.25, None, {}), "UtilityBox": ("utility_box_02", None, 1500, 1.15, B, {}), "UtilityBoxB": ("utility_box_01", None, 1200, 1.15, B, {}),
    "Hydrant": ("fire_hydrant", "aged", 2400, 1.1, B, {}), "AirCon": ("exterior_aircon_unit", "rusted", 1600, 1, B, {}),
    "Fence": ("modular_chainlink_fence", "^modular_chainlink_fence_double$|^modular_chainlink_fence_post$", 2600, 1, B, {"thin": 1}),
    "Pole": ("modular_electricity_poles", "^preset_01", 6500, 1.35, "post", {}), "PoleB": ("modular_electricity_poles", "^preset_02", 5500, 1.35, "post", {}),
    "Bench": ("modular_street_seating", None, 2400, 1, B, {"pick": ["seat", "seat_back", "back_support_l", "back_support_r", "legs_single"]}),
    "Barrel": ("barrel_03", None, 900, 1, B, {}), "BarrelB": ("Barrel_01", None, 900, 1, B, {}), "Jerrycan": ("metal_jerrycan", None, 900, 1, None, {}), "PortableGen": ("portable_generator", None, 3600, 1, B, {}), "Propane": ("propane_tank", None, 900, 1, None, {}),
    "CrateA": ("wooden_crate_02", None, 1500, 1, B, {}), "CrateB": ("wooden_military_crate", None, 2200, 1, B, {}), "CrateC": ("old_military_crate", "_a", 2200, 1, B, {}), "Carton": ("cardboard_box_01", None, 700, 1, None, {}),
    "PlasticCrate": ("plastic_crate_01", None, 1200, 1, None, {}), "Desk": ("metal_office_desk", None, 1800, 1, B, {}), "Bookshelf": ("wooden_bookshelf_worn", None, 1600, 1, B, {}), "Sofa": ("painted_wooden_sofa", None, 1800, .85, B, {}),
    "Table": ("painted_wooden_table", None, 600, .8, B, {}), "Cabinet": ("painted_wooden_cabinet_02", None, 966, .85, B, {}), "Chair": ("plastic_monobloc_chair_01", None, 1000, 1, None, {}), "Bed": ("vintage_day_bed", None, 1500, 1, B, {}),
    "PicnicTable": ("wooden_picnic_table", None, 1600, .9, B, {}), "HandTruck": ("hand_truck", None, 1400, 1, None, {}), "Cement": ("cement_bag", None, 500, 1, None, {}), "Payphone": ("korean_public_payphone_01", None, 1800, 1, None, {}),
    "FirePit": ("stone_fire_pit", None, 1300, 1, None, {}), "Manhole": ("water_manhole_cover", None, 700, 1, None, {}), "CeilingLamp": ("hanging_industrial_lamp", None, 1200, 1, None, {}),
    "IronGate": ("large_iron_gate", None, 6000, 1.1, None, {}), "BarkBits": ("bark_debris_01", None, 900, 1.6, None, {}),
}
TUFTS = {"Grass": ("grass_bermuda_01", "medium|single|seedling_b", 70, .55, 3.4), "GrassDry": ("grass_bermuda_01", "dead|flattened|medium_d|single", 60, .55, 3.6), "Nettles": ("nettle_plant", "tall|medium", 11, .45, 3.3), "Periwinkle": ("periwinkle_plant", "0[1-4]", 9, .45, 1.3)}


def load(scan):
    clean()
    bpy.ops.import_scene.gltf(filepath=os.path.join(SRC, scan, scan + ".gltf"))
    for o in list(bpy.data.objects):
        if o.type == "MESH":
            o.data = o.data.copy(); o.data.transform(o.matrix_world); o.parent = None; o.matrix_world = Matrix()
    return [o for o in bpy.data.objects if o.type == "MESH"]


def textures(scan):
    """The scans stay where they were downloaded; the Unreal builder imports them from there."""
    d = os.path.join(SRC, scan, "textures")
    for f in sorted(os.listdir(d)):
        k = re.match(r"(.*)_(diff|nor_gl|arm)_\dk\.jpg$", f)
        if k:
            info.setdefault("textures", {}).setdefault(k.group(1), {})[{"diff": "BC", "nor_gl": "N", "arm": "ARM"}[k.group(2)]] = scan + "/textures/" + f


def slot_of(m):
    """Material -> the texture set it uses."""
    for n in (m.node_tree.nodes if m and m.use_nodes else ()):
        if n.type == "TEX_IMAGE" and n.image:
            f = os.path.basename(n.image.filepath or n.image.name); k = re.match(r"(.*)_(diff|nor_gl|arm)", f)
            if k: return k.group(1)
    return "Rust"


def join(objs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs: o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    if len(objs) > 1: bpy.ops.object.join()
    return bpy.context.view_layer.objects.active


def tris(o): return sum(len(p.vertices) - 2 for p in o.data.polygons)


def rename_slots(objs):
    for o in objs:
        for i, m in enumerate(o.data.materials):
            s = slot_of(m); q = bpy.data.materials.get("P_" + s) or bpy.data.materials.new("P_" + s); o.data.materials[i] = q


def reduce(o, budget):
    if tris(o) > budget * 1.05:
        import bmesh
        bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5); bm.to_mesh(o.data); bm.free()
        if o.data.has_custom_normals:
            bpy.context.view_layer.objects.active = o; o.select_set(True); bpy.ops.mesh.customdata_custom_splitnormals_clear()
    if tris(o) > budget * 1.05:
        m = o.modifiers.new("d", "DECIMATE"); m.ratio = budget / tris(o)
        bpy.context.view_layer.objects.active = o; bpy.ops.object.modifier_apply(modifier="d")
    return o


def props():
    only = sys.argv[5] if len(sys.argv) > 5 else ""
    for name, (scan, pat, budget, scale, col, opt) in PROPS.items():
        if only and name != only: continue
        objs = load(scan); textures(scan)
        if "pick" in opt: use = [next(o for o in objs if re.sub(r"\.\d+$", "", o.name) == p) for p in opt["pick"]]
        else: use = [o for o in objs if not pat or re.search(pat, re.sub(r"\.\d+$", "", o.name))]
        if name == "Fence":
            post = [o for o in use if o.name.startswith("modular_chainlink_fence_post")][0]; pan = [o for o in use if o is not post][0]
            for o in (post, pan):
                x = [v.co.x for v in o.data.vertices]; y = [v.co.y for v in o.data.vertices]
                o.data.transform(Matrix.Translation((-(min(x) + max(x)) / 2 - (1.0 if o is post else 0), -(min(y) + max(y)) / 2, 0)))
        if name == "Bench":
            leg = use[-1]; l2 = leg.copy(); l2.data = leg.data.copy(); bpy.context.scene.collection.objects.link(l2)
            for o in use + [l2]:
                b = np.array([v.co for v in o.data.vertices]); c = (b.min(0) + b.max(0)) / 2; dx = {"legs_single": -.8, "back_support_l": -.7, "back_support_r": .7}.get(re.sub(r"\.\d+$", "", o.name), 0)
                if o is l2: dx = .8
                o.data.transform(Matrix.Translation((-c[0] + dx, 0, 0)))
            use.append(l2)
        rename_slots(use)
        o = join(use); 
        for x in list(bpy.data.objects):
            if x is not o: bpy.data.objects.remove(x, do_unlink=True)
        if name in ("CrateC",): pass
        b = np.array([v.co for v in o.data.vertices]); lo, hi = b.min(0), b.max(0); c = (lo + hi) / 2
        z0 = lo[2] if name in ("Pole", "PoleB", "StreetLamp", "Tyre", "AirCon", "CeilingLamp", "Barrier", "BarrierB") or col == B else 0
        if name == "Pole" or name == "PoleB":
            low = b[b[:, 2] < lo[2] + .3]; c[:2] = np.median(low[:, :2], 0)
        o.data.transform(Matrix.Scale(scale, 4) @ Matrix.Translation((-c[0], -c[1], -z0)))
        reduce(o, budget); out = "SM_FC_" + name; o.name = out
        b = np.array([v.co for v in o.data.vertices]); lo, hi = b.min(0), b.max(0); s = hi - lo; c = (lo + hi) / 2
        export([o], out); n = tris(o); lods = [n]
        if n > 1500:
            for k, q in ((1, .4), (2, .13)):
                reduce(o, max(90, int(n * q))); o.name = "%s_LOD%d" % (out, k); export([o], o.name); lods.append(tris(o))
        if col == B: box_col(out, [(c[0], c[1], lo[2], s[0] * .96, s[1] * .96 if s[1] > .12 else .12, s[2])])
        elif col == "post": box_col(out, [("c", 0, 0, 0, .14, s[2] * .92)])
        elif col == "car": box_col(out, [(c[0], c[1], .15, s[0] * .92, s[1] * .97, .72), (c[0], c[1] + s[1] * .06, .15, s[0] * .8, s[1] * .52, s[2] - .15)])
        elif col == "hull":
            import bmesh
            bm = bmesh.new(); bm.from_mesh(o.data); r = bmesh.ops.convex_hull(bm, input=bm.verts); bmesh.ops.delete(bm, geom=[g for g in bm.verts if not g.link_faces or g in set(r["geom_interior"]) | set(r["geom_unused"])], context="VERTS")
            me = bpy.data.meshes.new("h"); bm.to_mesh(me); q = bpy.data.objects.new(out + "_COL", me); bpy.context.scene.collection.objects.link(q); me.materials.clear(); me.materials.append(bpy.data.materials.new("Col"))
            for p in me.polygons: p.material_index = 0
            reduce(q, 160); export([q], out + "_COL")
        info[out] = dict(kind="prop", lods=lods, screens=[1.0, .30, .10][:len(lods)], size=[round(float(x), 2) for x in s], col=bool(col), leaf=bool(opt.get("leaf")), slots=[m.name for m in o.data.materials], thin=bool(opt.get("thin")))
        print(out, lods, info[out]["size"], info[out]["slots"])
    for name, (scan, pat, n, R, sc) in () if only else TUFTS.items():
        objs = [o for o in load(scan) if re.search(pat, o.name)]; textures(scan); rename_slots(objs); g = np.random.default_rng(8); made = []
        for o in objs:
            b = np.array([v.co for v in o.data.vertices]); o.data.transform(Matrix.Translation((-(b[:, 0].min() + b[:, 0].max()) / 2, -(b[:, 1].min() + b[:, 1].max()) / 2, 0)))
        for i in range(n):
            o = objs[g.integers(len(objs))]; q = o.copy(); q.data = o.data.copy(); bpy.context.scene.collection.objects.link(q); a, r = g.uniform(0, 6.28), R * math.sqrt(g.random())
            q.data.transform(Matrix.Translation((r * math.cos(a), r * math.sin(a), -.01)) @ Matrix.Rotation(g.uniform(0, 6.28), 4, "Z") @ Matrix.Rotation(g.uniform(-.25, .25), 4, "X") @ Matrix.Scale(sc * g.uniform(.65, 1.2), 4)); made.append(q)
        o = join(made)
        for x in list(bpy.data.objects):
            if x is not o: bpy.data.objects.remove(x, do_unlink=True)
        out = "SM_FC_" + name; reduce(o, 2600 if name != "Grass" else 1900); o.name = out; export([o], out); m = tris(o); lods = [m]
        reduce(o, int(m * .35)); export([o], out + "_LOD1"); lods.append(tris(o))
        info[out] = dict(kind="tuft", lods=lods, screens=[1.0, .12], col=False, leaf=True, slots=[x.name for x in o.data.materials]); print(out, lods)


def bare_tree(name, seed, H, r, first, keep):
    """Leafless broadleaf: every limb a tapering bent tube that forks. keep: how thin a twig still gets drawn (m)."""
    g = np.random.default_rng(seed); V, F, UV, N, C = [], [], [], [], []
    def limb(p, d, L, r0, depth):
        k = max(3, 11 - 2 * depth) if keep < .02 else max(3, 7 - 2 * depth); n = max(2, int(L / (.55 if depth else .9))); r1 = r0 * (.42 if depth else .30); pts, q, e = [p], p.copy(), d.copy()
        for i in range(n): e = e + g.normal(0, .085 + .035 * depth, 3) + np.array([0, 0, .055 if depth else .02]); e /= np.linalg.norm(e); q = q + e * L / n; pts.append(q)
        if r0 > keep:
            full, m0 = pts, n
            if keep > .02 and n > 2: pick = sorted(set(list(range(0, n, 2)) + [n])); pts = [pts[i] for i in pick]; n = len(pts) - 1
            base = len(V); up = np.array([0, 0, 1.]) if abs(d[2]) < .9 else np.array([1., 0, 0]); a = np.cross(d, up); a /= np.linalg.norm(a); rep = max(1, round(6.28 * r0 / .9))
            for i, c in enumerate(pts):
                t = pts[min(i + 1, n)] - pts[max(i - 1, 0)]; t /= np.linalg.norm(t); a = a - t * a.dot(t); a /= np.linalg.norm(a); b = np.cross(t, a); rr = (r0 + (r1 - r0) * i / n) * (1 + (.55 if not depth and i == 0 else 0))
                for j in range(k + 1): w = j / k * 2 * math.pi; o = a * math.cos(w) + b * math.sin(w); V.append(c + o * rr); N.append(o); C.append((0, 0, 1, 1))
            for i in range(n):
                for j in range(k): q0 = base + i * (k + 1) + j; F.append((q0, q0 + 1, q0 + k + 2, q0 + k + 1)); v0, v1 = i * L / n / 1.1, (i + 1) * L / n / 1.1; UV.extend([(j / k * rep, v0), ((j + 1) / k * rep, v0), ((j + 1) / k * rep, v1), (j / k * rep, v1)])
            pts, n = full, m0
        if depth >= 4 or L < .35: return
        m = int(L / (.95, .60, .42, .34)[min(depth, 3)] * (1 - (first if not depth else .22))); a0 = g.uniform(0, 6.28)
        for i in range(m):
            s = (first if not depth else .22) + (1 - (first if not depth else .22)) * (i + g.uniform(.2, .8)) / m; x = s * n; j = min(int(x), n - 1); c = pts[j] + (pts[j + 1] - pts[j]) * (x - j); t = pts[j + 1] - pts[j]; t /= np.linalg.norm(t); a0 += 2.4 + g.uniform(-.5, .5)
            u = np.cross(t, [0, 0, 1.]) if abs(t[2]) < .95 else np.array([1., 0, 0]); u /= np.linalg.norm(u); v = np.cross(t, u); w = u * math.cos(a0) + v * math.sin(a0); an = math.radians(g.uniform(32, 58)); rr = (r0 + (r1 - r0) * s)
            limb(c, t * math.cos(an) + w * math.sin(an), L * (.52 if not depth else .56) * (1.15 - .75 * s) * g.uniform(.75, 1.15), rr * g.uniform(.38, .58), depth + 1)
        limb(pts[-1], e, L * .34, r1, depth + 1)
    limb(np.array([0, 0, -.3]), np.array([0, 0, 1.]), H * .72, r, 0)
    return mesh_object(name, V, F, [0] * len(F), UV, ["BarkBare"], N, C)


def bare():
    for i, (n, H, r, first) in enumerate((("BareA", 15.0, .22, .26), ("BareB", 12.0, .17, .20), ("BareC", 18.0, .27, .36))):
        name = "SM_FC_" + n; count = []
        for q, keep in enumerate((.0030, .0085, .021, .034)): clean(); o = bare_tree(name + ("_LOD%d" % q if q else ""), 60 + i, H, r, first, keep) if q < 1 else bare_tree(name + "_LOD%d" % q, 60 + i, H, r, first, keep); count.append(len(o.data.polygons) * 2); export([o], o.name)
        clean(); box_col(name, [("c", 0, 0, -.3, r * 1.12, 9.3)]); info[name] = dict(kind="tree", lods=count, screens=[1.0, .55, .28, .13], H=H); print(name, count)


def terrain():
    """The ground of layout.py: 8 x 8 pieces, paint in the vertex colours (road, trail, moss, wet)."""
    z = np.load(os.path.join(os.path.dirname(FBX.rstrip("/")), "terrain.npz")); Z, C, half = z["Z"] / 100, z["C"], float(z["half"]) / 100
    G = Z.shape[0]; ax = np.linspace(-half, half, G); n = 8; cut = np.linspace(0, G - 1, n + 1).astype(int); gy, gx = np.gradient(Z, ax[1] - ax[0])
    names = []
    for i in range(n):
        for j in range(n):
            clean(); a, b, c, d = cut[i], cut[i + 1] + 1, cut[j], cut[j + 1] + 1
            X, Y = np.meshgrid(ax[c:d], ax[a:b]); H = Z[a:b, c:d]; h, w = H.shape
            V = np.stack([X, -Y, H], 2).reshape(-1, 3); N = np.stack([-gx[a:b, c:d], gy[a:b, c:d], np.ones_like(H)], 2).reshape(-1, 3); col = C[a:b, c:d].reshape(-1, 4)
            k = np.arange(h * w).reshape(h, w); F = np.stack([k[:-1, :-1], k[1:, :-1], k[1:, 1:], k[:-1, 1:]], 2).reshape(-1, 4)
            # the diagonal that follows the ground better, always wound upwards
            uv = V[F.ravel()][:, :2]; name = "SM_FC_Ground_%d%d" % (i, j)
            o = mesh_object(name, V, F, np.zeros(len(F), int), uv, ["GroundMix"], N, col)
            if o.data.polygons[0].normal.z < 0: o.data.flip_normals()
            export([o], name); names.append(name)
    info["terrain"] = names; print("terrain", len(names), G)


if WHAT == "terrain": terrain()
if WHAT in ("trees", "all"): trees()
if WHAT in ("bare", "all"): bare()
if WHAT in ("props", "all"): props()
json.dump(info, open(INFO, "w"), indent=1)
