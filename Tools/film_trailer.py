"""
LAST EXIT - films the gameplay trailer (Unreal Editor Python).

    globals: SIZE = (1920, 1080), SHOTS_WANTED = None or ["walk", ...], TAG = "hd"

Solo PIE on L_OldQuarter with a fixed time step: 60 simulation steps a second, every second one is captured through the
player's own camera (or a free camera for the two establishing shots), so the film is smooth however slow the machine is.
The player is driven with the game's own inputs (le.Test.*) and a smoothed look; zombies are the game's zombies, placed for
each shot. Frames: Saved/Trailer/<TAG>/<shot>_<nnnn>.jpg, events for the sound mix: Saved/Trailer/<TAG>/events.json.
"""
import json
import math
import os
import random
import subprocess
import time
import traceback
import zipfile

import unreal

_t = os.path.join(unreal.Paths.project_dir(), "Tools", "run_oldquarter_test.py")
with open(_t) as _f:
    exec(compile(_f.read().rsplit("\nmain()", 1)[0], _t, "exec"), globals())

SIZE = globals().get("SIZE", (1920, 1080))
WANTED = globals().get("SHOTS_WANTED")
TAG = globals().get("TAG", "hd")
MAP = globals().get("FILM_MAP", "/Game/LastExit/Maps/L_OldQuarter")
OUT = globals().get("FILM_LOG", "LE_Trailer.txt")
PACK = globals().get("PACK", False)   # True: zip the frames instead of encoding them
DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "Trailer", TAG)
S = {"shot": None, "t": 0, "yaw": 0.0, "pitch": 0.0, "ty": 0.0, "tp": 0.0, "speed": 7.0, "free": None, "events": {}, "z": []}
FPS = 60
V3 = unreal.Vector


def con(text):
    unreal.SystemLibrary.execute_console_command(S["w"], text)


def press(a, hold=0.08):
    con("le.Test.Press %s %.2f" % (a, hold))


def event(name):
    if S["rec"]:
        S["events"].setdefault(S["shot"]["name"], []).append([round(S["n"] / 30.0, 3), name])


def me():
    return S["me"]


def feet_z():
    return me().get_actor_location().z - 92.0


def tele(x, y, z, yaw, pitch=0.0):
    me().set_actor_location_and_rotation(V3(x, y, z + 94), unreal.Rotator(roll=0, pitch=0, yaw=yaw), False, True)
    S.update(yaw=yaw, pitch=pitch, ty=yaw, tp=pitch)


def look(yaw=None, pitch=None, speed=None):
    if yaw is not None:
        S["ty"] = yaw
    if pitch is not None:
        S["tp"] = pitch
    if speed is not None:
        S["speed"] = speed


def wrap(a):
    return (a + 180.0) % 360.0 - 180.0


def zombie(x, y, z=20.0, runner=False, yaw=None):
    q = director().spawn_zombie_at(V3(x, y, z + 100), runner)
    if q:
        l = me().get_actor_location()
        q.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=math.degrees(math.atan2(l.y - y, l.x - x)) if yaw is None else yaw), False)
        S["z"].append(q)
    else:
        note("  zombie at %.0f %.0f not spawned" % (x, y))
    return q


def alive():
    l = me().get_actor_location()
    out = []
    for q in S["z"]:
        try:
            if not q.is_dead() and not q.is_knocked_down():
                out.append(((q.get_actor_location() - l).length(), q))
        except Exception:
            pass
    return [q for _, q in sorted(out, key=lambda p: p[0])]


def aim(q, up=25.0, speed=9.0):
    eye = me().get_component_by_class(unreal.CameraComponent).get_world_location()
    l = q.get_actor_location()
    d = V3(l.x - eye.x, l.y - eye.y, l.z + up - eye.z)
    look(math.degrees(math.atan2(d.y, d.x)), math.degrees(math.atan2(d.z, math.hypot(d.x, d.y))), speed)
    return d.length()


def on_target():
    return abs(wrap(S["ty"] - S["yaw"])) < 1.6 and abs(S["tp"] - S["pitch"]) < 1.8


def torch(candela):
    me().get_flashlight().set_editor_property("intensity", float(candela))


def move(mode, world_yaw=None):
    """Runs in a world direction whatever the view does."""
    if S.get("mode") != mode:
        con("le.Test.AutoRun %d" % mode)
        S["mode"] = mode
    con("le.Test.AutoRunYaw %.1f" % (wrap(world_yaw - S["yaw"]) if world_yaw is not None else 0.0))


