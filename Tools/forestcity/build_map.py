"""
LAST EXIT - builds the forest city map (Grayhollow) (Unreal Editor Python).

    STAGES = ["textures", "meshes", "materials", "map"]     (set before exec; default: all)
    STAGES = ["parts", "roofs"], PARTS = ["SM_FC_RoofRack"]  only these meshes, and only the roof breakers of the level as it is

SourceArt/Generated/ForestCity (tex, fbx, snd, fc_level.json, fc_height.png; made by the scripts in this folder) ->
/Game/LastExit/Environment/ForestCity and /Game/LastExit/Maps/L_Grayhollow. Re-running replaces assets in place and only
the actors tagged LE_FC. Log: Saved/LE_ForestCity.txt.
Start the editor with -LEArt for the "materials" stage: the game classes then let go of the meshes that use them.
"""
import json
import os
import random
import re
import traceback

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJECT, "SourceArt", "Generated", "ForestCity")
DST = "/Game/LastExit/Environment/ForestCity"
MAP_PATH = "/Game/LastExit/Maps/L_Grayhollow"
TAG = "LE_FC"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
STAGES = globals().get("STAGES", ["textures", "meshes", "materials", "map"])
LOG = []
MODELS = json.load(open(os.path.join(SRC, "fbx", "models.json")))
P = unreal.MaterialProperty
F1, F3, F4 = (getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % i) for i in (1, 3, 4))


def log(m):
    LOG.append(str(m))
    unreal.log("[LE ForestCity] " + str(m))


def put(o, **kw):
    for k, v in kw.items():
        try:
            o.set_editor_property(k, v)
        except Exception as exc:
            log("set %s.%s: %s" % (type(o).__name__, k, str(exc)[:160]))
    return o


def V(x=0, y=0, z=0):
    return unreal.Vector(float(x), float(y), float(z))


def R(yaw=0.0, pitch=0.0, roll=0.0):
    return unreal.Rotator(roll=float(roll), pitch=float(pitch), yaw=float(yaw))


def load(name):
    return EAL.load_asset(DST + "/" + name)


def import_files(files, options=None):
    """files: (path, sub folder, asset name)"""
    tasks = []
    for path, sub, name in files:
        t = put(unreal.AssetImportTask(), filename=path, destination_path=DST + "/" + sub, destination_name=name,
                replace_existing=True, automated=True, save=False)
        if options:
            t.set_editor_property("options", options())
        tasks.append(t)
    for i in range(0, len(tasks), 24):
        TOOLS.import_asset_tasks(tasks[i:i + 24])


# ---------------------------------------------------------------------------------------------- textures and sounds

