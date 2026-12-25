"""
LAST EXIT - looks into eight looted Chinatown shops, built and lit in Blender (Cycles): python3 render_shops.py <out_dir> [samples]
-> shop_0..7.png, 768 x 768, 1.9 x 2.58 m of window front each; ct_textures.py puts them on T_CT_Shop (4 x 2).
"""
import math
import os
import random
import sys

import bpy

OUT, SPP = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 48
os.makedirs(OUT, exist_ok=True); W, H, D = 1.9, 2.58, 1.7


def mat(name, c, rough=.6, metal=0.0, emit=0.0, dirt=.5, scale=9.0, labels=False):
    m = bpy.data.materials.get(name)
    if m: return m
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; b = t.nodes["Principled BSDF"]; N = t.nodes.new; L = t.links.new
    b.inputs["Roughness"].default_value = rough; b.inputs["Metallic"].default_value = metal
    if emit: b.inputs["Emission Color"].default_value = (*c, 1); b.inputs["Emission Strength"].default_value = emit
    co = N("ShaderNodeTexCoord"); n = N("ShaderNodeTexNoise"); n.inputs["Scale"].default_value = scale; n.inputs["Detail"].default_value = 9; n.inputs["Roughness"].default_value = .68; L(co.outputs["Object"], n.inputs["Vector"])
    r = N("ShaderNodeValToRGB"); r.color_ramp.elements[0].position = .34; r.color_ramp.elements[1].position = .72; k = 1 - dirt
    r.color_ramp.elements[0].color = (c[0] * k, c[1] * k * .93, c[2] * k * .82, 1); r.color_ramp.elements[1].color = (*c, 1); L(n.outputs["Fac"], r.inputs["Fac"]); L(r.outputs["Color"], b.inputs["Base Color"])
    bu = N("ShaderNodeBump"); bu.inputs["Strength"].default_value = .25; bu.inputs["Distance"].default_value = .01; L(n.outputs["Fac"], bu.inputs["Height"]); L(bu.outputs["Normal"], b.inputs["Normal"])
    return m


def box(x0, y0, z0, x1, y1, z1, m, bev=.002, rot=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), rotation=(0, 0, rot)); o = bpy.context.object; o.scale = (abs(x1 - x0), abs(y1 - y0), abs(z1 - z0)); bpy.ops.object.transform_apply(location=False, rotation=False)
    o.data.materials.append(m)
    if bev: b = o.modifiers.new("b", "BEVEL"); b.width = bev; b.segments = 2
    return o


def lathe(x, y, z, prof, m, n=20):
    v, f = [], []
    for r, h in prof: v += [(r * math.cos(i * 2 * math.pi / n), r * math.sin(i * 2 * math.pi / n), h) for i in range(n)]
    for j in range(len(prof) - 1): f += [(j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i) for i in range(n)]
    f.append(tuple(range((len(prof) - 1) * n, len(prof) * n))); me = bpy.data.meshes.new("l"); me.from_pydata(v, [], f); me.materials.append(m); o = bpy.data.objects.new("l", me); o.location = (x, y, z); bpy.context.scene.collection.objects.link(o)
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); me.set_sharp_from_angle(angle=math.radians(38)); return o


INK = [(.30, .045, .035), (.05, .09, .20), (.42, .30, .09), (.07, .17, .10), (.46, .43, .36), (.34, .15, .05), (.12, .11, .10), (.40, .36, .30)]


def ware(rnd, x, y, z, room, kind):
    """One article; returns its width."""
    c = rnd.choice(INK); m = mat("w%d%d" % (INK.index(c), kind % 2), c, .45 + .2 * (kind % 2), 0, 0, .55, 30); paper = mat("paper", (.50, .46, .38), .8, 0, 0, .5, 20)
    if kind == 0:                                               # tin with a label
        r, h = rnd.uniform(.032, .045), min(room, rnd.uniform(.09, .14)); lathe(x + r, y, z, [(r, 0), (r, .006), (r * .97, .008), (r * .97, h - .008), (r, h - .006), (r, h), (r * .9, h - .003)], mat("tin", (.42, .42, .42), .32, .9, 0, .5, 40)); lathe(x + r, y, z + .014, [(r * .985, 0), (r * .985, h - .03)], m); return 2 * r + .006
    if kind == 1:                                               # bottle
        r, h = rnd.uniform(.028, .038), min(room, rnd.uniform(.20, .29)); g = mat("glass%d" % rnd.randrange(3), rnd.choice(((.03, .07, .03), (.10, .045, .015), (.05, .06, .055))), .12, 0, 0, .35, 25)
        lathe(x + r, y, z, [(r, 0), (r, h * .58), (r * .85, h * .66), (r * .36, h * .78), (r * .34, h * .95), (r * .42, h * .95), (r * .42, h)], g); lathe(x + r, y, z + h * .16, [(r * 1.015, 0), (r * 1.015, h * .28)], paper if rnd.random() < .5 else m); return 2 * r + .01
    if kind == 2:                                               # jar
        r, h = rnd.uniform(.045, .065), min(room, rnd.uniform(.13, .19)); lathe(x + r, y, z, [(r * .92, 0), (r, .02), (r, h * .74), (r * .72, h * .84), (r * .72, h * .87)], mat("jar%d" % rnd.randrange(3), rnd.choice(((.22, .13, .04), (.16, .17, .07), (.20, .06, .03))), .15, 0, 0, .5, 22)); lathe(x + r, y, z + h * .85, [(r * .78, 0), (r * .78, h * .15)], mat("lid", (.36, .06, .04), .4, .2, 0, .6, 30)); return 2 * r + .01
    w, h, d = rnd.uniform(.05, .15), min(room, rnd.uniform(.09, .24)), rnd.uniform(.05, .10); box(x, y - d / 2, z, x + w, y + d / 2, z + h, m if rnd.random() < .8 else paper, .0015, rnd.uniform(-.12, .12)); box(x + w * .14, y - d / 2 - .0016, z + h * .30, x + w * .86, y - d / 2 + .001, z + h * rnd.uniform(.55, .72), paper if rnd.random() < .6 else mat("w2", (.42, .30, .09)), 0); return w + .006


