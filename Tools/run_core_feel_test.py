"""
LAST EXIT - core movement / camera / traversal feel measurements (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_core_feel_test.py"            (movement gym)
    ONLY="..." / MAP="/Game/LastExit/Maps/L_City_PostApo" via runpy init_globals

Listen server + 1 client in PIE, NetEmulation.PktLag 100. Every stage is driven on the CLIENT (le.Test.Target 2)
and sampled every frame on the client's own character and camera:
  responsiveness  time to 90 % speed (run / sprint), stop time + distance, 180 deg reversal time
  air             jump height, air time, horizontal speed kept, speed lost on landing, hard-landing lock
  slide           entry / exit speed, duration, distance
  traversal       speed before -> after, time without control (traversal + landing lock), corrections
  camera          view height above the capsule floor (min / max), pitch / roll offsets from the control rotation,
                  vertical shake (frame-to-frame jerk), camera vs the visible body's head, camera inside geometry
Results: Saved/LE_CoreFeelTest.txt.
"""

import math
import os
import time

import unreal

_src_path = os.path.join(unreal.Paths.project_dir(), "Tools", "run_gasp_net_test.py")
with open(_src_path) as _f:
    exec(compile(_f.read().rsplit("\nmain()", 1)[0], _src_path, "exec"), globals())

OUT = "LE_CoreFeelTest.txt"
MAP = globals().get("MAP_OVERRIDE", MAP)


def _finish(self):
    if self.handle is not None:
        unreal.unregister_slate_post_tick_callback(self.handle)
        self.handle = None
    restore_throttle()
    try:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    except Exception:
        pass
    with open(os.path.join(unreal.Paths.project_saved_dir(), OUT), "w") as f:
        f.write("\n".join(LINES) + "\n")
    note("done")


Runner.finish = _finish


def throttle_off():
    try:
        perf = unreal.get_default_object(unreal.load_class(None, "/Script/UnrealEd.EditorPerformanceSettings"))
        perf.set_editor_property("bThrottleCPUWhenNotForeground", False)
        STATE["perf"] = perf
    except Exception as exc:
        note("throttle off failed %r" % (exc,))


def restore_throttle():
    if STATE.get("perf"):
        try:
            STATE["perf"].set_editor_property("bThrottleCPUWhenNotForeground", True)
        except Exception:
            pass


def client_world():
    for w in STATE["worlds"]:
        if w != STATE["world"]:
            return w
    return None


def setup2():
    setup()
    cw = client_world()
    me = [c for c in unreal.GameplayStatics.get_all_actors_of_class(cw, unreal.Character) if c.is_locally_controlled()]
    STATE["cw"] = cw
    STATE["me"] = me[0]
    STATE["pc"] = unreal.GameplayStatics.get_player_controller(cw, 0)
    for c in ("NetEmulation.PktLag 100", "le.Test.Target 2", "le.ParkourDebug 0", "t.MaxFPS 60"):
        cmd(c)
    body = [c for c in STATE["me"].get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == "VisibleBody"]
    STATE["body"] = body[0] if body else None
    note("client character %s, visible body %s" % (STATE["me"].get_name(), STATE["body"].get_name() if STATE["body"] else None))


def move_of(c):
    return c.get_editor_property("character_movement")


def place_client(x, y, yaw, z=Z):
    """Teleports the client's pawn on the server (authoritative) and faces the client's view."""
    place(STATE["client"], x, y, yaw)
    if z != Z:
        STATE["client"].set_actor_location(unreal.Vector(x, y, z), False, True)
    cmd("le.Test.Face %.1f" % yaw)


