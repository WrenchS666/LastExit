"""
LAST EXIT - imports our own zombies (Unreal Editor Python): SourceArt/Generated/Zombies (made by Tools/zombie) ->
/Game/LastExit/Characters/Zombies/Own, on the skeleton the zombie clips use. Safe to run again. Log: Saved/LE_ZombieImport.txt
"""
import os

import unreal

EAL, MEL, MP = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary, unreal.MaterialProperty
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC, DST = os.path.join(P, "SourceArt", "Generated", "Zombies"), "/Game/LastExit/Characters/Zombies/Own"
OLD = "/Game/LastExit/Characters/Zombies/Mixamo/SK_Warzombie"
NAMES = ("Civil", "Bare", "Patient", "Worker")
OUT = []


def log(m):
    OUT.append(str(m)); unreal.log("[LE Zombies] " + str(m))
    with open(os.path.join(P, "Saved", "LE_ZombieImport.txt"), "w") as f:
        f.write("\n".join(OUT))


def run(tasks):
    TOOLS.import_asset_tasks(tasks)


def task(file, name, options=None):
    t = unreal.AssetImportTask()
    for k, v in (("filename", os.path.join(SRC, file)), ("destination_path", DST), ("destination_name", name), ("replace_existing", True), ("automated", True), ("save", False)):
        t.set_editor_property(k, v)
    if options:
        t.set_editor_property("options", options)
    return t


def node(m, cls, x, y, **props):
    n = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def master(name):
    path = DST + "/" + name
    m = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, DST, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    m.set_editor_property("used_with_skeletal_mesh", True)
    return m


def tex(m, name, asset, kind, y):
    st = {"BC": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "N": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "ORM": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS}[kind]
    return node(m, unreal.MaterialExpressionTextureSampleParameter2D, -900, y, parameter_name=name, texture=EAL.load_asset(DST + "/" + asset), sampler_type=st)


