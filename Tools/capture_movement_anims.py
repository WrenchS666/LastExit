"""
LAST EXIT - movement animation capture (Unreal Editor Python).

    py "<ProjectDir>/Tools/capture_movement_anims.py"

Plays the client's movement set in L_TraversalGym (listen server + 1 client) and renders it frame by frame through two
scene captures, a side view and the player's own eye, to Saved/AnimShots/<stage>_<nn>_<side|eye>.png. Per frame it also
writes pelvis / head / foot heights above the floor, the capsule and the active montage to Saved/LE_AnimShots.txt.
Works with the editor in the background (no viewport screenshots).
"""
import math
import os
import time

import unreal

_t = os.path.join(unreal.Paths.project_dir(), "Tools", "run_traversal_gym_test.py")
with open(_t) as _f:
    exec(compile(_f.read().rsplit("\nmain()", 1)[0], _t, "exec"), globals())

OUT = "LE_AnimShots.txt"
SHOTS = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "AnimShots")
CAP = {"on": None, "n": 0, "last": 0.0}


def inspect_assets():
    note("SLIDE MONTAGES")
    for n in ("Enter", "Loop", "Exit"):
        m = unreal.EditorAssetLibrary.load_asset("/Game/LastExit/Animation/Montages/AM_LE_Slide_" + n)
        if not m:
            note("  %s MISSING" % n)
            continue
        info = []
        for p in ("blend_in", "blend_out", "blend_out_trigger_time", "enable_auto_blend_out", "enable_root_motion_translation", "rate_scale", "skeleton"):
            try:
                v = m.get_editor_property(p)
                info.append("%s=%s" % (p, v.get_editor_property("blend_time") if hasattr(v, "get_editor_property") and p.startswith("blend_") and p != "blend_out_trigger_time" else (v.get_name() if hasattr(v, "get_name") else v)))
            except Exception as exc:
                info.append("%s=?" % p)
        note("  %s: %.2f s, %s" % (n, m.get_play_length(), ", ".join(info)))
        try:
            deps = unreal.AssetRegistryHelpers.get_asset_registry().get_dependencies(m.get_outermost().get_name(), unreal.AssetRegistryDependencyOptions(True, False, False, False, False))
            note("     uses %s" % [str(d) for d in deps or [] if str(d).startswith("/Game")])
        except Exception as exc:
            note("     deps %r" % (exc,))
    reg = unreal.AssetRegistryHelpers.get_asset_registry()
    names = [str(a.package_name) for a in reg.get_assets_by_path("/Game", True) if "slide" in str(a.asset_name).lower()]
    note("assets named slide: %s" % names)


def add_cameras():
    STATE["render"] = True  # frames are wanted (gym_setup switches rendering off otherwise)
    """Two scene captures in the editor world; PIE duplicates them into both worlds. The level is not saved."""
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for tag in ("AnimSide", "AnimEye"):
        rt = unreal.RenderingLibrary.create_render_target2d(world, CAP.get("size", (480, 360))[0], CAP.get("size", (480, 360))[1], unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
        a = sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 300), unreal.Rotator())
        a.set_editor_property("tags", [unreal.Name(tag)])
        c = a.get_component_by_class(unreal.SceneCaptureComponent2D)
        c.set_editor_property("texture_target", rt)
        c.set_editor_property("capture_every_frame", False)
        c.set_editor_property("capture_on_movement", False)
        c.set_editor_property("always_persist_rendering_state", True)
        c.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)


def cams():
    out = {}
    for a in unreal.GameplayStatics.get_all_actors_of_class(STATE["client_world"], unreal.SceneCapture2D):
        for t in a.tags:
            out[str(t)] = a
    return out


def bone(mesh, names):
    for n in names:
        if mesh.get_bone_index(n) >= 0:
            return mesh.get_socket_location(n)
    return None


def frame():
    stage = CAP["on"]
    if not stage or time.time() - CAP["last"] < CAP["step"] or CAP["n"] >= CAP["max"]:
        return
    CAP["last"] = time.time()
    c = STATE["client_local"]
    l, v = c.get_actor_location(), c.get_velocity()
    yaw = c.get_actor_rotation().yaw
    a = math.radians(yaw + CAP.get("side", 90.0))
    base = "%s_%02d" % (stage, CAP["n"])
    cs = CAP["cams"]
    side = cs["AnimSide"]
    p = unreal.Vector(l.x + 330 * math.cos(a), l.y + 330 * math.sin(a), l.z + 30)
    side.set_actor_location_and_rotation(p, unreal.MathLibrary.find_look_at_rotation(p, unreal.Vector(l.x, l.y, l.z - 5)), False, True)
    cam = c.get_component_by_class(unreal.CameraComponent)
    eye = cs["AnimEye"]
    eye.set_actor_location_and_rotation(cam.get_world_location(), cam.get_world_rotation(), False, True)
    eye.get_component_by_class(unreal.SceneCaptureComponent2D).set_editor_property("fov_angle", cam.get_editor_property("field_of_view"))
    for tag, act in (("side", side), ("eye", eye)):
        comp = act.get_component_by_class(unreal.SceneCaptureComponent2D)
        comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(STATE["client_world"], comp.get_editor_property("texture_target"), SHOTS, base + "_" + tag + ".png")
    vb = c.get_editor_property("visible_body")
    drv = c.get_editor_property("mesh")
    floor = l.z - c.get_component_by_class(unreal.CapsuleComponent).get_scaled_capsule_half_height()
    h = {}
    for k, ns in (("pelvis", ("Hips", "mixamorig:Hips", "mixamorig_Hips", "pelvis")), ("head", ("Head", "mixamorig:Head", "mixamorig_Head", "head")),
                  ("footL", ("LeftFoot", "mixamorig:LeftFoot", "mixamorig_LeftFoot", "foot_l")), ("footR", ("RightFoot", "mixamorig:RightFoot", "mixamorig_RightFoot", "foot_r"))):
        for who, m in (("body", vb), ("driver", drv)):
            b = bone(m, ns)
            if b:
                h[who + "." + k] = b.z - floor
    mont = None
    try:
        mont = drv.get_anim_instance().get_current_active_montage()
    except Exception:
        pass
    note("  %s mode %s v %.0f/%.0f floor %.0f eye %.0f pitch %.0f montage %s | %s" % (
        base, mode_of(c).split(".")[-1].split(":")[0], math.hypot(v.x, v.y), v.z, floor, cam.get_world_location().z - floor, cam.get_world_rotation().pitch,
        mont.get_name() if mont else "-", " ".join("%s %.0f" % (k, x) for k, x in sorted(h.items()))))
    CAP["n"] += 1


