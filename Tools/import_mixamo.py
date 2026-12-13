"""
LAST EXIT - imports the Mixamo characters and animations (Unreal Editor Python).

    py "<ProjectDir>/Tools/import_mixamo.py"

Source files (downloaded from mixamo.com by the project owner, Adobe account, Mixamo terms: free for games, raw FBX files
are not redistributed and are not committed to Git): the folder in LE_MIXAMO_DIR (default: the user's Downloads).
    Warzombie F Pedroso.fbx           zombie character (T-pose, with skin)
    Scary Zombie Pack.zip             12 zombie animations (no skin)
    Zombie Walk.fbx, Zombie Run.fbx   in-place walk / run (no skin)
    Standing React Small From Front/Back/Left/Right.fbx   directional hit reactions (no skin, downloaded on the
                                                          Warzombie character so Mixamo retargets them to it)
    Standing React Large From Front/Back.fbx              optional heavy hit reactions
    Zombie Reaction Hit.fbx / Standing React Small From Headshot.fbx   optional
    Ch35_nonPBR.fbx                   "Gas Mask" survivor: the player character

Creates
    /Game/LastExit/Characters/Zombies/Mixamo/SK_Warzombie (+ skeleton, materials, textures)
    /Game/LastExit/Characters/Zombies/Mixamo/Anims/A_Zombie_*         (on the zombie skeleton)
    /Game/LastExit/Characters/Player/Mixamo/SK_GasMask (+ skeleton, materials, textures)
    /Game/LastExit/Characters/Player/Mixamo/IK_GasMask                 IK Rig, auto retarget chains
    /Game/LastExit/Characters/Player/Mixamo/RTG_UEFN_to_GasMask        IK Retargeter: GASP driver (UEFN) -> Gas Mask
Results: Saved/LE_MixamoImport.txt. Existing assets are kept (delete them to re-import).
"""

import os
import zipfile

import unreal

EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SRC = os.environ.get("LE_MIXAMO_DIR", os.path.join(os.path.expanduser("~"), "Downloads"))
WORK = os.path.join(unreal.Paths.project_saved_dir(), "MixamoImport")

ZOMBIE_DIR = "/Game/LastExit/Characters/Zombies/Mixamo"
PLAYER_DIR = "/Game/LastExit/Characters/Player/Mixamo"
UEFN_TO_MANNY = "/Game/Characters/UE5_Mannequins/Rigs/RTG_UEFN_to_UE5_Mannequin"

# Zombie animation files -> asset names (the names ALEZombieCharacter expects).
ZOMBIE_ANIMS = {
    "zombie idle.fbx": "A_Zombie_Idle",
    "zombie walk.fbx": "A_Zombie_Walk",
    "zombie run.fbx": "A_Zombie_Run",
    "zombie attack.fbx": "A_Zombie_Attack",
    "zombie neck bite.fbx": "A_Zombie_Neck_Bite",
    "zombie biting.fbx": "A_Zombie_Biting",
    "zombie biting (2).fbx": "A_Zombie_Biting_2",
    "zombie death.fbx": "A_Zombie_Death",
    "zombie dying.fbx": "A_Zombie_Dying",
    "zombie scream.fbx": "A_Zombie_Scream",
    "zombie crawl.fbx": "A_Zombie_Crawl",
    "running crawl.fbx": "A_Zombie_Running_Crawl",
    "Zombie Walk.fbx": "A_Zombie_Walk_InPlace",
    "Zombie Run.fbx": "A_Zombie_Run_InPlace",
    "Zombie Reaction Hit.fbx": "A_Zombie_Reaction_Hit",
    # Hit reactions (ALEZombieCharacter::HitAnims / HeavyHitAnims / HeadHitAnim). Missing ones are skipped: the
    # procedural flinch covers every direction without them.
    "Standing React Small From Front.fbx": "A_Zombie_Hit_Front",
    "Standing React Small From Back.fbx": "A_Zombie_Hit_Back",
    "Standing React Small From Left.fbx": "A_Zombie_Hit_Left",
    "Standing React Small From Right.fbx": "A_Zombie_Hit_Right",
    "Standing React Large From Front.fbx": "A_Zombie_Hit_Heavy_Front",
    "Standing React Large From Back.fbx": "A_Zombie_Hit_Heavy_Back",
    "Standing React Small From Headshot.fbx": "A_Zombie_Hit_Head",
}

REPORT = []


def log(msg):
    REPORT.append(str(msg))
    unreal.log("Mixamo import: " + str(msg))


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def use_legacy_fbx():
    # The FbxImportUI options below belong to the legacy FBX importer; turn Interchange's FBX path off for this run.
    unreal.SystemLibrary.execute_console_command(editor_world(), "Interchange.FeatureFlags.Import.FBX false")


