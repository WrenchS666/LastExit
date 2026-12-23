"""
LAST EXIT - imports the pistol (Unreal Editor Python).

    py "<ProjectDir>/Tools/import_pistol.py"

SourceArt/Generated/Pistol (made by Tools/blender/build_pistol.py and Tools/make_recorded_sounds.py) ->
/Game/LastExit/Weapons/Pistol: SM_Pistol_* meshes, T_Pistol_* textures, M_LE_Pistol, effect materials
(M_LE_MuzzleFlash, M_LE_BulletHole, M_LE_Puff) and the sounds. Safe to run again (replaces).
Also makes the player's Mixamo skeleton accept the zombie clips used for the knock-down.
"""
import os

import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(P, "SourceArt", "Generated", "Pistol")
DST = "/Game/LastExit/Weapons/Pistol"
OUT = []


def log(m):
    OUT.append(str(m))
    unreal.log("[LE Pistol] " + str(m))


def task(path, name, options=None):
    t = unreal.AssetImportTask()
    t.set_editor_property("filename", path)
    t.set_editor_property("destination_path", DST)
    t.set_editor_property("destination_name", name)
    t.set_editor_property("replace_existing", True)
    t.set_editor_property("automated", True)
    t.set_editor_property("save", False)
    if options:
        t.set_editor_property("options", options)
    return t


def import_all():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Interchange.FeatureFlags.Import.FBX false")
    tasks = []
    for n in ("Frame", "Slide", "Trigger", "Magazine", "Casing"):
        o = unreal.FbxImportUI()
        o.set_editor_property("import_mesh", True)
        o.set_editor_property("import_materials", False)
        o.set_editor_property("import_textures", False)
        o.set_editor_property("import_as_skeletal", False)
        o.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
        sm = o.get_editor_property("static_mesh_import_data")
        sm.set_editor_property("combine_meshes", True)
        sm.set_editor_property("auto_generate_collision", n in ("Magazine", "Casing"))
        sm.set_editor_property("generate_lightmap_u_vs", False)
        sm.set_editor_property("import_uniform_scale", 100.0)  # metres in the file
        sm.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        tasks.append(task(os.path.join(SRC, "SM_Pistol_%s.fbx" % n), "SM_Pistol_" + n, o))
    for k in ("BC", "N", "ORM"):
        tasks.append(task(os.path.join(SRC, "T_Pistol_%s.png" % k), "T_Pistol_" + k))
    for f in sorted(os.listdir(SRC)):
        if f.endswith(".wav"):
            tasks.append(task(os.path.join(SRC, f), f[:-4]))
    TOOLS.import_asset_tasks(tasks)
    for k, srgb, comp in (("BC", True, unreal.TextureCompressionSettings.TC_DEFAULT), ("N", False, unreal.TextureCompressionSettings.TC_NORMALMAP),
                          ("ORM", False, unreal.TextureCompressionSettings.TC_MASKS)):
        tex = EAL.load_asset(DST + "/T_Pistol_" + k)
        tex.set_editor_property("compression_settings", comp)
        tex.set_editor_property("srgb", srgb)


def material(name):
    path = DST + "/" + name
    m = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
    if m:
        MEL.delete_all_material_expressions(m)
        return m
    return TOOLS.create_asset(name, DST, unreal.Material, unreal.MaterialFactoryNew())


def node(m, cls, x, y, **props):
    n = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def custom(m, code, inputs, out, x=-400, y=0):
    n = node(m, unreal.MaterialExpressionCustom, x, y, code=code, output_type=out)
    ins = []
    for i in inputs:
        c = unreal.CustomInput()
        c.set_editor_property("input_name", i)
        ins.append(c)
    n.set_editor_property("inputs", ins)
    return n


F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3
MP = unreal.MaterialProperty
NOISE = """
struct H { float h(float2 p){ return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
 float n(float2 p){ float2 i = floor(p), f = frac(p); f = f*f*(3-2*f);
  return lerp(lerp(h(i), h(i+float2(1,0)), f.x), lerp(h(i+float2(0,1)), h(i+float2(1,1)), f.x), f.y); }
 float f(float2 p){ return n(p)*0.5 + n(p*2.1+7)*0.3 + n(p*4.3+13)*0.2; } } S;
"""