def begin(stage, step=0.1, count=14, side=90.0):
    CAP.update(on=stage, step=step, max=count, n=0, last=0.0, side=side)
    note("STAGE " + stage)


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    os.makedirs(SHOTS, exist_ok=True)
    r.add(0.0, begin_play)
    r.add(3.0, inspect_assets)
    r.add(0.2, add_cameras)
    r.add(1.0, start_pie)
    r.add(30.0, gym_setup)

    def ready():
        park_mate()
        place(STATE["host"], 3600, -2000, 0, 150)
        CAP["cams"] = cams()
        note("captures in the client world: %s" % sorted(CAP["cams"]))
        STATE["sampler"] = frame
    r.add(2.0, ready)
    stop = lambda: (cmd("le.Test.AutoRun 0"), cmd("le.Test.AutoRunYaw 0"), CAP.update(on=None))

    def st(name, setup, acts, total, **kw):
        r.add(0.6, setup)
        r.add(1.2, lambda: begin(name, **kw))
        t = 0.0
        for at, fn in acts:
            r.add(at - t, fn)
            t = at
        r.add(total - t, stop)
    street = lambda: put(-1200, -420, 0, 0, 0)
    look = lambda p: (lambda: cmd("le.Test.Face 0 %d" % p))
    st("idle", street, [(0.3, look(-50))], 1.0, count=5, step=0.2)
    st("run", street, [(0.05, lambda: cmd("le.Test.AutoRun 1"))], 1.7)
    st("sprint", street, [(0.05, lambda: cmd("le.Test.AutoRun 2"))], 1.7)
    st("strafe", street, [(0.05, lambda: (cmd("le.Test.AutoRunYaw 90"), cmd("le.Test.AutoRun 1")))], 1.5, side=0.0, count=12)
    st("back", lambda: put(-400, -420, 0, 0, 0), [(0.05, lambda: (cmd("le.Test.AutoRunYaw 180"), cmd("le.Test.AutoRun 1")))], 1.5, count=12)
    # The slide stages run the street the other way: that end is in the sun.
    back = lambda: put(-300, -420, 0, 180, 0)
    st("slide", back, [(0.0, lambda: cmd("le.Test.Slide 180 0.7 0.15"))], 3.2, step=0.1, count=30, side=-90.0)
    st("sliderun", back, [(0.05, lambda: cmd("le.Test.AutoRun 2")), (0.7, lambda: cmd("le.Test.Press Crouch 0.15"))], 3.2, step=0.1, count=30, side=-90.0)
    st("airslide", back, [(0.05, lambda: cmd("le.Test.AutoRun 2")), (0.6, lambda: cmd("le.Test.Press Jump 0.1")), (0.9, lambda: cmd("le.Test.Press Crouch 1.2"))], 3.2, step=0.1, count=30, side=-90.0)
    st("jump", street, [(0.05, lambda: cmd("le.Test.AutoRun 2")), (0.6, lambda: cmd("le.Test.Press Jump 0.1"))], 1.8, count=17)
    st("crouch", street, [(0.05, lambda: cmd("le.Test.Press Crouch 1.6")), (0.5, lambda: cmd("le.Test.AutoRun 1"))], 2.2, step=0.15, count=14)
    st("vault", lambda: put(300, -560, 0, 90, 0), [(0.05, lambda: cmd("le.Test.AutoRun 2")), (0.62, lambda: cmd("le.Test.Press Jump 0.1"))], 1.7, step=0.07, count=22)
    st("mantle", lambda: put(2650, -900, 0, 90, 0), [(0.05, lambda: cmd("le.Test.AutoRun 2")), (0.42, lambda: cmd("le.Test.Press Jump 0.1"))], 1.8, step=0.08, count=22)
    r.add(0.5, end_summary)
    r.add(0.1, lambda: cmd("le.Cheat.NoDamage 0"))
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