def shooter(every=0.42, first=0.0, far=720.0):
    """Turns to the nearest standing zombie and fires when on it."""
    st = {"next": first}

    def f(t):
        q = alive()
        if not q:
            return
        d = aim(q[0])
        if t >= st["next"] and on_target() and d < far:
            press("Fire", 0.05)
            event("shot")
            st["next"] = t + every * random.uniform(0.85, 1.25)
    return f


def trace(a, b):
    return bool(unreal.SystemLibrary.line_trace_single(S["w"], a, b, unreal.TraceTypeQuery.ECC_VISIBILITY, False, [me()], unreal.DrawDebugTrace.NONE, True))


def runner(yaw, pitch=-7.0, wall=175.0):
    """Sprints in one direction and jumps at whatever is in the way."""
    st = {"last": -1.0, "air": False}
    a = math.radians(yaw)
    dx, dy = math.cos(a), math.sin(a)

    def f(t):
        look(yaw + 2.5 * math.sin(t * 1.7), pitch + 1.5 * math.sin(t * 2.3), 6.0)
        l, z = me().get_actor_location(), feet_z()
        move = me().get_component_by_class(unreal.CharacterMovementComponent)
        falling = "FALLING" in str(move.get_editor_property("movement_mode")).upper()
        if st["air"] and not falling:
            event("land")
        st["air"] = falling
        block = trace(V3(l.x, l.y, z + 62), V3(l.x + dx * wall, l.y + dy * wall, z + 62))
        edge = not trace(V3(l.x + dx * 105, l.y + dy * 105, z + 40), V3(l.x + dx * 105, l.y + dy * 105, z - 200))
        if (block or edge) and not falling and t - st["last"] > 0.55:
            press("Jump", 0.2)
            event("jump")
            st["last"] = t
    return f


# ---------------------------------------------------------------------------------------------------------- shots
# setup(); run(t) every simulation step, t < 0 is pre-roll; rec: seconds filmed.

def every(step):
    st = {"n": 0}

    def due(t):
        if t >= st["n"] * step:
            st["n"] += 1
            return True
        return False
    return due


def shot_walk():
    tele(-11050, 6530, 12, 0, -4)
    S["zz"] = zombie(-9500, 6500, runner=False, yaw=80)

    def f(t):
        if t < 0:
            return
        if t < 0.1:
            con("le.Test.AutoRun 1")
            press("Crouch", 9.0)
        look(5 * math.sin(t * 0.8) + (28 * math.exp(-((t - 2.4) / 0.6) ** 2)), -5 + 3 * math.sin(t * 1.1), 3.2)
    return f


def shot_scare():
    """Something behind: turn round and it is there."""
    tele(-9560, 6470, 12, 20, -3)
    torch(420)
    st = {}

    def f(t):
        if t < 0:
            return
        if t < 1.0:
            look(20 + 14 * math.sin(t * 2.6), -3, 3)
            if t > 0.35 and not st.get("z"):
                st["z"] = zombie(-10130, 6500, runner=True)
        elif t < 1.3:
            look(183, 3, 15)
            if not st.get("e"):
                st["e"] = 1
                event("turn")
        elif alive():
            aim(alive()[0], 48, 12)
            if t > 2.05 and not st.get("a"):
                st["a"] = 1
                press("Fire", 0.05); event("shot")
            if t > 2.35 and not st.get("b"):
                st["b"] = 1
                press("Fire", 0.05); event("shot")
    return f


def shot_street():
    tele(-9500, 6530, 12, 0, -2)
    for dx, dy, q in ((620, -70, True), (850, 80, True), (1050, 0, True), (1300, -90, False), (1500, 100, True), (1750, 0, True), (2000, -60, True), (2250, 70, True)):
        zombie(-9500 + dx, 6530 + dy, runner=q)
    g = shooter(0.36, 0.3, 560)

    def f(t):
        if t >= 0:
            g(t)
            move(1 if 1.1 < t < 2.0 else 0, 180)
    return f