def import_fbx(path, dest_dir, name, skeleton=None, mesh=True):
    asset_path = dest_dir + "/" + name
    if EAL.does_asset_exist(asset_path):
        log("kept existing " + asset_path)
        return EAL.load_asset(asset_path)
    if not os.path.exists(path):
        log("MISSING source " + path)
        return None
    ui = unreal.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type", False)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("import_mesh", mesh)
    ui.set_editor_property("import_materials", mesh)
    ui.set_editor_property("import_textures", mesh)
    ui.set_editor_property("import_animations", not mesh)
    ui.set_editor_property("create_physics_asset", mesh)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH if mesh else unreal.FBXImportType.FBXIT_ANIMATION)
    if skeleton is not None:
        ui.set_editor_property("skeleton", skeleton)
    smd = ui.get_editor_property("skeletal_mesh_import_data")
    smd.set_editor_property("import_morph_targets", False)
    if not mesh:
        ad = ui.get_editor_property("anim_sequence_import_data")
        ad.set_editor_property("import_bone_tracks", True)
        ad.set_editor_property("remove_redundant_keys", False)
        ad.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", dest_dir)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    TOOLS.import_asset_tasks([task])
    imported = [p for p in task.get_editor_property("imported_object_paths")]
    log("imported %s -> %s" % (os.path.basename(path), ", ".join(imported) if imported else "NOTHING"))
    for p in imported:
        obj = EAL.load_asset(p)
        if mesh and isinstance(obj, unreal.SkeletalMesh):
            return obj
        if not mesh and isinstance(obj, unreal.AnimSequence):
            return obj
    return EAL.load_asset(asset_path) if EAL.does_asset_exist(asset_path) else None


def describe_mesh(mesh):
    skel = mesh.get_editor_property("skeleton")
    bounds = mesh.get_bounds()
    log("  %s: skeleton %s, bounds extent %s, origin %s" % (mesh.get_name(), skel.get_name() if skel else None,
                                                           bounds.box_extent, bounds.origin))


