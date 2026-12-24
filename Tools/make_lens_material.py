"""
LAST EXIT - creates /Game/LastExit/PostProcess/M_BodycamLens (barrel distortion post-process material) or brings it up to date.
Unreal Editor Python:  py "<ProjectDir>/Tools/make_lens_material.py"
"""
import unreal

LENS_DIR = "/Game/LastExit/PostProcess"
LENS_NAME = "M_BodycamLens"
EAL = unreal.EditorAssetLibrary

LENS_HLSL = """
float2 c = VUV - 0.5;
float r2 = dot(c, c);
float2 suv = 0.5 + c * (1.0 + K * r2) / (1.0 + K * 0.5);
// A cheap wide lens: sharp in the middle, smeared outwards towards the rim, colours drifting apart a little there.
float edge = smoothstep(0.10, 0.46, r2);
float3 sum = 0; float3 w = 0;
for (int i = 0; i < 9; i++)
{
	float t = (i - 4) / 4.0;
	float2 q = clamp(suv + c * t * edge * 0.030 + float2(-c.y, c.x) * t * edge * 0.006, 0.001, 0.999);
	float3 k = float3(1.0 + 0.5 * t, 1.0 - 0.3 * abs(t), 1.0 - 0.5 * t);
	sum += SceneTextureLookup(ViewportUVToBufferUV(q), 14, false).rgb * k; w += k;
}
return sum / w;
"""


def ensure_lens_material():
    path = LENS_DIR + "/" + LENS_NAME
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
    if mat:
        unreal.MaterialEditingLibrary.delete_all_material_expressions(mat)
    mat = mat or tools.create_asset(LENS_NAME, LENS_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    try:
        mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    except Exception as exc:  # enum name differs between versions; default location also works
        unreal.log_warning("LastExit: could not set blendable location (%s)" % exc)

    MEL = unreal.MaterialEditingLibrary
    screen = MEL.create_material_expression(mat, unreal.MaterialExpressionScreenPosition, -700, 0)
    param = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 200)
    param.set_editor_property("parameter_name", "Distortion")
    param.set_editor_property("default_value", 0.25)
    scene = MEL.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -700, 400)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)

    custom = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 100)
    custom.set_editor_property("code", LENS_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in ("VUV", "K", "Dummy"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)

    MEL.connect_material_expressions(screen, "ViewportUV", custom, "VUV")
    MEL.connect_material_expressions(param, "", custom, "K")
    MEL.connect_material_expressions(scene, "Color", custom, "Dummy")
    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("LastExit: created %s" % path)


ensure_lens_material()