def shot_reload():
    tele(-6900, 6530, 12, 180, -3)
    st = {"d": 0, "n": every(0.15)}
    for i, y in enumerate((6480, 6580, 6530)):
        zombie(-7500 - 230 * i, y, runner=True)

    def f(t):
        if t < 0.15:
            return
        if t < 1.5:
            q = alive()
            if q:
                aim(q[0], 5, 10)
            if st["n"](t) and st["d"] < 8:
                press("Fire", 0.05); event("shot"); st["d"] += 1
        elif not st.get("r"):
            st["r"] = 1
            con("le.Test.Press Reload 0.05"); event("reload")
            for i, y in enumerate((6470, 6580)):
                zombie(-8400 - 200 * i, y, runner=True)
        elif t > 3.7:
            if not st.get("g"):
                st["g"] = shooter(0.34, 0, 800)
            st["g"](t)
        else:
            look(180, -7, 5)
    return f


def shot_slide():
    tele(-9300, 6530, 12, 0, -5)
    for i in range(6):
        zombie(-9300 - 330 - 120 * i, 6530 + (-1) ** i * 65, runner=True)
    st = {}

    def f(t):
        if t < 0:
            return
        move(2, 0)
        if t < 0.55:
            look(0, -5, 6)
        elif t < 1.45:
            look(-172, -3, 9)
            if not st.get("e"):
                st["e"] = 1
                event("back")
        elif t < 2.5:
            look(0, -6, 9)
        elif not st.get("s"):
            st["s"] = 1
            press("Crouch", 0.2); event("slide")
        else:
            look(4 * math.sin((t - 2.5) * 3), -8, 6)
    return f


def shot_roof():
    tele(-7001, -11500, 1372, 90, -7)
    g = runner(90)

    def f(t):
        if t < 0:
            return
        if t < 0.05:
            con("le.Test.AutoRun 2")
        g(t)
    return f


def shot_roof2():
    tele(8900, -4639, 1712, 0, -9)
    g = runner(0, -9)

    def f(t):
        if t < 0:
            return
        if t < 0.05:
            con("le.Test.AutoRun 2")
        g(t)
    return f


def shot_generator():
    s = D["stations"][0]
    for a in range(0, 360, 45):
        x, y = s["x"] + 105 * math.cos(math.radians(a)), s["y"] + 105 * math.sin(math.radians(a))
        if trace(V3(x, y, s["z"] + 150), V3(x, y, s["z"] - 40)) and not trace(V3(x, y, s["z"] + 150), V3(s["x"], s["y"], s["z"] + 130)):
            break
    st = {}

    def f(t):
        if t < 0:
            return
        if not st.get("p") and t > 0.9:
            st["p"] = 1
            con("le.Test.Press Interact"); event("generator")
        if t < 1.9:
            look(a + 180, -27, 4)
        else:
            look(a + 180 + 75, -8, 2.6)
    tele(x, y, s["z"], a + 180, -14)
    return f


def shot_gate():
    tele(-330, -3780, 0, 68, 5)
    torch(60)
    g = [q for q in actors(S["w"], "LEMechanism") if q.get_actor_location().y < 0][0]
    g.set_editor_property("travel_time", 3.2)
    for x, y in ((-120, -2500), (60, -2350), (150, -2550), (-30, -2150), (90, -2000), (-90, -1900)):
        zombie(x, y, runner=True)
    st = {}

    def f(t):
        if t > 0.25 and not st.get("m"):
            st["m"] = 1
            g.move_to(True); event("gate")
        if t >= 0:
            look(66 + 2 * math.sin(t), 3, 3)
            if t > 2.6:
                move(1, 246)
    return f


def shot_ladder():
    x, y = h(-105, 1210)
    tele(x, y, 2 * H, -90, 12)

    def f(t):
        if t < 0:
            return
        if t < 0.05:
            con("le.Test.AutoRun 1")
        if t > 3.0:
            con("le.Test.AutoRun 0")
        look(-90 if t < 2.6 else -150, 22 if t < 2.4 else -12, 4)
    return f


def shot_shaft():
    torch(320)
    x, y = h(1200, 780)
    tele(x, y, 4 * H, 90, -4)
    st = {}

    def f(t):
        if t < 0:
            return
        if t < 0.05:
            con("le.Test.AutoRun 2")
        if me().get_actor_location().y > h(0, 935)[1] and not st.get("j"):
            st["j"] = 1
            press("Jump", 0.2); event("jump")
        look(90, 3 if t < 0.9 else 28, 5)
    return f