def make_ik_rig(mesh, dest_dir, name):
    path = dest_dir + "/" + name
    if EAL.does_asset_exist(path):
        log("kept existing " + path)
        return EAL.load_asset(path)
    rig = TOOLS.create_asset(name, dest_dir, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ctrl = unreal.IKRigController.get_controller(rig)
    ctrl.set_skeletal_mesh(mesh)
    ok = False
    for fn in ("apply_auto_generated_retarget_definition", "apply_auto_characterization"):
        if hasattr(ctrl, fn):
            try:
                getattr(ctrl, fn)()
                ok = True
                log("  IK rig: %s()" % fn)
                break
            except Exception as exc:
                log("  IK rig: %s failed: %r" % (fn, exc))
    if hasattr(ctrl, "apply_auto_fbik"):
        try:
            ctrl.apply_auto_fbik()
        except Exception as exc:
            log("  IK rig: apply_auto_fbik failed: %r" % (exc,))
    try:
        chains = [c.get_editor_property("chain_name") for c in ctrl.get_retarget_chains()]
        log("  IK rig chains: %s; retarget root %s" % (", ".join(str(c) for c in chains), ctrl.get_retarget_root()))
    except Exception as exc:
        log("  IK rig chains: %r" % (exc,))
    if not ok:
        log("  WARNING: no auto retarget definition API found")
    EAL.save_asset(path)
    return rig


def make_retargeter(source_rig, target_rig, dest_dir, name):
    path = dest_dir + "/" + name
    if EAL.does_asset_exist(path):
        log("kept existing " + path)
        return EAL.load_asset(path)
    rtg = TOOLS.create_asset(name, dest_dir, unreal.IKRetargeter, unreal.IKRetargetFactory())
    ctrl = unreal.IKRetargeterController.get_controller(rtg)
    SOURCE = unreal.RetargetSourceOrTarget.SOURCE
    TARGET = unreal.RetargetSourceOrTarget.TARGET
    ctrl.set_ik_rig(SOURCE, source_rig)
    ctrl.set_ik_rig(TARGET, target_rig)
    # UE 5.6+: the retargeter is a stack of ops; add the default stack and point it at the rigs.
    for fn, args in (("add_default_ops", ()), ("assign_ik_rig_to_all_ops", (SOURCE, source_rig)), ("assign_ik_rig_to_all_ops", (TARGET, target_rig))):
        if hasattr(ctrl, fn):
            try:
                getattr(ctrl, fn)(*args)
                log("  retargeter: %s" % fn)
            except Exception as exc:
                log("  retargeter: %s failed: %r" % (fn, exc))
    for call in (lambda: ctrl.auto_map_chains(unreal.AutoMapChainType.FUZZY, True),
                 lambda: ctrl.auto_map_chains(unreal.AutoMapChainType.FUZZY, True, None)):
        try:
            call()
            log("  retargeter: chains auto-mapped")
            break
        except Exception as exc:
            log("  retargeter: auto_map_chains: %r" % (exc,))
    # Align the target's retarget pose (Mixamo T-pose) to the source pose (UEFN A-pose) bone by bone.
    for fn, args in (("auto_align_all_bones", (TARGET,)), ("auto_align_all_bones", (TARGET, unreal.RetargetAutoAlignMethod.CHAIN_TO_CHAIN))):
        if hasattr(ctrl, fn):
            try:
                getattr(ctrl, fn)(*args)
                log("  retargeter: target pose auto-aligned")
                break
            except Exception as exc:
                log("  retargeter: %s failed: %r" % (fn, exc))
    EAL.save_asset(path)
    return rtg


def save_all():
    # The FBX import creates the skeleton, physics asset, materials and textures as extra packages: save every new one.
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    for d in (ZOMBIE_DIR, PLAYER_DIR):
        if EAL.does_directory_exist(d):
            EAL.save_directory(d, only_if_is_dirty=False, recursive=True)


def main():
    log("source folder: " + SRC)
    if os.environ.get("LE_MIXAMO_REIMPORT", "") == "1" or os.path.exists(os.path.join(unreal.Paths.project_saved_dir(), "LE_MixamoReimport.flag")):
        content = os.path.join(unreal.Paths.project_content_dir())
        for d in (ZOMBIE_DIR, PLAYER_DIR):
            disk = os.path.join(content, *d.replace("/Game/", "").split("/"))
            for asset in (EAL.list_assets(d, recursive=True) if EAL.does_directory_exist(d) else []):
                try:
                    EAL.delete_asset(asset.split(".")[0])
                except Exception as exc:
                    log("re-import: delete_asset %s: %r" % (asset, exc))
            removed = 0
            for root, _, files in os.walk(disk):
                for f in files:
                    if f.endswith(".uasset"):
                        try:
                            os.remove(os.path.join(root, f))
                            removed += 1
                        except OSError as exc:
                            log("re-import: could not remove %s: %r" % (f, exc))
            log("re-import: cleared %s (%d files removed from disk)" % (d, removed))
        unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([ZOMBIE_DIR, PLAYER_DIR], True)
        flag = os.path.join(unreal.Paths.project_saved_dir(), "LE_MixamoReimport.flag")
        if os.path.exists(flag):
            os.remove(flag)
    os.makedirs(WORK, exist_ok=True)
    use_legacy_fbx()

    # ---- Zombie ----
    zombie = import_fbx(os.path.join(SRC, "Warzombie F Pedroso.fbx"), ZOMBIE_DIR, "SK_Warzombie")
    if zombie:
        describe_mesh(zombie)
        skel = zombie.get_editor_property("skeleton")
        pack = os.path.join(SRC, "Scary Zombie Pack.zip")
        if os.path.exists(pack):
            with zipfile.ZipFile(pack) as z:
                z.extractall(WORK)
        for file_name, asset in ZOMBIE_ANIMS.items():
            src = os.path.join(SRC, file_name)
            if not os.path.exists(src):
                src = os.path.join(WORK, file_name)
            if not os.path.exists(src):
                log("skip %s (not downloaded)" % file_name)
                continue
            anim = import_fbx(src, ZOMBIE_DIR + "/Anims", asset, skeleton=skel, mesh=False)
            if anim:
                log("  %s: %.2fs" % (asset, anim.get_play_length()))

    # ---- Player character ----
    gas = import_fbx(os.path.join(SRC, "Ch35_nonPBR.fbx"), PLAYER_DIR, "SK_GasMask")
    if gas:
        describe_mesh(gas)
        rig = make_ik_rig(gas, PLAYER_DIR, "IK_GasMask")
        manny_rtg = EAL.load_asset(UEFN_TO_MANNY)
        source_rig = None
        if manny_rtg:
            try:
                source_rig = unreal.IKRetargeterController.get_controller(manny_rtg).get_ik_rig(unreal.RetargetSourceOrTarget.SOURCE)
            except Exception as exc:
                log("source IK rig from %s: %r" % (UEFN_TO_MANNY, exc))
        log("source (UEFN) IK rig: %s" % (source_rig.get_path_name() if source_rig else None))
        if rig and source_rig:
            make_retargeter(source_rig, rig, PLAYER_DIR, "RTG_UEFN_to_GasMask")

    unreal.SystemLibrary.execute_console_command(editor_world(), "Interchange.FeatureFlags.Import.FBX true")
    save_all()
    for d in (ZOMBIE_DIR, PLAYER_DIR):
        log("saved assets in %s: %s" % (d, ", ".join(sorted(p.split("/")[-1].split(".")[0] for p in EAL.list_assets(d, recursive=True)))))


try:
    main()
except Exception as exc:
    import traceback
    log("ERROR %r\n%s" % (exc, traceback.format_exc()))
with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_MixamoImport.txt"), "w") as f:
    f.write("\n".join(REPORT) + "\n")