def do_textures():
    """Scans straight from the download folder; the pictures made by textures.py / nature.py from Generated."""
    down = os.path.join(PROJECT, "SourceArt", "Downloaded")
    sets = json.load(open(os.path.join(SRC, "tex", "surfaces.json")))
    sets.update({"P_" + k: v for k, v in json.load(open(os.path.join(SRC, "fbx", "models.json")))["textures"].items()})
    files = [(os.path.join(down, p), "Textures", "T_FC_%s_%s" % (s, k)) for s, m in sorted(sets.items()) for k, p in m.items()]
    d = os.path.join(SRC, "tex")
    files += [(os.path.join(d, f), "Textures", f[:-4]) for f in sorted(os.listdir(d)) if f.endswith((".png", ".jpg"))]
    files.append((os.path.join(SRC, "fc_height.png"), "Textures", "T_FC_Height"))
    s = os.path.join(SRC, "snd")
    snd = [(os.path.join(s, f), "Sounds", f[:-4]) for f in sorted(os.listdir(s)) if f.endswith(".wav")]
    stamp = os.path.join(SRC, "imported_tex.json")
    seen = json.load(open(stamp)) if os.path.exists(stamp) else {}
    new = [f for f in files + snd if seen.get(f[2]) != os.path.getsize(f[0]) or not EAL.does_asset_exist(DST + "/%s/%s" % (f[1], f[2]))]
    C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
    for i in range(0, len(new), 6):
        yield
        import_files(new[i:i + 6])
        for f in new[i:i + 6]:
            t, n = load(f[1] + "/" + f[2]), f[2]
            if not t:
                log("import FAILED " + n)
                continue
            if f[1] == "Sounds":
                put(t, looping=("Rain" in n or "Generator" in n))
            elif n == "T_FC_Height":
                put(t, compression_settings=C.TC_VECTOR_DISPLACEMENTMAP, filter=unreal.TextureFilter.TF_NEAREST, srgb=False, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
                    never_stream=True, address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP)
            elif n.endswith("_N"):
                put(t, compression_settings=C.TC_NORMALMAP, srgb=False, lod_group=G.TEXTUREGROUP_WORLD_NORMAL_MAP, flip_green_channel=f[0].endswith("nor_gl_1k.jpg"))
            elif n.endswith("_ARM") or n == "T_FR_Grime":
                put(t, compression_settings=C.TC_MASKS, srgb=False)
            elif "FirCards" in n or "TreeFar" in n:
                put(t, do_scale_mips_for_alpha_coverage=True, alpha_coverage_thresholds=unreal.Vector4(0, 0, 0, 0.4), address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP)
            EAL.save_loaded_asset(t)
            seen[n] = os.path.getsize(f[0])
        with open(stamp, "w") as fh:
            json.dump(seen, fh)
    att = (load("Sounds/SA_FC_Generator") if EAL.does_asset_exist(DST + "/Sounds/SA_FC_Generator") else None) or TOOLS.create_asset("SA_FC_Generator", DST + "/Sounds", unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    a = att.get_editor_property("attenuation")
    put(a, falloff_distance=5200.0, attenuation_shape_extents=V(350, 0, 0))
    att.set_editor_property("attenuation", a)
    EAL.save_loaded_asset(att)
    put(load("Sounds/S_Generator"), attenuation_settings=att)
    EAL.save_loaded_asset(load("Sounds/S_Generator"))
    log("imported %d of %d textures and sounds" % (len(new), len(files + snd)))


# ---------------------------------------------------------------------------------------------- meshes

def fbx_options():
    o = put(unreal.FbxImportUI(), import_mesh=True, import_materials=False, import_textures=False, import_as_skeletal=False,
            mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH)
    put(o.get_editor_property("static_mesh_import_data"), combine_meshes=True, import_uniform_scale=float(SCALE), auto_generate_collision=False, generate_lightmap_u_vs=False,
        normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    return o


def finish_mesh(n):
    m = load(("Collision/" if n.endswith("_COL") else "Meshes/") + n)
    if not m:
        log("mesh FAILED " + n)
        return
    ns = m.get_editor_property("nanite_settings")
    if ns.get_editor_property("enabled"):  # Nanite with Lumen/VSM crashed this machine's GPU driver before
        ns.set_editor_property("enabled", False)
        m.set_editor_property("nanite_settings", ns)
    body = m.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    col = None if n.endswith("_COL") else load("Collision/" + n + "_COL") if EAL.does_asset_exist(DST + "/Collision/" + n + "_COL") else None
    if col:
        put(m, complex_collision_mesh=col)
    EAL.save_loaded_asset(m)


def detail_levels(d, n):
    i = MODELS.get(n)
    if not i or len(i["lods"]) < 2:
        return
    m, sub = load("Meshes/" + n), unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for k in range(1, len(i["lods"])):
        r = sub.import_lod(m, k, os.path.join(d, "%s_LOD%d.fbx" % (n, k)))
        if r != k:
            log("%s LOD%d: %s" % (n, k, r))
    sub.set_lod_screen_sizes(m, [float(x) for x in i["screens"]])
    EAL.save_loaded_asset(m)


def do_meshes():
    """A few per editor frame: hundreds in one blocking call brought the GPU driver down."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Interchange.FeatureFlags.Import.FBX false")
    d = os.path.join(SRC, "fbx")
    names = sorted([f[:-4] for f in os.listdir(d) if f.endswith(".fbx") and "_LOD" not in f], key=lambda n: (not n.endswith("_COL"), n))  # collision first
    stamp = os.path.join(SRC, "imported.json")
    seen = json.load(open(stamp)) if os.path.exists(stamp) else {}
    done = 0
    for n in names:
        path = os.path.join(d, n + ".fbx")
        sub = "Collision" if n.endswith("_COL") else "Meshes"
        key = [os.path.getsize(path), int(os.path.getmtime(path)), SCALE]
        if seen.get(n) == key and EAL.does_asset_exist(DST + "/%s/%s" % (sub, n)):
            continue
        if EAL.does_asset_exist(DST + "/%s/%s" % (sub, n)) and seen.get(n, [0])[-1] != SCALE:
            EAL.delete_asset(DST + "/%s/%s" % (sub, n))  # an existing asset keeps its old import scale
        import_files([(path, sub, n)], fbx_options)
        finish_mesh(n)
        detail_levels(d, n)
        seen[n] = key
        with open(stamp, "w") as f:
            json.dump(seen, f)
        done += 1
        yield
    b = load("Meshes/SM_FC_Hospital").get_bounding_box()
    log("meshes: %d imported, %d in the kit; hospital %s .. %s" % (done, len(names), b.min, b.max))


# ---------------------------------------------------------------------------------------------- materials

SCALE = 100  # the FBX files are in metres
HALF, HMAX = 15500.0, 4000.0

COMMON = """
struct OQ {
  static float H(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
  static float N(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f);
    return lerp(lerp(H(i), H(i + float2(1, 0)), f.x), lerp(H(i + float2(0, 1)), H(i + 1), f.x), f.y); }
  static float2 Ring(float2 p, float T) { float2 g = floor(p); float2 o = float2(H(g), H(g + 7.3)) * 0.5 + 0.25;
    float t = frac(T * (0.9 + 0.5 * H(g + 3.1)) + H(g + 1.7)); float2 d = frac(p) - o; float r = length(d);
    float w = sin((r - t * 0.36) * 95.0) * smoothstep(0.075, 0.0, abs(r - t * 0.36)) * (1 - t); return d / max(r, 0.01) * w; }
};
"""

SURFACE = COMMON + """
float2 uv = UV / Tile, dx = ddx(uv), dy = ddy(uv);
float3 bc = BC.SampleGrad(BCSampler, uv, dx, dy).rgb; float2 nt = NT.SampleGrad(NTSampler, uv, dx, dy).xy; float3 arm = ORH.SampleGrad(ORHSampler, uv, dx, dy).rgb;
[branch] if (Break > 0.01)                       // the same sheet from another place, in patches: no repeat to be seen along a street
{
    float2 q = uv + float2(0.37, 0.41); float k = OQ::N(UV / (Tile * 0.62) + 3.7) * 0.7 + OQ::N(UV / (Tile * 0.13)) * 0.3; float3 b2 = BC.SampleGrad(BCSampler, q, dx, dy).rgb;
    k = smoothstep(0.46, 0.54, k + dot(b2 - bc, 0.12)) * Break;
    bc = lerp(bc, b2, k); nt = lerp(nt, NT.SampleGrad(NTSampler, q, dx, dy).xy, k); arm = lerp(arm, ORH.SampleGrad(ORHSampler, q, dx, dy).rgb, k);
}
nt = nt * 2 - 1;
float3 orh = float3(arm.rg, saturate(dot(bc, 0.8)));
float macro = OQ::N(float2(WP.x + WP.y, WP.z + WP.x * 0.6) / 310.0) * 0.65 + OQ::N(float2(WP.x - WP.y, WP.z) / 90.0) * 0.35;
bc *= Tint * (0.84 + 0.28 * macro);
float roof = dot(HM.SampleLevel(HMSampler, (WP.xy + VN.xy * 45.0) / 31000.0 + 0.5, 0).rg, float2(65280.0, 255.0)) / 65535.0 * 4000.0;
float open = saturate((WP.z - roof + 45.0) / 30.0);
float up = VN.z;
float flat = smoothstep(0.90, 0.99, up);
float side = 1 - saturate(abs(up) * 1.6);
// Runs, blotches and hand marks from drawn-once maps, laid on the world so they pass over the joints of a wall.
float2 pw = abs(up) > 0.7 ? WP.xy : float2(abs(VN.x) > abs(VN.y) ? WP.y : WP.x, -WP.z);
float4 g1 = GR.Sample(GRSampler, pw / 430.0), g2 = GR.Sample(GRSampler, UV / 0.83);
float near = saturate(1.0 - distance(WP, Cam) / 900.0);
float streak = saturate(g1.r * 1.25) * smoothstep(0.44, 0.70, OQ::N(pw / 520.0) * 0.6 + OQ::N(pw / 170.0) * 0.4);      // only below some ledges
bc = lerp(bc, bc * float3(0.40, 0.37, 0.32), streak * side * (0.30 + 0.70 * open) * 0.80 * Grime);
bc *= 1 - Grime * (0.30 * g1.g + 0.16 * g2.g * near);
// Moss and dirt: climbs from the ground, sits on ledges and roofs, runs down under them.
float gm = OQ::N(WP.xy / 70.0 + WP.z / 55.0) * 0.55 + OQ::N(float2(WP.x + WP.y, WP.z) / 23.0) * 0.45;
float climb = smoothstep(330.0, 0.0, WP.z) * 0.75 + open * saturate(up * 1.6 - 0.35) * 0.8 + 0.22 * open;
float moss = Moss * smoothstep(0.62, 0.90, gm * 0.62 + climb * 0.5);
float lum = dot(bc, float3(0.3, 0.59, 0.11));
float mf = OQ::N(WP.xy / 6.0 + WP.z / 5.0) * 0.6 + OQ::N(float2(WP.x - WP.y, WP.z + WP.x) / 2.3) * 0.4;
moss *= smoothstep(0.30, 0.62, mf + (1 - orh.r) * 0.35 + moss * 0.18) * lerp(1.0, 0.75, flat);
bc = lerp(bc, float3(0.060, 0.066, 0.026) * (0.35 + 3.2 * lum) * (0.45 + 1.1 * mf), moss * 0.80);
// Splash dirt along the foot of the outer walls.
float foot = open * side * Moss * smoothstep(95.0, 0.0, WP.z + 70.0 * (g1.g - 0.4) + 25.0 * (mf - 0.5));
bc = lerp(bc, bc * float3(0.42, 0.37, 0.30), foot * 0.8);
orh.g = saturate(orh.g + Grime * ((g2.b - 0.30) * 0.24 + 0.10 * g1.g) - 0.10 * g2.a * near);
orh.g = lerp(orh.g, 0.92, moss);
float wet = open * lerp(1.0, saturate(0.62 + 0.55 * streak + 0.2 * g1.g), side) * Wet;
float hollow = OQ::N(WP.xy / 260.0) * 0.65 + OQ::N(WP.xy / 93.0) * 0.35;
float pud = flat * open * Puddles * smoothstep(0.50, 0.60, hollow + (0.5 - orh.b) * 0.42);
bc *= lerp(1.0, Darken, wet);
bc *= lerp(1.0, 0.55, pud);
float rough = lerp(orh.g, orh.g * 0.46, wet);
rough = lerp(rough, 0.035, pud);
nt *= lerp(1.0, 0.65, wet * flat);
nt += (MN.Sample(MNSampler, UV / 0.21).xy * 2 - 1) * Micro * near * (1 - pud);
float2 ring = 0;
if (flat * open > 0.01) { ring = OQ::Ring(WP.xy / 27.0, T) + OQ::Ring(WP.yx / 19.0 + 5.3, T * 1.17); }
nt = lerp(nt + ring * 0.16 * open * flat, ring * 0.5, pud);
Nrm = normalize(float3(nt, sqrt(saturate(1 - dot(nt, nt))) + 0.001));
AO = lerp(orh.r, 1.0, pud);
if (Debug > 0.5) { return float4(open, saturate(roof / 4000.0), pud, 1); }
return float4(bc, clamp(rough, 0.03, 1.0));
"""

# Enamel, bare metal, plastic: one colour, but handled, scratched and never quite clean.
PLAIN = COMMON + """
float seed = frac(dot(floor(OP.xy / 7.0), float2(0.137, 0.291)));
float4 g1 = GR.Sample(GRSampler, UV / 1.7 + seed), g2 = GR.Sample(GRSampler, UV / 0.52 + seed * 3.1);
float near = saturate(1.0 - distance(WP, Cam) / 900.0);
float dirt = saturate(0.55 * g1.g + 0.5 * g2.g * g1.g + 0.5 * g1.r);
float3 c = C * (0.93 + 0.12 * g2.b); c = lerp(c, c * float3(0.44, 0.38, 0.30) + 0.004, dirt * 0.62); c = lerp(c, c * (Metal > 0.5 ? 1.12 : 0.70), g2.a * 0.6);
Rough = clamp(R + 0.26 * (g2.b - 0.25) + 0.30 * dirt + 0.18 * g2.a, 0.05, 0.95);
float2 n = (MN.Sample(MNSampler, UV / 0.17).xy * 2 - 1) * 0.35 * near; Nrm = normalize(float3(n, 1));
return c;
"""

GLASS = COMMON + """
float4 g1 = GR.Sample(GRSampler, UV / 1.9), g2 = GR.Sample(GRSampler, UV / 0.47);
float2 p = UV * float2(52, 44); float2 g = floor(p); float2 f = frac(p) - 0.5;                 // drops that cling
float2 o = (float2(OQ::H(g), OQ::H(g + 9.1)) - 0.5) * 0.6; float r = 0.06 + 0.13 * OQ::H(g + 4.4);
float2 d = (f - o) / r; float in01 = saturate(1 - dot(d, d)) * step(0.62, OQ::H(g + 2.2)) * saturate(1.0 - distance(WP, Cam) / 700.0);
float dust = saturate(0.75 * g1.g + 0.55 * g1.r + 0.25 * g2.b * g2.g);
Nrm = normalize(float3(d * in01 * 0.8 + (OQ::N(UV * 2.1) - 0.5) * 0.05, 1));                    // old panes are not quite plane
return float4(lerp(float3(0.006, 0.008, 0.009), float3(0.085, 0.080, 0.068), dust * dust * 0.75), lerp(0.035 + 0.10 * g2.b, 0.55, dust * dust));
"""

PLACE = """
struct OQP { static float3 H3(float3 p) { return frac(sin(float3(dot(p, float3(127.1, 311.7, 74.7)), dot(p, float3(269.5, 183.3, 246.1)), dot(p, float3(113.5, 271.9, 124.6)))) * 43758.5453); } };
"""

RAIN_WPO = """
float3 B = float3(2600, 2600, 1500);
float speed = 1500.0 + 500.0 * R2.y;
float3 vel = float3(Wind.xy, -speed);
float3 p = frac(float3(R1, R2.x) + frac(vel / B * T) - frac(Cam / B));
float3 pos = Cam + (p - 0.5) * B;
float3 dir = normalize(vel);
float3 eye = Cam - pos; float dist = length(eye);
float3 side = normalize(cross(dir, eye));
float w = max(0.5, dist * 0.0017);
float roof = dot(HM.SampleLevel(HMSampler, pos.xy / 31000.0 + 0.5, 0).rg, float2(65280.0, 255.0)) / 65535.0 * 4000.0;
float3 target = pos + side * (UV.x - 0.5) * w + dir * (UV.y - 0.5) * (34.0 + 26.0 * R2.y);
if (pos.z < roof || dist < 45.0) { target = pos; }
return target - WP;
"""

SPLASH_WPO = PLACE + """
float2 B = float2(2000, 2000);
float c = T / 0.26 + R2.x * 17.0; float n = floor(c), f = frac(c);
float2 rnd = frac(R1 + OQP::H3(float3(R1 * 91.0, n * 0.37)).xy);
float2 xy = Cam.xy + (frac(rnd - frac(Cam.xy / B)) - 0.5) * B;
float roof = dot(HM.SampleLevel(HMSampler, xy / 31000.0 + 0.5, 0).rg, float2(65280.0, 255.0)) / 65535.0 * 4000.0;
float3 pos = float3(xy, roof + 0.5);
float3 eye = Cam - pos;
float s = (5.0 + 7.0 * R2.y) * (0.45 + 0.55 * f);
float3 side = normalize(cross(float3(0, 0, 1), eye) + 0.001);
float3 target = pos + side * (UV.x - 0.5) * s + float3(0, 0, 1) * UV.y * s * 0.6;
if (abs(eye.z) > 1500.0) { target = pos; }
return target - WP;
"""

SPLASH_OPACITY = """
float f = frac(T / 0.26 + R2.x * 17.0);
float2 q = float2(UV.x * 2 - 1, UV.y);
float crown = smoothstep(0.16, 0.0, abs(q.y - (0.15 + 0.75 * f) * sqrt(saturate(abs(q.x) * 1.2))));
float beads = 0.35 + 0.65 * step(0.2, sin(q.x * 21.0 + R2.y * 30.0));
return crown * beads * (1 - f) * smoothstep(1.0, 0.8, abs(q.x)) * 0.55;
"""

FLAME = COMMON + """
float x = UV.x * 2 - 1, y = saturate(1 - UV.y); float seed = frac(dot(OP, float3(0.013, 0.017, 0.0))) * 37.0;
float sway = OQ::N(float2(seed, y * 1.6 - T * 1.9)) - 0.5, gust = OQ::N(float2(seed * 3.0, T * 2.3));
x += sway * 1.5 * y + 0.10 * sin(T * 6.0 + y * 7.0 + seed) * y;
float e = OQ::N(float2(x * 2.7 + seed, y * 3.4 - T * 3.3)) * 0.55 + OQ::N(float2(x * 6.5 - seed, y * 7.5 - T * 5.6)) * 0.30 + OQ::N(float2(x * 14.0, y * 15.0 - T * 8.0)) * 0.15;
float w = 0.86 * sqrt(saturate(1.02 - y)) + 0.02, d = 1 - abs(x) / w;                     // wide at the coals, torn apart above
float m = saturate((d * 0.95 + e * 1.55 - 0.92 - y * (0.95 - 0.35 * gust)) * 2.4) * smoothstep(0.0, 0.05, y + 0.02) * step(abs(UV.x * 2 - 1), 0.985);
float3 c = lerp(float3(0.55, 0.055, 0.004), float3(1.0, 0.30, 0.045), smoothstep(0.05, 0.55, m)); c = lerp(c, float3(1.0, 0.66, 0.28), smoothstep(0.62, 1.0, m * (1.15 - y)));
return c * m;
"""


class Mat:
    def __init__(self, name, **props):
        path = DST + "/Materials/" + name
        self.m = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, DST + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
        MEL.delete_all_material_expressions(self.m)
        put(self.m, **props)
        self.y = 0

    def node(self, cls, **props):
        self.y += 130
        return put(MEL.create_material_expression(self.m, getattr(unreal, "MaterialExpression" + cls), -900, self.y), **props)

    def scalar(self, name, v):
        return self.node("ScalarParameter", parameter_name=name, default_value=v)

    def vector(self, name, v, prim=None):
        n = self.node("VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*v))
        if prim is not None:
            put(n, use_custom_primitive_data=True, primitive_data_index=prim)
        return n

    def tex(self, name, asset, kind):
        t = load("Textures/" + asset)
        s = {"c": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "n": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "m": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
             "h": unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR}[kind]
        n = self.node("TextureObjectParameter", parameter_name=name)
        put(n, texture=t)
        put(n, sampler_type=s)
        return n

    def uv(self, i=0):
        return self.node("TextureCoordinate", coordinate_index=i)

    def wp(self):
        return self.node("WorldPosition")

    def wp0(self):
        return self.node("WorldPosition", world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)

    def custom(self, code, out, inputs, extra=()):
        n = MEL.create_material_expression(self.m, unreal.MaterialExpressionCustom, -450, self.y)
        ins = []
        for k in inputs:
            c = unreal.CustomInput()
            c.set_editor_property("input_name", k)
            ins.append(c)
        outs = []
        for k, ty in extra:
            c = unreal.CustomOutput()
            c.set_editor_property("output_name", k)
            c.set_editor_property("output_type", ty)
            outs.append(c)
        put(n, code=code, output_type=out, inputs=ins)
        if outs:
            put(n, additional_outputs=outs)
        for k, (src, pin) in ((k, v if isinstance(v, tuple) else (v, "")) for k, v in inputs.items()):
            if not MEL.connect_material_expressions(src, pin, n, k):
                log("%s: input %s not connected" % (self.m.get_name(), k))
        return n

    def mask(self, src, ch, pin=""):
        n = put(MEL.create_material_expression(self.m, unreal.MaterialExpressionComponentMask, -200, self.y), **{c: c in ch for c in "rgba"})
        self.y += 90
        if not (MEL.connect_material_expressions(src, pin, n, "") or MEL.connect_material_expressions(src, "return", n, "")):
            log("%s: mask not connected" % self.m.get_name())
        return n

    def out(self, src, prop, pin=""):
        if not MEL.connect_material_property(src, pin, prop):
            log("%s: %s not connected (pin '%s')" % (self.m.get_name(), prop, pin))

    def mul(self, a, b):
        n = MEL.create_material_expression(self.m, unreal.MaterialExpressionMultiply, -150, self.y)
        self.y += 90
        MEL.connect_material_expressions(a, "", n, "A")
        MEL.connect_material_expressions(b, "", n, "B")
        return n

    def const(self, v):
        return self.node("Constant", r=v)

    def done(self):
        MEL.layout_material_expressions(self.m)
        MEL.recompile_material(self.m)
        EAL.save_loaded_asset(self.m)
        return self.m


def texname(tex, kind):
    """"@Name": made by real_tex.py; else a scan."""
    return "Textures/T_FR_%s_%s" % (tex[1:], kind) if tex[0] == "@" else "Textures/T_FC_%s_%s" % (tex, kind)


def surface(name, prim=None):
    m = Mat(name, two_sided=False)
    ins = {"UV": m.uv(), "Tile": m.scalar("Tile", 2.0), "BC": m.tex("BC", "T_FC_Plaster_BC", "c"), "NT": m.tex("NT", "T_FC_Plaster_N", "n"),
           "ORH": m.tex("ORH", "T_FC_Plaster_ARM", "m"), "HM": m.tex("HM", "T_FC_Height", "h"), "WP": m.wp(), "VN": m.node("VertexNormalWS"),
           "Tint": m.vector("Tint", (1, 1, 1, 1), prim), "Wet": m.scalar("Wet", 1.0), "Puddles": m.scalar("Puddles", 0.0), "Darken": m.scalar("Darken", 0.6), "Moss": m.scalar("Moss", 1.0),
           "T": m.node("Time"), "Debug": m.scalar("Debug", 0.0), "GR": m.tex("GR", "T_FR_Grime", "m"), "MN": m.tex("MN", "T_FR_Micro_N", "n"), "Cam": m.node("CameraPositionWS"),
           "Break": m.scalar("Break", 0.0), "Grime": m.scalar("Grime", 1.0), "Micro": m.scalar("Micro", 0.25)}
    c = m.custom(SURFACE, F4, ins, (("Nrm", F3), ("AO", F1)))
    m.out(m.mask(c, "rgb"), P.MP_BASE_COLOR)
    m.out(m.mask(c, "a"), P.MP_ROUGHNESS)
    m.out(c, P.MP_NORMAL, "Nrm")
    m.out(c, P.MP_AMBIENT_OCCLUSION, "AO")
    m.out(m.scalar("Metallic", 0.0), P.MP_METALLIC)
    m.out(m.scalar("Specular", 0.5), P.MP_SPECULAR)
    return m.done()


def simple(name, colour, rough, emissive=None, two_sided=False):
    m = Mat(name, two_sided=two_sided)
    m.out(m.vector("Colour", colour + (1,)), P.MP_BASE_COLOR)
    m.out(m.scalar("Rough", rough), P.MP_ROUGHNESS)
    if emissive:
        m.out(m.mul(m.vector("Glow", emissive[0] + (1,)), m.scalar("Power", emissive[1])), P.MP_EMISSIVE_COLOR)
    return m.done()


# slot: (texture, tile m, tint, wet darkening, puddles, metallic, master)
SURFACES = {
    "Wall": ("@PlasterOld", 3.0, (1, 1, 1), 0.6, 0, 0, "Tint0"), "Siding": ("Siding", 2.2, (0.95, 0.95, 0.95), 0.55, 0, 0, ""), "Panel": ("@ConcreteOld", 3.4, (0.78, 0.79, 0.76), 0.6, 0, 0, ""),
    "Brick": ("Brick", 2.0, (0.9, 0.9, 0.9), 0.55, 0, 0, ""), "Stone": ("Stone", 2.0, (0.9, 0.9, 0.9), 0.6, 0.3, 0, ""), "Concrete": ("@ConcreteOld", 3.0, (0.8, 0.8, 0.8), 0.6, 0.8, 0, ""),
    "Trim": ("@ConcreteOld", 1.6, (0.74, 0.71, 0.65), 0.6, 0, 0, ""), "RoofTile": ("RoofSlate", 2.0, (0.52, 0.53, 0.55), 0.6, 0, 0, ""),
    "Metal": ("MachinePaint", 1.6, (0.19, 0.21, 0.22), 0.8, 0.2, 0.0, ""), "Rust": ("Rust", 1.5, (0.52, 0.60, 0.66), 0.65, 0.2, 0.35, ""), "Wood": ("Wood", 1.8, (0.9, 0.9, 0.9), 0.55, 0, 0, ""),
    "Paint": ("MachinePaint", 2.0, (0.62, 0.61, 0.55), 0.8, 0, 0, ""), "FloorTile": ("FloorTile", 2.0, (0.75, 0.75, 0.75), 0.7, 0.6, 0, ""), "FloorWood": ("FloorWood", 2.2, (0.8, 0.8, 0.8), 0.6, 0.2, 0, ""),
    "InteriorWall": ("InteriorWall", 3.0, (0.85, 0.85, 0.85), 0.7, 0, 0, ""), "Pavement": ("Pavement", 2.6, (0.8, 0.8, 0.8), 0.6, 0.6, 0, ""), "Cobble": ("Cobble", 2.0, (0.85, 0.85, 0.85), 0.55, 0.8, 0, ""),
    "Asphalt": ("Asphalt", 4.0, (0.9, 0.9, 0.9), 0.55, 1.0, 0, ""),
    "Gravel": ("Gravel", 1.9, (0.9, 0.9, 0.9), 0.6, 0.6, 0, ""),
    "Machine": ("MachinePaint", 1.1, (0.17, 0.23, 0.15), 0.8, 0, 0.0, ""), "Copper": ("Rust", 1.2, (0.42, 0.62, 0.50), 0.7, 0, 0.6, ""), "LogBark": ("Bark", 1.4, (0.9, 0.85, 0.8), 0.6, 0, 0, ""),
}
NO_MOSS = ("FloorTile", "FloorWood", "InteriorWall", "Paint", "Machine", "Copper")
# the flats and the white houses (interior_slots.py)
FLATS = {}
if DST.endswith("/ForestCity"):
    exec(open(os.path.join(PROJECT, "Tools", "forestcity", "interior_slots.py"), encoding="utf-8").read(), FLATS)
    SURFACES.update({k: (t, m, c, 0.62, 0, me, "") for k, (t, m, c, me) in FLATS["SCANS"].items()})
    NO_MOSS += tuple(k for k in FLATS["SCANS"] if k not in ("Shingle", "SkirtWood"))
    SURFACES.update({k: ("@" + t, m or 1.0, (1, 1, 1), 0.62, 0, 0, "") for k, (t, m, _) in FLATS["PICTURES"].items()})
    NO_MOSS += tuple(k for k in FLATS["PICTURES"] if k not in ("Clapboard", "TrimWhite"))
# slots whose sheet is shown from two places at once; dirt on the clean ones; soft stuff without a shine
BREAK = {"Wall": 1, "Panel": 1, "Concrete": 1, "Trim": 1, "Clapboard": 1, "TrimWhite": 1, "WhiteWood": 1, "WhitePaint": 1, "PaintGreen": 1, "PaintCream": 1, "Ceiling": 1, "Rust": 1, "Metal": 1, "Machine": 1, "Pavement": 0, "Asphalt": 1, "Carpet": 1}
GRIME = {"Rug": 0.4, "Paper": 0.2, "CurtainA": 0.5, "CurtainB": 0.5, "LinenBlue": 0.5, "LinenRed": 0.5, "LinenGrey": 0.5, "Mattress": 0.6, "DarkWood": 0.5, "DoorWood": 0.6, "Parquet": 0.8, "Clapboard": 0.8, "TrimWhite": 0.8, "PaperA": 0.7, "PaperB": 0.7, "PaperC": 0.7}
SOFT = ("Rug", "Carpet", "CurtainA", "CurtainB", "LinenBlue", "LinenRed", "LinenGrey", "Mattress", "Paper", "PaperA", "PaperB", "PaperC")


def look(slot):
    return dict(Break=float(BREAK.get(slot, 0)), Grime=GRIME.get(slot, 1.0), Micro=0.10 if slot in SOFT else 0.25, Specular=0.2 if slot in SOFT else 0.5)


WALLS = [(0.92, 0.88, 0.80), (0.78, 0.72, 0.62), (0.80, 0.82, 0.80), (0.66, 0.72, 0.72), (0.88, 0.80, 0.68), (0.72, 0.76, 0.66), (0.82, 0.70, 0.62), (0.70, 0.71, 0.75)]


GROUND = COMMON + """
#define SMP View.MaterialTextureBilinearWrapedSampler
#define LAYER(I, T) { float2 u = WP.xy / T; b[I] = BC##I.Sample(SMP, u).rgb; n[I] = N##I.Sample(SMP, u).xy * 2 - 1; a[I] = A##I.Sample(SMP, u).rgb; }
float3 b[5]; float2 n[5]; float3 a[5];
LAYER(0, 310.0) LAYER(1, 270.0) LAYER(2, 420.0) LAYER(3, 190.0) LAYER(4, 230.0)
float m1 = OQ::N(WP.xy / 640.0) * 0.6 + OQ::N(WP.xy / 170.0) * 0.4, m2 = OQ::N(WP.xy / 45.0), m3 = OQ::N(WP.xy / 12.0);
float fine = (m2 - 0.5) * 0.7 + (m3 - 0.5) * 0.45;
float3 c = b[0]; float2 nn = n[0]; float3 ar = a[0]; float w;
w = smoothstep(0.42, 0.58, m1 + fine * 0.35);                         c = lerp(c, b[1], w); nn = lerp(nn, n[1], w); ar = lerp(ar, a[1], w);
w = smoothstep(0.35, 0.65, VC.g + fine * 0.8);                          c = lerp(c, b[3], w); nn = lerp(nn, n[3], w); ar = lerp(ar, a[3], w);
float road = smoothstep(0.38, 0.62, VC.r + fine * 0.62);                // the edge of the asphalt has crumbled
float over = smoothstep(0.60, 0.80, OQ::N(WP.xy / 330.0) * 0.55 + m2 * 0.3 + m3 * 0.25) * 0.9;   // leaves blown together on it
w = road * (1 - over);                                                  c = lerp(c, b[2], w); nn = lerp(nn, n[2], w); ar = lerp(ar, a[2], w);
w = saturate(VC.b * 1.3 - 0.2) * smoothstep(0.35, 0.7, m2 * 0.6 + m3 * 0.4) * (1 - 0.6 * w); c = lerp(c, b[4], w); nn = lerp(nn, n[4], w); ar = lerp(ar, a[4], w);
c *= 0.80 + 0.36 * m1;
float roof = dot(HM.SampleLevel(HMSampler, (WP.xy) / 31000.0 + 0.5, 0).rg, float2(65280.0, 255.0)) / 65535.0 * 4000.0;
float open = saturate((WP.z - roof + 60.0) / 40.0);
float up = VN.z, flat = smoothstep(0.955, 0.995, up);
float hollow = OQ::N(WP.xy / 300.0) * 0.6 + OQ::N(WP.xy / 110.0) * 0.4;
float pud = flat * open * smoothstep(0.60, 0.70, hollow + (0.35 - dot(c, 0.33)) * 0.30 + 0.08 * road + 0.05 * VC.g - 0.06);
c *= lerp(1.0, 0.62, open); c *= lerp(1.0, 0.5, pud);
float rough = lerp(lerp(ar.g, ar.g * 0.62, open), 0.04, pud);
float2 ring = pud > 0.01 || road > 0.3 ? OQ::Ring(WP.xy / 27.0, T) + OQ::Ring(WP.yx / 19.0 + 5.3, T * 1.17) : 0;
nn = lerp(nn + ring * 0.10 * road * open, ring * 0.5, pud);
// The slope of the ground turns the detail with it.
float3 g = normalize(VN); Nrm = normalize(float3(nn.x, nn.y, sqrt(saturate(1 - dot(nn, nn))) + 0.001)); Nrm = normalize(float3(g.xy + Nrm.xy, g.z * Nrm.z));
AO = ar.r;
return float4(c, max(rough, 0.03));
"""

# Trees stand still: a swaying forest looked broken and had every shadow drawn anew in every frame.
TUFT = COMMON + """
float gust = OQ::N(WP.xy / 1300.0 + T * float2(0.3, 0.17));
float h = saturate((WP.z - OP.z) / 60.0);
float s = sin(T * 3.1 + WP.x / 37.0 + WP.y / 51.0) + 0.5 * sin(T * 7.3 + WP.y / 23.0);
return float3(0.86, 0.5, -0.2) * h * h * (gust * 9.0 + s * 1.6 * (0.3 + gust)) * Power;
"""

# sets whose picture has black where there is nothing
CUT = ("P_modular_chainlink_fence_wire", "P_grass_bermuda_01")
LEAFY = ("P_grass_bermuda_01", "P_fern_02", "P_shrub_02", "P_nettle_plant", "P_periwinkle_plant")


def scanned(name, masked=False, leaf=False):
    m = Mat(name, two_sided=masked or leaf, **(dict(blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.4) if masked else {}))
    if leaf:
        put(m.m, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    put(m.m, used_with_instanced_static_meshes=True)
    t = {}
    for k, kind, d in (("BC", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "T_FC_Bark_BC"), ("N", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "T_FC_Bark_N"), ("ARM", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, "T_FC_Bark_ARM")):
        t[k] = m.node("TextureSampleParameter2D", parameter_name=k)
        put(t[k], texture=load("Textures/" + d))
        put(t[k], sampler_type=kind)
    wet = m.scalar("Wet", 0.72)
    m.out(m.custom("return BC * Tint * lerp(1.0, 0.72, Wet);", F3, {"BC": t["BC"], "Tint": m.vector("Tint", (1, 1, 1, 1)), "Wet": wet}), P.MP_BASE_COLOR)
    m.out(t["N"], P.MP_NORMAL)
    m.out(m.custom("return max(ARM.g * lerp(1.0, 0.55, Wet), 0.08);", F1, {"ARM": t["ARM"], "Wet": wet}), P.MP_ROUGHNESS)
    m.out(m.mask(t["ARM"], "r"), P.MP_AMBIENT_OCCLUSION)
    m.out(m.mul(m.mask(t["ARM"], "b"), m.scalar("Metal", 1.0)), P.MP_METALLIC)
    if masked:
        m.out(m.custom("return saturate(max(BC.r, max(BC.g, BC.b)) * 22.0);", F1, {"BC": t["BC"]}), P.MP_OPACITY_MASK)
    if leaf:
        m.out(m.custom("return BC * float3(0.55, 0.7, 0.3);", F3, {"BC": t["BC"]}), P.MP_SUBSURFACE_COLOR)
        m.out(m.custom(TUFT, F3, {"WP": m.wp0(), "OP": m.node("ObjectPositionWS"), "T": m.node("Time"), "Power": m.scalar("Wind", 0.4)}), P.MP_WORLD_POSITION_OFFSET)
    return m.done()


def nature_materials():
    m = Mat("M_FC_GroundMix")
    ins = {"WP": m.wp(), "VC": m.node("VertexColor"), "VN": m.node("VertexNormalWS"), "HM": m.tex("HM", "T_FC_Height", "h"), "T": m.node("Time")}
    for i, s in enumerate(("Leaves", "Forest", "Asphalt", "Gravel", "MossRock")):
        ins.update({"BC%d" % i: m.tex("BC%d" % i, "T_FC_%s_BC" % s, "c"), "N%d" % i: m.tex("N%d" % i, "T_FC_%s_N" % s, "n"), "A%d" % i: m.tex("A%d" % i, "T_FC_%s_ARM" % s, "m")})
    put(m.m, tangent_space_normal=False)
    c = m.custom(GROUND, F4, ins, (("Nrm", F3), ("AO", F1)))
    m.out(m.mask(c, "rgb"), P.MP_BASE_COLOR)
    m.out(m.mask(c, "a"), P.MP_ROUGHNESS)
    m.out(c, P.MP_NORMAL, "Nrm")
    m.out(c, P.MP_AMBIENT_OCCLUSION, "AO")
    m.done()
    scanned("M_FC_Scan"); scanned("M_FC_ScanCut", masked=True); scanned("M_FC_ScanLeaf", leaf=True); scanned("M_FC_ScanLeafCut", masked=True, leaf=True)
    for s in sorted(MODELS["textures"]):
        name, slot = "MI_FC_P_" + s, "P_" + s
        path = DST + "/Materials/" + name
        mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, DST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, load("Materials/M_FC_Scan" + ("Leaf" if slot in LEAFY else "") + ("Cut" if slot in CUT else "")))
        if s == "root_cluster_01":                  # a one-sided shell: from behind only loose splinters were left
            o = mi.get_editor_property("base_property_overrides"); o.set_editor_property("override_two_sided", True); o.set_editor_property("two_sided", True)
            mi.set_editor_property("base_property_overrides", o)
            MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(0.46, 0.38, 0.32, 1))   # wet earth, not sandstone
        for p in ("BC", "N", "ARM"):
            if p in MODELS["textures"][s]:
                MEL.set_material_instance_texture_parameter_value(mi, p, load("Textures/T_FC_%s_%s" % (slot, p)))
        EAL.save_loaded_asset(mi)
    for name, far in (("M_FC_FirCards", False), ("M_FC_TreeFar", True)):
        m = Mat(name, two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.38, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, used_with_instanced_static_meshes=True)
        t = m.node("TextureSampleParameter2D", parameter_name="BC", texture=load("Textures/T_FC_%s_BC" % name[5:]))
        vc = m.node("VertexColor")
        m.out(m.custom("return BC * lerp(0.35, 1.0, VC.b) * lerp(0.8, 1.15, frac(dot(OP.xy, float2(0.0137, 0.0191)))) * 0.85;", F3, {"BC": t, "VC": vc, "OP": m.node("ObjectPositionWS")}), P.MP_BASE_COLOR)
        m.out(t, P.MP_OPACITY_MASK, "A")
        m.out(m.custom("return BC * float3(0.5, 0.65, 0.3) * VC.b;", F3, {"BC": t, "VC": vc}), P.MP_SUBSURFACE_COLOR)
        m.out(m.const(0.62), P.MP_ROUGHNESS)
        m.out(m.const(0.3), P.MP_SPECULAR)
        if not far:
            nt = m.node("TextureSampleParameter2D", parameter_name="N")
            put(nt, texture=load("Textures/T_FC_FirCards_N"))
            put(nt, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
            m.out(m.custom("return normalize(float3(N.xy * 0.6, N.z));", F3, {"N": nt}), P.MP_NORMAL)
        m.done()
    for bark, grey in (("M_FC_Bark", 0.0), ("M_FC_BarkBare", 1.0)):
        m = Mat(bark, used_with_instanced_static_meshes=True)
        t = {k: m.node("TextureSampleParameter2D", parameter_name=k) for k in ("BC", "N", "ARM")}
        for k, kind in (("BC", "COLOR"), ("N", "NORMAL"), ("ARM", "MASKS")):
            put(t[k], texture=load("Textures/T_FC_Bark_" + k))
            put(t[k], sampler_type=getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_" + kind))
        m.out(m.custom("float h = (1.0 - UV.y) * 110.0; float q = UV.x * 6.2832; float n = sin(q * 2.0 + sin(h / 31.0) * 2.0) * sin(h / 23.0 + sin(q) * 1.7) * 0.5 + 0.5; float l = dot(BC.rgb, float3(0.3, 0.6, 0.1)); float g = saturate(saturate(1 - h / 220.0) * 0.9 + 0.10) * smoothstep(0.35, 0.8, n + l * 1.5); float3 b = lerp(BC.rgb, float3(0.62, 0.60, 0.57) * (l * 1.15 + 0.02), Grey); return lerp(b, float3(0.42, 0.50, 0.20) * (l * 1.1 + 0.01), g * lerp(1.0, 0.45, Grey)) * 0.85;", F3, {"BC": t["BC"], "UV": m.node("TextureCoordinate"), "Grey": m.const(grey)}), P.MP_BASE_COLOR)
        m.out(t["N"], P.MP_NORMAL)
        m.out(m.mul(m.mask(t["ARM"], "g"), m.const(0.72)), P.MP_ROUGHNESS)
        m.out(m.mask(t["ARM"], "r"), P.MP_AMBIENT_OCCLUSION)
        m.done()


def flat_materials():
    """Plain enamel, metal and plastic, spray paint, lit windows."""
    for slot, (c, rough, metal) in sorted(FLATS["PLAIN"].items()):
        m = Mat("M_FC_" + slot)
        k = m.custom(PLAIN, F3, {"C": m.vector("Colour", tuple(c) + (1,)), "R": m.const(max(rough, 0.05)), "Metal": m.const(metal), "UV": m.uv(), "WP": m.wp(), "OP": m.node("ObjectPositionWS"), "Cam": m.node("CameraPositionWS"),
                                 "GR": m.tex("GR", "T_FR_Grime", "m"), "MN": m.tex("MN", "T_FR_Micro_N", "n")}, (("Rough", F1), ("Nrm", F3)))
        m.out(m.mask(k, "rgb"), P.MP_BASE_COLOR)
        m.out(k, P.MP_ROUGHNESS, "Rough")
        m.out(k, P.MP_NORMAL, "Nrm")
        m.out(m.const(metal), P.MP_METALLIC)
        m.done()
    for a in EAL.list_assets(DST + "/Materials", False) + EAL.list_assets(DST + "/Textures", False):       # what the new sheets replaced
        n = a.split("/")[-1].split(".")[0]
        if (n.startswith("M_FC_") and n[5:] in FLATS["PICTURES"]) or n in ("M_FC_WhiteWood", "M_FC_WhitePaint") or (n.startswith("T_FI_") and n != "T_FI_Graffiti"):
            OLD.append(n)
    m = Mat("M_FC_Graffiti", blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=0.4)
    t = m.node("TextureSampleParameter2D", parameter_name="BC", texture=load("Textures/T_FI_Graffiti"))
    m.out(t, P.MP_BASE_COLOR)
    m.out(t, P.MP_OPACITY_MASK, "A")
    m.out(m.const(0.5), P.MP_ROUGHNESS)
    m.done()
    m = Mat("M_FC_WindowGlow")                # a lamp somewhere behind a drawn blind
    m.out(m.const(0.0), P.MP_BASE_COLOR)
    m.out(m.custom(COMMON + "float f = 0.82 + 0.18 * sin(UV.x * 74.0 + 2.0 * OQ::N(UV * float2(9, 2))); float s = 1 - smoothstep(0.1, 1.0, length((UV - float2(0.55, 0.62)) * float2(1.0, 0.8)) * 1.3); return float3(1.0, 0.56, 0.22) * f * (0.25 + s) * Power;",
                   F3, {"UV": m.uv(), "Power": m.scalar("Power", 2.2)}), P.MP_EMISSIVE_COLOR)
    m.done()


def flame():
    m = Mat("M_FC_Flames", blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
    m.out(m.mul(m.custom(FLAME, F3, {"UV": m.uv(), "T": m.node("Time"), "OP": m.node("ObjectPositionWS")}), m.scalar("Power", 2.4)), P.MP_EMISSIVE_COLOR)
    m.done()
    OLD.extend(n for n in ("M_FC_Flame", "M_FC_Fire") if EAL.does_asset_exist(DST + "/Materials/" + n))


def do_look():
    """Fire, and the materials on meshes that came in anew. The big materials stay: what the editor loads while it starts cannot be rebuilt (!IsRooted)."""
    flame()
    yield
    assign()


def do_materials():
    for n in ("", "Tint0"):
        yield
        surface("M_FC_Surface" + n, int(n[4:]) if n else None)
    for slot, (tex, tile, tint, dark, pud, metal, master) in SURFACES.items():
        path = DST + "/Materials/MI_FC_" + slot
        mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset("MI_FC_" + slot, DST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, load("Materials/M_FC_Surface" + master))
        for p, s in (("BC", "BC"), ("NT", "N"), ("ORH", "ARM")):
            MEL.set_material_instance_texture_parameter_value(mi, p, load(texname(tex, s)))
        for p, v in (("Tile", tile), ("Darken", dark), ("Puddles", pud), ("Metallic", metal), ("Moss", 0.0 if slot in NO_MOSS else 1.0)) + tuple(look(slot).items()):
            MEL.set_material_instance_scalar_parameter_value(mi, p, float(v))
        if not master:
            MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        MEL.update_material_instance(mi)        # without it a new texture shows only after the next start of the editor
        EAL.save_loaded_asset(mi)

    yield
    m = Mat("M_FC_Glass")
    c = m.custom(GLASS, F4, {"UV": m.uv(), "WP": m.wp(), "Cam": m.node("CameraPositionWS"), "GR": m.tex("GR", "T_FR_Grime", "m")}, (("Nrm", F3),))
    m.out(m.mask(c, "rgb"), P.MP_BASE_COLOR)
    m.out(m.mask(c, "a"), P.MP_ROUGHNESS)
    m.out(c, P.MP_NORMAL, "Nrm")
    m.out(m.const(0.9), P.MP_SPECULAR)
    m.done()
    for name, glow in (("M_FC_Sign", 0.0),):
        m = Mat(name)
        t = m.node("TextureSampleParameter2D", parameter_name="Atlas", texture=load("Textures/T_FC_SignAtlas_BC"))
        m.out(m.mul(t, m.const(0.75)), P.MP_BASE_COLOR)
        m.out(m.const(0.22), P.MP_ROUGHNESS)
        if glow:
            m.out(m.mul(t, m.scalar("Power", glow)), P.MP_EMISSIVE_COLOR)
        m.done()
    simple("M_FC_Dark", (0.012, 0.012, 0.012), 0.7)
    simple("M_FC_Dial", (0.62, 0.59, 0.48), 0.35, ((1.0, 0.86, 0.62), 0.03))
    m = Mat("M_FC_Fabric", two_sided=True)          # old upholstery: a colour per house, water stains, dust on top
    m.out(m.custom(COMMON + "float v = frac(dot(OP.xy, float2(0.00137, 0.00191))) * 3.0; float3 c = v < 1 ? float3(0.055, 0.060, 0.040) : v < 2 ? float3(0.080, 0.050, 0.034) : float3(0.043, 0.053, 0.062); "
                   "float2 p = float2(WP.x + WP.z * 0.7, WP.y - WP.z * 0.6); float a = OQ::N(p / 21.0) * 0.6 + OQ::N(p / 6.5) * 0.4; float stain = smoothstep(0.52, 0.60, OQ::N(p / 38.0 + 9.0)); "
                   "float fine = OQ::N(p * 1.3); c *= lerp(0.55, 1.35, a) * lerp(0.82, 1.1, fine) * lerp(1.0, 0.5, stain); return lerp(c, float3(0.10, 0.095, 0.08), saturate(VN.z) * 0.35 * a);",
                   F3, {"WP": m.wp(), "OP": m.node("ObjectPositionWS"), "VN": m.node("VertexNormalWS")}), P.MP_BASE_COLOR)
    m.out(m.const(0.93), P.MP_ROUGHNESS)
    m.out(m.const(0.2), P.MP_SPECULAR)
    m.done()
    simple("M_FC_Lamp", (0.2, 0.2, 0.2), 0.3, ((1.0, 0.60, 0.27), 40.0))

    yield
    nature_materials()
    if FLATS:
        yield
        flat_materials()

    fx = dict(blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
    yield
    m = Mat("M_FC_Rain", translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL, **fx)
    rnd = {"R1": m.uv(1), "R2": m.uv(2), "UV": m.uv(0), "T": m.node("Time")}
    m.out(m.custom(RAIN_WPO, F3, dict(rnd, Cam=m.node("CameraPositionWS"), WP=m.wp0(), HM=m.tex("HM", "T_FC_Height", "h"), Wind=m.vector("Wind", (210, 120, 0, 0)))), P.MP_WORLD_POSITION_OFFSET)
    m.out(m.vector("Colour", (0.75, 0.82, 0.9, 1)), P.MP_BASE_COLOR)
    m.out(m.mul(m.custom("return (1 - abs(2 * UV.x - 1)) * sin(3.14159 * saturate(UV.y));", F1, {"UV": m.uv(0)}), m.scalar("Opacity", 0.42)), P.MP_OPACITY)
    m.done()
    m = Mat("M_FC_Splash", translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL, **fx)
    rnd = {"R1": m.uv(1), "R2": m.uv(2), "UV": m.uv(0), "T": m.node("Time")}
    m.out(m.custom(SPLASH_WPO, F3, dict(rnd, Cam=m.node("CameraPositionWS"), WP=m.wp0(), HM=m.tex("HM", "T_FC_Height", "h"))), P.MP_WORLD_POSITION_OFFSET)
    m.out(m.vector("Colour", (0.8, 0.87, 0.95, 1)), P.MP_BASE_COLOR)
    m.out(m.custom(SPLASH_OPACITY, F1, {k: rnd[k] for k in ("R2", "UV", "T")}), P.MP_OPACITY)
    m.done()
    flame()
    log("materials done")
    assign()


OLD = []


def slot_material(slot):
    slot = slot.split(".")[0].replace("SignLit", "Sign")
    if slot.startswith("P_"):
        return load("Materials/MI_FC_" + slot) if EAL.does_asset_exist(DST + "/Materials/MI_FC_" + slot) else load("Materials/MI_FC_Rust")
    if slot in SURFACES:
        return load("Materials/MI_FC_" + slot)
    return load("Materials/M_FC_" + slot) if EAL.does_asset_exist(DST + "/Materials/M_FC_" + slot) else None


def assign():
    fx = {"SM_FC_RainCards": "M_FC_Rain", "SM_FC_SplashCards": "M_FC_Splash", "SM_FC_Flame": "M_FC_Flames"}
    missing = set()
    for path in EAL.list_assets(DST + "/Meshes", False):
        m = EAL.load_asset(path)
        if not m:
            log("empty asset " + path)
            continue
        mats = list(m.get_editor_property("static_materials"))
        for i, s in enumerate(mats):
            slot = str(s.get_editor_property("material_slot_name"))
            mat = load("Materials/" + fx[m.get_name()]) if m.get_name() in fx else slot_material(slot)
            if mat:
                s.set_editor_property("material_interface", mat)
                mats[i] = s
            else:
                missing.add(slot)
        m.set_editor_property("static_materials", mats)
        if m.get_name() in fx:
            m.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        EAL.save_loaded_asset(m)
    log("slots without material: %s" % sorted(missing))
    for n in OLD:
        p = DST + ("/Textures/" if n[0] == "T" else "/Materials/") + n
        log("replaced and deleted: %s %s" % (n, EAL.delete_asset(p) if not EAL.find_package_referencers_for_asset(p, False) else "still used"))


# ---------------------------------------------------------------------------------------------- level

def finish(a, label, folder, *tags):
    a.set_actor_label(label)
    a.set_editor_property("tags", [unreal.Name(TAG)] + [unreal.Name(t) for t in tags])
    a.set_folder_path(folder)
    return a


def spawn(cls, label, folder, loc=None, rot=None, *tags):
    return finish(actors.spawn_actor_from_class(cls, loc or V(), rot or R()), label, folder, *tags)


def comp(a, cls):
    return a.get_component_by_class(cls)


BIG = ("House", "Shell", "Brick", "Hospital", "Clock", "Factory", "Hamam", "Bazaar", "Ground", "Passage", "Wall", "Gate", "Bridge", "Compound")


def place_items(D):
    n = {}
    for it in D["items"]:
        m = load("Meshes/" + it["mesh"])
        if not m:
            n["MISSING " + it["mesh"]] = 1
            continue
        a = finish(actors.spawn_actor_from_object(m, V(it["x"], it["y"], it["z"]), R(it["yaw"], it.get("pitch", 0), it.get("roll", 0))), it["mesh"][6:], "ForestCity/" + it["folder"], *it["tags"])
        c = a.static_mesh_component
        if it.get("scale", 1) != 1:
            a.set_actor_scale3d(V(it["scale"], it["scale"], it["scale"]))
        if not (MODELS.get(it["mesh"]) or {"col": True}).get("col", True):
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        t = (it["tint"] or 0) % 8
        c.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*(WALLS[t] + (1.0,))))
        o, e = a.get_actor_bounds(False)
        size = max(e.x, e.y, e.z)
        if it.get("cull"):
            put(c, ld_max_draw_distance=float(it["cull"]))
        elif size < 90:
            put(c, ld_max_draw_distance=6000.0)
        elif size < 220:
            put(c, ld_max_draw_distance=11000.0)
        if size < 60:
            put(c, cast_shadow=size > 30, affect_distance_field_lighting=False)
        n["ok"] = n.get("ok", 0) + 1
    log("items %s" % n)


CULL = {"tree": 0, "Grass": 3600, "GrassDry": 3600, "Nettles": 4200, "Periwinkle": 3600, "FernA": 6000, "FernB": 5500, "FernC": 4200, "Twigs": 3500, "BarkBits": 2800, "ShrubA": 8000, "ShrubB": 7500, "FirYoung": 14000}


def place_forest(D):
    """Trees, undergrowth and rocks as instances of one actor, the ground as 64 pieces."""
    for n in MODELS["terrain"]:
        a = finish(actors.spawn_actor_from_object(load("Meshes/" + n), V(), R()), n[6:], "ForestCity/Ground")
        put(a.static_mesh_component, affect_distance_field_lighting=True)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    total = 0
    for n, rows in sorted(D["forest"].items()):
        i, short = MODELS[n], n[6:]
        a = spawn(unreal.Actor, "Forest_" + short, "ForestCity/Forest", None, None, "LE_Forest")
        root = sds.k2_gather_subobject_data_for_instance(a)[0]
        h, why = sds.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent, blueprint_context=None))
        c = lib.get_object(sds.k2_find_subobject_data_from_handle(h))
        if not c:
            log("forest %s: %s" % (n, why))
            continue
        c.set_mobility(unreal.ComponentMobility.STATIC)
        c.set_static_mesh(load("Meshes/" + n))
        far = CULL.get(short, 0 if i["kind"] == "tree" else 9000)
        solid = i["kind"] == "tree" or i.get("col")
        put(c, instance_end_cull_distance=int(far), instance_start_cull_distance=int(far * 0.7), cast_shadow=i["kind"] == "tree" or bool(i.get("col")) or short.startswith("Shrub"), affect_distance_field_lighting=False,
            affect_dynamic_indirect_lighting=i["kind"] == "tree", can_ever_affect_navigation=bool(solid), world_position_offset_disable_distance=6000 if i["kind"] == "tree" else 2200)
        c.set_collision_profile_name("BlockAll" if solid else "NoCollision")
        c.add_instances([unreal.Transform(V(r[0], r[1], r[2]), R(r[3], r[4], r[5]), V(r[6], r[6], r[6])) for r in rows], False, True, False)
        total += c.get_instance_count()
    log("forest: %d instances, ground %d pieces" % (total, len(MODELS["terrain"])))


def place_play(D):
    glass = EAL.load_asset("/Game/LastExit/Environment/Gym/M_LE_Glass")
    rust = load("Materials/MI_FC_Rust")
    for i, (x, y, z, yaw, h) in enumerate(D["ladders"]):
        a = spawn(unreal.LELadder, "Ladder_%d" % i, "ForestCity/Ladders", V(x, y, z), R(yaw))
        a.set_editor_property("height", float(h))
        for c in ("rail_left", "rail_right", "rungs"):
            a.get_editor_property(c).set_material(0, rust)
    for i, (x, y, z, yaw, w, h) in enumerate(D["glass"]):
        a = spawn(unreal.LEBreakableGlass, "Glass_%d" % i, "ForestCity/Glass", V(x, y, z), R(yaw))
        a.set_actor_scale3d(V(w / 100.0, 0.02, h / 100.0))
        a.get_editor_property("pane").set_material(0, glass)
    k = {}
    for s in D["spawns"]:
        k[s["team"]] = k.get(s["team"], 0) + 1
        a = spawn(unreal.LETeamSpawnPoint, "TeamSpawn_T%d_%d" % (s["team"] + 1, k[s["team"]]), "ForestCity/Spawns", V(s["x"], s["y"], s["z"]), R(s["yaw"]))
        a.set_editor_property("team_id", s["team"])
    gates = []
    for i, g in enumerate(D["gates"]):
        a = spawn(unreal.LEMechanism, "Gate_%d" % i, "ForestCity/Exit", V(g["x"], g["y"], g["z"]), R(g["yaw"]), "NoParkour")
        b = a.get_editor_property("body")
        b.set_static_mesh(load("Meshes/" + g["mesh"]))
        b.set_relative_scale3d(V(1, 1, 1))
        b.set_relative_location(V(), False, False)
        put(a, end_offset=V(0, 0, g["up"]), travel_time=7.0, start_at_end=False)
        gates.append(a)
    for s in D["stations"]:
        a = spawn(unreal.LEPowerStation, "Generator_" + s["name"], "ForestCity/Exit", V(s["x"], s["y"], s["z"] + s["h"]), R(s["yaw"]))
        put(a, gates=gates, engine_sound=load("Sounds/S_Generator"))
        a.get_editor_property("post").set_relative_scale3d(V(1, 1, 1))        # switch cabinet, the code places its lever and lamp
    place_roofs(D)
    e = D["extraction"]
    a = spawn(unreal.LEExtractionZone, "Extraction_HospitalRoof", "ForestCity/Exit", V(e["x"], e["y"], e["z"]))
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        c.set_visibility(False)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    H = D["half"]
    cube = EAL.load_asset("/Engine/BasicShapes/Cube.Cube")
    for i, (x, y, sx, sy) in enumerate(((0, H - 60, 2 * H, 100), (0, 60 - H, 2 * H, 100), (H - 60, 0, 100, 2 * H), (60 - H, 0, 100, 2 * H))):
        b = finish(actors.spawn_actor_from_object(cube, V(x, y, 2600), R()), "Border_%d" % i, "ForestCity/Border", "NoParkour")
        b.set_actor_scale3d(V(sx / 100.0, sy / 100.0, 60))
        put(b.static_mesh_component, cast_shadow=False, visible=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False)
        b.set_actor_hidden_in_game(True)
    nav = spawn(unreal.NavMeshBoundsVolume, "NavMeshBounds", "ForestCity", V(0, 0, 1700))
    nav.set_actor_scale3d(V(H / 100.0, H / 100.0, 19.0))
    log("ladders %d, glass %d, spawns %s, gates %d, stations %d" % (len(D["ladders"]), len(D["glass"]), k, len(gates), len(D["stations"])))


def place_roofs(D):
    """The generators' breakers on the roofs (layout.py: roofs) and a lamp at the foot of every fire escape."""
    F, up, ways = "ForestCity/Roofs", D["roofs"], []
    for it in up["extra"]:
        finish(actors.spawn_actor_from_object(load("Meshes/" + it["mesh"]), V(it["x"], it["y"], it["z"]), R(it["yaw"])), it["mesh"][6:], F, "Climbable")
    for i, w in enumerate(up["ways"]):
        a = spawn(unreal.LEWayUp, "WayUp_%d" % i, F, V(w["x"], w["y"], w["z"] + 235), R(w["yaw"]))
        put(a, top=V(w["tx"], w["ty"], w["top"]))
        ways.append(a)
    stations = {str(a.get_actor_label()): a for a in actors.get_all_level_actors() if isinstance(a, unreal.LEPowerStation)}
    n = 0
    for b in up["breakers"]:
        a = spawn(unreal.LERoofBreaker, "Breaker_" + b["station"], F, V(b["x"], b["y"], b["z"] + 125), R(b["yaw"]))
        a.get_editor_property("post").set_relative_scale3d(V(1, 1, 1))
        put(a, way=ways[b["way"]])
        s = stations.get("Generator_" + b["station"])
        if s:
            put(s, breaker=a)
            n += 1
    log("roof breakers %d, linked to generators %d, ways up %d" % (len(up["breakers"]), n, len(ways)))


def do_roofs():
    """The level as it is, with the breakers and lamps placed anew."""
    D = json.load(open(os.path.join(SRC, "fc_level.json")))
    levels.load_level(MAP_PATH)
    yield
    actors.destroy_actors([a for a in actors.get_all_level_actors() if str(a.get_folder_path()).endswith("/Roofs")])
    place_roofs(D)
    log("saved: %s" % levels.save_current_level())


def do_parts():
    """Imports the meshes named in PARTS and gives them their materials."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Interchange.FeatureFlags.Import.FBX false")
    d = os.path.join(SRC, "fbx")
    for n in globals().get("PARTS", []):
        for q, sub in ((n + "_COL", "Collision"), (n, "Meshes")):
            if os.path.exists(os.path.join(d, q + ".fbx")):
                import_files([(os.path.join(d, q + ".fbx"), sub, q)], fbx_options)
                finish_mesh(q)
                yield
        m = load("Meshes/" + n)
        mats = list(m.get_editor_property("static_materials"))
        for i, s in enumerate(mats):
            mat = slot_material(str(s.get_editor_property("material_slot_name")))
            if mat:
                s.set_editor_property("material_interface", mat)
                mats[i] = s
            else:
                log("%s: no material for %s" % (n, s.get_editor_property("material_slot_name")))
        m.set_editor_property("static_materials", mats)
        EAL.save_loaded_asset(m)
        b = m.get_bounding_box()
        log("part %s: %s .. %s, %d slots" % (n, b.min, b.max, len(mats)))


def place_lights(D):
    rnd = random.Random(12)
    for i, l in enumerate(D["lamps"]):
        cls = unreal.LEFlickerSpot if l["flicker"] else unreal.SpotLight
        a = spawn(cls, "Lamp_%s_%d" % (l["kind"], i), "ForestCity/Lights", V(l["x"], l["y"], l["z"]), R(pitch=-90))
        c = comp(a, unreal.SpotLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        post = l["kind"] == "post"
        put(c, intensity_units=unreal.LightUnits.CANDELAS, intensity=260.0 if post else 160.0, attenuation_radius=1500.0 if post else 1100.0,
            outer_cone_angle=76.0, inner_cone_angle=30.0, source_radius=8.0, cast_shadows=post, volumetric_scattering_intensity=.55,
            light_color=unreal.Color(r=255, g=198, b=138, a=255) if l["warm"] else unreal.Color(r=196, g=222, b=255, a=255),
            max_draw_distance=9000.0, max_distance_fade_range=1500.0)
    for i, (x, y, z) in enumerate(D["fires"]):
        a = spawn(unreal.LEFireLight, "Fire_%d" % i, "ForestCity/Lights", V(x, y, z + 55))
        c = comp(a, unreal.PointLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        put(c, intensity_units=unreal.LightUnits.CANDELAS, intensity=26.0, attenuation_radius=1000.0, source_radius=14.0, cast_shadows=False,
            volumetric_scattering_intensity=.30, light_color=unreal.Color(r=255, g=146, b=70, a=255), max_draw_distance=8000.0, max_distance_fade_range=1500.0)
        f = finish(actors.spawn_actor_from_object(load("Meshes/SM_FC_Flame"), V(x, y, z - 22), R(rnd.uniform(0, 90))), "Flame_%d" % i, "ForestCity/Lights")
        put(f.static_mesh_component, cast_shadow=False, ld_max_draw_distance=9000.0, affect_distance_field_lighting=False)
        f.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    for i, (x, y, z) in enumerate(D.get("room_lights", [])):
        a = spawn(unreal.PointLight, "Room_%d" % i, "ForestCity/Lights", V(x, y, z))
        c = comp(a, unreal.PointLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        put(c, intensity_units=unreal.LightUnits.CANDELAS, intensity=34.0, attenuation_radius=620.0, source_radius=12.0, cast_shadows=False, volumetric_scattering_intensity=0.4,
            light_color=unreal.Color(r=255, g=178, b=98, a=255), max_draw_distance=5200.0, max_distance_fade_range=900.0)
    F = "ForestCity/Atmosphere"
    moon = spawn(unreal.DirectionalLight, "Moon", F, V(0, 0, 6000), R(yaw=38, pitch=-64))
    c = comp(moon, unreal.DirectionalLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    put(c, intensity=1.9, light_source_angle=22.0, light_color=unreal.Color(r=214, g=225, b=240, a=255), forward_shading_priority=1, atmosphere_sun_light=False, volumetric_scattering_intensity=0.6)
    sky = spawn(unreal.SkyLight, "NightSky", F, V(0, 0, 6000))
    c = comp(sky, unreal.SkyLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    put(c, source_type=unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP, cubemap=EAL.load_asset("/Engine/EngineResources/GrayLightTextureCube") or EAL.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"),
        intensity=6.0, volumetric_scattering_intensity=.7, light_color=unreal.Color(r=208, g=221, b=235, a=255), real_time_capture=False)
    fog = spawn(unreal.ExponentialHeightFog, "RainFog", F, V(0, 0, 0))
    c = comp(fog, unreal.ExponentialHeightFogComponent)
    put(c, fog_density=0.030, fog_height_falloff=0.08, fog_max_opacity=1.0, fog_inscattering_luminance=unreal.LinearColor(0.60, 0.66, 0.72, 1),
        enable_volumetric_fog=True, volumetric_fog_scattering_distribution=0.35, volumetric_fog_distance=5500.0, volumetric_fog_extinction_scale=1.0,
        volumetric_fog_albedo=unreal.Color(r=232, g=234, b=236, a=255))
    pp = spawn(unreal.PostProcessVolume, "PostProcess", F)
    pp.set_editor_property("unbound", True)
    s = pp.get_editor_property("settings")
    for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM), ("auto_exposure_min_brightness", -1.0), ("auto_exposure_max_brightness", 5.0), ("auto_exposure_bias", 0.35),
                 ("auto_exposure_speed_up", 2.5), ("auto_exposure_speed_down", 1.2),
                 ("color_saturation", unreal.Vector4(0.74, 0.76, 0.80, 1)), ("color_contrast", unreal.Vector4(1.16, 1.16, 1.16, 1)), ("color_gain", unreal.Vector4(0.965, 1.0, 1.045, 1)), ("bloom_intensity", 0.22), ("bloom_threshold", 1.0),
                 ("local_exposure_highlight_contrast_scale", 0.72), ("local_exposure_shadow_contrast_scale", 0.86), ("sharpen", 0.7),
                 ("vignette_intensity", 0.5), ("film_grain_intensity", 0.18)):
        put(s, **{"override_" + k: True, k: v})
    pp.set_editor_property("settings", s)
    storm = spawn(unreal.LEStormWeather, "Storm", F)
    storm.get_editor_property("rain").set_static_mesh(load("Meshes/SM_FC_RainCards"))
    storm.get_editor_property("splashes").set_static_mesh(load("Meshes/SM_FC_SplashCards"))
    put(storm, rain_outside=load("Sounds/S_Rain_Outside"), rain_inside=load("Sounds/S_Rain_Inside"), thunder=[load("Sounds/S_Thunder_%d" % i) for i in (1, 2, 3)])
    log("sky cubemap %s" % comp(sky, unreal.SkyLightComponent).get_editor_property("cubemap"))
    log("lamps %d, fires %d" % (len(D["lamps"]), len(D["fires"])))


# Behaviour mix per area: wanderer, idler, group, guard, investigator
MIX = {
    "Street": (0.40, 0.20, 0.30, 0.0, 0.10),
    "Intersection": (0.30, 0.15, 0.45, 0.0, 0.10),
    "Alley": (0.20, 0.60, 0.0, 0.0, 0.20),
    "Apartment": (0.35, 0.50, 0.0, 0.0, 0.15),
    "Shop": (0.40, 0.45, 0.0, 0.0, 0.15),
    "Industrial": (0.35, 0.30, 0.25, 0.0, 0.10),
    "Yard": (0.40, 0.25, 0.25, 0.0, 0.10),
    "Parking": (0.25, 0.65, 0.0, 0.0, 0.10),
    "Rooftop": (0.40, 0.60, 0.0, 0.0, 0.0),
    "Shanty": (0.40, 0.30, 0.20, 0.0, 0.10),
    "Plaza": (0.35, 0.25, 0.30, 0.0, 0.10),
    "Guard": (0.0, 0.0, 0.0, 1.0, 0.0),
}
# Respawn delay (s) and how many kills a zone replaces in a match.
RESPAWN = {
    "Street": (75.0, 3), "Intersection": (75.0, 3), "Plaza": (60.0, 4), "Parking": (90.0, 2), "Alley": (120.0, 1),
    "Apartment": (180.0, 1), "Shop": (150.0, 1), "Industrial": (120.0, 2), "Yard": (90.0, 2), "Rooftop": (240.0, 0),
    "Shanty": (90.0, 2), "Guard": (150.0, 1),
}


def place_zones(D):
    total = 0
    rnd = random.Random(5)
    for i, z in enumerate(D["zones"]):
        pop = sum(rnd.random() < 0.62 for _ in range(z["pop"]))
        a = spawn(unreal.LEZombieSpawnZone, "ZZ_%s_%d" % (z["area"], i), "ForestCity/ZombieZones/" + z["area"], V(z["x"], z["y"], z["z"]), R(z["yaw"]))
        a.get_editor_property("bounds").set_box_extent(V(z["ex"], z["ey"], 110), False)
        mix = a.get_editor_property("behaviors")
        put(mix, **dict(zip(("wanderer", "idler", "group", "guard", "investigator"), MIX[z["area"]])))
        d, c = RESPAWN[z["area"]]
        put(a, area=getattr(unreal.LEZoneArea, re.sub(r"(?<!^)(?=[A-Z])", "_", z["area"]).upper()), initial_population=pop, max_zombies=max(pop, z["max"] - 1),
            behaviors=mix, respawn_delay=d, max_respawns=c)
        total += pop
    log("zombie zones %d, population %d" % (len(D["zones"]), total))


def do_lights():
    """Only the lamps, fires and the weather again (tuning)."""
    if levels.load_level(MAP_PATH):
        yield
    actors.destroy_actors([a for a in actors.get_all_level_actors() if unreal.Name(TAG) in a.tags and str(a.get_folder_path()).split("/")[-1] in ("Lights", "Atmosphere")])
    place_lights(json.load(open(os.path.join(SRC, "fc_level.json"))))
    log("saved: %s" % levels.save_current_level())


def do_map():
    D = json.load(open(os.path.join(SRC, "fc_level.json")))
    if EAL.does_asset_exist(MAP_PATH):
        levels.load_level(MAP_PATH)
        old = [a for a in actors.get_all_level_actors() if unreal.Name(TAG) in a.tags]
        actors.destroy_actors(old)
        log("removed %d generated actors" % len(old))
    else:
        log("new level: %s" % levels.new_level(MAP_PATH, False))
    yield
    place_items(D)
    yield
    place_forest(D)
    yield
    place_play(D)
    place_lights(D)
    yield
    place_zones(D)
    for n in ("SM_FC_House9C2s", "SM_FC_House11C2s") if DST.endswith("/ForestCity") else ():      # the cabins the white houses replace
        for q in ("Meshes/" + n, "Collision/" + n + "_COL"):
            if EAL.does_asset_exist(DST + "/" + q):
                log("old %s deleted: %s" % (n, EAL.delete_asset(DST + "/" + q)))
    log("saved: %s, actors %d" % (levels.save_current_level(), len(actors.get_all_level_actors())))


def do_prune():
    """The level as it is, minus what the plan no longer has (much quicker than building it again)."""
    D = json.load(open(os.path.join(SRC, "fc_level.json")))
    levels.load_level(MAP_PATH)
    yield
    key = lambda n, x, y: (n, round(x / 4), round(y / 4))
    want = set()
    for it in D["items"]:
        for a in (-1, 0, 1):
            for b in (-1, 0, 1):
                want.add((it["mesh"], round(it["x"] / 4) + a, round(it["y"] / 4) + b))
    gone, trees = [], []
    for a in actors.get_all_level_actors():
        label = str(a.get_actor_label())
        if label.startswith("Forest_") and D["forest"].get("SM_FC_" + label[7:]) is not None:
            c, rows = a.get_component_by_class(unreal.HierarchicalInstancedStaticMeshComponent), D["forest"]["SM_FC_" + label[7:]]
            if c and c.get_instance_count() != len(rows):
                trees.append("%s %d -> %d" % (label, c.get_instance_count(), len(rows)))
                c.clear_instances()
                c.add_instances([unreal.Transform(V(r[0], r[1], r[2]), R(r[3], r[4], r[5]), V(r[6], r[6], r[6])) for r in rows], False, True, False)
        elif isinstance(a, unreal.StaticMeshActor) and a.static_mesh_component.static_mesh and str(a.get_folder_path()).endswith("/Blockages"):
            l = a.get_actor_location()
            if key(str(a.static_mesh_component.static_mesh.get_name()), l.x, l.y) not in want:
                gone.append(a)
    log("pruned %d: %s; %s" % (len(gone), sorted(str(a.get_actor_label()) for a in gone), trees))
    actors.destroy_actors(gone)
    log("saved: %s" % levels.save_current_level())


def write_log():
    with open(os.path.join(PROJECT, "Saved", "LE_ForestCity.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(LOG) + "\n")


def jobs():
    if [x for x in STAGES if x not in ("map", "lights")]:
        unreal.EditorLoadingAndSavingUtils.new_blank_map(False)  # nothing on screen that uses what is replaced
        yield
    for s in STAGES:
        yield from globals()["do_" + s]()
        write_log()


JOB = {"it": jobs(), "busy": False, "wait": 0}


def tick(_):
    if JOB["busy"]:  # imports pump the UI
        return
    JOB["wait"] += 1
    if JOB["wait"] % 3:
        return
    JOB["busy"] = True
    end = False
    try:
        next(JOB["it"])
    except StopIteration:
        log("FINISHED %s" % STAGES)
        end = True
    except Exception:
        log("ERROR " + traceback.format_exc())
        end = True
    JOB["busy"] = False
    if end:
        unreal.unregister_slate_post_tick_callback(JOB["h"])
        write_log()


JOB["h"] = unreal.register_slate_post_tick_callback(tick)