def textured(name, sample, tint_index, vector):
    m = master(name)
    bc, n, orm = tex(m, "BC", sample + "_BC", "BC", -200), tex(m, "N", sample + "_N", "N", 100), tex(m, "ORM", sample + "_ORM", "ORM", 400)
    if vector:
        t = node(m, unreal.MaterialExpressionVectorParameter, -900, -450, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    else:
        t = node(m, unreal.MaterialExpressionScalarParameter, -900, -450, parameter_name="Tint", default_value=1.0)
    t.set_editor_property("use_custom_primitive_data", True)
    t.set_editor_property("primitive_data_index", tint_index)
    mul = node(m, unreal.MaterialExpressionMultiply, -500, -250)
    MEL.connect_material_expressions(bc, "RGB", mul, "A")
    MEL.connect_material_expressions(t, "", mul, "B")
    MEL.connect_material_property(mul, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(n, "RGB", MP.MP_NORMAL)
    MEL.connect_material_property(orm, "R", MP.MP_AMBIENT_OCCLUSION)
    MEL.connect_material_property(orm, "G", MP.MP_ROUGHNESS)
    return m, bc


def materials():
    skin, _ = textured("M_Z_Skin", "T_ZCivil_Skin", 0, False)
    MEL.recompile_material(skin)
    cloth, bc = textured("M_Z_Cloth", "T_ZCivil_Cloth", 1, True)
    cloth.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    cloth.set_editor_property("two_sided", True)
    cloth.set_editor_property("opacity_mask_clip_value", 0.4)
    MEL.connect_material_property(bc, "A", MP.MP_OPACITY_MASK)
    MEL.recompile_material(cloth)
    bits = master("M_Z_Bits")
    b = tex(bits, "BC", "T_Z_Bits_BC", "BC", 0)
    MEL.connect_material_property(b, "RGB", MP.MP_BASE_COLOR)
    r = node(bits, unreal.MaterialExpressionConstant, -500, 200, r=0.18)
    MEL.connect_material_property(r, "", MP.MP_ROUGHNESS)
    g = node(bits, unreal.MaterialExpressionConstant, -900, 320, r=0.012)
    e = node(bits, unreal.MaterialExpressionMultiply, -500, 320)
    MEL.connect_material_expressions(b, "RGB", e, "A")
    MEL.connect_material_expressions(g, "", e, "B")
    MEL.connect_material_property(e, "", MP.MP_EMISSIVE_COLOR)
    MEL.recompile_material(bits)
    out = {}
    for n in NAMES:
        for kind, parent in (("Skin", skin), ("Cloth", cloth)):
            nm = "MI_Z%s_%s" % (n, kind)
            path = DST + "/" + nm
            mi = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(nm, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            MEL.set_material_instance_parent(mi, parent)
            for t in ("BC", "N", "ORM"):
                MEL.set_material_instance_texture_parameter_value(mi, t, EAL.load_asset("%s/T_Z%s_%s_%s" % (DST, n, kind, t)))
            MEL.update_material_instance(mi)
            out[n, kind] = mi
    out["Bits"] = bits
    return out


def pose_of(mesh):
    a = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, -5000))
    c = a.skeletal_mesh_component
    c.set_skeletal_mesh_asset(mesh)
    r = {}
    for i in range(c.get_num_bones()):
        n = c.get_bone_name(i)
        t = c.get_socket_transform(n, unreal.RelativeTransformSpace.RTS_COMPONENT)
        r[str(n)] = (t.translation, t.rotation)
    unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(a)
    return r


def main():
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX false")
    old = EAL.load_asset(OLD)
    skeleton = old.get_editor_property("skeleton")
    body = EAL.load_asset(DST + "/PA_Zombie") if EAL.does_asset_exist(DST + "/PA_Zombie") else old.get_editor_property("physics_asset")  # Tools/build_zombie_physics.py
    pngs = sorted(f for f in os.listdir(SRC) if f.endswith(".png"))
    for i in range(0, len(pngs), 3):
        run([task(f, f[:-4]) for f in pngs[i:i + 3]])
        yield
    for f in pngs:
        t = EAL.load_asset(DST + "/" + f[:-4])
        kind = f[:-4].split("_")[-1]
        t.set_editor_property("srgb", kind == "BC")
        t.set_editor_property("compression_settings", {"BC": unreal.TextureCompressionSettings.TC_DEFAULT, "N": unreal.TextureCompressionSettings.TC_NORMALMAP, "ORM": unreal.TextureCompressionSettings.TC_MASKS}[kind])
    log("textures %d" % len(pngs))
    mats = materials()
    log("materials")
    yield
    ref = pose_of(old)
    for n in NAMES:
        o = unreal.FbxImportUI()
        for k, v in (("import_mesh", True), ("import_as_skeletal", True), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH), ("skeleton", skeleton),
                     ("import_materials", False), ("import_textures", False), ("import_animations", False), ("create_physics_asset", False), ("physics_asset", body)):
            o.set_editor_property(k, v)
        d = o.get_editor_property("skeletal_mesh_import_data")
        for k, v in (("update_skeleton_reference_pose", False), ("use_t0_as_ref_pose", False), ("import_morph_targets", False), ("preserve_smoothing_groups", True),
                     ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)):
            d.set_editor_property(k, v)
        run([task("SK_Z_%s.fbx" % n, "SK_Z_" + n, o)])
        mesh = EAL.load_asset(DST + "/SK_Z_" + n)
        if not mesh:
            log("%s: NOT IMPORTED" % n)
            continue
        slots = mesh.get_editor_property("materials")
        new = []
        for i, s in enumerate(slots):
            nm = str(s.get_editor_property("material_slot_name")) + str(s.get_editor_property("imported_material_slot_name"))
            m = mats["Bits"] if "Bits" in nm else mats[n, "Cloth" if "Cloth" in nm else "Skin"]
            s.set_editor_property("material_interface", m)
            new.append(s)
        mesh.set_editor_property("materials", new)
        mesh.set_editor_property("physics_asset", body)
        p = pose_of(mesh)
        both = [b for b in ref if b in p]
        worst = max(((p[b][0] - ref[b][0]).length(), b) for b in both)
        turn = max((abs(p[b][1].angular_distance(ref[b][1])) if hasattr(p[b][1], "angular_distance") else 0.0, b) for b in both)
        ok = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).regenerate_lod(mesh, 4, True, False)
        b = mesh.get_bounds()
        log("%s: slots %s, skeleton %s, bones %d of %d (missing %s), furthest bone %.2f cm %s, turned %.3f rad %s, half height %.1f, LODs %s" % (
            n, [str(s.get_editor_property("material_slot_name")) for s in new], mesh.get_editor_property("skeleton").get_name(), len(p), len(ref), [x for x in ref if x not in p][:4],
            worst[0], worst[1], turn[0], turn[1], b.box_extent.z, ok))
        yield
    EAL.save_directory(DST, True, True)
    log("DONE")


def start():
    """A little per frame: a long blocking import starves the graphics driver."""
    steps, state = main(), {"wait": 0, "busy": False}

    def tick(dt):
        state["wait"] += 1
        if state["wait"] % 6 or state["busy"]:  # the import's progress bar ticks Slate too
            return
        if unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).is_in_play_in_editor():
            return  # nothing can be imported while somebody plays
        state["busy"] = True
        try:
            next(steps)
            state["busy"] = False
        except StopIteration:
            unreal.unregister_slate_post_tick_callback(state["h"])
        except Exception as exc:
            import traceback
            log("FAILED " + traceback.format_exc())
            unreal.unregister_slate_post_tick_callback(state["h"])
    state["h"] = unreal.register_slate_post_tick_callback(tick)


start()