class Sampler(object):
    def __init__(self, label):
        self.label = label
        self.rows = []
        self.t0 = time.time()

    def __call__(self):
        me = STATE["me"]
        mv = move_of(me)
        v = me.get_velocity()
        cam = STATE["pc"].player_camera_manager
        cl = cam.get_camera_location()
        cr = cam.get_camera_rotation()
        ctrl = STATE["pc"].get_control_rotation()
        loc = me.get_actor_location()
        half = me.get_editor_property("capsule_component").get_scaled_capsule_half_height()
        head = None
        if STATE["body"]:
            for b in ("Head", "head", "mixamorig:Head", "mixamorig_Head"):
                try:
                    p = STATE["body"].get_socket_location(b)
                    if p.x != 0 or p.y != 0:
                        head = p
                        break
                except Exception:
                    pass
        mode = str(mv.movement_mode)
        trav = False
        try:
            trav = mv.is_traversing()
        except Exception:
            pass
        corr = -1
        try:
            corr = mv.get_client_correction_count()
        except Exception:
            pass
        self.rows.append(dict(t=time.time() - self.t0, sp=math.hypot(v.x, v.y), vz=v.z, vx=v.x, vy=v.y,
                              cz=cl.z - (loc.z - half), cl=cl, cp=cr.pitch - ctrl.pitch, cr=cr.roll,
                              head=(head - cl).length() if head else None, mode=mode, trav=trav, corr=corr, loc=loc,
                              fov=cam.get_fov_angle()))


def track(label):
    s = Sampler(label)
    STATE["sampler"] = s
    return s


def end_track():
    s = STATE.get("sampler")
    STATE["sampler"] = None
    return s


def tick_sampler(dt):
    s = STATE.get("sampler")
    if s:
        try:
            s()
        except Exception as exc:
            note("sampler error %r" % (exc,))
            STATE["sampler"] = None


def t_reach(rows, frac, target, start=0.0):
    for r in rows:
        if r["t"] >= start and r["sp"] >= frac * target:
            return r["t"] - start
    return None


