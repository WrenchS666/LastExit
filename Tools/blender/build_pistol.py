"""
LAST EXIT - models the service pistol (own generic design, no brand) and bakes its textures. Blender 5.x / bpy.

    python Tools/blender/build_pistol.py <out_dir> [--no-bake] [--size 2048]

Writes SM_Pistol_Frame / Slide / Trigger / Magazine / Casing / Round .fbx, T_Pistol_{BC,N,ORM}.png (one atlas) and
Pistol.blend. Units: 1 Blender unit = 1 cm while modelling, exported in metres.
Axes: +X muzzle, +Z up, -Y right side (= +Y right in Unreal). Origin: the web of the hand (top of the backstrap).
Key points in Unreal (cm): muzzle (16.6, 0, 2.55), sight line z 4.75, ejection port (7.0, 1.2, 3.3).
"""
import math
import os
import sys

import bpy
import bmesh  # after bpy
from mathutils import Matrix, Vector

BORE_Z = 2.55
SLIDE_X0, SLIDE_X1 = -2.4, 16.2
SLIDE_Z0, SLIDE_Z1 = 1.05, 4.05
SLIDE_HW = 1.27


# ---------------------------------------------------------------- helpers
def obj_from_bm(name, bm):
    me = bpy.data.meshes.new(name)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def prism(name, pts, axis, a0, a1):
    """Closed 2D outline extruded along an axis. axis 'x': pts are (y, z); 'y': pts are (x, z)."""
    bm = bmesh.new()
    def V(p, a):
        return (a, p[0], p[1]) if axis == "x" else (p[0], a, p[1])
    lo = [bm.verts.new(V(p, a0)) for p in pts]
    hi = [bm.verts.new(V(p, a1)) for p in pts]
    bm.faces.new(lo)
    bm.faces.new(list(reversed(hi)))
    n = len(pts)
    for i in range(n):
        bm.faces.new((lo[i], hi[i], hi[(i + 1) % n], lo[(i + 1) % n]))
    return obj_from_bm(name, bm)


def box(name, x0, x1, y0, y1, z0, z1):
    return prism(name, [(x0, z0), (x1, z0), (x1, z1), (x0, z1)], "y", y0, y1)


def cyl(name, p0, p1, r0, r1=None, seg=40):
    r1 = r0 if r1 is None else r1
    p0, p1 = Vector(p0), Vector(p1)
    d = p1 - p0
    q = d.to_track_quat("Z", "Y")
    bm = bmesh.new()
    a, b = [], []
    for i in range(seg):
        t = 2 * math.pi * i / seg
        c = Vector((math.cos(t), math.sin(t), 0))
        a.append(bm.verts.new(p0 + q @ (c * r0)))
        b.append(bm.verts.new(p1 + q @ (c * r1)))
    bm.faces.new(a)
    bm.faces.new(list(reversed(b)))
    for i in range(seg):
        j = (i + 1) % seg
        bm.faces.new((a[i], b[i], b[j], a[j]))
    return obj_from_bm(name, bm)


def lathe(name, prof, seg=40, z=BORE_Z):
    """Profile [(x, r)] revolved about the X axis at height z."""
    bm = bmesh.new()
    rings = []
    for (x, r) in prof:
        rings.append([bm.verts.new((x, r * math.cos(2 * math.pi * i / seg), z + r * math.sin(2 * math.pi * i / seg))) for i in range(seg)])
    for a, b in zip(rings, rings[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((a[i], b[i], b[j], a[j]))
    bm.faces.new(rings[0])
    bm.faces.new(list(reversed(rings[-1])))
    return obj_from_bm(name, bm)


def loft(name, sections, seg=48, power=3.2):
    """sections: [(cx, cz, half_x, half_y, tilt)] superellipse rings (in a plane tilted about Y), capped."""
    bm = bmesh.new()
    rings = []
    for (cx, cz, hx, hy, tilt) in sections:
        ring = []
        for i in range(seg):
            t = 2 * math.pi * i / seg
            c, s = math.cos(t), math.sin(t)
            u = math.copysign(abs(c) ** (2 / power), c) * hx
            v = math.copysign(abs(s) ** (2 / power), s) * hy
            ring.append(bm.verts.new((cx + u * math.cos(tilt), v, cz + u * math.sin(tilt))))
        rings.append(ring)
    for a, b in zip(rings, rings[1:]):
        for i in range(seg):
            j = (i + 1) % seg
            bm.faces.new((a[i], a[j], b[j], b[i]))
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])
    return obj_from_bm(name, bm)