def shot_beam():
    torch(320)
    x, y = h(1330, 1240)
    tele(x, y, 6 * H, 0, -34)

    def f(t):
        if t < 0:
            return
        if t < 0.05:
            con("le.Test.AutoRun 1")
        if t > 0.05 and not S.get("bc"):
            S["bc"] = 1
            press("Crouch", 6.0)
        look(3 * math.sin(t * 2.1), -36 + 5 * math.sin(t * 1.3) + (18 if t > 2.2 else 0), 4)
    return f


def shot_final():
    tele(260, 260, 9 * H + 15, 225, -4)
    a = math.radians(225)
    for d, side, q in ((880, -230, True), (1000, 120, True), (1250, 330, True), (1350, -420, True), (1500, 0, True), (1050, 480, False), (1150, -100, False), (1300, -650, False), (1420, 220, False),
                       (1650, -260, True), (1700, 160, False), (1200, 700, False)):
        x, y = 260 + d * math.cos(a) - side * math.sin(a), 260 + d * math.sin(a) + side * math.cos(a)
        zombie(max(-1110, min(1110, x)), max(-1110, min(1110, y)), 9 * H, runner=q)
    g = shooter(0.33, 0.3, 760)

    def f(t):
        if t < 0:
            return
        g(t)
        move(1 if 1.5 < t < 2.9 else 0, 45)
    return f


def path(points, total):
    """Free camera: (x, y, z, yaw, pitch) eased from the first to the last."""
    def f(t):
        k = min(1.0, max(0.0, (t + 0.0) / total))
        k = k * k * (3 - 2 * k) * 0.35 + k * 0.65
        n = len(points) - 1
        i = min(n - 1, int(k * n))
        u = k * n - i
        a, b = points[i], points[i + 1]
        q = [p + (r - p) * u for p, r in zip(a, b)]
        S["free"] = (V3(*q[:3]), unreal.Rotator(roll=0, pitch=q[4], yaw=q[3]))
    return f


def storm(period):
    for q in actors(S["w"], "LEStormWeather"):
        q.set_editor_property("lightning_period", period)
        q.set_editor_property("lightning_intensity", 16.0 if period < 4 else 6.0)


def shot_city():
    tele(-13000, 12000, 12, 0)
    storm(2.6)
    return path(((-11800, 11200, 2300, -28, -13), (-8300, 9500, 1950, -21, -9)), 5.0)


def shot_hospital():
    tele(-13000, 12000, 12, 0)
    storm(2.2)
    return path(((-4900, 3900, 1500, -39, 6), (-3600, 2900, 2650, -39, 3)), 5.0)


SHOTS = [dict(name=n, make=globals()["shot_" + n], rec=r, pre=p) for n, r, p in (
    ("city", 5.0, 1.2), ("walk", 6.0, 1.2), ("scare", 3.2, 1.0), ("street", 6.0, 0.5), ("reload", 6.0, 0.4), ("slide", 4.4, 0.5), ("roof", 8.0, 0.8),
    ("roof2", 6.0, 0.8), ("generator", 4.5, 1.0), ("gate", 4.6, 0.5), ("ladder", 4.2, 0.8), ("shaft", 4.5, 0.8), ("beam", 4.5, 0.8), ("final", 7.0, 0.55), ("hospital", 5.0, 1.2))
    if not WANTED or n in WANTED]
if globals().get("SHOT_FILE"):  # other shots with the same machinery (Tools/film_moves.py)
    exec(compile(open(os.path.join(unreal.Paths.project_dir(), "Tools", SHOT_FILE)).read(), SHOT_FILE, "exec"), globals())


# ---------------------------------------------------------------------------------------------------------- filming

