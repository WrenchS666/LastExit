"""
LAST EXIT - post-apocalyptic parkour city builder (Unreal Editor Python).

    py "<ProjectDir>/Tools/build_postapo_city.py"

Creates (or rebuilds) /Game/LastExit/Maps/L_City_PostApo: a 400 x 400 m World Partition map for 4 teams x 3 players.
Only actors tagged "LE_Generated" and assets under /Game/LastExit/Environment/Merged are replaced when it is run
again; nothing else is touched. Requires the JustBStudios "PostApo" pack under /Game/JustBStudios/PostApo.

Layout (8 x 8 cells of 50 m, 14 m streets):
  * centre (2 x 2 cells): plaza with the helicopter extraction pad, wrecks and an overwatch tower
  * north-west: downtown - 3-5 storey enterable apartment blocks, fire escapes, roof bridges, rooftop props
  * north-east: industrial - warehouses with mezzanines, container yards, water towers, pipes, power poles
  * south-west: shanty town - the pack's sheet-metal shacks (climbable), the shanty tower, palette steps, canopies
  * south-east: shops and apartments
  * corners: team spawn yards (3 spawns per team)
Parkour metrics follow Docs/MovementSystem.md: sills 90, parapets 100, barricades 72-90 (vault), dumpsters/
containers/landings <= 210 (mantle), "Climbable" faces <= 320 (climb), "NoParkour" for fences and poles.

Also (idempotent):
  * /Game/LastExit/Environment/Materials/M_LE_Triplanar + instances built from the pack's tileable textures
  * /Game/LastExit/Environment/Meshes/SM_LE_Block (Nanite copy of the engine cube)
  * adds simple collision to pack meshes that have none (plates, planks, props, vehicles) and enables Nanite on
    opaque pack meshes that lack it. Every change is logged to Saved/LE_CityBuild.txt.
"""

import math
import os
import random

import unreal

MAP_PATH = "/Game/LastExit/Maps/L_City_PostApo"
PACK = "/Game/JustBStudios/PostApo"
ENV = "/Game/LastExit/Environment"
MERGED_DIR = ENV + "/Merged"
GEN_TAG = "LE_Generated"
SEED = 4242
MERGE_BUILDINGS = True

CELL = 5000.0
STREET = 1400.0
BLOCK = CELL - STREET      # 3600
HALF_MAP = 20000.0         # playable area +-200 m
FLOOR_H = 400.0
WALL_T = 30.0
SLAB_T = 30.0
SIDEWALK = 10.0

rng = random.Random(SEED)
actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

REPORT = []
stats = {"actors": 0, "merged": 0, "merge_failed": 0, "pack_props": 0, "pack_buildings": 0}


def log(msg):
    REPORT.append(msg)
    unreal.log("LastExit city: " + msg)


def _soft_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception:
        return False


def _try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
        return True
    except Exception as exc:
        log("could not set %s (%s)" % (prop, exc))
        return False


# ---------------------------------------------------------------------------------------------------------------
# Assets: block mesh, materials, pack fixes
# ---------------------------------------------------------------------------------------------------------------

def ensure_block_mesh():
    path = ENV + "/Meshes/SM_LE_Block"
    if not EAL.does_asset_exist(path):
        EAL.duplicate_asset("/Engine/BasicShapes/Cube", path)
        log("created " + path)
    mesh = EAL.load_asset(path)
    ns = mesh.get_editor_property("nanite_settings")
    if not ns.enabled:
        ns.enabled = True
        mesh.set_editor_property("nanite_settings", ns)
        EAL.save_loaded_asset(mesh)
    return mesh


TRIPLANAR_HLSL = """
float3 w = pow(abs(N), 4.0);
w /= max(w.x + w.y + w.z, 0.0001);
float3 p = WP / max(Size, 1.0);
float4 a = Tex.Sample(TexSampler, p.yz);
float4 b = Tex.Sample(TexSampler, p.xz);
float4 c = Tex.Sample(TexSampler, p.xy);
return a * w.x + b * w.y + c * w.z;
"""

ORM_HLSL = TRIPLANAR_HLSL.replace("return a * w.x + b * w.y + c * w.z;", """
float4 s = a * w.x + b * w.y + c * w.z;
if (RoughOnly > 0.5) { return float4(1.0, s.r, 0.0, 1.0); }
return s;""")

NORMAL_HLSL = """
float3 w = pow(abs(N), 4.0);
w /= max(w.x + w.y + w.z, 0.0001);
float3 p = WP / max(Size, 1.0);
float2 a = Tex.Sample(TexSampler, p.yz).xy * 2.0 - 1.0;
float2 b = Tex.Sample(TexSampler, p.xz).xy * 2.0 - 1.0;
float2 c = Tex.Sample(TexSampler, p.xy).xy * 2.0 - 1.0;
float2 xy = (a * w.x + b * w.y + c * w.z) * Strength;
return float3(xy, sqrt(saturate(1.0 - dot(xy, xy))));
"""


def _custom(mat, code, inputs, out_type, x, y):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", out_type)
    ins = []
    for name in inputs:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        ins.append(ci)
    node.set_editor_property("inputs", ins)
    return node


def _param(mat, cls, name, x, y, default=None):
    node = MEL.create_material_expression(mat, cls, x, y)
    node.set_editor_property("parameter_name", name)
    if default is not None:
        node.set_editor_property("default_value" if cls != unreal.MaterialExpressionTextureObjectParameter else "texture", default)
    return node


def _mask(mat, src, channel, x, y):
    node = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    for c in "rgba":
        node.set_editor_property(c, c == channel)
    MEL.connect_material_expressions(src, "", node, "")
    return node


