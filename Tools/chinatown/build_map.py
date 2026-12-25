"""
LAST EXIT - builds the Chinatown map in the Unreal editor: exec this file (needs a real editor, not -nullrhi).

SourceArt/Generated/Chinatown (tex, fbx, ct_level.json, ct_height.png, made by layout.py, ct_textures.py, build_kit.py) ->
/Game/LastExit/Environment/Chinatown and /Game/LastExit/Maps/L_Chinatown. The importer, the wet surface material and the
placing of ladders, gates, zones ... are those of Tools/forestcity/build_map.py, run here with other paths; scanned props and
their textures stay in Environment/ForestCity. QUIT = True closes the editor at the end. Log: Saved/LE_Chinatown.txt
"""
import json
import os
import sys
import traceback

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
HERE = os.path.join(PROJECT, "Tools", "chinatown")
STAGES = globals().get("STAGES", ["textures", "meshes", "materials", "map"])
QUIT = globals().get("QUIT", False)
sys.path.insert(0, HERE)
sys.modules.pop("slots", None)
import slots as SL  # noqa: E402

_src = open(os.path.join(PROJECT, "Tools", "forestcity", "build_map.py"), encoding="utf-8").read()
_src = _src[:_src.index("def write_log")].replace('"ForestCity/', '"Chinatown/').replace("cast_shadows=post", "cast_shadows=False").replace("fc_level.json", "ct_level.json").replace("V(0, 0, 1700))", "V(0, 0, 1550))").replace("H / 100.0, 19.0)", "H / 100.0, 21.0)")      # the subway belongs to the nav mesh
B = {"__name__": "ct_base", "STAGES": []}
exec(compile(_src, "forestcity/build_map.py", "exec"), B)
FC_DST, DST = B["DST"], "/Game/LastExit/Environment/Chinatown"
SRC = os.path.join(PROJECT, "SourceArt", "Generated", "Chinatown")
EAL, MEL, P, F1, F3, V, R, put, log, actors = (B[k] for k in ("EAL", "MEL", "P", "F1", "F3", "V", "R", "put", "log", "actors"))
B.update(SRC=SRC, DST=DST, MAP_PATH="/Game/LastExit/Maps/L_Chinatown", TAG="LE_CT", SURFACES=SL.SURFACES, WALLS=SL.WALLS)


def load(name):
    """Chinatown first, then what the two maps share."""
    name = name.replace("T_FC_Height", "T_CT_Height").replace("T_FC_SignAtlas_BC", "T_CT_Signs")
    for d in (DST, FC_DST):
        if EAL.does_asset_exist(d + "/" + name):
            return EAL.load_asset(d + "/" + name)
    return None


B["load"] = load


def do_textures():
    d = os.path.join(SRC, "tex")
    files = [(os.path.join(d, f), "Textures", f[:-4]) for f in sorted(os.listdir(d)) if f.endswith(".png")] + [(os.path.join(SRC, "ct_height.png"), "Textures", "T_CT_Height")]
    A = unreal.TextureAddress
    for f in files:
        yield
        B["import_files"]([f])
        t = EAL.load_asset(DST + "/Textures/" + f[2])
        if not t:
            log("import FAILED " + f[2]); continue
        if f[2] == "T_CT_Height":
            put(t, compression_settings=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP, filter=unreal.TextureFilter.TF_NEAREST, srgb=False, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True, address_x=A.TA_CLAMP, address_y=A.TA_CLAMP)
        elif f[2] == "T_CT_Bars":
            put(t, do_scale_mips_for_alpha_coverage=True, alpha_coverage_thresholds=unreal.Vector4(0, 0, 0, .35))
        else:
            put(t, address_x=A.TA_CLAMP, address_y=A.TA_CLAMP)
        EAL.save_loaded_asset(t)
    log("textures %d" % len(files))


def do_meshes():
    yield from B["do_meshes"]()


