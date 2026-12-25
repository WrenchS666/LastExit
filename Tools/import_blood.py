"""LAST EXIT - blood (Unreal Editor Python): SourceArt/Generated/Blood -> T_LE_Blood, T_LE_Blood_N, the decal M_LE_Blood and the
flying drops M_LE_BloodDrop in /Game/LastExit/Weapons/Pistol. Safe to run again (replaces). Log: Saved/LE_Blood.txt"""
import os

import unreal

P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); SRC, DST = os.path.join(P, "SourceArt", "Generated", "Blood"), "/Game/LastExit/Weapons/Pistol"
EAL, MEL, TOOLS, MP = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.AssetToolsHelpers.get_asset_tools(), unreal.MaterialProperty
F1, F3, F2 = (getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % i) for i in (1, 3, 2))

tasks = []
for n in ("T_LE_Blood", "T_LE_Blood_N"):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.join(SRC, n + ".png"), destination_path=DST, destination_name=n, replace_existing=True, automated=True, save=False).items(): t.set_editor_property(k, v)
    tasks.append(t)
TOOLS.import_asset_tasks(tasks)
for n, c in (("T_LE_Blood", unreal.TextureCompressionSettings.TC_MASKS), ("T_LE_Blood_N", unreal.TextureCompressionSettings.TC_NORMALMAP)):
    x = EAL.load_asset(DST + "/" + n); x.set_editor_property("compression_settings", c); x.set_editor_property("srgb", False); EAL.save_loaded_asset(x)


def material(name):
    p = DST + "/" + name; m = EAL.load_asset(p) if EAL.does_asset_exist(p) else None
    if m: MEL.delete_all_material_expressions(m); return m
    return TOOLS.create_asset(name, DST, unreal.Material, unreal.MaterialFactoryNew())


def node(m, cls, x, y, **props):
    n = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items(): n.set_editor_property(k, v)
    return n


def custom(m, code, inputs, out, x, y):
    n = node(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=out); ins = []
    for i in inputs: c = unreal.CustomInput(); c.set_editor_property("input_name", i); ins.append(c)
    n.set_editor_property("inputs", ins)
    for i, (e, o) in inputs.items(): MEL.connect_material_expressions(e, o, n, i)
    return n


d = material("M_LE_Blood")
d.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)          # before the domain: opaque decals do not compile
d.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
uv = node(d, unreal.MaterialExpressionTextureCoordinate, -1200, 0); which = node(d, unreal.MaterialExpressionScalarParameter, -1200, 160, parameter_name="Cell", default_value=0.0)
at = custom(d, "return (saturate(UV) * 0.992 + 0.004 + float2(fmod(Cell, 2.0), floor(Cell * 0.5 + 0.01))) * 0.5;", {"UV": (uv, ""), "Cell": (which, "")}, F2, -950, 0)
tex = node(d, unreal.MaterialExpressionTextureSample, -700, 0, texture=EAL.load_asset(DST + "/T_LE_Blood"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
nor = node(d, unreal.MaterialExpressionTextureSample, -700, 300, texture=EAL.load_asset(DST + "/T_LE_Blood_N"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
for t in (tex, nor): MEL.connect_material_expressions(at, "", t, "UVs")
life = node(d, unreal.MaterialExpressionDecalLifetimeOpacity, -700, 600)
col = custom(d, "return lerp(float3(0.105, 0.0045, 0.0032), float3(0.025, 0.0014, 0.0011), T);", {"T": (tex, "G")}, F3, -350, -100)
rough = custom(d, "return lerp(0.55, 0.16, T);", {"T": (tex, "G")}, F1, -350, 60); op = custom(d, "return saturate(C) * L;", {"C": (tex, "R"), "L": (life, "")}, F1, -350, 220)
for e, o, q in ((col, "", MP.MP_BASE_COLOR), (rough, "", MP.MP_ROUGHNESS), (op, "", MP.MP_OPACITY), (nor, "RGB", MP.MP_NORMAL)): MEL.connect_material_property(e, o, q)
MEL.recompile_material(d); EAL.save_loaded_asset(d)

b = material("M_LE_BloodDrop"); b.set_editor_property("used_with_instanced_static_meshes", True)
MEL.connect_material_property(node(b, unreal.MaterialExpressionConstant3Vector, -400, 0, constant=unreal.LinearColor(.055, .0028, .0022)), "", MP.MP_BASE_COLOR)
MEL.connect_material_property(node(b, unreal.MaterialExpressionConstant, -400, 200, r=.12), "", MP.MP_ROUGHNESS)
MEL.recompile_material(b); EAL.save_loaded_asset(b)
old = DST + "/S_Bullet_Body"                                                       # its sounds are S_Hit_* in /Game/LastExit/Audio now
gone = EAL.delete_asset(old) if EAL.does_asset_exist(old) else "none"
open(os.path.join(P, "Saved", "LE_Blood.txt"), "w").write("blood ok, old body sound deleted: %s" % gone)