def ensure_triplanar_material():
    path = ENV + "/Materials/M_LE_Triplanar"
    if EAL.does_asset_exist(path):
        return EAL.load_asset(path)
    mat = tools.create_asset("M_LE_Triplanar", ENV + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
    base_tex = EAL.load_asset(PACK + "/Textures/T_Stone_B")
    norm_tex = EAL.load_asset(PACK + "/Textures/T_Stone_N")
    orm_tex = EAL.load_asset(PACK + "/Textures/T_Stone_R")

    wp = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1400, 0)
    nrm = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1400, 150)
    size = _param(mat, unreal.MaterialExpressionScalarParameter, "TileSize", -1400, 300, 300.0)
    rough_only = _param(mat, unreal.MaterialExpressionScalarParameter, "RoughnessOnlyTexture", -1400, 450, 0.0)
    strength = _param(mat, unreal.MaterialExpressionScalarParameter, "NormalStrength", -1400, 600, 0.7)
    tint = _param(mat, unreal.MaterialExpressionVectorParameter, "Tint", -400, -300, unreal.LinearColor(1, 1, 1, 1))
    rough_scale = _param(mat, unreal.MaterialExpressionScalarParameter, "RoughnessScale", -400, 300, 1.0)

    t_base = _param(mat, unreal.MaterialExpressionTextureObjectParameter, "BaseColorTex", -1100, -300, base_tex)
    t_norm = _param(mat, unreal.MaterialExpressionTextureObjectParameter, "NormalTex", -1100, 500, norm_tex)
    t_orm = _param(mat, unreal.MaterialExpressionTextureObjectParameter, "ORMTex", -1100, 150, orm_tex)

    c_base = _custom(mat, TRIPLANAR_HLSL, ("Tex", "WP", "N", "Size"), unreal.CustomMaterialOutputType.CMOT_FLOAT4, -700, -300)
    c_orm = _custom(mat, ORM_HLSL, ("Tex", "WP", "N", "Size", "RoughOnly"), unreal.CustomMaterialOutputType.CMOT_FLOAT4, -700, 150)
    c_norm = _custom(mat, NORMAL_HLSL, ("Tex", "WP", "N", "Size", "Strength"), unreal.CustomMaterialOutputType.CMOT_FLOAT3, -700, 500)
    for node, tex in ((c_base, t_base), (c_orm, t_orm), (c_norm, t_norm)):
        MEL.connect_material_expressions(tex, "", node, "Tex")
        MEL.connect_material_expressions(wp, "", node, "WP")
        MEL.connect_material_expressions(nrm, "", node, "N")
        MEL.connect_material_expressions(size, "", node, "Size")
    MEL.connect_material_expressions(rough_only, "", c_orm, "RoughOnly")
    MEL.connect_material_expressions(strength, "", c_norm, "Strength")

    base_rgb = _mask(mat, c_base, "r", -450, -450)
    for c in "gb":
        base_rgb.set_editor_property(c, True)
    mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, -300)
    MEL.connect_material_expressions(base_rgb, "", mul, "A")
    MEL.connect_material_expressions(tint, "", mul, "B")
    MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

    ao = _mask(mat, c_orm, "r", -450, 50)
    rough = _mask(mat, c_orm, "g", -450, 150)
    metal = _mask(mat, c_orm, "b", -450, 250)
    rmul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 150)
    MEL.connect_material_expressions(rough, "", rmul, "A")
    MEL.connect_material_expressions(rough_scale, "", rmul, "B")
    MEL.connect_material_property(ao, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(rmul, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    MEL.connect_material_property(c_norm, "", unreal.MaterialProperty.MP_NORMAL)

    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    log("created " + path)
    return mat


# name: (texture base, roughness-only?, tile size cm, tint)
MATERIALS = {
    "Plaster_Beige": ("T_Sand_01", True, 350.0, (0.85, 0.8, 0.72)),
    "Plaster_Gray": ("T_Sand_01", True, 350.0, (0.66, 0.66, 0.66)),
    "Plaster_Red": ("T_Sand_01", True, 350.0, (0.75, 0.58, 0.52)),
    "Floor": ("T_Ground_Stone", False, 300.0, (0.75, 0.73, 0.7)),
    "Roof": ("T_Ground_Stone", False, 350.0, (0.5, 0.5, 0.5)),
    "Street": ("T_Ground_Stone", False, 450.0, (0.55, 0.55, 0.55)),
    "Plaza": ("T_Rocky_Sand", False, 500.0, (0.85, 0.85, 0.85)),
    "Sand": ("T_Rocky_Sand", False, 600.0, (1.0, 1.0, 1.0)),
    "Rust": ("T_Metal_rust", False, 200.0, (1.0, 1.0, 1.0)),
    "Plates": ("T_Metal_rust", False, 300.0, (0.6, 0.65, 0.7)),
    "Wood": ("T_Old_Wood", False, 200.0, (1.0, 1.0, 1.0)),
    "Moss": ("T_Ground_Moss", False, 400.0, (1.0, 1.0, 1.0)),
}


def ensure_material_instances(parent):
    out = {}
    for name, (tex, rough_only, size, tint) in MATERIALS.items():
        path = ENV + "/Materials/MI_LE_" + name
        if EAL.does_asset_exist(path):
            mi = EAL.load_asset(path)  # re-apply the table so tuning it updates existing instances
        else:
            mi = tools.create_asset("MI_LE_" + name, ENV + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            MEL.set_material_instance_parent(mi, parent)
        b = EAL.load_asset("%s/Textures/%s_B" % (PACK, tex))
        n = EAL.load_asset("%s/Textures/%s_N" % (PACK, tex))
        o = EAL.load_asset("%s/Textures/%s_%s" % (PACK, tex, "R" if rough_only else "ORM"))
        if b:
            MEL.set_material_instance_texture_parameter_value(mi, "BaseColorTex", b)
        if n:
            MEL.set_material_instance_texture_parameter_value(mi, "NormalTex", n)
        if o:
            MEL.set_material_instance_texture_parameter_value(mi, "ORMTex", o)
        MEL.set_material_instance_scalar_parameter_value(mi, "TileSize", size)
        MEL.set_material_instance_scalar_parameter_value(mi, "RoughnessOnlyTexture", 1.0 if rough_only else 0.0)
        MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        EAL.save_loaded_asset(mi)
        out[name] = mi
        log("material %s: %s, tile %.0f (missing: %s)" % (path, tex, size, [k for k, v in (("B", b), ("N", n), ("ORM", o)) if not v]))
    return out


BOX_COLLISION = ["SM_AirConditioner", "SM_Barrel", "SM_Box_01", "SM_Box_02", "SM_Box_03", "SM_Box_04", "SM_ConcreteBarrier",
                 "SM_Electric_Cabinet", "SM_Electric_Pole_01", "SM_PaletteBoxes_01", "SM_PaletteBoxes_02", "SM_Part_02",
                 "SM_Part_03", "SM_Rubbish_Bin", "SM_Satellite_01", "SM_Solar_Panel", "SM_WaterTankBase_01",
                 "SM_WaterTankBase_02", "SM_Wheel", "SM_Gate_01", "SM_Railing_02", "SM_Railing_03"] + \
                ["SM_MetalPlate_%02d" % i for i in range(1, 15)] + ["SM_Pipe_%02d" % i for i in range(1, 7)] + \
                ["SM_Plank_%02d" % i for i in range(1, 11)]
CONVEX_COLLISION = ["SM_Car", "SM_Trailer", "SM_WaterTankMerged", "SM_WaterTankPipes", "SM_Water_Tank_Three_Pieces"]
COMPLEX_AS_SIMPLE = ["SM_Stairs_02"] + ["SM_Rock_%02d" % i for i in range(1, 7)]
NANITE_CANDIDATES = ["SM_Car", "SM_Trailer", "SM_Gate_01", "SM_Stairs_03"]


def pack_mesh(name):
    return EAL.load_asset("%s/Meshes/%s" % (PACK, name))


def fix_pack_assets():
    """Collision and Nanite for the pack meshes the city uses (the pack ships most props without simple collision)."""
    for name in BOX_COLLISION + CONVEX_COLLISION:
        mesh = pack_mesh(name)
        if not mesh:
            log("pack mesh missing: " + name)
            continue
        if sm_sub.get_simple_collision_count(mesh) > 0:
            continue
        if name in CONVEX_COLLISION:
            ok = sm_sub.set_convex_decomposition_collisions(mesh, 8, 16, 100000)
            log("collision %s: convex decomposition (8 hulls) -> %s" % (name, ok))
        else:
            idx = sm_sub.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
            log("collision %s: box -> %s" % (name, idx))
        EAL.save_loaded_asset(mesh)
    for name in COMPLEX_AS_SIMPLE:
        mesh = pack_mesh(name)
        if not mesh:
            continue
        body = mesh.get_editor_property("body_setup")
        if body and body.get_editor_property("collision_trace_flag") != unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE:
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
            EAL.save_loaded_asset(mesh)
            log("collision %s: complex as simple" % name)
    for name in NANITE_CANDIDATES:
        mesh = pack_mesh(name)
        if not mesh:
            continue
        ns = mesh.get_editor_property("nanite_settings")
        if ns.enabled:
            continue
        opaque = True
        for sm in mesh.get_editor_property("static_materials"):
            mi = sm.get_editor_property("material_interface")
            base = mi.get_base_material() if mi else None
            if base and base.get_editor_property("blend_mode") not in (unreal.BlendMode.BLEND_OPAQUE, unreal.BlendMode.BLEND_MASKED):
                opaque = False
        if opaque:
            ns.enabled = True
            mesh.set_editor_property("nanite_settings", ns)
            EAL.save_loaded_asset(mesh)
            log("nanite enabled on " + name)
        else:
            log("nanite skipped on %s (translucent material)" % name)


# ---------------------------------------------------------------------------------------------------------------
# Spawning helpers
# ---------------------------------------------------------------------------------------------------------------

BLOCK_MESH = None
M = {}
GROUP = None  # list collecting actors of the building being built (merged afterwards)


def _finish(actor, label, folder, tags, structure):
    actor.set_folder_path(folder)
    actor.set_actor_label(label)
    actor.set_editor_property("tags", [unreal.Name(GEN_TAG)] + [unreal.Name(t) for t in tags])
    if structure:
        _soft_set(actor, "is_spatially_loaded", False)
    stats["actors"] += 1


def box(label, cx, cy, cz, sx, sy, sz, mat="Plaster_Gray", yaw=0.0, pitch=0.0, folder="City", tags=(), structure=True):
    if sx <= 1 or sy <= 1 or sz <= 1:
        return None
    actor = actor_sub.spawn_actor_from_object(BLOCK_MESH, unreal.Vector(cx, cy, cz), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
    if actor is None:
        return None
    actor.set_actor_scale3d(unreal.Vector(sx / 100.0, sy / 100.0, sz / 100.0))
    actor.static_mesh_component.set_material(0, M.get(mat, M["Plaster_Gray"]))
    _finish(actor, label, folder, tags, structure)
    if GROUP is not None and not tags:
        GROUP.append(actor)
    return actor


def box_minmax(label, x0, y0, z0, x1, y1, z1, mat="Plaster_Gray", folder="City", tags=(), structure=True):
    return box(label, (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2, abs(x1 - x0), abs(y1 - y0), abs(z1 - z0), mat,
               folder=folder, tags=tags, structure=structure)


def prop(name, x, y, z_floor, yaw=0.0, scale=1.0, folder="City/Props", tags=(), structure=True, pitch=0.0, roll=0.0):
    """Pack static mesh standing on z_floor (uses the mesh bounds, so centre pivots land correctly)."""
    mesh = pack_mesh(name)
    if not mesh:
        return None
    zmin = mesh.get_bounding_box().min.z * scale
    actor = actor_sub.spawn_actor_from_object(mesh, unreal.Vector(x, y, z_floor - zmin), unreal.Rotator(roll=roll, pitch=pitch, yaw=yaw))
    if actor is None:
        return None
    if scale != 1.0:
        actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    _finish(actor, name.replace("SM_", ""), folder, tags, structure)
    stats["pack_props"] += 1
    return actor


def pack_building(name, x, y, z_floor, yaw, folder, tags=()):
    bp = EAL.load_asset("%s/Blueprints/%s" % (PACK, name))
    cls = bp.generated_class() if bp else None
    if not cls:
        log("pack blueprint missing: " + name)
        return None
    actor = actor_sub.spawn_actor_from_class(cls, unreal.Vector(x, y, z_floor), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    if actor is None:
        return None
    origin, extent = actor.get_actor_bounds(False)
    dz = z_floor - (origin.z - extent.z)
    actor.set_actor_location(unreal.Vector(x, y, z_floor + dz), False, False)
    _finish(actor, name.replace("BP_", ""), folder, tags, True)
    stats["pack_buildings"] += 1
    return actor


def spawn_class(class_path, x, y, z, yaw=0.0, folder="Gameplay", label=None):
    cls = unreal.load_class(None, class_path)
    if cls is None:
        log("class not found %s (compile the C++ project first)" % class_path)
        return None
    actor = actor_sub.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    if actor:
        actor.set_folder_path(folder)
        if label:
            actor.set_actor_label(label)
        actor.set_editor_property("tags", list(actor.tags) + [unreal.Name(GEN_TAG)])
        _soft_set(actor, "is_spatially_loaded", False)
        stats["actors"] += 1
    return actor


def merge_group(actors, label, folder):
    """Merge one building's blocks into a single Nanite mesh with merged simple collision."""
    if not MERGE_BUILDINGS or len(actors) < 2:
        return
    try:
        opts = unreal.MergeStaticMeshActorsOptions()
        opts.set_editor_property("destroy_source_actors", True)
        opts.set_editor_property("spawn_merged_actor", True)
        _soft_set(opts, "new_actor_label", label)
        opts.set_editor_property("base_package_name", MERGED_DIR + "/SM_" + label)
        settings = opts.get_editor_property("mesh_merging_settings")
        _soft_set(settings, "merge_physics_data", True)
        _soft_set(settings, "merge_materials", False)
        _soft_set(settings, "generate_light_map_uv", False)
        opts.set_editor_property("mesh_merging_settings", settings)
        merged = sm_sub.merge_static_mesh_actors(actors, opts)
        if isinstance(merged, tuple):
            merged = merged[-1]
        if not merged:
            raise RuntimeError("merge returned nothing")
        mesh = merged.static_mesh_component.get_editor_property("static_mesh")
        if mesh:
            ns = mesh.get_editor_property("nanite_settings")
            ns.enabled = True
            mesh.set_editor_property("nanite_settings", ns)
            EAL.save_loaded_asset(mesh)
        _finish(merged, label, folder, (), True)
        stats["actors"] -= len(actors)
        stats["merged"] += 1
    except Exception as exc:
        stats["merge_failed"] += 1
        if stats["merge_failed"] <= 3:
            log("merge failed for %s: %s" % (label, exc))


# ---------------------------------------------------------------------------------------------------------------
# Architecture
# ---------------------------------------------------------------------------------------------------------------

def wall(label, ax, ay, bx, by, z0, height, openings, folder, mat):
    """Straight axis-aligned wall with openings (offset_along_wall_centre, width, sill, open_height)."""
    horizontal = abs(by - ay) < 1.0
    length = abs(bx - ax) if horizontal else abs(by - ay)
    start = min(ax, bx) if horizontal else min(ay, by)
    fixed = ay if horizontal else ax

    def piece(s0, s1, zz0, zz1, part):
        if s1 - s0 < 2 or zz1 - zz0 < 2:
            return
        if horizontal:
            box_minmax(part, start + s0, fixed - WALL_T / 2, zz0, start + s1, fixed + WALL_T / 2, zz1, mat, folder)
        else:
            box_minmax(part, fixed - WALL_T / 2, start + s0, zz0, fixed + WALL_T / 2, start + s1, zz1, mat, folder)

    cursor = 0.0
    for (centre, width, sill, oh) in sorted(openings):
        o0 = max(0.0, centre - width / 2)
        o1 = min(length, centre + width / 2)
        if o0 <= cursor:
            continue
        piece(cursor, o0, z0, z0 + height, label + "_W")
        piece(o0, o1, z0, z0 + sill, label + "_Sill")
        piece(o0, o1, z0 + sill + oh, z0 + height, label + "_Lintel")
        cursor = o1
    piece(cursor, length, z0, z0 + height, label + "_W")


def slab_with_hole(label, x0, y0, x1, y1, z_top, hole, mat, folder):
    zb = z_top - SLAB_T
    if not hole:
        box_minmax(label, x0, y0, zb, x1, y1, z_top, mat, folder)
        return
    hx0, hy0, hx1, hy1 = hole
    box_minmax(label + "_S", x0, y0, zb, x1, hy0, z_top, mat, folder)
    box_minmax(label + "_N", x0, hy1, zb, x1, y1, z_top, mat, folder)
    box_minmax(label + "_W", x0, hy0, zb, hx0, hy1, z_top, mat, folder)
    box_minmax(label + "_E", hx1, hy0, zb, x1, hy1, z_top, mat, folder)


def ramp(label, x_start, y_start, z_start, run, rise, width, folder, yaw=0.0, mat="Floor"):
    length = math.hypot(run, rise)
    angle = math.degrees(math.atan2(rise, run))
    dx, dy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    box(label, x_start + dx * run / 2, y_start + dy * run / 2, z_start + rise / 2 - 10, length, width, 20, mat, yaw=yaw, pitch=angle, folder=folder)


def parapet(label, x0, y0, x1, y1, z, folder, mat, gap=320.0, height=100.0):
    mx, my = (x0 + x1) / 2, (y0 + y1) / 2
    for (ax, ay, bx, by) in ((x0, y0, x1, y0), (x0, y1, x1, y1)):
        box_minmax(label + "_P", ax, ay - 15, z, mx - gap / 2, ay + 15, z + height, mat, folder)
        box_minmax(label + "_P", mx + gap / 2, ay - 15, z, bx, ay + 15, z + height, mat, folder)
    for (ax, ay, bx, by) in ((x0, y0, x0, y1), (x1, y0, x1, y1)):
        box_minmax(label + "_P", ax - 15, ay, z, ax + 15, my - gap / 2, z + height, mat, folder)
        box_minmax(label + "_P", ax - 15, my + gap / 2, z, ax + 15, by, z + height, mat, folder)


def fire_escape(label, x, y0, y1, top_z, side, folder):
    """Rusted landings every 200 cm, alternating along the facade: a mantle chain to the roof."""
    depth, width = 160.0, 240.0
    z, i = 200.0, 0
    while z <= top_z + 1:
        yc = y0 + width / 2 + (0 if i % 2 == 0 else width + 40)
        if yc + width / 2 > y1:
            yc = y0 + width / 2
        px0 = x if side > 0 else x - depth
        px1 = x + depth if side > 0 else x
        box_minmax("%s_Landing%d" % (label, i), px0, yc - width / 2, z - 20, px1, yc + width / 2, z, "Rust", folder)
        # Pack railing on the outer edge (does not block the sideways mantle to the next landing).
        rail_x = px1 - 8 if side > 0 else px0 + 8
        prop("SM_Railing_03", rail_x, yc, z, yaw=90.0, scale=0.93, folder=folder + "/Rails", structure=True)
        z += 200.0
        i += 1


def roof_dressing(x0, y0, x1, y1, z, folder, allow_shack=True):
    """Rooftop props and cover. Kept away from the parapet gaps and the stair hatch corner."""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    choices = ["SM_AirConditioner", "SM_Satellite_01", "SM_Solar_Panel", "SM_Electric_Cabinet", "SM_PaletteBoxes_01"]
    for _ in range(rng.randint(2, 4)):
        px = rng.uniform(x0 + 300, x1 - 300)
        py = rng.uniform(cy, y1 - 300)
        prop(rng.choice(choices), px, py, z, rng.choice((0, 90, 180, 270)), folder=folder + "/Roof")
    if rng.random() < 0.35:
        prop("SM_WaterTankMerged", x1 - 300, y1 - 300, z, rng.uniform(0, 360), scale=0.8, folder=folder + "/Roof", structure=True)
    elif allow_shack and rng.random() < 0.4 and (x1 - x0) > 1100:
        pack_building(rng.choice(["BP_Building_01", "BP_Building_02", "BP_Building_07"]), cx + 150, y1 - 450, z,
                      rng.choice((0, 180)), folder + "/RoofShack", tags=("Climbable",))


def _midpoint_between_windows(length, spacing=520.0):
    """Offset along a wall that falls between two window openings (just past the middle)."""
    n = max(1, int((length - 200) // spacing))
    first = (length - (n - 1) * spacing) / 2
    return first + (((n - 1) // 2) + 0.5) * spacing


INTERIOR_PROPS = ["SM_PaletteBoxes_01", "SM_Barrel", "SM_Box_01", "SM_Box_02", "SM_Box_03", "SM_Rubbish_01",
                  "SM_Rubbish_02", "SM_Cloth_01", "SM_Electric_Cabinet"]


def interior(label, x0, y0, x1, y1, z_floor, keepouts, folder, shop_floor=False):
    """Furniture-like cover inside one storey. Merged blocks (tables, shelves, counters) go into the building's
    merge group; a couple of pack props are added as separate actors. A 170 cm band along every exterior wall,
    the stair lanes, doorways and partition doorways stay clear so window vaults and routes keep working."""
    band = 170.0
    ix0, iy0, ix1, iy1 = x0 + band, y0 + band, x1 - band, y1 - band
    placed = []

    def free(x, y, hx, hy):
        if x - hx < ix0 or x + hx > ix1 or y - hy < iy0 or y + hy > iy1:
            return False
        for (kx0, ky0, kx1, ky1) in keepouts:
            if x + hx > kx0 and x - hx < kx1 and y + hy > ky0 and y - hy < ky1:
                return False
        return all(abs(x - px) > hx + phx + 90 or abs(y - py) > hy + phy + 90 for (px, py, phx, phy) in placed)

    def spot(hx, hy, attempts=16):
        if ix1 - ix0 < 2 * hx or iy1 - iy0 < 2 * hy:
            return None
        for _ in range(attempts):
            x = rng.uniform(ix0 + hx, ix1 - hx)
            y = rng.uniform(iy0 + hy, iy1 - hy)
            if free(x, y, hx, hy):
                placed.append((x, y, hx, hy))
                return (x, y)
        return None

    if shop_floor:
        # Counter (100 cm: vault) and two shelving aisles (150 cm: vault/mantle cover).
        p = spot(min(250.0, (ix1 - ix0) / 2 - 10), 35)
        if p:
            hx = min(250.0, (ix1 - ix0) / 2 - 10)
            box_minmax(label + "_Counter", p[0] - hx, p[1] - 35, z_floor, p[0] + hx, p[1] + 35, z_floor + 100, "Wood", folder)
        for k in range(2):
            p = spot(150, 30)
            if p:
                box_minmax(label + "_Shelf", p[0] - 150, p[1] - 30, z_floor, p[0] + 150, p[1] + 30, z_floor + 150, "Rust", folder)
    else:
        for k in range(rng.randint(1, 2)):
            p = spot(80, 45)
            if p:
                box_minmax(label + "_Table", p[0] - 80, p[1] - 45, z_floor, p[0] + 80, p[1] + 45, z_floor + 75, "Wood", folder)
        p = spot(100, 25)
        if p:
            box_minmax(label + "_Shelf", p[0] - 100, p[1] - 25, z_floor, p[0] + 100, p[1] + 25, z_floor + 190, "Rust", folder)
    for k in range(rng.randint(1, 2)):
        p = spot(70, 70)
        if p:
            prop(rng.choice(INTERIOR_PROPS), p[0], p[1], z_floor, rng.uniform(0, 360), folder=folder + "/Interior")


def building(label, cx, cy, sx, sy, floors, folder, door_sides=("S",), shop_front=False, escape_side=1,
             climbable_face=False, wall_mat=None, roof_props=True):
    """Enterable building: floors with window openings (sill 90 / 220 high), interior stair ramps, roof hatch,
    100 cm parapet, optional fire escape and climbable scaffold. Its blocks are merged into one Nanite mesh."""
    global GROUP
    wall_mat = wall_mat or rng.choice(["Plaster_Beige", "Plaster_Gray", "Plaster_Red"])
    GROUP = []
    x0, x1 = cx - sx / 2, cx + sx / 2
    y0, y1 = cy - sy / 2, cy + sy / 2
    height = floors * FLOOR_H
    run = 700.0
    # Stairs run along the south wall (rising east) unless that would put the side of a ramp right behind a south
    # door or shop front; then they run along the west wall (rising north), which no such building opens onto.
    stairs_west = ("S" in door_sides or shop_front) and "W" not in door_sides
    if stairs_west:
        sw_x0 = x0 + WALL_T + 60
        sw_y0 = y0 + WALL_T + 210
        lanes = [(sw_x0, sw_y0, sw_x0 + 260, sw_y0 + run + 60), (sw_x0 + 300, sw_y0, sw_x0 + 560, sw_y0 + run + 60)]
        stair_keepout = (sw_x0 - 90, sw_y0 - 150, sw_x0 + 560 + 160, sw_y0 + run + 60 + 260)
    else:
        sw_x0 = x0 + WALL_T + 210
        sw_y0 = y0 + WALL_T + 60
        lanes = [(sw_x0, sw_y0, sw_x0 + run + 60, sw_y0 + 260), (sw_x0, sw_y0 + 300, sw_x0 + run + 60, sw_y0 + 560)]
        # Areas kept clear of interior walls/props: both stair lanes with their approach and arrival.
        stair_keepout = (sw_x0 - 150, sw_y0 - 90, sw_x0 + run + 60 + 260, sw_y0 + 560 + 160)

    def hole_above(storey):
        return lanes[storey % 2]

    door_keepouts = []
    for side in door_sides:
        if side == "S":
            door_keepouts.append((cx - 260, y0, cx + 260, y0 + 460))
        elif side == "N":
            door_keepouts.append((cx - 260, y1 - 460, cx + 260, y1))
        elif side == "W":
            door_keepouts.append((x0, cy - 260, x0 + 460, cy + 260))
        elif side == "E":
            door_keepouts.append((x1 - 460, cy - 260, x1, cy + 260))

    for f in range(floors):
        z0 = f * FLOOR_H
        if f == 0:
            box_minmax(label + "_F0", x0, y0, 0, x1, y1, SIDEWALK, "Floor", folder)
        else:
            slab_with_hole("%s_F%d" % (label, f), x0, y0, x1, y1, z0, hole_above(f - 1), "Floor", folder)

        def openings_for(length, side, f=f):
            ops = []
            spacing = 520.0
            n = max(1, int((length - 200) // spacing))
            first = (length - (n - 1) * spacing) / 2
            for k in range(n):
                ops.append((first + k * spacing, 230.0, 90.0, 220.0))
            if f == 0:
                if side in door_sides:
                    ops = [o for o in ops if abs(o[0] - length / 2) > 300]
                    ops.append((length / 2, 200.0, 0.0, 250.0))
                if shop_front and side == "S":
                    ops = [(length / 2, length - 300.0, 60.0, 260.0)]
            return ops

        wall("%s_S%d" % (label, f), x0, y0, x1, y0, z0, FLOOR_H, openings_for(sx, "S"), folder, wall_mat)
        wall("%s_N%d" % (label, f), x0, y1, x1, y1, z0, FLOOR_H, openings_for(sx, "N"), folder, wall_mat)
        wall("%s_W%d" % (label, f), x0, y0, x0, y1, z0, FLOOR_H, openings_for(sy, "W"), folder, wall_mat)
        wall("%s_E%d" % (label, f), x1, y0, x1, y1, z0, FLOOR_H, openings_for(sy, "E"), folder, wall_mat)
        lane = hole_above(f)
        z_ramp = z0 + (SIDEWALK if f == 0 else 0)
        if stairs_west:
            ramp("%s_Stair%d" % (label, f), (lane[0] + lane[2]) / 2, lane[1] + 30, z_ramp, run, FLOOR_H, 220, folder, yaw=90.0)
        else:
            ramp("%s_Stair%d" % (label, f), lane[0] + 30, (lane[1] + lane[3]) / 2, z_ramp, run, FLOOR_H, 220, folder)

        # Interior: partition walls (between windows, 220 cm doorways) and cover.
        zf = SIDEWALK if f == 0 else z0
        keepouts = [stair_keepout]
        if f == 0:
            keepouts += door_keepouts
        if sy >= 1800 and sx >= 900:
            py = y0 + _midpoint_between_windows(sy)
            ops = [(sx * 0.25, 220.0, 0.0, 240.0), (sx * 0.75, 220.0, 0.0, 240.0)]
            wall("%s_PartX%d" % (label, f), x0 + WALL_T / 2, py, x1 - WALL_T / 2, py, zf, FLOOR_H - SLAB_T - (zf - z0), ops, folder, wall_mat)
            keepouts.append((x0, py - 60, x1, py + 60))
            for (o, _, _, _) in ops:
                keepouts.append((x0 + o - 200, py - 250, x0 + o + 200, py + 250))
            # North rooms: not on the ground floor of buildings with a north door (the wall would split the doorway).
            if sx >= 1400 and not (f == 0 and "N" in door_sides):
                px = x0 + _midpoint_between_windows(sx)
                seg = y1 - WALL_T / 2 - (py + WALL_T / 2)
                wall("%s_PartY%d" % (label, f), px, py + WALL_T / 2, px, y1 - WALL_T / 2, zf, FLOOR_H - SLAB_T - (zf - z0),
                     [(seg / 2, 220.0, 0.0, 240.0)], folder, wall_mat)
                keepouts.append((px - 60, py, px + 60, y1))
                keepouts.append((px - 250, py + seg / 2 - 200, px + 250, py + seg / 2 + 200))
        interior("%s_In%d" % (label, f), x0, y0, x1, y1, zf, keepouts, folder, shop_floor=(shop_front and f == 0))

    slab_with_hole(label + "_Roof", x0, y0, x1, y1, height, hole_above(floors - 1), "Roof", folder)
    parapet(label, x0, y0, x1, y1, height, folder, wall_mat)

    if escape_side:
        fx = x1 if escape_side > 0 else x0
        # Landings at 200, 600, 1000 ... cm sit inside the window band of their storey, so they go in the wall
        # between the first two windows (otherwise they block the window behind them); the 400, 800 ... landings,
        # one landing-width further along, sit just below a window sill and lead into that window.
        n_win = max(1, int((sy - 200) // 520))
        first_win = (sy - (n_win - 1) * 520.0) / 2
        fire_escape(label + "_Escape", fx, y0 + first_win + 260.0 - 120.0, y1 - 200, height, escape_side, folder)

    actors, GROUP = GROUP, None
    merge_group(actors, label, folder)

    # Climbable scaffold (separate actor: the parkour scan reads the "Climbable" tag from the hit actor).
    if climbable_face:
        box_minmax(label + "_Scaffold", x0 + 400, y0 - 220, 0, x0 + 700, y0 - WALL_T / 2, 300, "Rust", folder, tags=("Climbable",))
        prop("SM_Pipe_04", x0 + 380, y0 - 30, 300, scale=3.0, folder=folder)
    if roof_props:
        roof_dressing(x0, y0, x1, y1, height, folder)
    facade_decals(x0, y0, x1, y1, height, folder)
    return (x0, y0, x1, y1, height)


# ---------------------------------------------------------------------------------------------------------------
# Props (pack meshes where the size fits the parkour metrics, engine blocks otherwise)
# ---------------------------------------------------------------------------------------------------------------

DECALS = []


def load_decals():
    """Pack grime decals whose base material really is a deferred decal."""
    for name in ("MI_Decal_Grunge_01", "MI_Decal_Grunge_01_dark", "MI_Decal_Grunge_02_dark", "MI_Decal_Grunge_03"):
        mi = EAL.load_asset("%s/Materials/%s" % (PACK, name))
        base = mi.get_base_material() if mi else None
        if base and base.get_editor_property("material_domain") == unreal.MaterialDomain.MD_DEFERRED_DECAL:
            DECALS.append(mi)
    log("decal materials usable: %d" % len(DECALS))


def decal(x, y, z, yaw, pitch, size_x, size_y, size_z, folder):
    """size_y/size_z are half extents across the surface, size_x the projection depth."""
    if not DECALS:
        return None
    actor = actor_sub.spawn_actor_from_class(unreal.DecalActor, unreal.Vector(x, y, z), unreal.Rotator(roll=rng.uniform(0, 360), pitch=pitch, yaw=yaw))
    if actor is None:
        return None
    comp = actor.get_editor_property("decal")
    comp.set_decal_material(rng.choice(DECALS))
    _soft_set(comp, "decal_size", unreal.Vector(size_x, size_y, size_z))
    _finish(actor, "Decal_Grime", folder + "/Decals", (), True)
    return actor


def facade_decals(x0, y0, x1, y1, height, folder):
    """Grime at the foot of the facades (and higher up on tall buildings)."""
    # The decal box sits outside the wall (projection depth 40 cm, wall face 15 cm from the centre line), so the
    # grime lands on the outer face only.
    out = 40.0
    for (side, yaw) in (("S", 90.0), ("N", -90.0), ("W", 0.0), ("E", 180.0)):
        if rng.random() > 0.65:
            continue
        for level in ([0] + ([1] if height > 800 and rng.random() < 0.5 else [])):
            z = 140 + level * rng.uniform(300, height - 300)
            if side in ("S", "N"):
                x, y = rng.uniform(x0 + 300, x1 - 300), (y0 - out if side == "S" else y1 + out)
            else:
                x, y = (x0 - out if side == "W" else x1 + out), rng.uniform(y0 + 300, y1 - 300)
            decal(x, y, z, yaw, 0.0, out, rng.uniform(150, 260), rng.uniform(100, 170), folder)


def street_clutter(x, y, folder="City/Props"):
    """Small debris that does not block movement much (rubbish, wheels, boxes) plus a ground stain."""
    for _ in range(rng.randint(2, 4)):
        prop(rng.choice(["SM_Rubbish_01", "SM_Rubbish_02", "SM_Rubbish_03", "SM_Wheel", "SM_Box_04", "SM_Barrel"]),
             x + rng.uniform(-500, 500), y + rng.uniform(-500, 500), 0, rng.uniform(0, 360), folder=folder + "/Clutter")
    decal(x + rng.uniform(-300, 300), y + rng.uniform(-300, 300), 0, rng.uniform(0, 360), -90.0, 60, rng.uniform(200, 400), rng.uniform(200, 400), folder)


def car(x, y, yaw, folder="City/Vehicles"):
    """Pack wreck: 6 m long, bonnet ~110 cm, roof ~220 cm (mantle bonnet, then roof)."""
    prop("SM_Car", x, y, 0, yaw, folder=folder, structure=True)


def trailer(x, y, yaw, folder="City/Vehicles"):
    prop("SM_Trailer", x, y, 0, yaw, folder=folder, structure=True, tags=("Climbable",))


def barrier_line(x, y, yaw, count=3, folder="City/Props"):
    """Concrete barriers (72 cm): low vault."""
    a = math.radians(yaw)
    for k in range(count):
        off = (k - (count - 1) / 2) * 125
        prop("SM_ConcreteBarrier", x + off * math.cos(a), y + off * math.sin(a), 0, yaw + rng.uniform(-6, 6), folder=folder, structure=True)


def barricade(x, y, yaw, length=300, folder="City/Props"):
    """Plank barricade 90 cm (vault): wood block + pack planks/pallets for the look."""
    box("Barricade", x, y, 45, length, 60, 90, "Wood", yaw=yaw, folder=folder)
    a = math.radians(yaw)
    for k in (-1, 1):
        prop("SM_PaletteBoxes_02", x + k * length * 0.3 * math.cos(a), y + k * length * 0.3 * math.sin(a), 90,
             yaw + rng.uniform(-10, 10), folder=folder)


def dumpster(x, y, yaw, folder="City/Props"):
    """Mantle obstacle: rusted block 130 cm with a bin and rubbish."""
    box("Dumpster", x, y, 65, 200, 120, 130, "Rust", yaw=yaw, folder=folder)
    prop("SM_Rubbish_Bin", x + 160 * math.cos(math.radians(yaw)), y + 160 * math.sin(math.radians(yaw)), 0, yaw, folder=folder)
    prop(rng.choice(["SM_Rubbish_01", "SM_Rubbish_03"]), x, y - 90, 0, rng.uniform(0, 360), folder=folder)


def crate_stack(x, y, z=0.0, folder="City/Props"):
    prop("SM_PaletteBoxes_01", x, y, z, rng.choice((0, 90)), folder=folder)


def container(x, y, z, yaw, climbable=False, folder="City/Industrial"):
    tags = ("Climbable",) if climbable else ()
    box("Container", x, y, z + 130, 600, 240, 260, rng.choice(["Rust", "Plates"]), yaw=yaw, folder=folder, tags=tags)


def fence(x0, y0, x1, y1, folder="City/Props"):
    box_minmax("Fence_Tall", min(x0, x1), min(y0, y1), 0, max(x0, x1) + 10, max(y0, y1) + 10, 260, "Plates", folder, tags=("NoParkour",))
    length = math.hypot(x1 - x0, y1 - y0)
    yaw = math.degrees(math.atan2(y1 - y0, x1 - x0))
    for k in range(int(length // 100)):
        t = (k + 0.5) / max(1, int(length // 100))
        prop("SM_BarbedWire", x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, 262, yaw, folder=folder + "/Wire")


def spawn_spots():
    """Per team: three spots in the streets around its corner yard, 30-50 m apart, clear of buildings."""
    out = []
    for team, (sx, sy) in enumerate([(-1, -1), (1, -1), (1, 1), (-1, 1)]):
        for (x, y) in ((15000, 18500), (18500, 15000), (15000, 15000)):
            out.append((team, sx * x, sy * y))
    return out


def near_spawn(x, y, radius=900.0):
    return any(math.hypot(x - sx, y - sy) < radius for (_, sx, sy) in spawn_spots())


def street_dressing(cx, cy):
    """Wrecks, barriers and power poles on the streets east and north of each block."""
    half = CELL / 2
    for (sx, sy, yaw) in ((cx + half, cy, 90.0), (cx, cy + half, 0.0)):
        if abs(sx) > HALF_MAP - 500 or abs(sy) > HALF_MAP - 500:
            continue
        for _ in range(rng.randint(1, 2)):
            off = rng.uniform(-BLOCK / 2 + 400, BLOCK / 2 - 400)
            lane = rng.uniform(-300, 300)
            px = sx + (lane if yaw == 90.0 else off)
            py = sy + (off if yaw == 90.0 else lane)
            if abs(px) < 4800 and abs(py) < 4800:
                continue
            if near_spawn(px, py):
                continue
            car(px, py, yaw + (90 if rng.random() < 0.2 else 0) + rng.uniform(-25, 25))
        if near_spawn(sx, sy):
            continue
        if rng.random() < 0.5:
            barrier_line(sx + rng.uniform(-150, 150), sy + rng.uniform(-150, 150), yaw + 90 + rng.uniform(-10, 10), rng.randint(2, 4))
        elif rng.random() < 0.5:
            barricade(sx + rng.uniform(-200, 200), sy + rng.uniform(-200, 200), yaw + 90 + rng.uniform(-15, 15), 400)
        # Power poles on the kerb (NoParkour), every half block.
        for k in (-1, 1):
            off = k * BLOCK / 4
            px = sx + (STREET / 2 - 120 if yaw == 90.0 else off)
            py = sy + (off if yaw == 90.0 else STREET / 2 - 120)
            prop("SM_Electric_Pole_01", px, py, 0, yaw, folder="City/Poles", tags=("NoParkour",))
        cx_off = rng.uniform(-BLOCK / 3, BLOCK / 3)
        street_clutter(sx + (rng.uniform(-350, 350) if yaw == 90.0 else cx_off), sy + (cx_off if yaw == 90.0 else rng.uniform(-350, 350)))


# ---------------------------------------------------------------------------------------------------------------
# Districts
# ---------------------------------------------------------------------------------------------------------------

def sidewalk(cx, cy, mat="Floor", folder="City/Ground"):
    box_minmax("Sidewalk", cx - BLOCK / 2, cy - BLOCK / 2, 0, cx + BLOCK / 2, cy + BLOCK / 2, SIDEWALK, mat, folder)


def apartment_block(i, j, cx, cy, tall=False):
    folder = "City/Downtown/A_%d_%d" % (i, j)
    sidewalk(cx, cy)
    floors = rng.choice((4, 5)) if tall else rng.choice((3, 4))
    alley = 450.0
    w = (BLOCK - alley) / 2 - 100
    d = BLOCK - 600
    west = building("Apt_%d_%d_W" % (i, j), cx - (w + alley) / 2, cy, w, d, floors, folder,
                    door_sides=("S", "E"), escape_side=-1, climbable_face=((i + j) % 2 == 0))
    east_floors = max(2, floors - rng.choice((0, 1)))
    east = building("Apt_%d_%d_E" % (i, j), cx + (w + alley) / 2, cy, w, d, east_floors, folder,
                    door_sides=("N", "W"), escape_side=1)
    ROOFS[(i, j)] = (west, east)
    dumpster(cx, cy - d / 4, 90, folder)
    crate_stack(cx + 60, cy + d / 4, folder=folder)
    # Plank bridge between the roofs (pack plank panel laid flat; a drop if the east roof is lower).
    z = east_floors * FLOOR_H
    length = east[0] - west[2] + 80
    # If the west building is taller, the bridge ends at a west window (sill 90 = vault into the storey).
    box_minmax("RoofBridge", west[2] - 40, cy - 70, z - 15, east[0] + 40, cy + 70, z, "Wood", folder + "/Bridges")
    return max(floors, east_floors) * FLOOR_H


def shop_block(i, j, cx, cy):
    folder = "City/Shops/S_%d_%d" % (i, j)
    sidewalk(cx, cy)
    n = 3
    w = (BLOCK - 200) / n
    for k in range(n):
        bx = cx - BLOCK / 2 + 100 + w * (k + 0.5)
        building("Shop_%d_%d_%d" % (i, j, k), bx, cy, w - 120, BLOCK * 0.55, 2, folder,
                 door_sides=("N",), shop_front=True, escape_side=(1 if k == n - 1 else 0))
    # Kiosk route: barrier -> kiosk (200, mantle) -> shop awning level.
    box_minmax("Kiosk_%d_%d" % (i, j), cx - 200, cy - BLOCK * 0.4, 0, cx + 200, cy - BLOCK * 0.4 + 250, 200, "Plates", folder)
    prop("SM_Cloth_01", cx, cy - BLOCK * 0.4 + 125, 200, rng.uniform(0, 360), folder=folder)
    barrier_line(cx - 600, cy - BLOCK * 0.45, 0, 3, folder)


def industrial_block(i, j, cx, cy):
    folder = "City/Industrial/I_%d_%d" % (i, j)
    global GROUP
    sidewalk(cx, cy, "Moss", folder)
    wx0, wx1 = cx - 1400, cx + 1400
    wy0, wy1 = cy - 900, cy + 900
    h = 900.0
    GROUP = []
    box_minmax("Warehouse_Floor", wx0, wy0, 0, wx1, wy1, SIDEWALK, "Floor", folder)
    wm = "Plates"
    wall("Warehouse_S", wx0, wy0, wx1, wy0, 0, h, [(700, 500, 0, 520), (2100, 500, 0, 520), (1400, 600, 620, 200)], folder, wm)
    wall("Warehouse_N", wx0, wy1, wx1, wy1, 0, h, [(1400, 500, 0, 520), (500, 600, 620, 200), (2300, 600, 620, 200)], folder, wm)
    wall("Warehouse_W", wx0, wy0, wx0, wy1, 0, h, [(900, 400, 0, 450)], folder, wm)
    wall("Warehouse_E", wx1, wy0, wx1, wy1, 0, h, [(900, 900, 620, 220)], folder, wm)
    box_minmax("Mezzanine", wx0 + 30, wy1 - 400, 370, wx1 - 30, wy1 - 30, 400, "Rust", folder)
    ramp("Mezzanine_Ramp", wx0 + 600, wy1 - 400 - 700, 0, 700, 400, 220, folder, yaw=90.0, mat="Rust")
    box_minmax("Mezzanine_Rail", wx0 + 800, wy1 - 415, 400, wx1 - 30, wy1 - 400, 500, "Rust", folder)
    slab_with_hole("Warehouse_Roof", wx0, wy0, wx1, wy1, h, (cx - 200, wy1 - 380, cx + 200, wy1 - 60), "Roof", folder)
    parapet("Warehouse", wx0, wy0, wx1, wy1, h, folder, "Rust")
    box_minmax("Skylight_Crates_A", cx - 190, wy1 - 370, 400, cx - 10, wy1 - 200, 600, "Wood", folder)
    box_minmax("Skylight_Crates_B", cx + 10, wy1 - 370, 400, cx + 190, wy1 - 200, 800, "Wood", folder)
    actors, GROUP = GROUP, None
    merge_group(actors, "Warehouse_%d_%d" % (i, j), folder)
    # Interior dressing.
    for k in range(4):
        prop(rng.choice(["SM_PaletteBoxes_01", "SM_PaletteBoxes_02", "SM_Barrel"]), rng.uniform(wx0 + 300, wx1 - 300),
             rng.uniform(wy0 + 300, wy1 - 600), SIDEWALK, rng.uniform(0, 360), folder=folder + "/Interior")
    # Container yard: palette (96) -> container (260) -> stacked container (520, climbable).
    yard_y = wy0 - 650
    for k, x in enumerate((cx - 1200, cx - 400, cx + 400, cx + 1200)):
        container(x, yard_y, 0, 0, folder=folder)
        if k % 2 == 0:
            container(x, yard_y, 260, 0, climbable=True, folder=folder)
        crate_stack(x - 380, yard_y, folder=folder)
    box_minmax("LoadingDock_Annex", wx1, wy0 + 200, 0, wx1 + 400, wy0 + 800, 300, "Rust", folder, tags=("Climbable",))
    # Water tower and pipes by the annex.
    prop("SM_Water_Tank_Three_Pieces", cx - 700, wy1 + 450, SIDEWALK, 0, folder=folder, structure=True)
    prop("SM_WaterTankPipes", wx1 + 250, wy1 + 300, SIDEWALK, rng.uniform(0, 360), folder=folder, structure=True)
    for k in range(3):
        prop("SM_Electric_Cabinet", wx0 + 200 + k * 90, wy1 + 120, SIDEWALK, 180, folder=folder)


ROOFS = {}
SHACKS_LOW = ["BP_Building_01", "BP_Building_02", "BP_Building_04", "BP_Building_07", "BP_Building_08"]


def shanty_block(i, j, cx, cy, tower=False):
    """Sheet-metal shacks from the pack on sand: 4-5 m alleys, palette steps, barrels, cloth canopies."""
    folder = "City/Shanty/H_%d_%d" % (i, j)
    sidewalk(cx, cy, "Sand", folder)
    if tower:
        pack_building("BP_Building_03", cx, cy, SIDEWALK, 0, folder, tags=())
    spacing = 1150.0
    n = int(BLOCK // spacing)
    origin = -(n - 1) * spacing / 2
    for a in range(n):
        for b in range(n):
            x = cx + origin + a * spacing + rng.uniform(-80, 80)
            y = cy + origin + b * spacing + rng.uniform(-80, 80)
            if tower and abs(x - cx) < 1000 and abs(y - cy) < 1300:
                continue
            if (a + b) % 3 == 1 and rng.random() < 0.5:
                # Open yard: palettes (96 cm step), barrels.
                crate_stack(x, y, SIDEWALK, folder)
                prop("SM_Barrel", x + 150, y + 60, SIDEWALK, rng.uniform(0, 360), folder=folder)
                continue
            name = "BP_Building_06" if rng.random() < 0.15 else rng.choice(SHACKS_LOW)
            tags = ("Climbable",) if name in SHACKS_LOW else ()
            shack = pack_building(name, x, y, SIDEWALK, rng.choice((0, 90, 180, 270)), folder, tags)
            if shack and name in SHACKS_LOW:
                if rng.random() < 0.5:
                    crate_stack(x + 380, y, SIDEWALK, folder)  # step next to a climbable shack
                if rng.random() < 0.3:
                    origin_b, extent_b = shack.get_actor_bounds(False)
                    prop(rng.choice(["SM_Cloth_01", "SM_Cloth_02"]), x, y, origin_b.z + extent_b.z - 5, rng.uniform(0, 360), folder=folder)


def plaza():
    """Central extraction plaza (100 m): helipad, ring of cover, wrecks, overwatch tower and a container fort."""
    folder = "City/Plaza"
    r = CELL - STREET / 2  # 4300
    box_minmax("Plaza_Paving", -r, -r, 0, r, r, 8, "Plaza", folder)
    box_minmax("Helipad", -900, -900, 8, 900, 900, 20, "Roof", folder)
    for k in range(10):
        ang = k * 36 + 18
        rad = 1700
        if k % 2:
            barrier_line(rad * math.cos(math.radians(ang)), rad * math.sin(math.radians(ang)), ang + 90, 3, folder)
        else:
            barricade(rad * math.cos(math.radians(ang)), rad * math.sin(math.radians(ang)), ang + 90, 350, folder)
    for (x, y, yaw) in ((-2600, 2400, 35), (2600, -2300, -20), (-3000, -1500, 80), (2200, 2900, 160)):
        car(x, y, yaw, folder)
    trailer(-2600, -2900, 15, folder)
    container(2800, 1200, 0, 90, folder=folder)
    container(2800, 1200, 260, 90, climbable=True, folder=folder)
    crate_stack(2800, 650, folder=folder)
    dumpster(-3200, 600, 10, folder)
    # Overwatch: steps 120 -> 320 -> 520 (mantle chain), then a rusted lookout platform at 720.
    box_minmax("Overwatch_Step1", 1500, 1500, 0, 1700, 1700, 120, "Rust", folder)
    box_minmax("Overwatch_Step2", 1500, 1700, 0, 1900, 2100, 320, "Rust", folder)
    box_minmax("Overwatch_Step3", 1900, 1900, 0, 2300, 2300, 520, "Rust", folder)
    box_minmax("Overwatch_Deck", 2300, 2100, 700, 2900, 2700, 720, "Rust", folder)
    box_minmax("Overwatch_Leg", 2550, 2350, 0, 2650, 2450, 700, "Rust", folder, tags=("NoParkour",))


def spawn_yard(i, j, cx, cy):
    folder = "City/Outskirts/O_%d_%d" % (i, j)
    sidewalk(cx, cy, "Sand", folder)
    building("Outskirt_%d_%d_A" % (i, j), cx - 700, cy - 600, 1600, 1400, 2, folder, door_sides=("N", "E"), escape_side=1)
    building("Outskirt_%d_%d_B" % (i, j), cx + 900, cy + 900, 1200, 1200, 1, folder, door_sides=("S",), escape_side=0)
    fence(cx - 1700, cy + 1700, cx + 200, cy + 1700, folder)
    barricade(cx + 500, cy - 1300, 0, 400, folder)
    dumpster(cx - 1500, cy + 900, 90, folder)
    pack_building(rng.choice(SHACKS_LOW), cx + 1000, cy - 1100, SIDEWALK, 0, folder, tags=("Climbable",))


# ---------------------------------------------------------------------------------------------------------------
# Level, environment, gameplay actors
# ---------------------------------------------------------------------------------------------------------------

def open_or_create_map():
    if EAL.does_asset_exist(MAP_PATH):
        level_sub.load_level(MAP_PATH)
        removed = 0
        for a in actor_sub.get_all_level_actors():
            if unreal.Name(GEN_TAG) in a.tags:
                actor_sub.destroy_actor(a)
                removed += 1
        log("reloaded %s, removed %d generated actors" % (MAP_PATH, removed))
    else:
        ok = False
        try:
            ok = level_sub.new_level(MAP_PATH, True)
            log("created World Partition map " + MAP_PATH)
        except TypeError:
            ok = level_sub.new_level(MAP_PATH)
            log("created map (World Partition flag not supported by this API) " + MAP_PATH)
        if not ok:
            raise RuntimeError("Could not create " + MAP_PATH)
    if EAL.does_directory_exist(MERGED_DIR):
        EAL.delete_directory(MERGED_DIR)


def environment():
    folder = "Environment"
    # Ground: streets everywhere (blocks add their own sidewalks on top), sand outside the play area.
    box("Ground_Streets", 0, 0, -50, HALF_MAP * 2, HALF_MAP * 2, 100, "Street", folder=folder)
    box("Ground_Outer", 0, 0, -60, 300000, 300000, 100, "Sand", folder=folder)

    # Boundary: invisible walls (NoParkour) + rock dressing.
    for (x, y, sx, sy) in ((0, HALF_MAP + 50, HALF_MAP * 2 + 200, 100), (0, -HALF_MAP - 50, HALF_MAP * 2 + 200, 100),
                           (HALF_MAP + 50, 0, 100, HALF_MAP * 2 + 200), (-HALF_MAP - 50, 0, 100, HALF_MAP * 2 + 200)):
        wall_actor = box("Boundary", x, y, 2500, sx, sy, 5000, "Plates", folder=folder + "/Boundary", tags=("NoParkour",))
        if wall_actor:
            wall_actor.set_actor_hidden_in_game(True)
    for k in range(28):
        side = k % 4
        t = rng.uniform(-HALF_MAP, HALF_MAP)
        x, y = [(t, HALF_MAP + 900), (t, -HALF_MAP - 900), (HALF_MAP + 900, t), (-HALF_MAP - 900, t)][side]
        prop(rng.choice(["SM_Rock_01", "SM_Rock_03", "SM_Rock_05"]), x, y, -150, rng.uniform(0, 360),
             scale=rng.uniform(0.6, 1.0), folder=folder + "/Rocks", structure=True)
    # Backdrop mountains well outside the map.
    for k, name in enumerate(["SM_Mountain_01", "SM_Mountain_02", "SM_Mountain_03", "SM_Mountain_01", "SM_Mountain_02"]):
        ang = math.radians(k * 72 + 20)
        prop(name, math.cos(ang) * 110000, math.sin(ang) * 110000, -300, rng.uniform(0, 360), folder=folder + "/Backdrop", structure=True)

    sun = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 3000), unreal.Rotator(roll=0.0, pitch=-22.0, yaw=125.0))
    _finish(sun, "Sun", folder, (), True)
    lc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    _try_set(lc, "intensity", 6.0)
    _try_set(lc, "light_color", unreal.Color(r=255, g=196, b=150, a=255))
    _try_set(lc, "atmosphere_sun_light", True)
    for cls, label in ((unreal.SkyAtmosphere, "SkyAtmosphere"), (unreal.SkyLight, "SkyLight"), (unreal.ExponentialHeightFog, "DustFog")):
        a = actor_sub.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator())
        _finish(a, label, folder, (), True)
        if cls == unreal.SkyLight:
            sl = a.get_component_by_class(unreal.SkyLightComponent)
            _try_set(sl, "real_time_capture", True)
            _try_set(sl, "intensity", 1.0)
        if cls == unreal.ExponentialHeightFog:
            fog = a.get_component_by_class(unreal.ExponentialHeightFogComponent)
            _try_set(fog, "fog_density", 0.02)
            _try_set(fog, "fog_height_falloff", 0.15)
            _try_set(fog, "volumetric_fog", True)
            _try_set(fog, "fog_inscattering_luminance", unreal.LinearColor(0.55, 0.42, 0.3, 1.0))
    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
    _finish(ppv, "PostProcess", folder, (), True)
    ppv.set_editor_property("unbound", True)
    settings = ppv.get_editor_property("settings")
    _try_set(settings, "override_color_saturation", True)
    _try_set(settings, "color_saturation", unreal.Vector4(0.8, 0.78, 0.72, 1.0))
    _try_set(settings, "override_auto_exposure_bias", True)
    _try_set(settings, "auto_exposure_bias", 0.3)
    ppv.set_editor_property("settings", settings)
    nav = actor_sub.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(0, 0, 1500), unreal.Rotator())
    _finish(nav, "NavMeshBounds", folder, (), True)
    nav.set_actor_scale3d(unreal.Vector(HALF_MAP / 100.0, HALF_MAP / 100.0, 20.0))


def team_spawns():
    """4 teams x 3 spawns in the streets around their corner yard, facing the centre."""
    counts = {}
    for (team, x, y) in spawn_spots():
        counts[team] = counts.get(team, 0) + 1
        yaw = math.degrees(math.atan2(-y, -x))
        sp = spawn_class("/Script/LastExit.LETeamSpawnPoint", x, y, 120, yaw, "Gameplay/Spawns", "TeamSpawn_T%d_%d" % (team + 1, counts[team]))
        if sp:
            sp.set_editor_property("team_id", team)


def apply_streaming_policy():
    """All generated actors stay loaded: at 400 m the whole city is ~2,300 Nanite actors, every route must exist on the
    server and on all clients, and nothing pops in at range. No HLOD layer is assigned (in UE 5.8 the runtime
    partition HLOD setups are not exposed to Python; configure them in World Settings before streaming props)."""
    # Load every actor of the partition first (spatially loaded ones are not in memory in the editor otherwise).
    try:
        wpbl = unreal.WorldPartitionBlueprintLibrary
        guids = [d.get_editor_property("guid") for d in wpbl.get_actor_descs()]
        wpbl.load_actors(guids)
        log("loaded %d actor descs for the streaming pass" % len(guids))
    except Exception as exc:
        log("could not load all World Partition actors: %s" % exc)
    count = 0
    for a in actor_sub.get_all_level_actors():
        if unreal.Name(GEN_TAG) in a.tags and _soft_set(a, "is_spatially_loaded", False):
            count += 1
    try:
        world = unreal.EditorLevelLibrary.get_editor_world()
        wp = world.get_world_settings().get_editor_property("world_partition")
        if wp:
            _soft_set(wp, "default_hlod_layer", None)
    except Exception as exc:
        log("could not clear HLOD layer: %s" % exc)
    old = ENV + "/HLOD/HLOD_LE_Instancing"
    if EAL.does_asset_exist(old):
        EAL.delete_asset(old)
    log("streaming policy: %d generated actors always loaded, no HLOD layer" % count)


def build():
    global BLOCK_MESH, M
    random.seed(SEED)
    BLOCK_MESH = ensure_block_mesh()
    parent = ensure_triplanar_material()
    M = ensure_material_instances(parent)
    fix_pack_assets()
    load_decals()
    open_or_create_map()

    with unreal.ScopedSlowTask(70, "Building LAST EXIT post-apocalyptic city") as task:
        task.make_dialog(True)
        task.enter_progress_frame(1, "Environment")
        environment()
        task.enter_progress_frame(1, "Plaza")
        plaza()
        for i in range(-4, 4):
            for j in range(-4, 4):
                task.enter_progress_frame(1, "Block %d,%d" % (i, j))
                cx, cy = (i + 0.5) * CELL, (j + 0.5) * CELL
                if i in (-1, 0) and j in (-1, 0):
                    continue  # plaza
                if i in (-4, 3) and j in (-4, 3):
                    spawn_yard(i, j, cx, cy)
                elif cx < 0 < cy:
                    apartment_block(i, j, cx, cy, tall=(abs(i) + abs(j) <= 4))
                elif cx > 0 and cy > 0:
                    if (i + j) % 3 == 0:
                        apartment_block(i, j, cx, cy)
                    else:
                        industrial_block(i, j, cx, cy)
                elif cx < 0 and cy < 0:
                    shanty_block(i, j, cx, cy, tower=(i, j) in ((-2, -2), (-3, -1)))
                else:
                    if (i + j) % 2 == 0:
                        shop_block(i, j, cx, cy)
                    else:
                        apartment_block(i, j, cx, cy)
                street_dressing(cx, cy)

        task.enter_progress_frame(1, "Rooftop shortcuts")
        # Narrow rusted beams across streets between neighbouring apartment roofs of equal height (through the
        # parapet gaps at the middle of each side).
        beams = 0
        for (i, j), (west, east) in sorted(ROOFS.items()):
            up = ROOFS.get((i, j + 1))
            if up and abs(up[0][4] - west[4]) < 1:
                xc = (west[0] + west[2]) / 2
                box_minmax("Beam_Shortcut_N", xc - 40, west[3] - 30, west[4] - 20, xc + 40, up[0][1] + 30, west[4], "Rust", "City/Bridges")
                beams += 1
            right = ROOFS.get((i + 1, j))
            if right and abs(right[0][4] - east[4]) < 1:
                yc = (east[1] + east[3]) / 2
                box_minmax("Beam_Shortcut_E", east[2] - 30, yc - 40, east[4] - 20, right[0][0] + 30, yc + 40, east[4], "Rust", "City/Bridges")
                beams += 1
        log("rooftop beams: %d" % beams)

        task.enter_progress_frame(1, "Gameplay actors")
        team_spawns()
        spawn_class("/Script/LastExit.LEExtractionZone", 0, 0, 400, 0, "Gameplay", "ExtractionZone")
        apply_streaming_policy()

    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("done: %(actors)d actors, %(merged)d merged buildings (%(merge_failed)d merges failed), %(pack_props)d pack props, %(pack_buildings)d pack buildings" % stats)
    with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_CityBuild.txt"), "w") as f:
        f.write("\n".join(REPORT))


if __name__ == "__main__":
    import sys
    if "streaming" in sys.argv[1:]:
        apply_streaming_policy()
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
        with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_CityBuild.txt"), "a") as f:
            f.write("\n" + "\n".join(REPORT))
    elif "materials" in sys.argv[1:]:
        # Only re-apply the material table (no level changes).
        ensure_material_instances(ensure_triplanar_material())
        with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_CityBuild.txt"), "a") as f:
            f.write("\n" + "\n".join(REPORT))
    else:
        build()