def add_camera():
    sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    rt = unreal.RenderingLibrary.create_render_target2d(world, SIZE[0], SIZE[1], unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    a = sub.spawn_actor_from_class(unreal.SceneCapture2D, V3(0, 0, 300), unreal.Rotator())
    a.set_editor_property("tags", [unreal.Name("Film")])
    c = a.get_component_by_class(unreal.SceneCaptureComponent2D)
    for k, v in (("texture_target", rt), ("capture_every_frame", False), ("capture_on_movement", False), ("always_persist_rendering_state", True), ("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)):
        c.set_editor_property(k, v)


def lens(comp, on):
    pp = me().get_component_by_class(unreal.CameraComponent).get_editor_property("post_process_settings") if on else unreal.PostProcessSettings()
    for k, v in (("dynamic_global_illumination_method", unreal.DynamicGlobalIlluminationMethod.LUMEN), ("reflection_method", unreal.ReflectionMethod.LUMEN), ("motion_blur_amount", 0.6), ("motion_blur_max", 4.0)):
        pp.set_editor_property("override_" + k, True)
        pp.set_editor_property(k, v)
    comp.set_editor_property("post_process_settings", pp)


def ready():
    w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()
    if not w or not unreal.GameplayStatics.get_player_character(w, 0):
        S["wait"] = 60
        return False
    S["w"] = STATE["world"] = STATE["client_world"] = w
    S["me"] = unreal.GameplayStatics.get_player_character(w, 0)
    S["cam"] = [a for a in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.SceneCapture2D) if a.actor_has_tag("Film")][0]
    S["comp"] = S["cam"].get_component_by_class(unreal.SceneCaptureComponent2D)
    for c in ("le.Cheat.NoDamage 1", "le.Test.Target 0", "le.Companion.Enable 0", "le.Zombies.Zones 0", "le.Zombies.Ambient 0", "t.OverrideFPS %d" % FPS, "r.VSync 0", "t.MaxFPS 0", "r.ScreenPercentage 30"):
        con(c)
    for c in unreal.GameplayStatics.get_all_actors_of_class(w, S["me"].get_class()):
        if c != S["me"]:
            c.set_actor_location(V3(13000, 13000, 200), False, True)
    p = unreal.get_default_object(unreal.load_class(None, "/Script/UnrealEd.EditorPerformanceSettings"))
    p.set_editor_property("bThrottleCPUWhenNotForeground", False)
    return True


def step():
    """One simulation step of the current shot."""
    if S["shot"] is None:
        if not SHOTS:
            return False
        S["shot"] = SHOTS.pop(0)
        con("le.Test.AutoRun 0")
        con("le.Test.AutoRunYaw 0")
        director().despawn_all()
        S.update(z=[], free=None, mode=0, n=0, rec=False, bc=0, gap=50, run=None)
        return True
    if S["gap"] > 0:  # let the last shot's inputs end
        S["gap"] -= 1
        if S["gap"] == 0:
            storm(9.0)
            torch(globals().get("TORCH", 230))
            random.seed(7)
            S["run"] = S["shot"]["make"]()
            S["t"] = -int(S["shot"]["pre"] * FPS)
            lens(S["comp"], S["free"] is None and S["shot"]["name"] not in ("city", "hospital"))
            S["g0"] = unreal.GameplayStatics.get_time_seconds(S["w"])
            note("SHOT %s at %.1f s" % (S["shot"]["name"], time.time() - S["wall"]))
        return True
    t = S["t"] / float(FPS)
    S["rec"] = S["t"] >= 0
    S["run"](t)
    k = 1 - math.exp(-S["speed"] / FPS)
    S["yaw"] += wrap(S["ty"] - S["yaw"]) * k
    S["pitch"] += (S["tp"] - S["pitch"]) * k
    pc = unreal.GameplayStatics.get_player_controller(S["w"], 0)
    pc.set_control_rotation(unreal.Rotator(roll=0, pitch=S["pitch"], yaw=S["yaw"]))
    if S["t"] % S["shot"].get("every", 2) == 0 and S["t"] >= -44:
        if S["free"]:
            loc, rot = S["free"]
            fov = 74.0
        else:
            m = unreal.GameplayStatics.get_player_camera_manager(S["w"], 0)
            loc, rot, fov = m.get_camera_location(), m.get_camera_rotation(), m.get_fov_angle()
        S["cam"].set_actor_location_and_rotation(loc, rot, False, True)
        S["comp"].set_editor_property("fov_angle", fov)
        S["comp"].capture_scene()
        if S["rec"]:
            unreal.RenderingLibrary.export_render_target(S["w"], S["comp"].get_editor_property("texture_target"), DIR, "%s_%04d.jpg" % (S["shot"]["name"], S["n"]))
            if S["shot"].get("side") is not None:  # a second look from beside the player
                l = me().get_actor_location()
                a = math.radians(S["shot"]["side"])
                d = S["shot"].get("dist", 270.0)
                at = V3(l.x + d * math.cos(a), l.y + d * math.sin(a), l.z + 35)
                S["cam"].set_actor_location_and_rotation(at, unreal.MathLibrary.find_look_at_rotation(at, V3(l.x, l.y, l.z + 5)), False, True)
                S["comp"].set_editor_property("fov_angle", 65.0)
                S["comp"].capture_scene()
                unreal.RenderingLibrary.export_render_target(S["w"], S["comp"].get_editor_property("texture_target"), DIR, "%s-side_%04d.jpg" % (S["shot"]["name"], S["n"]))
            if S["shot"].get("watch"):
                S["shot"]["watch"](S["n"])
            S["n"] += 1
    S["t"] += 1
    if S["t"] >= S["shot"]["rec"] * FPS:
        l = me().get_actor_location()
        note("  %d frames, %.2f s of game time, ends at %.0f %.0f feet %.0f, standing zombies %d" % (S["n"], unreal.GameplayStatics.get_time_seconds(S["w"]) - S["g0"], l.x, l.y, feet_z(), len(alive())))
        S["shot"] = None
    return True


def finish_film():
    for c in ("t.OverrideFPS 0", "le.Cheat.NoDamage 0", "le.Companion.Enable 1", "le.Zombies.Zones 1", "le.Zombies.Ambient 1", "le.Test.AutoRun 0", "r.ScreenPercentage 0"):
        con(c)
    p = unreal.get_default_object(unreal.load_class(None, "/Script/UnrealEd.EditorPerformanceSettings"))
    p.set_editor_property("bThrottleCPUWhenNotForeground", True)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()


def encode():
    """Blender (installed on this machine) turns the frames into one mp4 per shot, in the background."""
    exe = r"C:\Program Files\Blender Foundation\Blender 4.2\blender.exe"
    done = os.path.join(DIR, "encoded.txt")
    if os.path.exists(done):
        os.remove(done)
    script = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools", "encode_trailer.py")
    subprocess.Popen([exe, "-b", "-P", script, "--", DIR], stdout=open(os.path.join(DIR, "encode.log"), "w"), stderr=subprocess.STDOUT, creationflags=0x08000000)
    note("encoding started")


def pack():
    json.dump(S["events"], open(os.path.join(DIR, "events.json"), "w"))
    if not PACK:
        encode()
        return
    files = sorted(f for f in os.listdir(DIR) if f.endswith(".jpg"))
    part, size, z = 0, 0, None
    for f in files:
        if z is None or size > 300e6:
            if z:
                z.close()
            z = zipfile.ZipFile(os.path.join(DIR, "frames%d.zip" % part), "w", zipfile.ZIP_STORED)
            part, size = part + 1, 0
        q = os.path.join(DIR, f)
        z.write(q, f)
        size += os.path.getsize(q)
    if z:
        z.close()
    note("packed %d frames in %d parts" % (len(files), part))


def tick(_):
    if S.get("busy"):
        return
    S["busy"] = True
    try:
        ph = S["phase"]
        if S.get("wait", 0) > 0:
            S["wait"] -= 1
        elif ph == 0:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
            unreal.LEGraphTools.configure_play_in_editor(1, True)
            add_camera()
            S.update(phase=1, wait=20)
        elif ph == 1:
            for c in ("le.Cheat.NoDamage 1", "le.Zombies.Zones 0", "le.Zombies.Ambient 0"):
                unreal.SystemLibrary.execute_console_command(None, c)  # before the first zombie gets to the player
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
            S.update(phase=2, wait=120)
        elif ph == 2:
            if ready():
                S.update(phase=3, wait=240)
        elif ph == 3:
            if not step():
                finish_film()
                pack()
                S["phase"] = 4
                note("DONE in %.0f s" % (time.time() - S["wall"]))
    except Exception:
        note("ERROR " + traceback.format_exc())
        S["phase"] = 4
        try:
            finish_film()
        except Exception:
            pass
    S["busy"] = False
    if S["phase"] == 4:
        unreal.unregister_slate_post_tick_callback(S["h"])
    if S["phase"] == 4 or S.get("shot") is None:
        with open(os.path.join(unreal.Paths.project_saved_dir(), OUT), "w") as f:
            f.write("\n".join(LINES) + "\n")


os.makedirs(DIR, exist_ok=True)
for _f in os.listdir(DIR):
    if _f.endswith((".jpg", ".zip")) and (not WANTED or _f.split("_")[0] in WANTED or _f.endswith(".zip")):
        os.remove(os.path.join(DIR, _f))
S.update(phase=0, wall=time.time(), rec=False, n=0)
S["h"] = unreal.register_slate_post_tick_callback(tick)