def cam_summary(rows):
    if len(rows) < 5:
        return "no samples"
    cz = [r["cz"] for r in rows]
    jerk = []
    for i in range(2, len(rows)):
        dt = max(rows[i]["t"] - rows[i - 1]["t"], 1e-3)
        a = (rows[i]["cz"] - 2 * rows[i - 1]["cz"] + rows[i - 2]["cz"]) / (dt * dt)
        jerk.append(abs(a))
    jerk.sort()
    heads = [r["head"] for r in rows if r["head"] is not None]
    return "eye %.0f..%.0f cm, pitch off %.1f..%.1f, roll %.1f..%.1f, vert accel p50 %.0f p95 %.0f cm/s2, fov %.0f..%.0f, cam-head %s" % (
        min(cz), max(cz), min(r["cp"] for r in rows), max(r["cp"] for r in rows), min(r["cr"] for r in rows),
        max(r["cr"] for r in rows), jerk[len(jerk) // 2] if jerk else 0, jerk[int(len(jerk) * 0.95)] if jerk else 0,
        min(r["fov"] for r in rows), max(r["fov"] for r in rows),
        ("%.0f..%.0f cm" % (min(heads), max(heads))) if heads else "n/a")


# ---------------------------------------------------------------------------------------------------------------

OPEN = globals().get("OPEN_OVERRIDE", (-2200.0, 2100.0))


def stage_ground(r):
    def go(name, mode, yaw_off, secs, target):
        def start():
            note("STAGE %s" % name)
            place_client(OPEN[0], OPEN[1], 0.0)
        r.add(1.0, start)
        r.add(0.8, lambda: (track(name), run(mode, yaw_off)(), STATE.__setitem__("corr0", move_of(STATE["me"]).get_client_correction_count())))
        r.add(secs, run(0))

        def stop():
            s = end_track()
            rows = s.rows
            stop_at = secs
            run_rows = [x for x in rows if x["t"] < stop_at]
            vmax = max(x["sp"] for x in run_rows) if run_rows else 0
            t90 = t_reach(rows, 0.9, target)
            after = [x for x in rows if x["t"] >= stop_at]
            t_stop = None
            for x in after:
                if x["sp"] < 20:
                    t_stop = x["t"] - stop_at
                    break
            d_stop = 0.0
            if after:
                a0 = after[0]["loc"]
                end = next((x for x in after if x["sp"] < 20), after[-1])["loc"]
                d_stop = math.hypot(end.x - a0.x, end.y - a0.y)
            note("  %s: max %.0f cm/s, t90%%(%d) %s s, stop %s s over %.0f cm, corrections %s | %s" % (
                name, vmax, target, ("%.2f" % t90) if t90 is not None else "never", ("%.2f" % t_stop) if t_stop is not None else ">1.2",
                d_stop, rows[-1]["corr"] - STATE.get("corr0", 0), cam_summary(run_rows)))
        r.add(1.2, stop)
    go("run_forward", 1, 0.0, 1.6, 500)
    go("strafe", 1, 90.0, 1.4, 350)
    go("sprint", 2, 0.0, 2.0, 700)

    # Reversal while running.
    def rev_start():
        note("STAGE reverse")
        place_client(OPEN[0], OPEN[1], 0.0)
    r.add(1.0, rev_start)
    r.add(0.8, lambda: (track("reverse"), run(1, 0.0)()))
    r.add(1.2, run(1, 180.0))

    def rev_end():
        s = end_track()
        run(0)()
        t_flip = None
        for x in s.rows:
            if x["t"] > 1.2 and x["vx"] < -0.9 * 300:
                t_flip = x["t"] - 1.2
                break
        note("  reverse 500 -> -300: %s s" % (("%.2f" % t_flip) if t_flip else ">1.2"))
    r.add(1.2, rev_end)


def stage_air(r):
    def jump_start():
        note("STAGE sprint jump")
        place_client(OPEN[0], OPEN[1] - 600, 0.0)
    r.add(1.0, jump_start)
    r.add(0.5, run(2))
    r.add(1.2, lambda: (track("jump"), cmd("le.Test.Press Jump 0.2")))
    r.add(1.6, None)

    def jump_end():
        s = end_track()
        run(0)()
        rows = s.rows
        z0 = rows[0]["loc"].z
        peak = max(x["loc"].z for x in rows) - z0
        air = [x for x in rows if "FALLING" in x["mode"].upper()]
        air_t = (air[-1]["t"] - air[0]["t"]) if air else 0
        before = rows[0]["sp"]
        in_air = sum(x["sp"] for x in air) / len(air) if air else 0
        land_i = next((i for i, x in enumerate(rows) if air and x["t"] > air[-1]["t"]), None)
        after = rows[land_i + 6]["sp"] if land_i is not None and land_i + 6 < len(rows) else None
        note("  jump: height %.0f cm, air %.2f s, speed before %.0f / in air %.0f / 0.1 s after landing %s | %s" % (
            peak, air_t, before, in_air, ("%.0f" % after) if after is not None else "?", cam_summary(rows)))
    r.add(0.0, jump_end)

    for up in (700, 1000, 1300):
        def drop_start(up=up):
            note("STAGE fall %d (launch up %d cm/s while running)" % (up, up))
            place_client(OPEN[0], OPEN[1], 0.0)
        r.add(1.0, drop_start)
        r.add(0.5, run(1))
        r.add(0.8, lambda up=up: (track("fall"), cmd("le.Test.Target 2"), cmd("le.Test.Launch %d 500" % up)))
        r.add(3.0, None)

        def drop_end(up=up):
            s = end_track()
            run(0)()
            rows = s.rows
            air = [x for x in rows if "FALLING" in x["mode"].upper()]
            if not air:
                note("  no fall detected")
                return
            land_t = air[-1]["t"]
            impact = min(x["vz"] for x in air)
            post = [x for x in rows if x["t"] > land_t]
            slow = [x for x in post if x["sp"] < 420]
            lock = (slow[-1]["t"] - land_t) if slow else 0.0
            note("  fall %d: impact %.0f cm/s, speed after landing min %.0f, below 420 cm/s for %.2f s | %s" % (
                up, impact, min(x["sp"] for x in post) if post else -1, lock, cam_summary(rows)))
        r.add(0.0, drop_end)


def stage_slide(r):
    def start():
        note("STAGE slide")
        place_client(OPEN[0], OPEN[1] - 600, 0.0)
    r.add(1.0, start)
    r.add(0.5, lambda: (track("slide"), cmd("le.Test.Slide 0 1.3 1.2")))
    r.add(3.2, None)

    def end():
        s = end_track()
        rows = s.rows
        sl = [x for x in rows if "CUSTOM" in x["mode"].upper()]
        if not sl:
            note("  no slide (mode never custom)")
            return
        d = math.hypot(sl[-1]["loc"].x - sl[0]["loc"].x, sl[-1]["loc"].y - sl[0]["loc"].y)
        note("  slide: enter %.0f, exit %.0f cm/s, %.2f s, %.0f cm | %s" % (sl[0]["sp"], sl[-1]["sp"], sl[-1]["t"] - sl[0]["t"], d, cam_summary(sl)))
    r.add(0.0, end)


def stage_traversal(r):
    for name, front, expected in OBSTACLES:
        if name == "wall_400":
            continue

        def start(n=name, e=expected, f=front):
            note("STAGE traversal %s (expected %s)" % (n, e))
            place_client(f - 450, LANE_Y[1], 0.0)
        r.add(1.0, start)
        r.add(0.5, lambda: (track("trav"), run(2)(), STATE.__setitem__("corr0", move_of(STATE["me"]).get_client_correction_count())))
        r.add(2.6, run(0))

        def end(n=name, f=front):
            s = end_track()
            rows = s.rows
            tr = [i for i, x in enumerate(rows) if x["trav"]]
            if not tr:
                xmax = max(x["loc"].x for x in rows)
                note("  %s: NO TRAVERSAL (reached x %.0f, obstacle at %.0f)" % (n, xmax, f))
                return
            i0, i1 = tr[0], tr[-1]
            before = rows[max(0, i0 - 2)]["sp"]
            after = [x["sp"] for x in rows[i1 + 1:i1 + 30]]
            t_after = None
            for x in rows[i1 + 1:]:
                if x["sp"] >= 0.9 * before:
                    t_after = x["t"] - rows[i1]["t"]
                    break
            note("  %s: speed before %.0f, exit %.0f, back to 90%% after %s s, traversal %.2f s, corrections %d | %s" % (
                n, before, after[0] if after else -1, ("%.2f" % t_after) if t_after is not None else "never",
                rows[i1]["t"] - rows[i0]["t"], rows[-1]["corr"] - STATE.get("corr0", 0), cam_summary(rows[i0:i1 + 1])))
        r.add(0.4, end)


def stage_crouch(r):
    def start():
        note("STAGE crouch")
        place_client(OPEN[0], OPEN[1], 0.0)
    r.add(1.0, start)
    r.add(0.5, lambda: (track("crouch"), cmd("le.Test.Press Crouch 1.2")))
    r.add(1.8, None)

    def end():
        s = end_track()
        note("  crouch: %s" % cam_summary(s.rows))
    r.add(0.0, end)


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    r.add(0.0, throttle_off)
    r.add(0.1, open_map)
    r.add(8.0, begin_play)
    r.add(30.0, setup2)
    only = globals().get("ONLY")
    for name, fn in (("ground", stage_ground), ("air", stage_air), ("slide", stage_slide), ("crouch", stage_crouch),
                     ("traversal", stage_traversal)):
        if not only or name in only.split(","):
            fn(r)
    r.add(0.5, lambda: (cmd("le.Test.Target 0"), cmd("le.Test.AutoRun 0")))
    # Steps with fn None are pure waits.
    r.steps = [(t, (fn if fn else (lambda: None))) for t, fn in r.steps]
    r.start()
    STATE["sample_handle"] = unreal.register_slate_post_tick_callback(tick_sampler)


main()
