"""LAST EXIT - materials of the flats, shared by the previews and the Unreal builder."""
import os

# picture (interior_tex.py), metres it covers (0: fitted to the piece), roughness
PICTURES = {"Clapboard": ("PaintBoard", 1.55, .62), "TrimWhite": ("PaintTrim", 1.4, .55), "WhiteWood": ("PaintIvory", 1.2, .40), "WhitePaint": ("PaintIvory", 1.2, .40), "PaperA": ("PaperA", 1.06, .78), "PaperB": ("PaperB", .80, .80), "PaperC": ("PaperC", .90, .80), "WallTile": ("WallTile", 1.2, .16), "Lino": ("Lino", 1.2, .42), "Carpet": ("Carpet", 1.0, .95), "Rug": ("Rug", 0, .95), "TarpGreen": ("TarpGreen", 1.6, .55), "Paper": ("Paper", 0, .85),
            "CurtainA": ("CurtainA", 1.0, .9), "CurtainB": ("CurtainB", 1.0, .9), "LinenBlue": ("LinenBlue", 1.0, .92), "LinenRed": ("LinenRed", 1.0, .92), "LinenGrey": ("LinenGrey", 1.0, .92), "Mattress": ("Mattress", .8, .92),
            "DarkWood": ("WoodDark", 1.1, .34), "DoorWood": ("WoodDoor", 1.4, .42), "KitchenWood": ("WoodKitchen", 1.2, .45), "KitchenDoor": ("PaintSage", 1.3, .36)}
# scan, metres, tint, metallic
SCANS = {"Sheath": ("Wood", 1.8, (.34, .30, .27), 0), "Deck": ("Wood", 1.4, (.78, .76, .74), 0), "RawWood": ("FloorWood", 2.0, (1.05, .92, .72), 0), "SkirtWood": ("Wood", 1.2, (.55, .53, .50), 0), "Shingle": ("RoofSlate", 1.7, (1.05, 1.05, 1.03), 0),
         "PaintGreen": ("@PlasterOld", 2.6, (.50, .62, .52), 0), "PaintCream": ("@PlasterOld", 2.6, (.94, .87, .70), 0), "Ceiling": ("@PlasterOld", 3.0, (.92, .89, .82), 0), "Parquet": ("FloorWood", 1.7, (.78, .66, .52), 0),
         "Worktop": ("Stone", 1.6, (.50, .47, .42), 0)}
# colour, roughness, metallic
PLAIN = {"Ceramic": ((.74, .73, .68), .10, 0), "Enamel": ((.70, .69, .62), .24, 0), "WhitePlastic": ((.66, .64, .58), .34, 0), "Chrome": ((.62, .63, .65), .20, 1), "Brass": ((.62, .44, .18), .30, 1),
         "HeliRed": ((.42, .035, .022), .30, 0), "HeliWhite": ((.62, .62, .58), .28, 0), "Galva": ((.50, .52, .54), .38, .8), "Steel": ((.55, .56, .57), .28, 1), "Mirror": ((.80, .82, .82), .04, 1), "GlassShelf": ((.30, .38, .36), .08, 0)}
TEX = os.environ.get("LE_INTTEX", "/home/claude/work/fc/int")


def patch(TB):
    """Previews: teaches to_blender these slots."""
    import bpy
    old, base = TB.material, TB.surfaces()
    base.update({k: (t, m, c, .6, 0, me, "") for k, (t, m, c, me) in SCANS.items()}); TB.surfaces = lambda: base

    def material(slot, tex=None):
        m = bpy.data.materials.get(slot)
        if m: return m
        if slot not in PICTURES and slot not in PLAIN and slot not in ("Graffiti", "WindowGlow"): return old(slot, tex)
        m = bpy.data.materials.new(slot); m.use_nodes = True; nt = m.node_tree; b = nt.nodes["Principled BSDF"]
        if slot == "Graffiti": im = nt.nodes.new("ShaderNodeTexImage"); im.image = bpy.data.images.load(os.path.join(TEX, "T_FI_Graffiti.png")); nt.links.new(im.outputs[0], b.inputs["Base Color"]); nt.links.new(im.outputs[1], b.inputs["Alpha"]); return m
        if slot == "WindowGlow": b.inputs["Emission Color"].default_value = (1, .60, .22, 1); b.inputs["Emission Strength"].default_value = 1.6; return m
        if slot in PLAIN: c, r, me = PLAIN[slot]; b.inputs["Base Color"].default_value = (*c, 1); b.inputs["Roughness"].default_value = r; b.inputs["Metallic"].default_value = me
        else:
            n, t, r = PICTURES[slot]; im = nt.nodes.new("ShaderNodeTexImage"); im.image = bpy.data.images.load(os.path.join(TB.REAL, "T_FR_%s_BC.jpg" % n), check_existing=True); uv, mp = nt.nodes.new("ShaderNodeUVMap"), nt.nodes.new("ShaderNodeMapping")
            if t: mp.inputs["Scale"].default_value = (1 / t, 1 / t, 1)
            nt.links.new(uv.outputs[0], mp.inputs[0]); nt.links.new(mp.outputs[0], im.inputs[0]); nt.links.new(im.outputs[0], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = r
        if slot in PICTURES: TB.relief(m, mp, os.path.join(TB.REAL, "T_FR_%s_N.jpg" % n), os.path.join(TB.REAL, "T_FR_%s_ARM.jpg" % n))
        return m
    TB.material = material
