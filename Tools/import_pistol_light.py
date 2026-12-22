"""
LAST EXIT - imports the weapon light (Unreal Editor Python): SourceArt/Generated/Pistol/SM_Pistol_Light.fbx (made by
Tools/blender/build_pistol_light.py) -> /Game/LastExit/Weapons/Pistol with its three materials. Safe to run again.
"""
import os

import unreal

EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
DST = "/Game/LastExit/Weapons/Pistol"
MP = unreal.MaterialProperty


def material(name, colour, rough, metal, glow=False):
    path = DST + "/" + name
    m = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, DST, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    c = MEL.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -400, 0)
    c.set_editor_property("constant", unreal.LinearColor(*colour))
    MEL.connect_material_property(c, "", MP.MP_BASE_COLOR)
    for v, prop, y in ((rough, MP.MP_ROUGHNESS, 150), (metal, MP.MP_METALLIC, 250)):
        k = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -400, y)
        k.set_editor_property("r", v)
        MEL.connect_material_property(k, "", prop)
    if glow:
        g = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -700, 400)
        g.set_editor_property("parameter_name", "Glow")
        g.set_editor_property("default_value", 0.0)
        x = MEL.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -700, 520)
        x.set_editor_property("constant", unreal.LinearColor(55.0, 60.0, 66.0))
        t = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, -400, 420)
        MEL.connect_material_expressions(g, "", t, "A")
        MEL.connect_material_expressions(x, "", t, "B")
        MEL.connect_material_property(t, "", MP.MP_EMISSIVE_COLOR)
    MEL.recompile_material(m)
    return m


unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX false")
o = unreal.FbxImportUI()
for k, v in (("import_mesh", True), ("import_materials", False), ("import_textures", False), ("import_as_skeletal", False),
             ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
    o.set_editor_property(k, v)
sm = o.get_editor_property("static_mesh_import_data")
for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False), ("import_uniform_scale", 100.0),
             ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
    sm.set_editor_property(k, v)
t = unreal.AssetImportTask()
for k, v in (("filename", os.path.join(P, "SourceArt", "Generated", "Pistol", "SM_Pistol_Light.fbx")), ("destination_path", DST),
             ("destination_name", "SM_Pistol_Light"), ("replace_existing", True), ("automated", True), ("save", False), ("options", o)):
    t.set_editor_property(k, v)
TOOLS.import_asset_tasks([t])
mesh = EAL.load_asset(DST + "/SM_Pistol_Light")
mats = [material("M_LE_LampBody", (0.012, 0.012, 0.013), 0.52, 0.0), material("M_LE_LampMetal", (0.45, 0.45, 0.46), 0.28, 1.0),
        material("M_LE_LampLens", (0.35, 0.38, 0.4), 0.12, 0.0, True)]
slots = len(mesh.get_editor_property("static_materials"))
for i, m in enumerate(mats[:slots]):
    mesh.set_material(i, m)
b = mesh.get_bounding_box()
EAL.save_directory(DST, True, True)
with open(os.path.join(P, "Saved", "LE_PistolLight.txt"), "w") as f:
    f.write("slots %d box %s .. %s" % (slots, b.min, b.max))