def shop(k):
    bpy.ops.wm.read_factory_settings(use_empty=True); rnd = random.Random(40 + k); S = bpy.context.scene
    wall = mat("wall", ((.30, .27, .21), (.21, .25, .23), (.34, .32, .29), (.25, .20, .15))[k % 4], .8, 0, 0, .55, 3.2); wood = mat("wood", (.16, .085, .04), .55, 0, 0, .6, 14); steel = mat("steel", (.30, .31, .31), .38, .8, 0, .6, 20)
    A = -W / 2 - .5; box(A, D, -.1, -A, D + .1, H + .4, wall, 0); box(A, -.2, -.1, A + .1, D, H + .4, wall, 0); box(-A - .1, -.2, -.1, -A, D, H + .4, wall, 0); box(A, -.2, H + .05, -A, D, H + .2, wall, 0); box(A, -.2, -.1, -A, D, 0, mat("floor", (.16, .15, .13), .35, 0, 0, .6, 6), 0)
    if k in (0, 3, 5):                                          # shelves to the ceiling, half of it gone
        for x in (-1.3, -.42, .46, 1.32): box(x - .015, D - .42, 0, x + .015, D - .02, 2.2, wood if k != 3 else steel)
        for i in range(6):
            z = .22 + i * .37; box(-1.3, D - .42, z - .02, 1.32, D - .02, z, wood if k != 3 else steel)
            for row in (.14, .32):
                x = -1.28
                while x < 1.2:
                    x += rnd.uniform(.12, .5) if rnd.random() < .16 else ware(rnd, x, D - .42 + row - .06, z, .33, rnd.choice((0, 0, 1, 1, 2, 3, 3, 3) if k != 5 else (1, 1, 1, 2, 3)))
        box(-1.0, .35, 0, .5, .85, .86, wood, .006); box(-1.05, .30, .86, .55, .9, .90, mat("top", (.24, .22, .19), .3), .004); box(-.6, .45, .90, -.25, .75, 1.12, mat("till", (.05, .055, .05), .4), .01)
        for i in range(6): ware(rnd, rnd.uniform(-1.1, 1), rnd.uniform(.0, .3), 0, .3, rnd.choice((0, 3)))
    elif k in (1, 6):                                           # barbecue shop, hooks left
        for z in (1.95,): box(-1.3, .42, z, 1.3, .45, z + .03, steel)
        for i in range(9):
            x = -1.0 + i * .25 + rnd.uniform(-.04, .04); lathe(x, .435, 1.80, [(.003, 0), (.003, .16)], steel, 6)
            if rnd.random() < (.75 if k == 1 else .35): r = rnd.uniform(.055, .08); L = rnd.uniform(.34, .48); lathe(x, .435, 1.80 - L, [(r * .1, 0), (r * .75, L * .12), (r, L * .32), (r * .8, L * .62), (r * .38, L * .82), (r * .3, L)], mat("duck%d" % (i % 2), ((.17, .045, .012), (.11, .028, .010))[i % 2], .22, 0, 0, .6, 18))
        box(-1.3, .22, 0, 1.3, .8, .92, mat("tiles", (.42, .43, .40), .25, 0, 0, .5, 8), .004); box(-1.3, .18, .92, 1.3, .84, .97, steel, .004)
        for i in range(4): box(-.95 + i * .5, .3, .97, -.6 + i * .5, .6, 1.03, steel, .01)
        lathe(.7, .45, .97, [(.13, 0), (.14, .1), (.13, .1)], mat("block", (.20, .12, .06), .7))
        for i in range(7): x = -1.2 + i * .4; box(x, D - .03, 1.25, x + .30, D - .005, 2.0, mat("menu%d" % (i % 2), ((.42, .36, .25), (.34, .05, .03))[i % 2], .8, 0, 0, .55, 12), 0)
    elif k in (2, 7):                                           # tanks / kitchen counter with stools
        if k == 2:
            for i in range(2):
                for j in range(2): x, z = -.92 + i * .96, .45 + j * .95; box(x, .5, z, x + .88, 1.1, z + .72, mat("water", (.018, .06, .055), .08, 0, 0, .6, 5), .004); [box(x + a, .47, z - .03, x + b, 1.12, z + .75, steel) for a, b in ((-.03, 0), (.88, .91))]; box(x - .03, .47, z - .05, x + .91, 1.12, z, steel); box(x - .03, .47, z + .72, x + .91, 1.12, z + .77, steel)
            for i in range(3): box(-.95 + i * .65, .05, 0, -.5 + i * .65, .4, .3, mat("foam", (.50, .50, .47), .8, 0, 0, .5, 14), .012)
        else:
            box(-1.4, .55, 0, 1.4, 1.0, 1.02, mat("tiles2", (.14, .22, .19), .22, 0, 0, .5, 9), .004); box(-1.4, .5, 1.02, 1.4, 1.05, 1.06, steel, .004)
            for i in range(4): x = -.8 + i * .55; lathe(x, .25, 0, [(.13, 0), (.13, .015), (.022, .03), (.022, .62), (.15, .64), (.155, .68), (.14, .69)], steel); lathe(x, .25, .68, [(.15, 0), (.15, .035), (.13, .05)], mat("seat", (.26, .03, .022), .4))
            for i in range(5): lathe(-.95 + i * .42, .7, 1.06, [(.07, 0), (.10, .12), (.105, .13), (.09, .13)], mat("bowl", (.48, .46, .42), .25))
            for i in range(6): x = -1.2 + i * .45; box(x, D - .03, 1.5, x + .34, D - .005, 2.15, mat("menu%d" % (i % 2), ((.42, .36, .25), (.34, .05, .03))[i % 2], .8, 0, 0, .55, 12), 0)
    else:                                                       # emptied: bare racks, boxes on the floor
        for i in range(5): z = .3 + i * .44; box(-1.2, D - .4, z - .015, .2, D - .05, z, steel)
        for x in (-1.2, .2): box(x - .02, D - .4, 0, x + .02, D - .36, 2.2, steel); box(x - .02, D - .09, 0, x + .02, D - .05, 2.2, steel)
        for i in range(9): x, y, s = rnd.uniform(-1, .9), rnd.uniform(.15, 1.1), rnd.uniform(.2, .42); box(x, y, 0, x + s, y + s * .8, s * .75, mat("carton", (.25, .16, .085), .85, 0, 0, .45, 12), .004, rnd.uniform(-.6, .6))
        for i in range(12): ware(rnd, rnd.uniform(-1.1, 1), rnd.uniform(.1, .8), 0, .3, rnd.choice((0, 1, 3)))
    # one of two tubes still works, a cold bulb of daylight from the street
    for i, x in enumerate((-.45, .5)):
        on = (i + k) % 2 == 0 or k in (0, 1); t = box(x - .32, .62, H - .10, x + .32, .66, H - .06, mat("tube%d" % on, (.86, 1.0, .90) if on else (.3, .3, .28), .4, 0, 14.0 if on else 0, 0), 0); box(x - .35, .58, H - .05, x + .35, .70, H + .06, steel, .003)
    f = bpy.data.lights.new("f", "AREA"); f.energy = 14; f.size = 2.2; f.color = (1, .93, .82); fo = bpy.data.objects.new("f", f); fo.location = (.3, -1.0, 2.3); fo.rotation_euler = (math.radians(52), 0, 0); S.collection.objects.link(fo); fo.visible_camera = False
    w = bpy.data.worlds.new("w"); S.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[0].default_value = (.35, .45, .6, 1); w.node_tree.nodes["Background"].inputs[1].default_value = .03
    c = bpy.data.objects.new("c", bpy.data.cameras.new("c")); S.collection.objects.link(c); S.camera = c; dist = 3.4; c.location = (0, -dist, H / 2 + .12); c.rotation_euler = (math.radians(90), 0, 0); c.data.sensor_fit = "VERTICAL"; c.data.sensor_width = c.data.sensor_height = 36; c.data.lens = 36 * dist / H; c.data.shift_y = -.12 / H
    r = S.render; r.engine = "CYCLES"; S.cycles.samples = SPP; S.cycles.use_denoising = True; S.cycles.max_bounces = 5; r.resolution_x, r.resolution_y = 768, 768; r.pixel_aspect_x = W / H if W / H >= 1 else 1; r.pixel_aspect_y = 1 if W / H >= 1 else H / W
    S.view_settings.view_transform = "AgX"; S.view_settings.exposure = 1.7; r.image_settings.file_format = "PNG"; r.filepath = os.path.join(OUT, "shop_%d.png" % k); bpy.ops.render.render(write_still=True); print("SHOP", k, flush=True)


for k in ([int(v) for v in sys.argv[3].split(",")] if len(sys.argv) > 3 else range(8)): shop(k)