def boolean(a, others, op="DIFFERENCE"):
    for o in others if isinstance(others, (list, tuple)) else [others]:
        m = a.modifiers.new("b", "BOOLEAN")
        m.operation = op
        m.object = o
        m.solver = "EXACT"
        apply_all(a)
        bpy.data.objects.remove(o, do_unlink=True)
    return a


def apply_all(ob):
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
    old = ob.data
    ob.modifiers.clear()
    ob.data = me
    me.name = old.name
    bpy.data.meshes.remove(old)


def clean(ob, dist=0.004):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=dist)
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(1.0), verts=bm.verts, edges=bm.edges)
    bm.to_mesh(ob.data)
    bm.free()


def finish(ob, bevel=0.06, segments=2, angle=32):
    clean(ob)
    for p in ob.data.polygons:
        p.use_smooth = True
    m = ob.modifiers.new("bevel", "BEVEL")
    m.width = bevel
    m.segments = segments
    m.limit_method = "ANGLE"
    m.angle_limit = math.radians(angle)
    m.harden_normals = True
    m.use_clamp_overlap = True
    m.miter_outer = "MITER_ARC"
    w = ob.modifiers.new("wn", "WEIGHTED_NORMAL")
    w.keep_sharp = True
    apply_all(ob)
    return ob


def mat(name):
    return bpy.data.materials.get(name) or bpy.data.materials.new(name)


def paint(ob, name):
    ob.data.materials.clear()
    ob.data.materials.append(mat(name))
    for p in ob.data.polygons:
        p.material_index = 0
    return ob


