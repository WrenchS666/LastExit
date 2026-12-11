"""LAST EXIT - animation setup for the GAS parkour abilities (run inside the Unreal Editor, Python console:
    py "<project>/Tools/setup_parkour_animation.py"

Idempotent. It:
  1. Marks SK_Mannequin and SK_UEFN_Mannequin as compatible skeletons, so the Game Animation Sample (GASP)
     traversal/slide/landing animations (UEFN skeleton) play on the SKM_Manny_Simple body.
  2. Turns root motion off (root locked) on the slide and landing sequences: the movement component moves the
     capsule during those actions, so animation root motion would move the character twice.
  3. Creates the slide and landing montages used by ULETraversalAnimSet (/Game/LastExit/Animation/Montages).
  4. Writes a report (Saved/LE_AnimReport.txt) describing every traversal montage: length, root-motion travel,
     motion-warping windows (target, provider, bone, ignore-Z) so the C++ thresholds can be checked against the data.
"""

import unreal

REPORT = []


def log(msg):
    REPORT.append(msg)
    unreal.log("[LE anim setup] " + msg)


UEFN = "/Game/Characters/UEFN_Mannequin"
SKEL_MANNY = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
SKEL_UEFN_MESH = UEFN + "/Meshes/SK_UEFN_Mannequin"
MONTAGE_DIR = "/Game/LastExit/Animation/Montages"

SLIDE = {
    "AM_LE_Slide_Enter": UEFN + "/Animations/Slide/M_Neutral_Slide_KneesOut_Into_Lfoot",
    "AM_LE_Slide_Loop": UEFN + "/Animations/Slide/M_Neutral_Slide_KneesOut_Loop",
    "AM_LE_Slide_Exit": UEFN + "/Animations/Slide/M_Neutral_Slide_KneesOut_Out_Moving_Run",
}
LANDING = {
    "AM_LE_Land_Light_Moving": UEFN + "/Animations/Jump/M_Neutral_Jump_F_Land_Run_Light_Lfoot",
    "AM_LE_Land_Light_Standing": UEFN + "/Animations/Jump/M_Neutral_Jump_F_Land_Stand_Light_Lfoot",
    "AM_LE_Land_Heavy_Moving": UEFN + "/Animations/Jump/M_Neutral_Jump_F_Land_Run_Heavy_Lfoot",
    "AM_LE_Land_Heavy_Standing": UEFN + "/Animations/Jump/M_Neutral_Jump_F_Land_Stand_Heavy_Lfoot",
    "AM_LE_FallRecovery_Roll": UEFN + "/Animations/Jump/M_Neutral_Jump_F_Land_Roll_Lfoot",
    "AM_LE_FallRecovery_Stumble": UEFN + "/Animations/Jump/M_Neutral_Jump_F_Land_Stumble_Lfoot",
}
TRAVERSAL_MONTAGES = [
    UEFN + "/Animations/Traversal/Hurdle/AM_M_Neutral_Traversal_Hurdle_1_0_run_F_Lfoot",
    UEFN + "/Animations/Traversal/Hurdle/AM_M_Neutral_Traversal_Hurdle_1_0_walk_F_Lfoot",
    UEFN + "/Animations/Traversal/Hurdle/AM_M_Neutral_Traversal_Hurdle_1_0_stand_F_V2_Lfoot",
    UEFN + "/Animations/Traversal/Vault/AM_M_Neutral_Traversal_Vault_1_0_run_F_Lfoot",
    UEFN + "/Animations/Traversal/Vault/AM_M_Neutral_Traversal_Vault_1_0_walk_F_Rfoot",
    UEFN + "/Animations/Traversal/Vault/AM_M_Neutral_Traversal_Vault_1_0_stand_F_Lfoot",
    UEFN + "/Animations/Traversal/Mantle/AM_M_Neutral_Traversal_Mantle_1_0_run_F_Lfoot",
    UEFN + "/Animations/Traversal/Mantle/AM_M_Neutral_Traversal_Mantle_1_0_walk_F_Lfoot",
    UEFN + "/Animations/Traversal/Mantle/AM_M_Neutral_Traversal_Mantle_1_0_stand_F_Lfoot",
    UEFN + "/Animations/Traversal/Climb/AM_M_Neutral_Traversal_Climb_Start_2_5_run_F_Lfoot",
    UEFN + "/Animations/Traversal/Climb/AM_M_Neutral_Traversal_Climb_Start_2_5_walk_F_Lfoot",
    UEFN + "/Animations/Traversal/Climb/AM_M_Neutral_Traversal_Climb_Start_2_5_stand_F_Lfoot",
]


def load(path):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if asset is None:
        log("MISSING asset: " + path)
    return asset


def skeleton_of(asset):
    try:
        return asset.get_editor_property("skeleton")
    except Exception:
        return None