def instance(name, parent, **over):
    path = DST + "/Materials/" + name
    mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else B["TOOLS"].create_asset(name, DST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for k, v in over.items():
        if isinstance(v, (int, float)): MEL.set_material_instance_scalar_parameter_value(mi, k, float(v))
        elif isinstance(v, tuple): MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], 1))
        else: MEL.set_material_instance_texture_parameter_value(mi, k, v)
    MEL.update_material_instance(mi); EAL.save_loaded_asset(mi)
    return mi


# One sign in eight has a bad transformer. The place of the sign decides which, so it is the same for everybody.
FLICKER = B["COMMON"] + """
float h = OQ::H(OP.xy * 0.013);
float buzz = step(0.42, OQ::N(float2(T * 9.0, h * 77.0)) * 0.6 + OQ::N(float2(T * 2.3, h * 31.0)) * 0.5);
return Pic * Power * (h < 0.12 ? lerp(0.06, 1.0, buzz) : 0.96 + 0.04 * sin(T * 50.0 + h * 40.0));
"""


def do_materials():
    Mat = B["Mat"]
    for n in ("", "Tint0"):
        yield
        B["surface"]("M_CT_Surface" + n, 0 if n else None)
    for slot, (tex, tile, tint, dark, pud, metal, master) in SL.SURFACES.items():
        o = dict(BC=load(B["texname"](tex, "BC")), NT=load(B["texname"](tex, "N")), ORH=load(B["texname"](tex, "ARM")), **B["look"](slot), Tile=tile, Darken=dark, Puddles=pud, Metallic=metal, Moss=0.0 if slot in SL.NO_DIRT else .22)
        if not master: o["Tint"] = tint
        instance("MI_CT_" + slot, EAL.load_asset(DST + "/Materials/M_CT_Surface" + master), **o)
    yield
    for slot, (tex, base, power) in SL.PICTURES.items():
        m = Mat("M_CT_" + slot)
        t = m.node("TextureSampleParameter2D", parameter_name="Picture", texture=load("Textures/" + tex))
        m.out(m.mul(t, m.const(base)), P.MP_BASE_COLOR); m.out(m.const(.65 if slot == "Posters" else .16), P.MP_ROUGHNESS)
        if power:
            m.out(m.custom(FLICKER if slot == "Neon" else "return Pic * Power;", F3, dict({"Pic": t, "Power": m.scalar("Power", power)}, **({"T": m.node("Time"), "OP": m.node("ObjectPositionWS")} if slot == "Neon" else {}))), P.MP_EMISSIVE_COLOR)
        m.done()
    simple = B["simple"]
    for slot, (c, power) in SL.LIGHTS.items(): simple("M_CT_" + slot, tuple(.5 * v for v in c), .4, (c, power))
    for slot, c in SL.COLOURS.items():
        if slot not in ("Net", "Cloth"): simple("M_CT_" + slot, c, .7 if slot in ("Dark", "Fabric") else .32)
    yield
    m = Mat("M_CT_Cloth", two_sided=False)          # washing, tilts: a colour per piece
    m.out(m.custom("float h = frac(dot(OP.xy, float2(0.0137, 0.0091)) + floor(UV.x * 0.7) * 0.37); return (h < .25 ? float3(.50,.50,.47) : h < .5 ? float3(.10,.16,.28) : h < .75 ? float3(.36,.09,.08) : float3(.42,.36,.22));", F3, {"OP": m.node("ObjectPositionWS"), "UV": m.uv()}), P.MP_BASE_COLOR)
    m.out(m.const(.8), P.MP_ROUGHNESS); m.done()
    for slot, c in SL.STRIPES.items():
        m = Mat("M_CT_" + slot)
        m.out(m.custom("float s = smoothstep(.48, .52, abs(frac(UV.x * 2.5) - .5) * 2); return lerp(C, float3(.56, .54, .48), s) * (.72 + .28 * frac(sin(floor(UV.y * 9)) * 43.7));", F3, {"UV": m.uv(), "C": m.vector("Colour", c + (1,))}), P.MP_BASE_COLOR)
        m.out(m.const(.38), P.MP_ROUGHNESS); m.done()
    cut = dict(two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=.35)
    m = Mat("M_CT_Bars", **cut)
    t = m.node("TextureSampleParameter2D", parameter_name="Picture", texture=load("Textures/T_CT_Bars"))
    m.out(t, P.MP_BASE_COLOR); m.out(t, P.MP_OPACITY_MASK, "A"); m.out(m.const(.4), P.MP_ROUGHNESS); m.done()
    m = Mat("M_CT_Net", **cut)
    m.out(m.vector("Colour", SL.COLOURS["Net"] + (1,)), P.MP_BASE_COLOR); m.out(m.const(.6), P.MP_ROUGHNESS)
    m.out(m.custom("float2 g = abs(frac(UV * 22) - .5) * 2; return max(g.x, g.y) > .55 ? 1 : 0;", F1, {"UV": m.uv()}), P.MP_OPACITY_MASK); m.done()
    m = Mat("M_CT_Steam", blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True, translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
    m.out(m.vector("Colour", (.8, .8, .8, 1)), P.MP_BASE_COLOR)
    m.out(m.custom(B["COMMON"] + "float y = 1 - UV.y; float n = OQ::N(float2(UV.x * 3.0, y * 3.0 - T * .9)) * .6 + OQ::N(float2(UV.x * 8.0 + 4.0, y * 7.0 - T * 1.7)) * .4; float w = lerp(.16, .5, y); return saturate(1 - abs(UV.x - .5) / w) * smoothstep(.28, .8, n) * (1 - y) * smoothstep(0, .06, y) * .5;", F1, {"UV": m.uv(), "T": m.node("Time")}), P.MP_OPACITY)
    m.done()
    yield
    H = load("Textures/T_CT_Height")
    for n in ("Rain", "Splash"): instance("MI_CT_" + n, EAL.load_asset(FC_DST + "/Materials/M_FC_" + n), HM=H)
    log("materials done")
    yield
    missing = set()
    for path in EAL.list_assets(DST + "/Meshes", False):
        me = EAL.load_asset(path); mats = list(me.get_editor_property("static_materials"))
        for i, s in enumerate(mats):
            slot = str(s.get_editor_property("material_slot_name")).split(".")[0].replace("SignLit", "Sign").replace("GlassLit", "Glass")
            mat = next((EAL.load_asset(p) for p in (DST + "/Materials/MI_CT_" + slot, DST + "/Materials/M_CT_" + slot, FC_DST + "/Materials/MI_FC_" + slot, FC_DST + "/Materials/M_FC_" + slot) if EAL.does_asset_exist(p)), None)
            if mat: s.set_editor_property("material_interface", mat); mats[i] = s
            else: missing.add(slot)
        me.set_editor_property("static_materials", mats); EAL.save_loaded_asset(me)
    log("slots without material: %s" % sorted(missing))


THIN = ("Lanterns", "Laundry", "Cables", "Bulbs", "Bills", "RoadPaint", "LampWall")


def do_map():
    D = json.load(open(os.path.join(SRC, "ct_level.json"))); levels = B["levels"]; MAP = B["MAP_PATH"]
    if EAL.does_asset_exist(MAP):
        levels.load_level(MAP); actors.destroy_actors([a for a in actors.get_all_level_actors() if unreal.Name("LE_CT") in a.tags])
    else:
        log("new level: %s" % levels.new_level(MAP, False))
    yield
    B["place_items"](D)
    for a in actors.get_all_level_actors():
        if isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh:
            n = str(a.static_mesh_component.static_mesh.get_name())[6:]; c = a.static_mesh_component
            if n.startswith(THIN): c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); put(c, cast_shadow=False, can_ever_affect_navigation=False)
            if n.startswith(("Blade", "Board", "Flat", "Roof")): put(c, cast_shadow=False, ld_max_draw_distance=0.0)
    yield
    B["place_play"](D)
    yield
    B["place_lights"](D)
    storm = next(a for a in actors.get_all_level_actors() if isinstance(a, unreal.LEStormWeather))
    storm.get_editor_property("rain").set_material(0, load("Materials/MI_CT_Rain")); storm.get_editor_property("splashes").set_material(0, load("Materials/MI_CT_Splash"))
    neon(D)
    yield
    B["place_zones"](D)
    log("saved: %s, actors %d" % (levels.save_current_level(), len(actors.get_all_level_actors())))


