"""
LAST EXIT - builds the Old Quarter map (Unreal Editor Python).

    STAGES = ["textures", "meshes", "materials", "map"]     (set before exec; default: all)

SourceArt/Generated/OldQuarter (tex, fbx, snd, oq_level.json, oq_height.png; made by the scripts in this folder) ->
/Game/LastExit/Environment/OldQuarter and /Game/LastExit/Maps/L_OldQuarter. Re-running replaces assets in place and only
the actors tagged LE_OQ. Log: Saved/LE_OldQuarter.txt.
"""
import json
import os
import random
import re
import traceback

import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJECT, "SourceArt", "Generated", "OldQuarter")
DST = "/Game/LastExit/Environment/OldQuarter"
MAP_PATH = "/Game/LastExit/Maps/L_OldQuarter"
TAG = "LE_OQ"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
STAGES = globals().get("STAGES", ["textures", "meshes", "materials", "map"])
LOG = []
P = unreal.MaterialProperty
F1, F3, F4 = (getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % i) for i in (1, 3, 4))


def log(m):
    LOG.append(str(m))
    unreal.log("[LE OldQuarter] " + str(m))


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
    d = os.path.join(SRC, "tex")
    files = [(os.path.join(d, f), "Textures", f[:-4]) for f in sorted(os.listdir(d)) if f.endswith(".png")]
    yield
    files.append((os.path.join(SRC, "oq_height.png"), "Textures", "T_OQ_Height"))
    s = os.path.join(SRC, "snd")
    snd = [(os.path.join(s, f), "Sounds", f[:-4]) for f in sorted(os.listdir(s)) if f.endswith(".wav")]
    stamp = os.path.join(SRC, "imported_tex.json")
    seen = json.load(open(stamp)) if os.path.exists(stamp) else {}
    new = [f for f in files + snd if seen.get(f[2]) != os.path.getsize(f[0]) or not EAL.does_asset_exist(DST + "/%s/%s" % (f[1], f[2]))]
    import_files(new)
    with open(stamp, "w") as f:
        json.dump({f[2]: os.path.getsize(f[0]) for f in files + snd}, f)
    files, snd = [f for f in files if f in new], [f for f in snd if f in new]
    C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
    for _, sub, n in files:
        t = load(sub + "/" + n)
        if not t:
            log("texture FAILED " + n)
            continue
        if n.endswith("_N"):
            put(t, compression_settings=C.TC_NORMALMAP, srgb=False, lod_group=G.TEXTUREGROUP_WORLD_NORMAL_MAP)
        elif n.endswith("_ORH"):
            put(t, compression_settings=C.TC_MASKS, srgb=False)
        elif n == "T_OQ_Height":
            put(t, compression_settings=C.TC_VECTOR_DISPLACEMENTMAP, filter=unreal.TextureFilter.TF_NEAREST, srgb=False, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS,
                never_stream=True, address_x=unreal.TextureAddress.TA_CLAMP, address_y=unreal.TextureAddress.TA_CLAMP)
        EAL.save_loaded_asset(t)
    for _, sub, n in snd:
        w = load(sub + "/" + n)
        if w:
            put(w, looping=("Rain" in n or "Generator" in n))
            EAL.save_loaded_asset(w)
    att = (load("Sounds/SA_OQ_Generator") if EAL.does_asset_exist(DST + "/Sounds/SA_OQ_Generator") else None) or TOOLS.create_asset("SA_OQ_Generator", DST + "/Sounds", unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    a = att.get_editor_property("attenuation")
    put(a, falloff_distance=5200.0, attenuation_shape_extents=V(350, 0, 0))
    att.set_editor_property("attenuation", a)
    EAL.save_loaded_asset(att)
    put(load("Sounds/S_Generator"), attenuation_settings=att)
    EAL.save_loaded_asset(load("Sounds/S_Generator"))
    log("textures %d, sounds %d" % (len(files), len(snd)))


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


def do_meshes():
    """A few per editor frame: hundreds in one blocking call brought the GPU driver down."""
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Interchange.FeatureFlags.Import.FBX false")
    d = os.path.join(SRC, "fbx")
    names = sorted([f[:-4] for f in os.listdir(d) if f.endswith(".fbx")], key=lambda n: (not n.endswith("_COL"), n))  # collision first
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
        seen[n] = key
        with open(stamp, "w") as f:
            json.dump(seen, f)
        done += 1
        yield
    b = load("Meshes/SM_OQ_Hospital").get_bounding_box()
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
float2 uv = UV / Tile;
float3 bc = BC.Sample(BCSampler, uv).rgb;
float2 nt = NT.Sample(NTSampler, uv).xy * 2 - 1;
float3 orh = ORH.Sample(ORHSampler, uv).rgb;
float macro = OQ::N(float2(WP.x + WP.y, WP.z + WP.x * 0.6) / 310.0) * 0.65 + OQ::N(float2(WP.x - WP.y, WP.z) / 90.0) * 0.35;
bc *= Tint * (0.86 + 0.26 * macro);
float roof = dot(HM.SampleLevel(HMSampler, (WP.xy + VN.xy * 45.0) / 31000.0 + 0.5, 0).rg, float2(65280.0, 255.0)) / 65535.0 * 4000.0;
float open = saturate((WP.z - roof + 45.0) / 30.0);
float up = VN.z;
float flat = smoothstep(0.90, 0.99, up);
float side = 1 - saturate(abs(up) * 1.6);
float streak = smoothstep(0.35, 0.75, OQ::N(float2((WP.x + WP.y) / 14.0, WP.z / 420.0)) * 0.6 + 0.4 * OQ::N(float2((WP.x + WP.y) / 5.0, WP.z / 300.0)));
float wet = open * lerp(1.0, 0.72 + 0.28 * streak, side) * Wet;
float hollow = OQ::N(WP.xy / 260.0) * 0.65 + OQ::N(WP.xy / 93.0) * 0.35;
float pud = flat * open * Puddles * smoothstep(0.50, 0.60, hollow + (0.5 - orh.b) * 0.42);
bc *= lerp(1.0, Darken, wet);
bc *= lerp(1.0, 0.55, pud);
float rough = lerp(orh.g, orh.g * 0.42, wet);
rough = lerp(rough, 0.035, pud);
nt *= lerp(1.0, 0.65, wet * flat);
float2 ring = 0;
if (flat * open > 0.01) { ring = OQ::Ring(WP.xy / 27.0, T) + OQ::Ring(WP.yx / 19.0 + 5.3, T * 1.17); }
nt = lerp(nt + ring * 0.16 * open * flat, ring * 0.5, pud);
Nrm = normalize(float3(nt, sqrt(saturate(1 - dot(nt, nt))) + 0.001));
AO = lerp(orh.r, 1.0, pud);
if (Debug > 0.5) { return float4(open, saturate(roof / 4000.0), pud, 1); }
return float4(bc, max(rough, 0.03));
"""

GLASS = COMMON + """
float2 p = UV * float2(38, 26);
float2 g = floor(p); float2 f = frac(p) - 0.5;
float2 o = (float2(OQ::H(g), OQ::H(g + 9.1)) - 0.5) * 0.6;
float r = 0.08 + 0.16 * OQ::H(g + 4.4);
float2 d = (f - o) / r; float in01 = saturate(1 - dot(d, d)) * step(0.45, OQ::H(g + 2.2));
Nrm = normalize(float3(d * in01 * 0.9, 1));
float dust = OQ::N(UV * 3.0) * 0.5 + OQ::N(UV * 11.0) * 0.5;
return float4(float3(0.020, 0.024, 0.028) + 0.05 * dust * dust, lerp(0.05, 0.28, dust * dust));
"""

LIT = COMMON + """
float room = OQ::H(floor(OP.xy / 90.0) + floor(OP.z / 100.0));
float folds = 0.72 + 0.28 * sin(UV.x * 62.0 + 2.0 * OQ::N(UV * 4.0));
float gap = smoothstep(0.02, 0.10, abs(frac(UV.x * 0.9) - 0.5));
float fall = 0.55 + 0.45 * OQ::N(UV * 1.3 + room * 9.0);
return lerp(float3(1.0, 0.42, 0.11), float3(1.0, 0.62, 0.30), room) * folds * lerp(1.5, 1.0, gap) * fall * (0.45 + 1.1 * OQ::N(UV * 0.8 + room * 31.0));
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
float2 q = float2(UV.x * 2 - 1, 1 - UV.y);
q.y = UV.y < 0 ? 0 : q.y;
float seed = frac(dot(OP, float3(0.013, 0.017, 0.0)));
float n = OQ::N(float2(q.x * 2.2 + seed * 40, q.y * 2.6 - T * 2.6)) * 0.6 + OQ::N(float2(q.x * 5.0, q.y * 5.5 - T * 4.4 + seed * 9)) * 0.4;
float body = saturate(1 - abs(q.x + (n - 0.5) * 0.6 * q.y) / (0.62 * (1 - q.y) + 0.08));
float m = smoothstep(0.30, 0.95, body * (0.55 + n) * smoothstep(1.0, 0.45, q.y + (0.5 - n) * 0.5));
return lerp(float3(1.0, 0.16, 0.02), float3(1.0, 0.62, 0.20), m) * m * m;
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


def surface(name, prim=None):
    m = Mat(name, two_sided=False)
    ins = {"UV": m.uv(), "Tile": m.scalar("Tile", 2.0), "BC": m.tex("BC", "T_OQ_Plaster_BC", "c"), "NT": m.tex("NT", "T_OQ_Plaster_N", "n"),
           "ORH": m.tex("ORH", "T_OQ_Plaster_ORH", "m"), "HM": m.tex("HM", "T_OQ_Height", "h"), "WP": m.wp(), "VN": m.node("VertexNormalWS"),
           "Tint": m.vector("Tint", (1, 1, 1, 1), prim), "Wet": m.scalar("Wet", 1.0), "Puddles": m.scalar("Puddles", 0.0), "Darken": m.scalar("Darken", 0.6),
           "T": m.node("Time"), "Debug": m.scalar("Debug", 0.0)}
    c = m.custom(SURFACE, F4, ins, (("Nrm", F3), ("AO", F1)))
    m.out(m.mask(c, "rgb"), P.MP_BASE_COLOR)
    m.out(m.mask(c, "a"), P.MP_ROUGHNESS)
    m.out(c, P.MP_NORMAL, "Nrm")
    m.out(c, P.MP_AMBIENT_OCCLUSION, "AO")
    m.out(m.scalar("Metallic", 0.0), P.MP_METALLIC)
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
    "Wall": ("Plaster", 4.0, (1, 1, 1), 0.55, 0, 0, "Tint0"), "Brick": ("Brick", 2.1, (0.95, 0.95, 0.95), 0.5, 0, 0, ""),
    "Stone": ("Stone", 2.0, (0.8, 0.8, 0.8), 0.55, 0.4, 0, ""), "Concrete": ("Concrete", 3.0, (0.8, 0.8, 0.8), 0.55, 0.8, 0, ""),
    "Trim": ("Concrete", 2.0, (1.0, 0.96, 0.88), 0.6, 0, 0, ""), "RoofTile": ("RoofTile", 2.0, (0.85, 0.85, 0.85), 0.5, 0, 0, ""),
    "Metal": ("PaintedMetal", 2.0, (1, 1, 1), 0.8, 0.2, 0.0, "Tint4"), "Rust": ("Rust", 1.5, (0.9, 0.9, 0.9), 0.65, 0.2, 0.35, ""),
    "Wood": ("Wood", 1.6, (0.85, 0.85, 0.85), 0.5, 0, 0, ""), "Paint": ("PaintedMetal", 2.4, (0.55, 0.55, 0.52), 0.8, 0, 0, ""),
    "FloorTile": ("FloorTile", 1.6, (0.8, 0.8, 0.8), 0.7, 0.6, 0, ""), "InteriorWall": ("InteriorWall", 3.0, (0.8, 0.8, 0.8), 0.7, 0, 0, ""),
    "Pavement": ("Pavement", 2.4, (0.8, 0.8, 0.8), 0.55, 0.75, 0, ""), "Cobble": ("Cobble", 2.0, (0.85, 0.85, 0.85), 0.5, 1.0, 0, ""),
    "Asphalt": ("Asphalt", 4.0, (0.9, 0.9, 0.9), 0.5, 1.0, 0, ""),
}
WALLS = [(0.62, 0.47, 0.27), (0.44, 0.24, 0.17), (0.50, 0.50, 0.46), (0.30, 0.38, 0.38), (0.60, 0.52, 0.40), (0.38, 0.42, 0.31), (0.55, 0.33, 0.24), (0.36, 0.36, 0.40)]
METALS = [(0.17, 0.24, 0.22), (0.27, 0.27, 0.26), (0.13, 0.20, 0.31), (0.33, 0.10, 0.07), (0.36, 0.34, 0.29), (0.10, 0.23, 0.16), (0.21, 0.21, 0.24), (0.33, 0.25, 0.11)]