def setup_compatible_skeletons():
    manny = load(SKEL_MANNY)
    uefn_mesh = load(SKEL_UEFN_MESH)
    if manny is None or uefn_mesh is None:
        return
    uefn = uefn_mesh if isinstance(uefn_mesh, unreal.Skeleton) else skeleton_of(uefn_mesh)
    if uefn is None:
        log("Could not resolve the UEFN skeleton from " + SKEL_UEFN_MESH)
        return
    for target, other in ((manny, uefn), (uefn, manny)):
        try:
            current = list(target.get_editor_property("compatible_skeletons"))
            names = [str(c.get_path_name()) if hasattr(c, "get_path_name") else str(c) for c in current]
            if other.get_path_name() not in names:
                current.append(other)
                target.set_editor_property("compatible_skeletons", current)
                unreal.EditorAssetLibrary.save_loaded_asset(target)
                log("Compatible skeleton added: %s -> %s" % (target.get_name(), other.get_name()))
            else:
                log("Compatible skeleton already set: %s -> %s" % (target.get_name(), other.get_name()))
        except Exception as e:
            log("FAILED to set compatible skeletons on %s: %s" % (target.get_name(), e))


def lock_root_motion(sequence):
    changed = False
    for prop, value in (("enable_root_motion", False), ("force_root_lock", True)):
        try:
            if sequence.get_editor_property(prop) != value:
                sequence.set_editor_property(prop, value)
                changed = True
        except Exception as e:
            log("Could not set %s on %s: %s" % (prop, sequence.get_name(), e))
    if changed:
        unreal.EditorAssetLibrary.save_loaded_asset(sequence)
    log("Root motion disabled / root locked: " + sequence.get_name())


def create_montage(name, sequence_path, blend_time=None):
    sequence = load(sequence_path)
    if sequence is None:
        return None
    lock_root_motion(sequence)
    path = MONTAGE_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        log("Montage exists: " + path)
        return unreal.EditorAssetLibrary.load_asset(path)
    factory = unreal.AnimMontageFactory()
    factory.set_editor_property("source_animation", sequence)
    skeleton = skeleton_of(sequence)
    if skeleton is not None:
        factory.set_editor_property("target_skeleton", skeleton)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    montage = tools.create_asset(name, MONTAGE_DIR, unreal.AnimMontage, factory)
    if montage is None:
        log("FAILED to create montage " + path)
        return None
    if blend_time is not None:
        for prop in ("blend_in", "blend_out"):
            try:
                blend = montage.get_editor_property(prop)
                blend.set_editor_property("blend_time", blend_time)
                montage.set_editor_property(prop, blend)
            except Exception as e:
                log("Could not set %s on %s: %s" % (prop, name, e))
    unreal.EditorAssetLibrary.save_loaded_asset(montage)
    log("Created montage %s (%.2fs) from %s" % (path, montage.get_play_length(), sequence.get_name()))
    return montage


def report_traversal_montages():
    for path in TRAVERSAL_MONTAGES:
        montage = load(path)
        if montage is None:
            continue
        length = montage.get_play_length()
        try:
            total = unreal.MotionWarpingUtilities.extract_root_motion_from_animation(montage, 0.0, length)
            t = total.translation
            travel = "root travel x=%.0f y=%.0f z=%.0f" % (t.x, t.y, t.z)
        except Exception as e:
            travel = "root travel n/a (%s)" % e
        log("%s: %.2fs, %s" % (montage.get_name(), length, travel))
        try:
            windows = unreal.MotionWarpingUtilities.get_motion_warping_windows_from_animation(montage)
        except Exception as e:
            windows = []
            log("   windows n/a: %s" % e)
        for w in windows:
            notify = w.get_editor_property("anim_notify")
            start = w.get_editor_property("start_time")
            end = w.get_editor_property("end_time")
            desc = "   window %.2f-%.2f" % (start, end)
            try:
                mod = notify.get_editor_property("root_motion_modifier")
                desc += " target=%s provider=%s bone=%s ignoreZ=%s feet=%s" % (
                    mod.get_editor_property("warp_target_name"),
                    mod.get_editor_property("warp_point_anim_provider"),
                    mod.get_editor_property("warp_point_anim_bone_name"),
                    mod.get_editor_property("ignore_z_axis"),
                    mod.get_editor_property("warp_to_feet_location"))
                try:
                    part = unreal.MotionWarpingUtilities.extract_root_motion_from_animation(montage, 0.0, end).translation
                    desc += " | root at window end x=%.0f y=%.0f z=%.0f" % (part.x, part.y, part.z)
                except Exception:
                    pass
            except Exception as e:
                desc += " (modifier n/a: %s)" % e
            log(desc)


def report_locomotion():
    for path in ("/Game/Characters/Mannequins/Anims/Unarmed/BS_Idle_Walk_Run",
                 "/Game/Characters/Mannequins/Anims/Unarmed/Walk/BS_Idle_Walk_Run"):
        bs = unreal.EditorAssetLibrary.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else None
        if bs is None:
            continue
        try:
            params = bs.get_editor_property("blend_parameters")
            log("%s axis0 '%s' %.0f..%.0f" % (path, params[0].get_editor_property("display_name"),
                                                 params[0].get_editor_property("min"), params[0].get_editor_property("max")))
        except Exception as e:
            log("%s found; axis n/a (%s)" % (path, e))


def main():
    setup_compatible_skeletons()
    for name, seq in SLIDE.items():
        create_montage(name, seq, 0.12 if name.endswith("Loop") else 0.15)
    for name, seq in LANDING.items():
        create_montage(name, seq, 0.12)
    report_traversal_montages()
    report_locomotion()
    out = unreal.Paths.project_saved_dir() + "LE_AnimReport.txt"
    with open(out, "w") as f:
        f.write("\n".join(REPORT))
    log("Report written to " + out)


main()