def neon(D):
    """Coloured light of the signs, without shadows and only near the camera."""
    F = "Chinatown/Neon"
    for i, l in enumerate(D["neon"]):
        a = B["spawn"](unreal.PointLight, "Neon_%d" % i, F, V(l["x"], l["y"], l["z"])); c = a.point_light_component
        c.set_mobility(unreal.ComponentMobility.MOVABLE); r, g, b = l["rgb"]
        put(c, intensity_units=unreal.LightUnits.CANDELAS, intensity=30.0 if l["big"] else 17.0, attenuation_radius=700.0 if l.get("under") else 1150.0 if l["big"] else 850.0, source_radius=20.0, source_length=120.0 if l["big"] else 60.0, cast_shadows=False,
            volumetric_scattering_intensity=.9 if l["big"] else .45, light_color=unreal.Color(r=r, g=g, b=b, a=255), max_draw_distance=4800.0, max_distance_fade_range=900.0)
    plane, steam = EAL.load_asset("/Engine/BasicShapes/Plane.Plane"), load("Materials/M_CT_Steam")
    for i, (x, y, z) in enumerate(D["steam"]):
        for yaw in (0, 90):
            a = B["finish"](actors.spawn_actor_from_object(plane, V(x, y, z + 150), R(yaw=yaw, roll=90)), "Steam_%d_%d" % (i, yaw), F); a.set_actor_scale3d(V(1.7, 3.2, 1)); c = a.static_mesh_component
            c.set_material(0, steam); c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); put(c, cast_shadow=False, ld_max_draw_distance=4500.0, affect_distance_field_lighting=False)
    for a in actors.get_all_level_actors():
        if isinstance(a, unreal.DirectionalLight) and unreal.Name("LE_CT") in a.tags: put(a.get_component_by_class(unreal.DirectionalLightComponent), intensity=.55, light_color=unreal.Color(r=150, g=170, b=230, a=255))
        if isinstance(a, unreal.SkyLight): put(a.get_component_by_class(unreal.SkyLightComponent), intensity=1.5, light_color=unreal.Color(r=170, g=160, b=205, a=255))
        if isinstance(a, unreal.ExponentialHeightFog): put(a.get_component_by_class(unreal.ExponentialHeightFogComponent), fog_inscattering_luminance=unreal.LinearColor(.040, .032, .050, 1))
        if isinstance(a, unreal.PostProcessVolume):
            s = a.get_editor_property("settings"); put(s, color_saturation=unreal.Vector4(1.04, 1.02, 1.05, 1), bloom_intensity=.75); a.set_editor_property("settings", s)
    log("neon lights %d" % len(D["neon"]))


def write_log():
    with open(os.path.join(PROJECT, "Saved", "LE_Chinatown.txt"), "w", encoding="utf-8") as f: f.write("\n".join(B["LOG"]) + "\n")


def jobs():
    unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
    yield
    for s in STAGES:
        yield from {"textures": do_textures, "meshes": do_meshes, "materials": do_materials, "map": do_map, "roofs": B["do_roofs"]}[s]()
        log("stage done: " + s); write_log()


JOB = {"it": jobs(), "busy": False, "wait": 0}


def tick(_):
    if JOB["busy"]: return
    JOB["wait"] += 1
    if JOB["wait"] % 2: return
    JOB["busy"], end = True, False
    try: next(JOB["it"])
    except StopIteration: log("FINISHED %s" % STAGES); end = True
    except Exception: log("ERROR " + traceback.format_exc()); end = True
    JOB["busy"] = False
    if end:
        unreal.unregister_slate_post_tick_callback(JOB["h"]); write_log()
        if QUIT: unreal.SystemLibrary.quit_editor()


JOB["h"] = unreal.register_slate_post_tick_callback(tick)