def do_materials():
    for n in ("", "Tint0", "Tint4"):
        yield
        surface("M_OQ_Surface" + n, int(n[4:]) if n else None)
    for slot, (tex, tile, tint, dark, pud, metal, master) in SURFACES.items():
        path = DST + "/Materials/MI_OQ_" + slot
        mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset("MI_OQ_" + slot, DST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, load("Materials/M_OQ_Surface" + master))
        for p, s in (("BC", "BC"), ("NT", "N"), ("ORH", "ORH")):
            MEL.set_material_instance_texture_parameter_value(mi, p, load("Textures/T_OQ_%s_%s" % (tex, s)))
        for p, v in (("Tile", tile), ("Darken", dark), ("Puddles", pud), ("Metallic", metal)):
            MEL.set_material_instance_scalar_parameter_value(mi, p, float(v))
        if not master:
            MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        EAL.save_loaded_asset(mi)

    yield
    m = Mat("M_OQ_Glass")
    c = m.custom(GLASS, F4, {"UV": m.uv()}, (("Nrm", F3),))
    m.out(m.mask(c, "rgb"), P.MP_BASE_COLOR)
    m.out(m.mask(c, "a"), P.MP_ROUGHNESS)
    m.out(c, P.MP_NORMAL, "Nrm")
    m.out(m.const(0.9), P.MP_SPECULAR)
    m.done()
    m = Mat("M_OQ_GlassLit")
    c = m.custom(LIT, F3, {"UV": m.uv(), "OP": m.node("ObjectPositionWS")})
    m.out(m.mul(c, m.scalar("Power", 0.27)), P.MP_EMISSIVE_COLOR)
    m.out(m.const(0.1), P.MP_ROUGHNESS)
    m.out(m.vector("Colour", (0.02, 0.02, 0.02, 1)), P.MP_BASE_COLOR)
    m.done()
    for name, glow in (("M_OQ_Sign", 0.0), ("M_OQ_SignLit", 2.2)):
        m = Mat(name)
        t = m.node("TextureSampleParameter2D", parameter_name="Atlas", texture=load("Textures/T_OQ_SignAtlas_BC"))
        m.out(m.mul(t, m.const(0.75)), P.MP_BASE_COLOR)
        m.out(m.const(0.22), P.MP_ROUGHNESS)
        if glow:
            m.out(m.mul(t, m.scalar("Power", glow)), P.MP_EMISSIVE_COLOR)
        m.done()
    simple("M_OQ_Dark", (0.012, 0.012, 0.012), 0.7)
    simple("M_OQ_Fabric", (0.16, 0.045, 0.035), 0.55, two_sided=True)
    simple("M_OQ_Lamp", (0.2, 0.2, 0.2), 0.3, ((1.0, 0.60, 0.27), 40.0))

    fx = dict(blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
    yield
    m = Mat("M_OQ_Rain", translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL, **fx)
    rnd = {"R1": m.uv(1), "R2": m.uv(2), "UV": m.uv(0), "T": m.node("Time")}
    m.out(m.custom(RAIN_WPO, F3, dict(rnd, Cam=m.node("CameraPositionWS"), WP=m.wp0(), HM=m.tex("HM", "T_OQ_Height", "h"), Wind=m.vector("Wind", (210, 120, 0, 0)))), P.MP_WORLD_POSITION_OFFSET)
    m.out(m.vector("Colour", (0.75, 0.82, 0.9, 1)), P.MP_BASE_COLOR)
    m.out(m.mul(m.custom("return (1 - abs(2 * UV.x - 1)) * sin(3.14159 * saturate(UV.y));", F1, {"UV": m.uv(0)}), m.scalar("Opacity", 0.42)), P.MP_OPACITY)
    m.done()
    m = Mat("M_OQ_Splash", translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL, **fx)
    rnd = {"R1": m.uv(1), "R2": m.uv(2), "UV": m.uv(0), "T": m.node("Time")}
    m.out(m.custom(SPLASH_WPO, F3, dict(rnd, Cam=m.node("CameraPositionWS"), WP=m.wp0(), HM=m.tex("HM", "T_OQ_Height", "h"))), P.MP_WORLD_POSITION_OFFSET)
    m.out(m.vector("Colour", (0.8, 0.87, 0.95, 1)), P.MP_BASE_COLOR)
    m.out(m.custom(SPLASH_OPACITY, F1, {k: rnd[k] for k in ("R2", "UV", "T")}), P.MP_OPACITY)
    m.done()
    m = Mat("M_OQ_Flame", blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_UNLIT)
    m.out(m.mul(m.custom(FLAME, F3, {"UV": m.uv(), "T": m.node("Time"), "OP": m.node("ObjectPositionWS")}), m.scalar("Power", 14.0)), P.MP_EMISSIVE_COLOR)
    m.done()
    log("materials done")
    assign()


def slot_material(slot):
    slot = slot.split(".")[0]
    if slot in SURFACES:
        return load("Materials/MI_OQ_" + slot)
    return load("Materials/M_OQ_" + slot) if EAL.does_asset_exist(DST + "/Materials/M_OQ_" + slot) else None


def assign():
    fx = {"SM_OQ_RainCards": "M_OQ_Rain", "SM_OQ_SplashCards": "M_OQ_Splash", "SM_OQ_Flame": "M_OQ_Flame"}
    missing = set()
    for path in EAL.list_assets(DST + "/Meshes", False):
        m = EAL.load_asset(path)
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
        a = finish(actors.spawn_actor_from_object(m, V(it["x"], it["y"], it["z"]), R(it["yaw"])), it["mesh"][6:], "OldQuarter/" + it["folder"], *it["tags"])
        c = a.static_mesh_component
        t = (it["tint"] or 0) % 8
        c.set_default_custom_primitive_data_vector4(0, unreal.Vector4(*(WALLS[t] + (1.0,))))
        c.set_default_custom_primitive_data_vector4(4, unreal.Vector4(*(METALS[t] + (1.0,))))
        o, e = a.get_actor_bounds(False)
        size = max(e.x, e.y, e.z)
        if size < 90:
            put(c, ld_max_draw_distance=6000.0)
        elif size < 220:
            put(c, ld_max_draw_distance=11000.0)
        if size < 60:
            put(c, cast_shadow=size > 30, affect_distance_field_lighting=False)
        n["ok"] = n.get("ok", 0) + 1
    log("items %s" % n)


def place_play(D):
    glass = EAL.load_asset("/Game/LastExit/Environment/Gym/M_LE_Glass")
    rust = load("Materials/MI_OQ_Rust")
    for i, (x, y, z, yaw, h) in enumerate(D["ladders"]):
        a = spawn(unreal.LELadder, "Ladder_%d" % i, "OldQuarter/Ladders", V(x, y, z), R(yaw))
        a.set_editor_property("height", float(h))
        for c in ("rail_left", "rail_right", "rungs"):
            a.get_editor_property(c).set_material(0, rust)
    for i, (x, y, z, yaw, w, h) in enumerate(D["glass"]):
        a = spawn(unreal.LEBreakableGlass, "Glass_%d" % i, "OldQuarter/Glass", V(x, y, z), R(yaw))
        a.set_actor_scale3d(V(w / 100.0, 0.02, h / 100.0))
        a.get_editor_property("pane").set_material(0, glass)
    k = {}
    for s in D["spawns"]:
        k[s["team"]] = k.get(s["team"], 0) + 1
        a = spawn(unreal.LETeamSpawnPoint, "TeamSpawn_T%d_%d" % (s["team"] + 1, k[s["team"]]), "OldQuarter/Spawns", V(s["x"], s["y"], s["z"]), R(s["yaw"]))
        a.set_editor_property("team_id", s["team"])
    gates = []
    for i, g in enumerate(D["gates"]):
        a = spawn(unreal.LEMechanism, "Gate_%d" % i, "OldQuarter/Exit", V(g["x"], g["y"], g["z"]), R(g["yaw"]), "NoParkour")
        b = a.get_editor_property("body")
        b.set_static_mesh(load("Meshes/" + g["mesh"]))
        b.set_relative_scale3d(V(1, 1, 1))
        b.set_relative_location(V(), False, False)
        put(a, end_offset=V(0, 0, g["up"]), travel_time=7.0, start_at_end=False)
        gates.append(a)
    for s in D["stations"]:
        a = spawn(unreal.LEPowerStation, "Generator_" + s["name"], "OldQuarter/Exit", V(s["x"], s["y"], s["z"] + 55), R(s["yaw"]))
        put(a, gates=gates, engine_sound=load("Sounds/S_Generator"))
        a.get_editor_property("post").set_material(0, rust)
    e = D["extraction"]
    a = spawn(unreal.LEExtractionZone, "Extraction_HospitalRoof", "OldQuarter/Exit", V(e["x"], e["y"], e["z"]))
    for c in a.get_components_by_class(unreal.StaticMeshComponent):
        c.set_visibility(False)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    H = D["half"]
    cube = EAL.load_asset("/Engine/BasicShapes/Cube.Cube")
    for i, (x, y, sx, sy) in enumerate(((0, H - 60, 2 * H, 100), (0, 60 - H, 2 * H, 100), (H - 60, 0, 100, 2 * H), (60 - H, 0, 100, 2 * H))):
        b = finish(actors.spawn_actor_from_object(cube, V(x, y, 2600), R()), "Border_%d" % i, "OldQuarter/Border", "NoParkour")
        b.set_actor_scale3d(V(sx / 100.0, sy / 100.0, 60))
        put(b.static_mesh_component, cast_shadow=False, visible=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False)
        b.set_actor_hidden_in_game(True)
    nav = spawn(unreal.NavMeshBoundsVolume, "NavMeshBounds", "OldQuarter", V(0, 0, 1700))
    nav.set_actor_scale3d(V(H / 100.0, H / 100.0, 19.0))
    log("ladders %d, glass %d, spawns %s, gates %d, stations %d" % (len(D["ladders"]), len(D["glass"]), k, len(gates), len(D["stations"])))


def place_lights(D):
    rnd = random.Random(12)
    for i, l in enumerate(D["lamps"]):
        cls = unreal.LEFlickerSpot if l["flicker"] else unreal.SpotLight
        a = spawn(cls, "Lamp_%s_%d" % (l["kind"], i), "OldQuarter/Lights", V(l["x"], l["y"], l["z"]), R(pitch=-90))
        c = comp(a, unreal.SpotLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        post = l["kind"] == "post"
        put(c, intensity_units=unreal.LightUnits.CANDELAS, intensity=95.0 if post else 60.0, attenuation_radius=1500.0 if post else 1100.0,
            outer_cone_angle=76.0, inner_cone_angle=30.0, source_radius=8.0, cast_shadows=post, volumetric_scattering_intensity=1.6,
            light_color=unreal.Color(r=255, g=176, b=92, a=255) if l["warm"] else unreal.Color(r=196, g=222, b=255, a=255),
            max_draw_distance=9000.0, max_distance_fade_range=1500.0)
    for i, (x, y, z) in enumerate(D["fires"]):
        a = spawn(unreal.LEFireLight, "Fire_%d" % i, "OldQuarter/Lights", V(x, y, z + 55))
        c = comp(a, unreal.PointLightComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        put(c, intensity_units=unreal.LightUnits.CANDELAS, intensity=26.0, attenuation_radius=1000.0, source_radius=14.0, cast_shadows=False,
            volumetric_scattering_intensity=1.5, light_color=unreal.Color(r=255, g=122, b=40, a=255), max_draw_distance=8000.0, max_distance_fade_range=1500.0)
        f = finish(actors.spawn_actor_from_object(load("Meshes/SM_OQ_Flame"), V(x, y, z - 22), R(rnd.uniform(0, 90))), "Flame_%d" % i, "OldQuarter/Lights")
        put(f.static_mesh_component, cast_shadow=False, ld_max_draw_distance=9000.0, affect_distance_field_lighting=False)
        f.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    F = "OldQuarter/Atmosphere"
    moon = spawn(unreal.DirectionalLight, "Moon", F, V(0, 0, 6000), R(yaw=38, pitch=-47))
    c = comp(moon, unreal.DirectionalLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    put(c, intensity=1.1, light_color=unreal.Color(r=186, g=203, b=230, a=255), atmosphere_sun_light=False, volumetric_scattering_intensity=0.5)
    sky = spawn(unreal.SkyLight, "NightSky", F, V(0, 0, 6000))
    c = comp(sky, unreal.SkyLightComponent)
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    put(c, source_type=unreal.SkyLightSourceType.SLS_SPECIFIED_CUBEMAP, cubemap=EAL.load_asset("/Engine/EngineResources/GrayLightTextureCube") or EAL.load_asset("/Engine/MapTemplates/Sky/DaylightAmbientCubemap"),
        intensity=1.7, light_color=unreal.Color(r=176, g=192, b=214, a=255), real_time_capture=False)
    fog = spawn(unreal.ExponentialHeightFog, "RainFog", F, V(0, 0, 0))
    c = comp(fog, unreal.ExponentialHeightFogComponent)
    put(c, fog_density=0.035, fog_height_falloff=0.08, fog_max_opacity=1.0, fog_inscattering_luminance=unreal.LinearColor(0.040, 0.047, 0.058, 1),
        enable_volumetric_fog=True, volumetric_fog_scattering_distribution=0.35, volumetric_fog_distance=5500.0, volumetric_fog_extinction_scale=1.0,
        volumetric_fog_albedo=unreal.Color(r=205, g=215, b=230, a=255))
    pp = spawn(unreal.PostProcessVolume, "PostProcess", F)
    pp.set_editor_property("unbound", True)
    s = pp.get_editor_property("settings")
    for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM), ("auto_exposure_min_brightness", -1.8), ("auto_exposure_max_brightness", 1.0), ("auto_exposure_bias", 0.0),
                 ("auto_exposure_speed_up", 2.5), ("auto_exposure_speed_down", 1.2),
                 ("color_saturation", unreal.Vector4(0.88, 0.90, 0.94, 1)), ("color_contrast", unreal.Vector4(1.0, 1.0, 1.0, 1)), ("bloom_intensity", 0.55),
                 ("vignette_intensity", 0.5), ("film_grain_intensity", 0.18)):
        put(s, **{"override_" + k: True, k: v})
    pp.set_editor_property("settings", s)
    storm = spawn(unreal.LEStormWeather, "Storm", F)
    storm.get_editor_property("rain").set_static_mesh(load("Meshes/SM_OQ_RainCards"))
    storm.get_editor_property("splashes").set_static_mesh(load("Meshes/SM_OQ_SplashCards"))
    put(storm, rain_outside=load("Sounds/S_Rain_Outside"), rain_inside=load("Sounds/S_Rain_Inside"), thunder=[load("Sounds/S_Thunder_%d" % i) for i in (1, 2, 3)])
    log("sky cubemap %s" % comp(sky, unreal.SkyLightComponent).get_editor_property("cubemap"))
    log("lamps %d, fires %d" % (len(D["lamps"]), len(D["fires"])))


def place_zones(D):
    src = open(os.path.join(PROJECT, "Tools", "place_zombie_zones.py")).read()
    ns = {}
    exec(src[src.index("MIX = {"):src.index("def log(")], ns)  # behaviour mix and respawn tables
    total = 0
    rnd = random.Random(5)
    for i, z in enumerate(D["zones"]):
        pop = sum(rnd.random() < 0.62 for _ in range(z["pop"]))
        a = spawn(unreal.LEZombieSpawnZone, "ZZ_%s_%d" % (z["area"], i), "OldQuarter/ZombieZones/" + z["area"], V(z["x"], z["y"], z["z"]), R(z["yaw"]))
        a.get_editor_property("bounds").set_box_extent(V(z["ex"], z["ey"], 110), False)
        mix = a.get_editor_property("behaviors")
        put(mix, **dict(zip(("wanderer", "idler", "group", "guard", "investigator"), ns["MIX"][z["area"]])))
        d, c = ns["RESPAWN"][z["area"]]
        put(a, area=getattr(unreal.LEZoneArea, re.sub(r"(?<!^)(?=[A-Z])", "_", z["area"]).upper()), initial_population=pop, max_zombies=max(pop, z["max"] - 1),
            behaviors=mix, respawn_delay=d, max_respawns=c)
        total += pop
    log("zombie zones %d, population %d" % (len(D["zones"]), total))


def do_lights():
    """Only the lamps, fires and the weather again (tuning)."""
    if levels.load_level(MAP_PATH):
        yield
    actors.destroy_actors([a for a in actors.get_all_level_actors() if unreal.Name(TAG) in a.tags and str(a.get_folder_path()).split("/")[-1] in ("Lights", "Atmosphere")])
    place_lights(json.load(open(os.path.join(SRC, "oq_level.json"))))
    log("saved: %s" % levels.save_current_level())


def do_map():
    D = json.load(open(os.path.join(SRC, "oq_level.json")))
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
    place_play(D)
    place_lights(D)
    yield
    place_zones(D)
    log("saved: %s, actors %d" % (levels.save_current_level(), len(actors.get_all_level_actors())))


def write_log():
    with open(os.path.join(PROJECT, "Saved", "LE_OldQuarter.txt"), "w", encoding="utf-8") as f:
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
