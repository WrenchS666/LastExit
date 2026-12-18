"""
LAST EXIT - imports and measures the zombie animation set (Unreal Editor Python).

    py "<ProjectDir>/Tools/zombie_anim_prep.py"

1. Extracts "Not So Scary Zombie Pack.zip" (Mixamo, downloaded on the Warzombie character) from the owner's Downloads
   folder into Saved/MixamoImport/NotSoScary and imports every clip onto the zombie skeleton as
   /Game/LastExit/Characters/Zombies/Mixamo/Anims/A_ZP_<name>.
2. Locomotion clips with root motion (walks, run) get an in-place copy (A_ZP_<name>_InPlace): the hips' horizontal
   drift is removed (linear trend over the clip), the vertical bob is kept. The drift slope is the clip's authored
   speed, which the animation graph needs to match the play rate to the real ground speed.
3. Measures every clip: length, authored speed and direction, turn angle, the frame where a hand / foot / the head
   reaches furthest forward (attack impact), hips height at start / end, the lowest foot height (floating check), and
   which get-up clip starts in the pose each fall clip ends in.
Results: Saved/LE_ZombieAnimPrep.json and .txt.
"""

import json
import math
import os
import zipfile

import unreal

ROOT = "/Game/LastExit/Characters/Zombies/Mixamo"
ANIMS = ROOT + "/Anims"
SRC = os.path.join(os.path.expanduser("~"), "Downloads", "Not So Scary Zombie Pack.zip")
WORK = os.path.join(unreal.Paths.project_saved_dir(), "MixamoImport", "NotSoScary")
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LIB = unreal.AnimationLibrary
REPORT = []
DATA = {}

NAMES = {
    "walking.fbx": "A_ZP_Walking_A",
    "walking (2).fbx": "A_ZP_Walking_B",
    "zombie idle.fbx": "A_ZP_Idle_A",
    "zombie idle (2).fbx": "A_ZP_Idle_B",
    "zombie idle (3).fbx": "A_ZP_Idle_C",
    "zombie idle (4).fbx": "A_ZP_Idle_D",
    "zombie punching.fbx": "A_ZP_Punch_A",
    "zombie punching (2).fbx": "A_ZP_Punch_B",
    "zombie headbutt.fbx": "A_ZP_Headbutt",
    "zombie kicking.fbx": "A_ZP_Kick_A",
    "zombie kicking (2).fbx": "A_ZP_Kick_B",
    "zombie transition.fbx": "A_ZP_Transition_A",
    "zombie transition (2).fbx": "A_ZP_Transition_B",
    "zombie reaction hit.fbx": "A_ZP_Reaction_A",
    "zombie reaction hit (2).fbx": "A_ZP_Reaction_B",
    "zombie running.fbx": "A_ZP_Running",
    "zombie stand up.fbx": "A_ZP_StandUp_A",
    "zombie stand up (2).fbx": "A_ZP_StandUp_B",
    "zombie stand up (3).fbx": "A_ZP_StandUp_C",
    "zombie turn.fbx": "A_ZP_Turn",
    "zombie stumbling.fbx": "A_ZP_Stumble_Fall",
    "zombie agonizing.fbx": "A_ZP_Agonizing",
    "zombie scratch idle.fbx": "A_ZP_Scratch_Idle",
    "zombie attack.fbx": "A_ZP_Attack_Swipe",
}
LOCOMOTION = ["A_ZP_Walking_A", "A_ZP_Walking_B", "A_ZP_Running"]
MEASURE_ROOT = ["A_Zombie_Walk", "A_Zombie_Run"]  # root-motion originals of the in-place walk / run already in use
FALLS = ["A_Zombie_Death", "A_Zombie_Dying", "A_ZP_Stumble_Fall", "A_Zombie_Hit_Heavy_Back", "A_Zombie_Hit_Heavy_Front"]
GETUPS = ["A_ZP_StandUp_A", "A_ZP_StandUp_B", "A_ZP_StandUp_C"]


def log(msg):
    REPORT.append(str(msg))
    unreal.log("Zombie anim prep: " + str(msg))


def editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def import_anim(path, name, skeleton):
    asset_path = ANIMS + "/" + name
    if EAL.does_asset_exist(asset_path):
        return EAL.load_asset(asset_path)
    ui = unreal.FbxImportUI()
    ui.set_editor_property("automated_import_should_detect_type", False)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("create_physics_asset", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.set_editor_property("skeleton", skeleton)
    ad = ui.get_editor_property("anim_sequence_import_data")
    ad.set_editor_property("import_bone_tracks", True)
    ad.set_editor_property("remove_redundant_keys", False)
    ad.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", ANIMS)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    TOOLS.import_asset_tasks([task])
    for p in task.get_editor_property("imported_object_paths"):
        obj = EAL.load_asset(p)
        if isinstance(obj, unreal.AnimSequence):
            log("imported %s -> %s" % (os.path.basename(path), p))
            return obj
    log("IMPORT FAILED " + path)
    return None


# ---------------------------------------------------------------------------------------------------------------

def bone_names(anim):
    try:
        return [str(n) for n in LIB.get_animation_track_names(anim)]
    except Exception:
        return []


def find_bone(names, short):
    for n in names:
        s = n.split(":")[-1]
        if s.startswith("mixamorig_"):
            s = s[len("mixamorig_"):]
        if s.lower() == short.lower():
            return n
    return None


def num_frames(anim):
    for fn in ("get_num_frames",):
        try:
            return int(getattr(LIB, fn)(anim))
        except Exception:
            pass
    return int(round(LIB.get_sequence_length(anim) * 30))


def local_pose(anim, bone, frame):
    for call in (lambda: LIB.get_bone_pose_for_frame(anim, bone, frame, False),
                 lambda: LIB.get_bone_pose_for_time(anim, bone, frame / 30.0, False),
                 lambda: LIB.get_bone_poses_for_frame(anim, [bone], frame, False)[0]):
        try:
            return call()
        except Exception:
            continue
    return unreal.Transform()


CHAIN_CACHE = {}


def parent_chain(names, bone_short):
    """Hips -> ... -> bone using the Mixamo naming (no skeleton query needed)."""
    chains = {
        "RightHand": ["Hips", "Spine", "Spine1", "Spine2", "RightShoulder", "RightArm", "RightForeArm", "RightHand"],
        "LeftHand": ["Hips", "Spine", "Spine1", "Spine2", "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand"],
        "RightFoot": ["Hips", "RightUpLeg", "RightLeg", "RightFoot"],
        "LeftFoot": ["Hips", "LeftUpLeg", "LeftLeg", "LeftFoot"],
        "Head": ["Hips", "Spine", "Spine1", "Spine2", "Neck", "Head"],
        "Spine2": ["Hips", "Spine", "Spine1", "Spine2"],
    }
    return [find_bone(names, b) for b in chains[bone_short]]


def cs_location(anim, names, bone_short, frame):
    """Component-space location of a bone (composition of the local transforms down the chain)."""
    t = None
    for b in parent_chain(names, bone_short):
        if b is None:
            return None
        local = local_pose(anim, b, frame)
        t = local if t is None else local * t
    return t.translation if t else None


def measure(anim):
    names = bone_names(anim)
    hips = find_bone(names, "Hips")
    n = num_frames(anim)
    length = LIB.get_sequence_length(anim)
    out = {"length": round(length, 3), "frames": n}
    if not hips or n < 2:
        out["error"] = "no hips track"
        return out
    p0 = local_pose(anim, hips, 0)
    p1 = local_pose(anim, hips, n - 1)
    d = p1.translation - p0.translation
    out["hips_start_z"] = round(p0.translation.z, 1)
    out["hips_end_z"] = round(p1.translation.z, 1)
    out["drift_xy_cm"] = [round(d.x, 1), round(d.y, 1)]
    out["speed_cm_s"] = round(math.hypot(d.x, d.y) / max(length, 1e-3), 1)
    out["yaw_change_deg"] = round(unreal.MathLibrary.normalize_axis(p1.rotation.rotator().yaw - p0.rotation.rotator().yaw), 1)
    # Effector reaching furthest forward (+Y is the Mixamo facing in component space): attack impact frame.
    best = (None, -1e9, 0)
    lowest_foot = 1e9
    step = max(1, n // 60)
    start_reach = {}
    for f in range(0, n, step):
        base = local_pose(anim, hips, f).translation
        for eff in ("RightHand", "LeftHand", "RightFoot", "LeftFoot", "Head"):
            loc = cs_location(anim, names, eff, f)
            if loc is None:
                continue
            if eff.endswith("Foot"):
                lowest_foot = min(lowest_foot, loc.z)
            reach = loc.y - base.y if eff != "Head" else loc.y - base.y - 20.0
            if f == 0:
                start_reach[eff] = reach
            gain = reach - start_reach.get(eff, reach)
            if gain > best[1]:
                best = (eff, gain, f)
    out["impact_effector"] = best[0]
    out["impact_time"] = round(best[2] / max(n - 1, 1) * length, 3)
    out["impact_reach_gain_cm"] = round(best[1], 1)
    out["lowest_foot_z"] = round(lowest_foot, 1)
    return out


def pose_signature(anim, frame):
    names = bone_names(anim)
    hips = find_bone(names, "Hips")
    base = local_pose(anim, hips, frame)
    sig = [base.translation.z]
    r = base.rotation.rotator()
    sig += [r.roll / 30.0, r.pitch / 30.0]
    for eff in ("Head", "Spine2", "RightHand", "LeftHand", "RightFoot", "LeftFoot"):
        loc = cs_location(anim, names, eff, frame)
        if loc is None:
            return None
        rel = loc - base.translation
        sig += [rel.x, rel.y, rel.z]
    return sig


def make_in_place(anim, name):
    """Copy of a root-motion locomotion clip with the hips' horizontal drift removed (vertical bob kept)."""
    dst = ANIMS + "/" + name + "_InPlace"
    if EAL.does_asset_exist(dst):
        # Generated by this tool (an earlier, failed run may have left an unconverted copy): rebuild it.
        EAL.delete_asset(dst)
    copy = EAL.duplicate_asset(ANIMS + "/" + name, dst)
    names = bone_names(copy)
    hips = find_bone(names, "Hips")
    n = num_frames(copy)
    poses = [local_pose(copy, hips, f) for f in range(n)]
    d = poses[-1].translation - poses[0].translation
    pos, rot, scl = [], [], []
    for f, p in enumerate(poses):
        a = f / max(n - 1, 1)
        t = p.translation
        pos.append(unreal.Vector(t.x - d.x * a, t.y - d.y * a, t.z))
        rot.append(p.rotation)
        scl.append(p.scale3d)
    ctrls = []
    for get in (lambda: copy.get_editor_property("controller"), lambda: copy.controller, lambda: copy.get_controller(),
                lambda: unreal.AnimationLibrary.get_animation_data_controller(copy)):
        try:
            c = get()
            if c is not None:
                ctrls.append(c)
        except Exception:
            pass
    log("controllers found for %s: %d" % (name, len(ctrls)))
    done = False
    for c in ctrls:
        try:
            c.set_bone_track_keys(unreal.Name(hips), pos, rot, scl, True)
            done = True
            break
        except Exception as exc:
            log("set_bone_track_keys on %s: %r" % (name, exc))
    EAL.save_asset(dst)
    log("in place %s: drift %.0f/%.0f cm removed (%s)" % (name, d.x, d.y, "ok" if done else "FAILED"))
    return copy


DRIFT_CLIPS = ["A_Zombie_Hit_Heavy_Front", "A_Zombie_Hit_Heavy_Back", "A_ZP_Reaction_B", "A_Zombie_Death", "A_Zombie_Dying",
               "A_ZP_Stumble_Fall", "A_ZP_StandUp_A", "A_ZP_StandUp_B", "A_ZP_StandUp_C"]


def make_root_extracted(name):
    """In-place copy (<name>_InPlace) of a clip whose body travels (falls, heavy reactions, get-ups): the smoothed
    horizontal hips path is removed from the hips and written out (mesh space, every 0.1 s) so the game moves the
    capsule along the same path. The body then stays over its capsule: no pop back when the clip ends."""
    src = ANIMS + "/" + name
    dst = src + "_InPlace"
    if not EAL.does_asset_exist(src):
        return None
    if EAL.does_asset_exist(dst):
        EAL.delete_asset(dst)
    copy = EAL.duplicate_asset(src, dst)
    names = bone_names(copy)
    hips = find_bone(names, "Hips")
    n = num_frames(copy)
    length = LIB.get_sequence_length(copy)
    poses = [local_pose(copy, hips, f) for f in range(n)]
    p0 = poses[0].translation
    raw = [(p.translation.x - p0.x, p.translation.y - p0.y) for p in poses]
    dt = length / max(n - 1, 1)
    half = max(1, int(round(0.15 / max(dt, 1e-4))))
    smooth = []
    for f in range(n):
        a, b = max(0, f - half), min(n - 1, f + half)
        xs = [raw[k][0] for k in range(a, b + 1)]
        ys = [raw[k][1] for k in range(a, b + 1)]
        smooth.append((sum(xs) / len(xs), sum(ys) / len(ys)))
    # Pin the path's ends to the real start / end so the whole travel is handed to the capsule.
    smooth[0] = (0.0, 0.0)
    smooth[-1] = raw[-1]
    pos, rot, scl = [], [], []
    for f, p in enumerate(poses):
        t = p.translation
        pos.append(unreal.Vector(t.x - smooth[f][0], t.y - smooth[f][1], t.z))
        rot.append(p.rotation)
        scl.append(p.scale3d)
    done = False
    for get in (lambda: copy.get_editor_property("controller"), lambda: copy.controller):
        try:
            get().set_bone_track_keys(unreal.Name(hips), pos, rot, scl, True)
            done = True
            break
        except Exception as exc:
            log("set_bone_track_keys %s: %r" % (name, exc))
    EAL.save_asset(dst)
    pts = []
    steps = int(math.floor(length / 0.1)) + 1
    for i in range(steps + 1):
        t = min(i * 0.1, length)
        fi = t / max(dt, 1e-6)
        f0 = int(math.floor(fi))
        f1 = min(f0 + 1, n - 1)
        a = fi - f0
        x = smooth[f0][0] * (1 - a) + smooth[f1][0] * a
        y = smooth[f0][1] * (1 - a) + smooth[f1][1] * a
        pts.append([round(x, 1), round(y, 1)])
    log("root extracted %s: travel %.0f/%.0f cm over %.2f s (%s)" % (name, raw[-1][0], raw[-1][1], length, "ok" if done else "FAILED"))
    return {"length": round(length, 3), "step": 0.1, "pts": pts}


def main():
    skel_mesh = EAL.load_asset(ROOT + "/SK_Warzombie")
    skeleton = skel_mesh.get_editor_property("skeleton")
    unreal.SystemLibrary.execute_console_command(editor_world(), "Interchange.FeatureFlags.Import.FBX false")
    if os.path.exists(SRC):
        os.makedirs(WORK, exist_ok=True)
        with zipfile.ZipFile(SRC) as z:
            z.extractall(WORK)
    for fbx, name in NAMES.items():
        path = os.path.join(WORK, fbx)
        if os.path.exists(path):
            import_anim(path, name, skeleton)
        elif not EAL.does_asset_exist(ANIMS + "/" + name):
            log("missing " + fbx)

    for name in LOCOMOTION:
        if EAL.does_asset_exist(ANIMS + "/" + name):
            make_in_place(EAL.load_asset(ANIMS + "/" + name), name)

    DATA["_drift"] = {}
    for name in DRIFT_CLIPS:
        d = make_root_extracted(name)
        if d:
            DATA["_drift"][name] = d

    names = sorted(set(list(NAMES.values()) + [n + "_InPlace" for n in LOCOMOTION] + [n + "_InPlace" for n in DRIFT_CLIPS] + MEASURE_ROOT +
                       ["A_Zombie_Idle", "A_Zombie_Walk_InPlace", "A_Zombie_Run_InPlace", "A_Zombie_Attack", "A_Zombie_Neck_Bite",
                        "A_Zombie_Death", "A_Zombie_Dying", "A_Zombie_Scream"] + FALLS))
    for name in names:
        if EAL.does_asset_exist(ANIMS + "/" + name):
            try:
                DATA[name] = measure(EAL.load_asset(ANIMS + "/" + name))
            except Exception as exc:
                DATA[name] = {"error": repr(exc)}
            log("%-28s %s" % (name, DATA[name]))

    # Which get-up starts in the pose each fall ends in (smaller = closer).
    match = {}
    for fall in FALLS:
        if not EAL.does_asset_exist(ANIMS + "/" + fall):
            continue
        fa = EAL.load_asset(ANIMS + "/" + fall)
        fs = pose_signature(fa, num_frames(fa) - 1)
        row = {}
        for g in GETUPS:
            if fs is None or not EAL.does_asset_exist(ANIMS + "/" + g):
                continue
            gs = pose_signature(EAL.load_asset(ANIMS + "/" + g), 0)
            if gs is None:
                continue
            row[g] = round(math.sqrt(sum((a - b) ** 2 for a, b in zip(fs, gs)) / len(fs)), 1)
        match[fall] = row
        log("fall %s end -> get-up start distance %s" % (fall, row))
    DATA["_fall_to_getup"] = match
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)


try:
    main()
except Exception as exc:
    import traceback
    log("ERROR %r\n%s" % (exc, traceback.format_exc()))
saved = unreal.Paths.project_saved_dir()
with open(os.path.join(saved, "LE_ZombieAnimPrep.json"), "w") as f:
    json.dump(DATA, f, indent=1)
with open(os.path.join(saved, "LE_ZombieAnimPrep.txt"), "w") as f:
    f.write("\n".join(REPORT) + "\n")