def join(name, obs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    obs[0].name = name
    obs[0].data.name = name
    return obs[0]


# ---------------------------------------------------------------- parts
def build_slide():
    W, z0, z1 = SLIDE_HW, SLIDE_Z0, SLIDE_Z1
    sec = [(-W, z0), (W, z0), (W, z1 - 0.62), (W - 0.36, z1 - 0.08), (W - 0.62, z1), (-W + 0.62, z1), (-W + 0.36, z1 - 0.08), (-W, z1 - 0.62)]
    s = prism("Slide", sec, "x", SLIDE_X0, SLIDE_X1)
    cuts = []
    # Nose: bevelled lower and side edges so it re-holsters.
    for sgn in (-1, 1):
        c = prism("c", [(12.9, sgn * (W + 1)), (12.9, sgn * (W + 0.001)), (SLIDE_X1 + 0.01, sgn * (W - 0.34)), (SLIDE_X1 + 0.01, sgn * (W + 1))], "y", 0, 1)
        me = c.data
        for v in me.vertices:   # (x, y, 0/1) outline: move into plan view
            x, h, y = v.co.x, v.co.y, v.co.z
            v.co = (x, y, 0.0 + h * 2.15)
        cuts.append(c)
    cuts.append(prism("c", [(13.6, z0 - 1), (13.6, z0), (SLIDE_X1 + 0.1, z0 + 0.55), (SLIDE_X1 + 0.1, z0 - 1)], "y", -2, 2))
    # Ejection port: right side and top (right is -Y).
    cuts.append(box("c", 4.9, 9.15, -2.0, 0.42, 2.62, 5.0))
    # Bore and guide rod openings.
    cuts.append(cyl("c", (10.5, 0, BORE_Z), (17, 0, BORE_Z), 0.76))
    cuts.append(cyl("c", (13, 0, 1.52), (17, 0, 1.52), 0.36, seg=24))
    # Inside of the slide (seen through the port and when locked back).
    cuts.append(box("c", 0.6, 15.2, -0.86, 0.86, 0.5, 3.45))
    s = boolean(s, cuts)
    # Serrations: slanted grooves on both sides, rear and front.
    grooves = []
    for (xs, n) in ((-1.75, 8), (10.4, 5)):
        for i in range(n):
            x = xs + i * 0.46
            for sgn in (-1, 1):
                g = prism("g", [(x, z0 + 0.32), (x + 0.23, z0 + 0.32), (x + 0.23 + 0.55, z1 - 0.66), (x + 0.55, z1 - 0.66)], "y",
                          sgn * (W - 0.075), sgn * (W + 0.5))
                grooves.append(g)
    g = join("g", grooves)
    s = boolean(s, g)
    # Flat top rib with fine lengthwise line, rear plate seam, sight dovetails.
    s = boolean(s, [box("c", -2.1, -2.04, -2, 2, z0 - 1, z1 - 0.35), box("c", 10.2, 14.4, -0.02, 0.02, z1 - 0.03, z1 + 1)])
    finish(s, 0.045, 2)
    paint(s, "Steel")

    barrel = lathe("Barrel", [(9.0, 0.70), (15.9, 0.70), (16.45, 0.70), (16.6, 0.62), (16.6, 0.47), (16.35, 0.455), (12.0, 0.455), (12.0, 0.01)], 48)
    finish(barrel, 0.02, 1, 40)
    paint(barrel, "Barrel")
    hood = box("Hood", 4.98, 9.08, -0.98, 0.38, 2.0, 3.88)
    hood = boolean(hood, [cyl("c", (4.5, 0, BORE_Z), (6.4, 0, BORE_Z), 0.5)])
    finish(hood, 0.09, 2)
    paint(hood, "Barrel")
    hood2 = cyl("Chamber", (9.0, 0, BORE_Z), (10.6, 0, BORE_Z), 0.92, 0.72)
    paint(finish(hood2, 0.03, 1), "Barrel")
    ext = box("Extractor", 3.0, 5.35, -W - 0.045, -W + 0.2, 2.72, 3.08)
    paint(finish(ext, 0.05, 2), "SteelBare")
    # Sights: rear notch with two dots, front post with one.
    rear = prism("Rear", [(-0.95, z1 - 0.05), (0.95, z1 - 0.05), (0.88, z1 + 0.62), (-0.88, z1 + 0.62)], "x", -1.75, -0.65)
    rear = boolean(rear, [box("c", -3, 1, -0.17, 0.17, z1 + 0.27, z1 + 2),
                          prism("c", [(-0.62, z1 + 0.7), (-0.4, z1 + 0.7), (-0.4, z1 + 0.15), (-0.62, z1 + 0.62)], "y", -2, 2)])
    paint(finish(rear, 0.035, 2), "SightBlack")
    front = prism("Front", [(14.55, z1 - 0.05), (15.75, z1 - 0.05), (15.35, z1 + 0.6), (14.8, z1 + 0.6)], "y", -0.155, 0.155)
    paint(finish(front, 0.03, 2), "SightBlack")
    dots = []
    for (x, y, z, r) in ((-1.765, -0.46, z1 + 0.4, 0.09), (-1.765, 0.46, z1 + 0.4, 0.09)):
        dots.append(cyl("Dot", (x, y, z), (x + 0.1, y, z), r, seg=20))
    # Front dot sits on the slanted rear face of the post.
    dots.append(cyl("Dot", (14.68, 0, z1 + 0.4), (14.95, 0, z1 + 0.4), 0.105, seg=20))
    for d in dots:
        paint(d, "SightDot")
    return join("SM_Pistol_Slide", [s, barrel, hood, hood2, ext, rear, front] + dots)


def sq(z):
    """Grip height scale below the frame (a 17-round grip is about 10 cm tall)."""
    return z if z > -0.5 else -0.5 + (z + 0.5) * 0.86


GRIP = [  # centre x, centre z, half depth, half width, tilt
    (1.55, 0.85, 3.05, 1.36, 0.0),
    (1.45, 0.1, 2.75, 1.38, -0.05),
    (1.05, -1.2, 2.45, 1.42, -0.16),
    (0.62, -2.8, 2.42, 1.50, -0.22),
    (0.08, -4.6, 2.50, 1.55, -0.24),
    (-0.48, -6.4, 2.52, 1.56, -0.25),
    (-1.0, -8.0, 2.55, 1.56, -0.25),
    (-1.45, -9.35, 2.68, 1.60, -0.25),
]


def build_frame():
    grip = loft("Grip", [(x, sq(z), a, b, t) for (x, z, a, b, t) in GRIP])
    # Beavertail over the web of the hand.
    tail = prism("Tail", [(-3.05, 0.32), (-2.85, 0.58), (-2.2, 0.85), (-1.2, 1.0), (0.2, 1.0), (0.2, -2.3), (-1.62, -2.3), (-1.72, -1.7),
                          (-1.80, -1.1), (-1.98, -0.55), (-2.3, -0.1), (-2.7, 0.14)], "y", -1.12, 1.12)
    finish(tail, 0.3, 4, 60)
    clean(tail, 0.001)
    upper = prism("Upper", [(-1.33, 0.05), (1.33, 0.05), (1.33, 1.0), (-1.33, 1.0)], "x", -2.2, 9.2)
    dust = prism("Dust", [(-1.22, -0.55), (1.22, -0.55), (1.33, -0.3), (1.33, 1.0), (-1.33, 1.0), (-1.33, -0.3)], "x", 4.0, 15.55)
    dust = boolean(dust, prism("c", [(13.8, -1.5), (13.8, -0.56), (15.7, -0.1), (15.7, -1.5)], "y", -2, 2))
    # Accessory rail: side grooves and two cross slots.
    rail = [box("c", 9.6, 16, 1.02, 2, -0.12, 0.2), box("c", 9.6, 16, -2, -1.02, -0.12, 0.2)]
    rail += [box("c", x, x + 0.52, -2, 2, -1.0, -0.22) for x in (10.6, 11.9, 13.2)]
    dust = boolean(dust, rail)
    # Trigger guard: outline ring, undercut at the front of the grip.
    out = [(3.0, -0.3), (9.35, -0.3), (9.3, -1.2), (8.95, -2.6), (8.55, -3.25), (7.9, -3.62), (4.6, -3.62), (3.2, -3.35), (2.6, -2.9), (2.4, -1.5)]
    inn = [(3.55, -0.62), (8.55, -0.62), (8.62, -1.2), (8.38, -2.35), (8.05, -2.82), (7.55, -3.08), (4.75, -3.08), (3.85, -2.75), (3.4, -2.1), (3.3, -1.2)]
    guard = boolean(prism("Guard", out, "y", -0.72, 0.72), prism("c", inn, "y", -2, 2))
    finish(guard, 0.17, 3, 25)
    clean(guard, 0.001)
    body = boolean(upper, [dust, grip, tail], "UNION")
    # Trigger well, magazine well, slide channel, thumb shelf.
    body = boolean(body, [
        box("c", 3.6, 6.6, -0.42, 0.42, -0.7, 0.7),
        box("c", -0.2, 14.8, -0.78, 0.78, 0.35, 2.0),
    ])
    well = loft("c", [(1.35, 0.8, 1.72, 1.02, -0.25), (-0.1, sq(-5.0), 1.72, 1.02, -0.25), (-1.45, sq(-10.4), 1.76, 1.06, -0.25)], power=5)
    body = boolean(body, well)
    # Flat base: cut the grip along the magazine plate plane.
    body = boolean(body, prism("c", [(-8, sq(-8.35)), (6, sq(-9.9)), (6, -14), (-8, -14)], "y", -4, 4))
    finish(body, 0.07, 2, 38)
    paint(body, "Polymer")
    paint(guard, "Polymer")
    body2 = join("Body", [body, guard])
    # The gripping surface gets its own material (stippled in the bake).
    body2.data.materials.append(mat("Grip"))
    for p in body2.data.polygons:
        c = p.center
        axis_x = 1.45 + (c.z - 0.1) * 0.355
        if -7.9 < c.z < -0.9 and c.x < axis_x + 2.75 and abs(p.normal.z) < 0.75 and abs(c.x) < 6:
            p.material_index = 1
    extras = []
    # Slide stop (left), take-down lever, magazine release, pins.
    stop = prism("Stop", [(2.7, 0.35), (6.6, 0.35), (6.6, 0.72), (4.2, 0.78), (3.6, 1.02), (2.7, 1.02)], "y", 1.31, 1.5)
    extras.append(paint(finish(stop, 0.05, 2), "SteelBare"))
    for sgn in (1, -1):
        lev = box("Lever", 6.95, 8.0, sgn * 1.3, sgn * 1.45, 0.42, 0.74)
        extras.append(paint(finish(lev, 0.05, 2), "SteelBare"))
        rel = cyl("Release", (2.72, sgn * 1.3, -1.95), (2.72, sgn * 1.62, -1.95), 0.42, 0.38, 28)
        extras.append(paint(finish(rel, 0.05, 2), "Polymer"))
    for (x, z, r) in ((5.05, -0.02, 0.2), (0.35, 0.35, 0.17), (6.3, 0.18, 0.14)):
        pin = cyl("Pin", (x, -1.355, z), (x, 1.355, z), r, seg=24)
        extras.append(paint(finish(pin, 0.03, 1), "SteelBare"))
    rod = cyl("Rod", (10, 0, 1.52), (15.95, 0, 1.52), 0.3, seg=24)
    extras.append(paint(finish(rod, 0.04, 1), "SteelBare"))
    rail2 = box("Chassis", 0.4, 9.0, -0.6, 0.6, 0.36, 0.98)
    extras.append(paint(finish(rail2, 0.04, 1), "SteelBare"))
    return join("SM_Pistol_Frame", [body2] + extras)


def build_trigger():
    """Pivot (origin of the part) at the trigger pin: (5.05, 0, -0.02)."""
    prof = [(4.75, 0.25), (5.35, 0.25), (5.42, -0.5), (5.3, -1.1), (5.38, -1.7), (5.72, -2.35), (5.5, -2.42), (5.12, -2.05), (4.88, -1.5), (4.78, -0.8)]
    t = prism("T", prof, "y", -0.36, 0.36)
    finish(t, 0.09, 3, 25)
    paint(t, "Polymer")
    blade = prism("B", [(5.3, -0.9), (5.46, -0.9), (5.4, -1.2), (5.5, -1.7), (5.68, -2.05), (5.4, -2.0)], "y", -0.1, 0.1)
    paint(finish(blade, 0.03, 2), "SteelBare")
    ob = join("SM_Pistol_Trigger", [t, blade])
    for v in ob.data.vertices:
        v.co -= Vector((5.05, 0, -0.02))
    return ob


MAG_AXIS = Vector((-0.2852, 0, -0.9585))  # down the magazine well


def build_magazine():
    """Same origin as the gun when seated; slides out along MAG_AXIS."""
    body = loft("M", [(1.72, 0.55, 1.62, 0.95, -0.25), (-1.38, sq(-9.9), 1.62, 0.95, -0.25)], power=6, seg=56)
    # Open top with feed lips; witness holes on the back.
    body = boolean(body, [prism("c", [(0.9, 0.3), (4.4, 0.0), (4.4, 2.0), (0.9, 2.0)], "y", -0.55, 0.55)])
    holes = []
    for i in range(6):
        z = -1.9 - i * 1.0
        x = 1.72 + (z - 0.55) * 0.337
        for sgn in (-1, 1):
            holes.append(cyl("c", (x - 0.2, sgn * 0.8, z), (x - 0.2, sgn * 2, z), 0.13, seg=16))
    body = boolean(body, holes)
    paint(finish(body, 0.05, 2, 40), "SteelMag")
    base = loft("P", [(-1.36, sq(-9.28), 2.62, 1.52, -0.11), (-1.42, sq(-9.28) - 0.45, 2.72, 1.58, -0.11), (-1.5, sq(-9.28) - 0.9, 2.62, 1.5, -0.11)], power=4, seg=56)
    paint(finish(base, 0.08, 2), "Polymer")
    rnd = make_round("R", 0.0)
    for v in rnd.data.vertices:
        v.co += Vector((0.85, 0, 0.42 - BORE_Z + BORE_Z))
    return join("SM_Pistol_Magazine", [body, base, rnd])


def make_round(name, x0):
    case = lathe(name + "case", [(x0, 0.40), (x0, 0.478), (x0 + 0.12, 0.485), (x0 + 0.17, 0.43), (x0 + 0.24, 0.43), (x0 + 0.33, 0.49), (x0 + 1.9, 0.478)], 28, 0.0)
    paint(finish(case, 0.02, 1, 45), "Brass")
    tip = lathe(name + "tip", [(x0 + 1.85, 0.44), (x0 + 1.95, 0.452), (x0 + 2.25, 0.43), (x0 + 2.55, 0.34), (x0 + 2.75, 0.22), (x0 + 2.85, 0.06)], 28, 0.0)
    for p in tip.data.polygons:
        p.use_smooth = True
    paint(tip, "Copper")
    return join(name, [case, tip])


def build_casing():
    x0 = -0.95
    ob = lathe("SM_Pistol_Casing", [(x0, 0.17), (x0 + 0.03, 0.40), (x0, 0.478), (x0 + 0.12, 0.485), (x0 + 0.17, 0.43), (x0 + 0.24, 0.43), (x0 + 0.33, 0.49), (x0 + 1.9, 0.478),
                                    (x0 + 1.9, 0.44), (x0 + 0.4, 0.42), (x0 + 0.35, 0.05)], 28, 0.0)
    for p in ob.data.polygons:
        p.use_smooth = True
    m = ob.modifiers.new("e", "EDGE_SPLIT"); m.split_angle = math.radians(40)
    apply_all(ob)
    return paint(ob, "Brass")


# ---------------------------------------------------------------- materials (procedural, baked)
PRESETS = {  # base colour, metallic, roughness, wear colour, wear amount, micro bump scale/strength
    "Steel": ((0.018, 0.019, 0.021), 0.55, 0.42, (0.33, 0.33, 0.34), 0.85, 90, 0.04),
    "SteelBare": ((0.05, 0.05, 0.053), 0.85, 0.36, (0.42, 0.42, 0.43), 0.9, 90, 0.04),
    "SteelMag": ((0.045, 0.045, 0.048), 0.85, 0.34, (0.4, 0.4, 0.41), 0.8, 90, 0.03),
    "Barrel": ((0.30, 0.30, 0.31), 1.0, 0.28, (0.5, 0.5, 0.5), 0.5, 140, 0.03),
    "SightBlack": ((0.012, 0.012, 0.012), 0.1, 0.62, (0.12, 0.12, 0.12), 0.5, 90, 0.05),
    "SightDot": ((0.78, 0.80, 0.72), 0.0, 0.5, (0.78, 0.80, 0.72), 0.0, 90, 0.0),
    "Polymer": ((0.0115, 0.0115, 0.012), 0.0, 0.60, (0.05, 0.05, 0.052), 0.55, 170, 0.12),
    "Grip": ((0.010, 0.010, 0.0105), 0.0, 0.70, (0.045, 0.045, 0.046), 0.5, 170, 0.12),
    "Brass": ((0.55, 0.36, 0.12), 1.0, 0.27, (0.75, 0.56, 0.26), 0.4, 60, 0.02),
    "Copper": ((0.46, 0.19, 0.09), 1.0, 0.33, (0.6, 0.3, 0.17), 0.3, 60, 0.02),
}


def setup_material(name):
    base, metal, rough, wear, wear_amt, mscale, mstr = PRESETS[name]
    m = mat(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    N, L = nt.nodes.new, nt.links.new
    out = N("ShaderNodeOutputMaterial")
    bsdf = N("ShaderNodeBsdfPrincipled")
    L(bsdf.outputs[0], out.inputs[0])
    tc = N("ShaderNodeTexCoord")
    # Edge wear: where a wide bevel normal differs from the surface normal, broken up by noise.
    bev = N("ShaderNodeBevel"); bev.samples = 3; bev.inputs["Radius"].default_value = 0.11
    geo = N("ShaderNodeNewGeometry")
    dot = N("ShaderNodeVectorMath"); dot.operation = "DOT_PRODUCT"
    L(bev.outputs[0], dot.inputs[0]); L(geo.outputs["Normal"], dot.inputs[1])
    edge = N("ShaderNodeMapRange"); edge.inputs[1].default_value = 0.995; edge.inputs[2].default_value = 0.90
    L(dot.outputs["Value"], edge.inputs[0])
    n1 = N("ShaderNodeTexNoise"); n1.inputs["Scale"].default_value = 1.6; n1.inputs["Detail"].default_value = 8; n1.inputs["Roughness"].default_value = 0.68
    L(tc.outputs["Object"], n1.inputs["Vector"])
    nr = N("ShaderNodeMapRange"); nr.inputs[1].default_value = 0.42; nr.inputs[2].default_value = 0.62
    L(n1.outputs[0], nr.inputs[0])
    mul = N("ShaderNodeMath"); mul.operation = "MULTIPLY"
    L(edge.outputs[0], mul.inputs[0]); L(nr.outputs[0], mul.inputs[1])
    # Fine scratches: stretched noise.
    mp = N("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (0.7, 9, 9); mp.inputs["Rotation"].default_value = (0, 0.18, 0.1)
    L(tc.outputs["Object"], mp.inputs[0])
    sc = N("ShaderNodeTexNoise"); sc.inputs["Scale"].default_value = 3.0; sc.inputs["Detail"].default_value = 4
    L(mp.outputs[0], sc.inputs["Vector"])
    sr = N("ShaderNodeMapRange"); sr.inputs[1].default_value = 0.69; sr.inputs[2].default_value = 0.75; sr.inputs[4].default_value = 0.35 if metal > 0.3 else 0.12
    L(sc.outputs[0], sr.inputs[0])
    add = N("ShaderNodeMath"); add.operation = "MAXIMUM"
    L(mul.outputs[0], add.inputs[0]); L(sr.outputs[0], add.inputs[1])
    w = N("ShaderNodeMath"); w.operation = "MULTIPLY"; w.inputs[1].default_value = wear_amt; w.use_clamp = True
    L(add.outputs[0], w.inputs[0])
    # Base colour with soft smudges.
    n2 = N("ShaderNodeTexNoise"); n2.inputs["Scale"].default_value = 0.55; n2.inputs["Detail"].default_value = 6
    L(tc.outputs["Object"], n2.inputs["Vector"])
    smudge = N("ShaderNodeMix"); smudge.data_type = "RGBA"
    smudge.inputs["A"].default_value = (*[c * 0.8 for c in base], 1); smudge.inputs["B"].default_value = (*[min(1, c * 1.3 + 0.002) for c in base], 1)
    L(n2.outputs[0], smudge.inputs["Factor"])
    col = N("ShaderNodeMix"); col.data_type = "RGBA"
    L(w.outputs[0], col.inputs["Factor"]); L(smudge.outputs["Result"], col.inputs["A"]); col.inputs["B"].default_value = (*wear, 1)
    L(col.outputs["Result"], bsdf.inputs["Base Color"])
    rg = N("ShaderNodeMapRange"); rg.inputs[1].default_value = 0.3; rg.inputs[2].default_value = 0.7
    rg.inputs[3].default_value = max(0.05, rough - 0.10); rg.inputs[4].default_value = min(1, rough + 0.12)
    L(n2.outputs[0], rg.inputs[0])
    L(rg.outputs[0], bsdf.inputs["Roughness"])
    me = N("ShaderNodeMath"); me.operation = "MAXIMUM"; me.inputs[0].default_value = metal
    wm = N("ShaderNodeMath"); wm.operation = "MULTIPLY"; wm.inputs[1].default_value = 1.0 if metal > 0.3 else 0.0
    L(w.outputs[0], wm.inputs[0]); L(wm.outputs[0], me.inputs[1])
    L(me.outputs[0], bsdf.inputs["Metallic"])
    # Micro surface.
    mic = N("ShaderNodeTexNoise"); mic.inputs["Scale"].default_value = mscale / 10.0; mic.inputs["Detail"].default_value = 3
    L(tc.outputs["Object"], mic.inputs["Vector"])
    bump = N("ShaderNodeBump"); bump.inputs["Strength"].default_value = mstr * 2; bump.inputs["Distance"].default_value = 0.02
    L(mic.outputs[0], bump.inputs["Height"])
    last = bump
    if name == "Grip":
        # Stippling: small raised pyramids (voronoi cells).
        vo = N("ShaderNodeTexVoronoi"); vo.inputs["Scale"].default_value = 7.5; vo.inputs["Randomness"].default_value = 0.35
        L(tc.outputs["Object"], vo.inputs["Vector"])
        vr = N("ShaderNodeMapRange"); vr.inputs[1].default_value = 0.0; vr.inputs[2].default_value = 0.55; vr.inputs[3].default_value = 1; vr.inputs[4].default_value = 0
        L(vo.outputs["Distance"], vr.inputs[0])
        b2 = N("ShaderNodeBump"); b2.inputs["Strength"].default_value = 0.9; b2.inputs["Distance"].default_value = 0.06
        L(vr.outputs[0], b2.inputs["Height"]); L(bump.outputs[0], b2.inputs["Normal"])
        last = b2
    L(last.outputs[0], bsdf.inputs["Normal"])
    m["le_metal"] = me.name
    m["le_rough"] = rg.name
    return m


def unwrap(obs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        while o.data.uv_layers:
            o.data.uv_layers.remove(o.data.uv_layers[0])
        o.data.uv_layers.new(name="UVMap")
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(58), island_margin=0.0025, area_weight=0.3, correct_aspect=True, scale_to_bounds=False)
    bpy.ops.uv.average_islands_scale()
    bpy.ops.uv.pack_islands(margin=0.0025, rotate=True)
    bpy.ops.object.mode_set(mode="OBJECT")


def triangulate(ob):
    m = ob.modifiers.new("t", "TRIANGULATE")
    m.keep_custom_normals = True
    apply_all(ob)


def bake(obs, out_dir, size):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.render.bake.margin = 6
    imgs = {}
    # Parts that come apart in the game bake apart (no occlusion from the grip around the magazine).
    for i, o in enumerate(obs):
        o.location = (0, 0, 0 if i < 3 else 40 * i)
    obs[2].location = (60, 0, 0)

    def image(key, data):
        res = size if key in ("N", "BC") else size // 2
        im = bpy.data.images.new("T_" + key, res, res, alpha=False, float_buffer=False, is_data=data)
        imgs[key] = im
        for name in PRESETS:
            nt = mat(name).node_tree
            nd = nt.nodes.get("BAKE") or nt.nodes.new("ShaderNodeTexImage")
            nd.name = "BAKE"
            nd.image = im
            nt.nodes.active = nd
        return im
    bpy.ops.object.select_all(action="DESELECT")
    for o in obs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]

    def emit(kind):
        for name in PRESETS:
            nt = mat(name).node_tree
            out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
            bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
            em = nt.nodes.get("EMIT") or nt.nodes.new("ShaderNodeEmission")
            em.name = "EMIT"
            if kind is None:
                nt.links.new(bsdf.outputs[0], out.inputs[0])
                continue
            src = bsdf.inputs[kind].links[0].from_socket
            nt.links.new(src, em.inputs["Color"])
            nt.links.new(em.outputs[0], out.inputs[0])

    def run(key, type_, samples, data, **kw):
        im = image(key, data)
        sc.cycles.samples = samples
        bpy.ops.object.bake(type=type_, use_clear=True, **kw)
        print("baked", key, flush=True)
        return im
    emit(None)
    run("N", "NORMAL", 3, True, normal_space="TANGENT", normal_g="NEG_Y")
    run("AO", "AO", 24, True)
    emit("Base Color"); run("BC", "EMIT", 4, False)
    emit("Roughness"); run("R", "EMIT", 2, True)
    emit("Metallic"); run("M", "EMIT", 6, True)
    emit(None)
    import numpy as np
    def arr(k):
        im = imgs[k]
        a = np.empty(im.size[0] * im.size[1] * 4, dtype=np.float32)
        im.pixels.foreach_get(a)
        return a.reshape(-1, 4)
    half = size // 2
    orm = np.ones((half * half, 4), dtype=np.float32)
    orm[:, 0] = arr("AO")[:, 0]; orm[:, 1] = arr("R")[:, 0]; orm[:, 2] = arr("M")[:, 0]
    im = bpy.data.images.new("T_ORM", half, half, alpha=False, is_data=True)
    im.pixels.foreach_set(orm.ravel())
    imgs["ORM"] = im
    for o in obs:
        o.location = (0, 0, 0)
    for k in ("BC", "N", "ORM"):
        imgs[k].filepath_raw = os.path.join(out_dir, "T_Pistol_%s.png" % k)
        imgs[k].file_format = "PNG"
        imgs[k].save()


def export(ob, out_dir):
    bpy.ops.object.select_all(action="DESELECT")
    c = ob.copy(); c.data = ob.data.copy()
    bpy.context.scene.collection.objects.link(c)
    c.data.transform(Matrix.Scale(0.01, 4))
    c.data.materials.clear()
    c.data.materials.append(mat("M_Pistol"))
    name = ob.name
    ob.name = name + "_src"; c.name = name
    c.select_set(True)
    bpy.context.view_layer.objects.active = c
    bpy.ops.export_scene.fbx(filepath=os.path.join(out_dir, name + ".fbx"), use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_UNITS",
                             mesh_smooth_type="FACE", add_leaf_bones=False, bake_space_transform=False, use_tspace=False)
    bpy.data.objects.remove(c, do_unlink=True)
    ob.name = name


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "SourceArt", "Generated", "Pistol")
    size = int(sys.argv[sys.argv.index("--size") + 1]) if "--size" in sys.argv else 2048
    os.makedirs(out, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if bpy.context.scene.world is None:
        bpy.context.scene.world = bpy.data.worlds.new("W")
    obs = [build_slide(), build_frame(), build_trigger(), build_magazine(), build_casing()]
    for o in obs:
        triangulate(o)
        print(o.name, len(o.data.polygons), "tris", [round(v, 2) for v in o.dimensions], flush=True)
    for name in PRESETS:
        setup_material(name)
    unwrap(obs)
    if "--no-bake" not in sys.argv:
        # Every part bakes alone (the magazine sits inside the grip: no false occlusion).
        bake(obs, out, size)
    for o in obs:
        export(o, out)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, "Pistol.blend"))


if __name__ == "__main__":
    main()
