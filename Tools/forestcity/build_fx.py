"""LAST EXIT - rain, splash and flame card meshes for the storm: python3 build_fx.py <out_dir>
Rain/splash: every card is one quad; UV0 = corner, UV1 = random (x, y), UV2 = random (z, speed). M_OQ_Rain / M_OQ_Splash move them."""
import os
import random
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import to_blender as TB  # noqa: E402

out = sys.argv[1]
rnd = random.Random(4)


def cards(name, n):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    vs, fs, uv = [], [], [[], [], []]
    for i in range(n):
        x, y, z = (rnd.uniform(-10, 10) for _ in range(3))
        k = len(vs)
        vs += [(x - .1, y, z - .2), (x + .1, y, z - .2), (x + .1, y, z + .2), (x - .1, y, z + .2)]
        fs.append((k, k + 1, k + 2, k + 3))
        r = [rnd.random() for _ in range(4)]
        for c in ((0, 0), (1, 0), (1, 1), (0, 1)):
            uv[0].append(c)
            uv[1].append((r[0], r[1]))
            uv[2].append((r[2], r[3]))
    me = bpy.data.meshes.new(name)
    me.from_pydata(vs, [], fs)
    me.materials.append(bpy.data.materials.new("Fx"))
    for i in range(3):
        layer = me.uv_layers.new(name="UV%d" % i)
        for j, c in enumerate(uv[i]):
            layer.data[j].uv = c
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    TB.export(o, os.path.join(out, name + ".fbx"))


cards("SM_FC_RainCards", 7000)
cards("SM_FC_SplashCards", 3200)
bpy.ops.wm.read_factory_settings(use_empty=True)
c = [(0, 0), (1, 0), (1, 1), (0, 1)]
q = [([(-34, 0, 0), (34, 0, 0), (34, 0, 105), (-34, 0, 105)], "Fx", c), ([(0, -34, 0), (0, 34, 0), (0, 34, 105), (0, -34, 105)], "Fx", c)]
TB.LOOK["Fx"] = TB.LOOK["Dark"]
TB.export(TB.to_object("SM_FC_Flame", q), os.path.join(out, "SM_FC_Flame.fbx"))