def make_materials():
    m = material("M_LE_Pistol")
    bc = node(m, unreal.MaterialExpressionTextureSample, -500, -200, texture=EAL.load_asset(DST + "/T_Pistol_BC"))
    nm = node(m, unreal.MaterialExpressionTextureSample, -500, 100, texture=EAL.load_asset(DST + "/T_Pistol_N"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    orm = node(m, unreal.MaterialExpressionTextureSample, -500, 400, texture=EAL.load_asset(DST + "/T_Pistol_ORM"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    MEL.connect_material_property(bc, "RGB", MP.MP_BASE_COLOR)
    MEL.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    MEL.connect_material_property(orm, "R", MP.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(orm, "G", MP.MP_ROUGHNESS)
    MEL.connect_material_property(orm, "B", MP.MP_METALLIC)
    MEL.recompile_material(m)

    f = material("M_LE_MuzzleFlash")
    f.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    f.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    f.set_editor_property("two_sided", True)
    uv = node(f, unreal.MaterialExpressionTextureCoordinate, -700, 0)
    c = custom(f, NOISE + "float2 p = UV*2-1; float r = length(p); float a = atan2(p.y, p.x);"
               "float s = 0.55 + 0.45*cos(a*5 + 1.7); s *= 0.7 + 0.6*S.f(p*5);"
               "float g = pow(saturate(1 - r/(0.35 + 0.65*s)), 1.6); float core = pow(saturate(1 - r*2.6), 1.5);"
               "return float3(1.0, 0.42, 0.12)*g*26 + float3(1.0, 0.85, 0.6)*core*70;", ["UV"], F3)
    MEL.connect_material_expressions(uv, "", c, "UV")
    MEL.connect_material_property(c, "", MP.MP_EMISSIVE_COLOR)
    MEL.recompile_material(f)

    d = material("M_LE_BulletHole")
    d.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)  # before the domain: opaque decals do not compile
    d.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    uv = node(d, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    col = custom(d, NOISE + "float2 p = UV*2-1; float r = length(p) + (S.f(p*4+3)-0.5)*0.22;"
                 "return lerp(float3(0.004,0.004,0.004), float3(0.42,0.40,0.37)*(0.7+0.6*S.f(p*9)), smoothstep(0.16, 0.30, r));", ["UV"], F3, -500, -100)
    op = custom(d, NOISE + "float2 p = UV*2-1; float a = atan2(p.y,p.x); float r = length(p);"
                "float edge = 0.42 + 0.30*S.n(float2(a*2.3+9, 1)) ; float n = r + (S.f(p*6)-0.5)*0.25;"
                "return saturate(max(1 - smoothstep(0.17, 0.24, r), 0.85*(1 - smoothstep(edge*0.75, edge, n))));", ["UV"], F1, -500, 200)
    MEL.connect_material_expressions(uv, "", col, "UV")
    MEL.connect_material_expressions(uv, "", op, "UV")
    MEL.connect_material_property(col, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(op, "", MP.MP_OPACITY)
    ro = node(d, unreal.MaterialExpressionConstant, -300, 400, r=0.9)
    MEL.connect_material_property(ro, "", MP.MP_ROUGHNESS)
    MEL.recompile_material(d)

    q = material("M_LE_Puff")
    q.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    q.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    q.set_editor_property("two_sided", True)
    uv = node(q, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    colour = node(q, unreal.MaterialExpressionVectorParameter, -900, 200, parameter_name="Colour", default_value=unreal.LinearColor(0.36, 0.33, 0.29, 0.55))
    fade = node(q, unreal.MaterialExpressionScalarParameter, -900, 420, parameter_name="Fade", default_value=1.0)
    seed = node(q, unreal.MaterialExpressionScalarParameter, -900, 520, parameter_name="Seed", default_value=0.0)
    op = custom(q, NOISE + "float2 p = UV*2-1; float r = length(p); float n = S.f(p*2.4 + Seed*37);"
                "float2 q = float2(n - 0.5, S.f(p*2.4 + 19 + Seed*37) - 0.5); r += dot(q, normalize(p + 1e-4))*0.5;"
                "return saturate(pow(saturate(1 - r), 1.3)*(0.5 + 1.1*n)*1.5)*Fade*Alpha;", ["UV", "Fade", "Seed", "Alpha"], F1, -450, 300)
    MEL.connect_material_expressions(uv, "", op, "UV")
    MEL.connect_material_expressions(fade, "", op, "Fade")
    MEL.connect_material_expressions(seed, "", op, "Seed")
    MEL.connect_material_expressions(colour, "A", op, "Alpha")
    MEL.connect_material_property(colour, "RGB", MP.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(op, "", MP.MP_OPACITY)
    MEL.recompile_material(q)


def finish():
    mat = EAL.load_asset(DST + "/M_LE_Pistol")
    for n in ("Frame", "Slide", "Trigger", "Magazine", "Casing"):
        mesh = EAL.load_asset(DST + "/SM_Pistol_" + n)
        mesh.set_material(0, mat)
        b = mesh.get_bounding_box()
        log("SM_Pistol_%s: %s .. %s" % (n, b.min, b.max))
    gas = EAL.load_asset("/Game/LastExit/Characters/Player/Mixamo/SK_GasMask")
    zom = EAL.load_asset("/Game/LastExit/Characters/Zombies/Mixamo/SK_Warzombie")
    a, b = gas.get_editor_property("skeleton"), zom.get_editor_property("skeleton")
    try:
        current = list(a.get_editor_property("compatible_skeletons"))
        if b.get_path_name() not in [c.get_path_name() if hasattr(c, "get_path_name") else str(c) for c in current]:
            a.set_editor_property("compatible_skeletons", current + [b])
            EAL.save_loaded_asset(a)
        log("compatible skeleton: %s <- %s" % (a.get_name(), b.get_name()))
    except Exception as exc:
        log("compatible skeleton FAILED %r" % (exc,))
    EAL.save_directory(DST, False, True)
    log("saved %d assets" % len(EAL.list_assets(DST)))


import_all()
make_materials()
finish()
with open(os.path.join(P, "Saved", "LE_PistolImport.txt"), "w") as f:
    f.write("\n".join(OUT))
