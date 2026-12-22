"""
LAST EXIT - traversal gym test (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_traversal_gym_test.py"

Opens /Game/LastExit/Maps/L_TraversalGym, PIE listen server + 1 client (one process, NetEmulation.PktLag 100) and drives
the client through the gym with the test driver (le.Test.*): facade climbing sill to sill up to the roof (look up +
jump held), vaulting into a ground-floor window, sprinting into glass, the tower's back ladder, the open elevator
(button), the roof bridge (button) and the street barricade (button). Positions are read on the server and the client.
Results: Saved/LE_GymTest.txt.
"""

import math
import os
import sys
import time

import unreal

_city = os.path.join(unreal.Paths.project_dir(), "Tools", "run_zombie_city_test.py")
with open(_city) as _f:
    exec(compile(_f.read().rsplit("\nmain()", 1)[0], _city, "exec"), globals())

sys.path.insert(0, os.path.join(unreal.Paths.project_dir(), "Tools"))
import importlib  # noqa: E402
import gym_layout as GL  # noqa: E402
importlib.reload(GL)

MAP = "/Game/LastExit/Maps/L_TraversalGym"
OUT = "LE_GymTest.txt"
HH = 92.0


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


class GameClock(object):
    """time.time() in slowed game time: with the world slowed down by K the simulation gets K times finer steps, so the
    result does not depend on how busy the machine is. Runner delays and all measured durations stay in game seconds."""

    def __init__(self, module, k):
        self.module, self.k, self.t0 = module, k, module.time()

    def time(self):
        return self.t0 + (self.module.time() - self.t0) / self.k

    def __getattr__(self, name):
        return getattr(self.module, name)


def slow_motion(k):
    globals()["time"] = GameClock(time, k)
    for w in worlds():
        unreal.GameplayStatics.set_global_time_dilation(w, 1.0 / k)
    cmd("NetEmulation.PktLag %d" % int(100 * k))
    note("slow motion x%.0f" % k)


def cmd_any(text):
    unreal.SystemLibrary.execute_console_command(None, text)


def gym_setup():
    if not STATE.get("setup_tries"):
        # Movement at the game's speed even when the graphics card is busy with something else. (2 = back to normal)
        cmd_any("ShowFlag.Rendering %d" % (2 if STATE.get("render") else 0))
    ws = worlds()
    ready = len(ws) >= 2 and all(players(w) for w in ws)
    if not ready and STATE.get("setup_tries", 0) < 40:
        STATE["setup_tries"] = STATE.get("setup_tries", 0) + 1
        RUNNER.postpone(3.0)
        RUNNER.steps.insert(0, (time.time() - RUNNER.t0 + 3.0, gym_setup))
        return
    server = None
    for w in ws:
        chars = players(w)
        if chars and all(c.has_authority() for c in chars):
            server = w
    STATE["world"] = server
    STATE["client_world"] = [w for w in ws if w != server][0]
    chars = players(server)
    STATE["host"] = [c for c in chars if c.is_locally_controlled()][0]
    STATE["client"] = [c for c in chars if not c.is_locally_controlled()][0]
    STATE["client_local"] = [c for c in players(STATE["client_world"]) if c.is_locally_controlled()][0]
    note("%d PIE worlds, players %s" % (len(ws), [c.get_name() for c in chars]))
    try:
        perf = unreal.get_default_object(unreal.load_class(None, "/Script/UnrealEd.EditorPerformanceSettings"))
        STATE["throttle"] = perf.get_editor_property("bThrottleCPUWhenNotForeground")
        perf.set_editor_property("bThrottleCPUWhenNotForeground", False)
        STATE["throttle_name"] = "bThrottleCPUWhenNotForeground"
    except Exception as exc:
        note("throttle: %r" % (exc,))
    for c in ("r.ScreenPercentage 70", "NetEmulation.PktLag 100", "le.Cheat.NoDamage 1", "le.Test.Target 2", "le.Companion.Enable 1"):
        cmd(c)
    # The gym has ambient zombies; one standing in a slide lane or doorway decides the result. Restored in end_summary.
    cmd("le.Zombies.Enable 0")
    d = director()
    if d:
        d.despawn_all()
    STATE["corr0"] = corrections()
    if STATE.get("slow"):
        slow_motion(STATE["slow"])


def corrections():
    try:
        return STATE["client_local"].get_editor_property("character_movement").get_client_correction_count()
    except Exception:
        return -1


def feet(c):
    return c.get_actor_location().z - HH


def where(tag):
    s, c = STATE["client"], STATE["client_local"]
    ls, lc = s.get_actor_location(), c.get_actor_location()
    mode = ""
    try:
        mode = str(c.get_editor_property("character_movement").get_editor_property("movement_mode")).split(".")[-1].split(":")[0]
    except Exception:
        pass
    note("  %s: client feet %.0f at %s | server feet %.0f | gap %.0f cm | mode %s" % (
        tag, lc.z - HH, fmt(lc), ls.z - HH, (ls - lc).length(), mode))
    return lc


def put(x, y, z_feet, yaw, pitch=0.0):
    """Teleport the client (server copy) and set its view."""
    place(STATE["client"], x, y, yaw, z_feet + HH + 2)
    cmd("le.Test.Face %.0f %.0f" % (yaw, pitch))


def world_of(name, lx, ly):
    p = [q for q in GL.PLACEMENTS if q[0] == name][0]
    a = math.radians(p[3])
    return (p[1] + lx * math.cos(a) - ly * math.sin(a), p[2] + lx * math.sin(a) + ly * math.cos(a))


def actors(world, cls_name):
    cls = getattr(unreal, cls_name, None)
    cls = cls.static_class() if cls else unreal.load_class(None, "/Script/LastExit." + cls_name)
    found = list(unreal.GameplayStatics.get_all_actors_of_class(world, cls)) if cls else []
    if not found:
        note("  (no %s in %s)" % (cls_name, world.get_name()))
    return found


def by_label(world, cls_name, part):
    for a in actors(world, cls_name):
        if part in a.get_name() or part in a.get_actor_label() if hasattr(a, "get_actor_label") else False:
            return a
    return None


def nearest(world, cls_name, x, y, z):
    best, bd = None, 1e9
    for a in actors(world, cls_name):
        l = a.get_actor_location()
        d = math.sqrt((l.x - x) ** 2 + (l.y - y) ** 2 + (l.z - z) ** 2)
        if d < bd:
            best, bd = a, d
    return best


# ---------------------------------------------------------------------------------------------------------------

def facade_stage(r):
    x, y = world_of("FacadeHouse", 200, -60)

    def start():
        note("STAGE facade (window column A, look up 35, jump held): stand on the first sill, no window-to-window climb")
        put(x, y, 0, 90, 35)
    r.add(1.0, start)
    r.add(1.5, lambda: where("in front of the facade"))
    # Window-to-window climbing is off (bAllowFacadeClimb): the first sill is reached, the next ones are not.
    for i, expect in enumerate([90, 90, 90]):
        r.add(0.2, lambda: cmd("le.Test.Face 90 35"))
        r.add(0.1, lambda: cmd("le.Test.Press Jump 0.9"))
        r.add(2.6, lambda i=i, expect=expect: STATE.setdefault("climb", []).append((expect, where("jump %d (expect feet %d)" % (i + 1, expect)))))

    def summary():
        ok = sum(1 for (e, l) in STATE.get("climb", []) if abs(l.z - HH - e) < 25)
        note("  facade result: %d / %d ledges reached" % (ok, len(STATE.get("climb", []))))
    r.add(0.1, summary)


def window_vault_stage(r):
    x, y = world_of("FacadeHouse", 200, -350)

    def start():
        note("STAGE dive through an open ground-floor window (sprint + jump)")
        put(x, y, 0, 90, 0)
        cmd("le.Test.AutoRun 2")
    r.add(1.0, start)
    r.add(0.6, lambda: cmd("le.Test.Press Jump 0.1"))
    r.add(2.2, lambda: cmd("le.Test.AutoRun 0"))

    def check():
        l = where("after sprinting at the window")
        note("  inside the house: %s (y %.0f, wall at %.0f)" % (l.y > 600 + GL.WALL_T, l.y, 600 + GL.WALL_T))
    r.add(1.0, check)


def glass_stage(r):
    x, y = world_of("FacadeHouse", 800, -350)

    def start():
        note("STAGE dive through glass (ground-floor window column C, sprint + jump)")
        STATE["glass_s"] = nearest(STATE["world"], "LEBreakableGlass", x, 615, 195)
        STATE["glass_c"] = nearest(STATE["client_world"], "LEBreakableGlass", x, 615, 195)
        note("  pane %s broken: server %s client %s" % (STATE["glass_s"].get_name(), STATE["glass_s"].is_broken(), STATE["glass_c"].is_broken()))
        put(x, y, 0, 90, 0)
        cmd("le.Test.AutoRun 2")
    r.add(1.0, start)
    r.add(0.6, lambda: cmd("le.Test.Press Jump 0.1"))
    r.add(1.8, lambda: cmd("le.Test.AutoRun 0"))

    def check():
        l = where("after sprinting into the glass")
        note("  pane broken: server %s client %s; inside: %s" % (STATE["glass_s"].is_broken(), STATE["glass_c"].is_broken(), l.y > 630))
    r.add(1.2, check)


def ladder_stage(r):
    tb = GL.building("Tower")
    x, y = world_of("Tower", 150, tb["d"] + 5 + 120)

    def start():
        note("STAGE tower back ladder (%.0f cm)" % tb["height"])
        put(x, y, 0, -90, 0)
        STATE["ladder_t0"] = time.time()
        cmd("le.Test.AutoRun 1")
    r.add(1.0, start)
    for t in (2, 5):
        r.add(t if t == 2 else 3, lambda t=t: where("%d s on the ladder" % t))
    r.add(5.0, lambda: where("10 s"))
    r.add(0.1, lambda: cmd("le.Test.AutoRun 0"))

    def check():
        l = where("ladder end")
        note("  on the tower roof: %s (feet %.0f, roof %.0f)" % (abs(l.z - HH - tb["height"]) < 30, l.z - HH, tb["height"]))
    r.add(1.0, check)


def elevator_stage(r):
    E = GL.ELEVATOR
    bx, by = E["x0"] - 40, E["y0"] - 40
    px, py = E["x0"] + 70, E["y0"] + 60

    def start():
        note("STAGE open elevator (button at the bottom, ride up %.0f cm)" % E["top"])
        yaw = math.degrees(math.atan2(by - py, bx - px))
        put(px, py, 10, yaw, -20)
    r.add(1.0, start)
    r.add(1.2, lambda: cmd("le.Test.Press Interact"))
    r.add(3.0, lambda: where("3 s after the button"))
    r.add(5.0, lambda: where("8 s after the button"))

    def off():
        l = where("top")
        note("  platform reached the roof: %s" % (abs(l.z - HH - E["top"]) < 40))
        cmd("le.Test.Face 0 0")
        cmd("le.Test.AutoRun 1")
    r.add(0.1, off)
    r.add(1.8, lambda: cmd("le.Test.AutoRun 0"))

    def check():
        l = where("walked off onto the tower roof")
        note("  on the tower roof: %s" % (l.x > E["x1"] and abs(l.z - HH - E["top"]) < 30))
    r.add(0.8, check)


def bridge_stage(r):
    Bq = GL.BRIDGE
    bx, by = Bq["hinge_x"] - 120, Bq["y"] - 180

    def start():
        note("STAGE roof bridge (starts raised; button on the west roof)")
        STATE["bridge_s"] = nearest(STATE["world"], "LEMechanism", Bq["hinge_x"], Bq["y"], Bq["z"])
        STATE["bridge_c"] = nearest(STATE["client_world"], "LEMechanism", Bq["hinge_x"], Bq["y"], Bq["z"])
        note("  bridge alpha before: server %.2f client %.2f" % (STATE["bridge_s"].get_alpha(), STATE["bridge_c"].get_alpha()))
        put(bx - 100, by - 60, Bq["z"], math.degrees(math.atan2(60, 100)), -15)
    r.add(1.0, start)
    r.add(1.0, lambda: cmd("le.Test.Press Interact"))

    def lowered():
        note("  bridge alpha 5 s after the button: server %.2f client %.2f (0 = down)" % (STATE["bridge_s"].get_alpha(), STATE["bridge_c"].get_alpha()))
        put(Bq["hinge_x"] - 80, Bq["y"], Bq["z"], 0, 0)
        cmd("le.Test.AutoRun 1")
    r.add(5.0, lowered)
    r.add(3.5, lambda: cmd("le.Test.AutoRun 0"))

    def check():
        l = where("after crossing")
        note("  crossed to the east roof: %s (x %.0f > %.0f)" % (l.x > Bq["hinge_x"] + Bq["length"], l.x, Bq["hinge_x"] + Bq["length"]))
    r.add(0.8, check)


def barricade_stage(r):
    Bc = GL.BARRICADE
    bx, by = Bc["x"] - 200, Bc["width"] * 0.5 + 60

    def start():
        note("STAGE street barricade (button)")
        STATE["barr_s"] = nearest(STATE["world"], "LEMechanism", Bc["x"], Bc["y"], 0)
        STATE["barr_c"] = nearest(STATE["client_world"], "LEMechanism", Bc["x"], Bc["y"], 0)
        put(bx - 150, by - 60, 0, math.degrees(math.atan2(60, 150)), -20)
    r.add(1.0, start)
    r.add(1.0, lambda: cmd("le.Test.Press Interact"))
    r.add(3.5, lambda: note("  barricade alpha 3.5 s after the button: server %.2f client %.2f (1 = up)" % (
        STATE["barr_s"].get_alpha(), STATE["barr_c"].get_alpha())))


def stairs_stage(r):
    b = GL.building("FacadeHouse")
    x0, y0 = GL.stair_origin(b)
    H = GL.FLOOR_H
    note_once = []

    def flight(f, which):
        def go():
            if which == "A":
                x, y = world_of("FacadeHouse", x0 + 60, y0 - 60)
                put(x, y, f * H, 90, 0)
            else:
                x, y = world_of("FacadeHouse", x0 + 180, y0 + 360)
                put(x, y, f * H + H / 2, -90, 0)
            cmd("le.Test.AutoRun 1")
        return go

    def check(f, which):
        def c():
            cmd("le.Test.AutoRun 0")
            expect = f * H + (H / 2 if which == "A" else H)
            l = where("floor %d flight %s (expect feet %.0f)" % (f, which, expect))
            STATE.setdefault("stairs", []).append(abs(l.z - HH - expect) < 25)
        return c
    r.add(1.0, lambda: (note("STAGE stairs, FacadeHouse: every flight from the ground floor to the top floor"), park_mate()))
    for f in range(b["floors"] - 1):
        for which in ("A", "B"):
            r.add(0.5, flight(f, which))
            r.add(1.8, check(f, which))

    def hatch():
        hx0, hy0, hx1, hy1 = GL.roof_hatch(b)
        x, y = world_of("FacadeHouse", (hx0 + hx1) * 0.5, hy0 + 30)
        put(x, y, (b["floors"] - 1) * H, 90, 0)
        cmd("le.Test.AutoRun 1")
    r.add(0.5, hatch)
    r.add(3.5, lambda: cmd("le.Test.AutoRun 0"))

    def done():
        l = where("roof hatch ladder (expect feet %.0f)" % b["height"])
        ok = STATE.get("stairs", [])
        note("  stairs result: %d / %d flights climbed; roof via hatch: %s" % (sum(ok), len(ok), abs(l.z - HH - b["height"]) < 25))
    r.add(0.5, done)


def sprint_parapet_stage(r):
    def start():
        note("STAGE sprint into the roof parapet (must stay on the roof)")
        put(300, 1000, GL.building("FacadeHouse")["height"], -90, 0)
        cmd("le.Test.AutoRun 2")
    r.add(1.0, start)
    r.add(1.6, lambda: cmd("le.Test.AutoRun 0"))

    def check():
        l = where("after sprinting into the parapet")
        note("  still on the roof: %s" % (abs(l.z - HH - 1360) < 25 and l.y > 600))
    r.add(0.8, check)


def air_mantle_stage(r):
    def start():
        note("STAGE jump + push forward at a 2.6 m container (air mantle, no tag needed)")
        put(2650, -760, 0, 90, 0)
        cmd("le.Test.AutoRun 1")
    r.add(1.0, start)
    r.add(0.35, lambda: cmd("le.Test.Press Jump 0.1"))
    r.add(1.3, lambda: cmd("le.Test.AutoRun 0"))
    r.add(1.5, lambda: None)  # let the mantle finish before the next teleport

    def check():
        l = where("after the jump")
        note("  on top of the container: %s" % (abs(l.z - HH - 260) < 25))
    r.add(0.5, check)


def cam_sample(tag):
    """Sampler: the client's eye above its feet and the eye's distance to its own neck (self-intersection)."""
    c = STATE["client_local"]
    cam = c.get_component_by_class(unreal.CameraComponent)
    if not cam:
        return
    eye = cam.get_world_location()
    feet = c.get_actor_location().z - HH
    neck_d = -1.0
    try:
        vb = c.get_editor_property("visible_body")
        for bone in ("neck_01", "neck_02", "Neck", "mixamorig:Neck"):
            if vb.get_bone_index(bone) >= 0:
                n = vb.get_socket_location(bone)
                neck_d = math.hypot(eye.x - n.x, eye.y - n.y)
                break
    except Exception:
        pass
    STATE.setdefault("cam", {}).setdefault(tag, []).append((eye.z - feet, neck_d, eye.z))


def cam_report(tag, label):
    v = STATE.get("cam", {}).get(tag, [])
    if not v:
        note("  %s: no camera samples" % label)
        return
    eyes = [e for (e, n, z) in v]
    necks = [n for (e, n, z) in v if n >= 0]
    note("  %s: eye above feet min %.0f / avg %.0f / max %.0f cm; eye-to-neck (horizontal) max %s cm; eye z range %.0f..%.0f (%d samples)" % (
        label, min(eyes), sum(eyes) / len(eyes), max(eyes), ("%.0f" % max(necks)) if necks else "?", min(z for (e, n, z) in v), max(z for (e, n, z) in v), len(v)))


def view_stage(r):
    def flat():
        note("STAGE first-person view: standing, stairs, turning in place, window dive")
        put(300, -200, 0, 90, 0)
        STATE["sampler"] = lambda: cam_sample("flat")
    r.add(1.0, flat)
    r.add(1.5, lambda: (STATE.update(sampler=None), cam_report("flat", "standing still")))

    b = GL.building("FacadeHouse")
    x0, y0 = GL.stair_origin(b)

    def bodycam():
        return STATE["client_local"].get_component_by_class(unreal.LEBodycamComponent)

    def stairs(tag, dip):
        def go():
            bodycam().set_editor_property("grounded_head_dip", float(dip))
            x, y = world_of("FacadeHouse", x0 + 60, y0 - 60)
            put(x, y, 0, 90, 0)
        def run():
            cmd("le.Test.AutoRun 1")
            STATE["sampler"] = lambda: cam_sample(tag)
        return go, run
    for tag, dip, label in (("stairs_old", 500, "walking up a flight, eye follows the head freely (old)"),
                            ("stairs", 4, "walking up a flight, eye held near standing height (new)")):
        go, run = stairs(tag, dip)
        r.add(0.5, go)
        r.add(0.6, run)
        r.add(1.4, lambda tag=tag, label=label: (cmd("le.Test.AutoRun 0"), STATE.update(sampler=None), cam_report(tag, label)))

    def turn():
        put(300, -200, 0, 0, 0)
        STATE["turn_i"] = 0
        STATE["sampler"] = lambda: cam_sample("turn")
    r.add(0.8, turn)
    for i, yaw in enumerate((60, 120, 180, 240, 300, 0, 150, 300)):
        r.add(0.25, lambda yaw=yaw: cmd("le.Test.Face %d 0" % yaw))
    r.add(0.8, lambda: (STATE.update(sampler=None), cam_report("turn", "turning in place (8 snaps of 60-150 deg)")))

    def dive():
        x, y = world_of("FacadeHouse", 200, -350)
        put(x, y, 0, 90, 0)
        cmd("le.Test.AutoRun 2")
        STATE["sampler"] = lambda: cam_sample("dive")
    r.add(0.5, dive)
    r.add(0.6, lambda: cmd("le.Test.Press Jump 0.1"))
    r.add(1.6, lambda: (cmd("le.Test.AutoRun 0"), STATE.update(sampler=None), cam_report("dive", "window dive (sill at 90, lintel at 300)")))


def park_mate():
    """After the start check, remove the client's teammate: it follows into stairwells, windows and slide lanes and
    makes the scripted runs depend on where it happens to stand."""
    for m in unreal.GameplayStatics.get_all_actors_of_class(STATE["world"], unreal.Character):
        try:
            if m.get_companion_leader() == STATE["client"]:
                ctrl = m.get_controller()
                m.destroy_actor()
                if ctrl:
                    ctrl.destroy_actor()
        except Exception:
            pass


def basics_stage(r):
    def start():
        note("STAGE basics: AI teammate at start, gravity / jump, stamina")
        c = STATE["client"]
        mates = []
        for m in unreal.GameplayStatics.get_all_actors_of_class(STATE["world"], unreal.Character):
            try:
                if m.get_companion_leader() is not None:
                    mates.append(m)
            except Exception:
                pass
        mine = [m for m in mates if m.get_companion_leader() == c]
        note("  teammates on the server: %d; the client's: %s" % (len(mates), ("%.1f m away" % (mine[0].get_distance_to(c) / 100.0)) if mine else "NONE"))
        mv = STATE["client_local"].get_editor_property("character_movement")
        note("  client movement: gravity scale %.2f, jump z %.0f" % (mv.get_editor_property("gravity_scale"), mv.get_editor_property("jump_z_velocity")))
        put(300, -200, 0, 90, 0)
    r.add(1.0, start)

    r.add(0.5, park_mate)

    def moves():
        return [STATE["client"].get_editor_property("character_movement"), STATE["client_local"].get_editor_property("character_movement")]

    def jump_with(jz):
        def go():
            for mv in moves():
                mv.set_editor_property("jump_z_velocity", float(jz))
            put(1100, -350, 0, 180, 0)  # open street: nothing to vault within reach
        def press():
            c = STATE["client_local"]
            STATE["jump"] = {"base": c.get_actor_location().z, "max": c.get_actor_location().z, "t0": time.time(), "land": None, "air": False}
            cmd("le.Test.Press Jump 0.1")

            def sample():
                j = STATE["jump"]
                z = STATE["client_local"].get_actor_location().z
                j["max"] = max(j["max"], z)
                falling = "FALLING" in str(STATE["client_local"].get_editor_property("character_movement").get_editor_property("movement_mode")).upper()
                if falling:
                    j["air"] = True
                elif j["air"] and j["land"] is None:
                    j["land"] = time.time()
            STATE["sampler"] = sample
        def done():
            STATE["sampler"] = None
            j = STATE["jump"]
            air = (j["land"] - j["t0"]) if j["land"] else -1
            note("  jump z %d: apex %.0f cm above the start, %.2f s from the press to landing" % (jz, j["max"] - j["base"], air))
        return go, press, done
    for jz in (605, 660, 720):
        go, press, done = jump_with(jz)
        r.add(0.8, go)
        r.add(1.0, press)
        r.add(1.8, done)
    r.add(0.2, lambda: ([mv.set_editor_property("jump_z_velocity", 605.0) for mv in moves()], cmd("le.Test.AutoRun 2")))

    def stamina():
        cmd("le.Test.AutoRun 0")
        try:
            v = STATE["client"].get_component_by_class(unreal.LEVitalsComponent)
            note("  stamina after 6 s of sprint: %.0f / %.0f" % (v.get_stamina(), v.get_editor_property("max_stamina")))
        except Exception as exc:
            note("  stamina: %r" % (exc,))
    r.add(6.0, stamina)


def mode_of(c):
    return str(c.get_editor_property("character_movement").get_editor_property("movement_mode")).upper()


def parkour_feel_stage(r):
    def no_climb():
        note("STAGE parkour feel: no climbing a 2.6 m container from a standstill (tap jump, no forward)")
        park_mate()
        put(2650, -620, 0, 90, 0)
    r.add(1.0, no_climb)
    r.add(0.8, lambda: cmd("le.Test.Press Jump 0.1"))

    def no_climb_check():
        l = where("after tapping jump at the container")
        note("  stayed on the ground (no climb): %s" % (l.z - HH < 50))
    r.add(1.8, no_climb_check)

    def vault_turn():
        note("STAGE vault a barrier while turning to look back mid-vault")
        STATE["corr_v"] = corrections()
        put(300, -265, 0, 90, 0)  # barrier at (300, -150): 2 m wide, 60 cm deep, 72 cm high; front face at y -180
    r.add(0.5, vault_turn)
    r.add(0.8, lambda: cmd("le.Test.Press Jump 0.1"))
    r.add(0.15, lambda: cmd("le.Test.Face 270 0"))  # look back while the vault runs

    def vault_check():
        l = where("after the vault (looking back)")
        note("  over the barrier: %s (y %.0f > -100); corrections during it: %d" % (l.y > -100, l.y, corrections() - STATE["corr_v"]))
    r.add(1.5, vault_check)

    def roof_jump():
        note("STAGE jump over the roof parapet and look back at the building mid-air (no input)")
        STATE["corr_r"] = corrections()
        put(300, 690, GL.building("FacadeHouse")["height"], 270, 0)  # facing the street over the front parapet
    r.add(0.5, roof_jump)
    r.add(0.8, lambda: cmd("le.Test.Press Jump 0.1"))
    r.add(0.5, lambda: cmd("le.Test.Face 90 0"))
    r.add(2.5, lambda: None)

    def roof_check():
        l = where("after the roof jump")
        note("  not pulled back onto the roof: %s (feet %.0f); corrections: %d" % (l.z - HH < 100, l.z - HH, corrections() - STATE["corr_r"]))
    r.add(0.5, roof_check)

    def slide(tag, hold):
        def go():
            put(-1200, -420, 0, 0, 0)
        def start():
            c = STATE["client_local"]
            STATE["slide"] = {"start": None, "end": None, "p0": None, "p1": None, "v0": 0.0}
            cmd("le.Test.Slide 0 1.2 %.2f" % hold)

            def sample():
                sl = STATE["slide"]
                c = STATE["client_local"]
                custom = "CUSTOM" in mode_of(c)
                v = c.get_velocity()
                if custom and sl["start"] is None:
                    sl["start"], sl["p0"], sl["v0"] = time.time(), c.get_actor_location(), math.hypot(v.x, v.y)
                if not custom and sl["start"] is not None and sl["end"] is None:
                    sl["end"], sl["p1"] = time.time(), c.get_actor_location()
                sl.setdefault("log", []).append((time.time(), c.get_actor_location(), math.hypot(v.x, v.y), "slide" if custom else "-"))
            STATE["sampler"] = sample
        def done():
            STATE["sampler"] = None
            sl = STATE["slide"]
            lg = sl.get("log", [])
            prev = None
            for q in lg:
                if prev and prev[2] - q[2] > 120:
                    near = []
                    for o in unreal.GameplayStatics.get_all_actors_of_class(STATE["client_world"], unreal.Actor):
                        if o == STATE["client_local"]:
                            continue
                        try:
                            org, ext = o.get_actor_bounds(True)
                        except Exception:
                            continue
                        dx = max(0.0, abs(org.x - q[1].x) - ext.x)
                        dy = max(0.0, abs(org.y - q[1].y) - ext.y)
                        if math.hypot(dx, dy) < 60 and org.z + ext.z > 20:
                            near.append(o.get_name())
                    note("    speed %.0f -> %.0f at (%.0f, %.0f) %s; near: %s" % (prev[2], q[2], q[1].x, q[1].y, q[3], near[:6]))
                prev = q
            if lg:
                note("    from (%.0f, %.0f) to (%.0f, %.0f)" % (lg[0][1].x, lg[0][1].y, lg[-1][1].x, lg[-1][1].y))
            if sl["start"] and sl["end"]:
                note("  %s: entered at %.0f cm/s, slid %.2f s over %.1f m" % (tag, sl["v0"], sl["end"] - sl["start"], (sl["p1"] - sl["p0"]).length() / 100.0))
            else:
                note("  %s: no complete slide recorded (start %s, end %s)" % (tag, sl["start"] is not None, sl["end"] is not None))
        return go, start, done
    r.add(0.5, lambda: (note("STAGE slide length from a sprint"), cmd("le.NetDebug 1")))
    for tag, hold in (("slide, crouch held", 2.5), ("slide, crouch tapped (0.15 s)", 0.15), ("slide, tapped again", 0.15), ("slide, tapped 0.05 s", 0.05)):
        go, start, done = slide(tag, hold)
        r.add(0.5, go)
        r.add(0.8, start)
        r.add(4.5, done)
    r.add(0.1, lambda: cmd("le.NetDebug 0"))


def parkour_comps():
    return [STATE[k].get_component_by_class(unreal.LEParkourComponent) for k in ("client", "client_local")]


def flow_track(trigger=None, action=None):
    """Sampler: records the client's motion every frame; runs action once when trigger(location, falling) is true."""
    f = STATE["flow"] = {"s": [], "fired": None, "t0": time.time()}

    def sample():
        c = STATE["client_local"]
        l, v, m = c.get_actor_location(), c.get_velocity(), mode_of(c)
        kind = "fly" if "FLYING" in m else "fall" if "FALLING" in m else "custom" if "CUSTOM" in m else "walk"
        prev = f["s"][-1] if f["s"] else None
        now = time.time()
        # Root motion moves the capsule without a meaningful velocity: speed from the positions.
        sp = math.hypot(l.x - prev[1].x, l.y - prev[1].y) / max(1e-3, now - prev[0]) if prev else 0.0
        f["s"].append((now, l, v, kind, sp))
        if f["fired"] is None and trigger and trigger(l, v, kind):
            f["fired"] = now
            action()
    STATE["sampler"] = sample


def span(kind):
    t = [x[0] for x in STATE["flow"]["s"] if x[3] == kind]
    return (t[-1] - t[0]) if t else 0.0


def phases(s):
    kinds = []
    for x in s:
        if not kinds or kinds[-1][0] != x[3]:
            kinds.append([x[3], x[1], x[2]])
    return "; ".join("%s at (%.0f, %.0f) feet %.0f v %.0f/%.0f" % (k, l.x, l.y, l.z - HH, math.hypot(v.x, v.y), v.z) for k, l, v in kinds[:9])


def flow_stage(r):
    def clear():
        note("STAGE flow: speed and time through obstacles")
        place(STATE["host"], 3600, -2000, 0, 150)
        STATE["corr_f"] = corrections()
    r.add(0.5, clear)

    def rates(v, m):
        for p in parkour_comps():
            p.set_editor_property("vault_play_rate", v)
            p.set_editor_property("mantle_play_rate", m)
    press = lambda: cmd("le.Test.Press Jump 0.1")

    for label, v, m in (("old rate 1.0", 1.0, 1.0), ("new rate", 1.9, 2.1)):
        def barrier(v=v, m=m):
            rates(v, m)
            put(300, -560, 0, 90, 0)
        r.add(1.0, barrier)
        r.add(0.8, lambda: (flow_track(lambda l, vel, k: l.y > -285, press), cmd("le.Test.AutoRun 2")))

        def barrier_done(label=label):
            cmd("le.Test.AutoRun 0")
            STATE["sampler"] = None
            s = STATE["flow"]["s"]
            fly = [x for x in s if x[3] == "fly"]
            before = max([x[4] for x in s if not fly or x[0] < fly[0][0]] or [0])
            after = [x for x in s if fly and x[0] > fly[-1][0]]
            v0 = math.hypot(after[1][2].x, after[1][2].y) if len(after) > 1 else -1
            note("  sprint over the 72 cm barrier, %s: in the vault %.2f s, speed %.0f before, %.0f right after; end y %.0f" % (label, span("fly"), before, v0, s[-1][1].y))
        r.add(2.4, barrier_done)

        def cont():
            put(2650, -900, 0, 90, 0)
        r.add(0.5, cont)
        r.add(0.1, lambda: cmd("le.NetDebug 1"))
        r.add(0.8, lambda: (flow_track(lambda l, vel, k: l.y > -720, press), cmd("le.Test.AutoRun 2")))

        def cont_done(label=label):
            cmd("le.Test.AutoRun 0")
            STATE["sampler"] = None
            s = STATE["flow"]["s"]
            fly = [x for x in s if x[3] == "fly"]
            after = [x for x in s if fly and x[0] > fly[-1][0]]
            v0 = math.hypot(after[1][2].x, after[1][2].y) if len(after) > 1 else -1
            note("  sprint jump onto the 2.6 m container, %s: mantle %.2f s, %.0f cm/s right after; reached the top: %s" % (
                label, span("fly"), v0, any(abs(x[1].z - HH - 260) < 25 for x in after)))
            note("    phases: " + phases(s))
            i1 = next((i for i, x in enumerate(s) if fly and x[0] > fly[-1][0]), 0)
            note("    speed after the mantle: " + " ".join("%.2fs:%.0f" % (x[0] - s[i1][0], math.hypot(x[2].x, x[2].y)) for x in s[i1:i1 + 40:4]))
        r.add(2.8, cont_done)
        r.add(0.0, lambda: cmd("le.NetDebug 0"))

    H = GL.building("FacadeHouse")["height"]

    def roof(tag, trig_x):
        r.add(1.0, lambda: put(300, 900, H, 0, 0))
        r.add(0.8, lambda: (flow_track(lambda l, vel, k: l.x > trig_x, press), cmd("le.Test.AutoRun 2")))

        def done():
            cmd("le.Test.AutoRun 0")
            STATE["sampler"] = None
            s = STATE["flow"]["s"]
            i0 = next((i for i, x in enumerate(s) if x[0] == STATE["flow"]["fired"]), 0)
            end = next((x for x in s[i0:] if x[1].x > 1870 and x[3] == "walk"), None)
            low = min(x[1].z for x in s[i0:]) - HH
            note("  roof to roof over 8 m, %s: on the other roof %s, %.2f s from the press; lowest feet %.0f (roof %.0f), in vault/mantle %.2f s, end %s" % (
                tag, bool(end) and abs(end[1].z - HH - H) < 30, (end[0] - STATE["flow"]["fired"]) if end else -1, low, H, span("fly"), fmt(s[-1][1])))
            kinds = []
            for x in s[i0:]:
                if not kinds or kinds[-1][0] != x[3]:
                    kinds.append([x[3], x[1], x[2]])
            note("    phases: " + "; ".join("%s at x %.0f feet %.0f v %.0f/%.0f" % (k, l.x, l.z - HH, math.hypot(v.x, v.y), v.z) for k, l, v in kinds[:9]))
        r.add(4.0, done)
    roof("Space at the parapet", 890)
    roof("Space 1.5 m early", 800)

    def coyote():
        put(2350, 1200, H, 180, 0)
    r.add(1.0, coyote)
    r.add(0.8, lambda: (flow_track(lambda l, vel, k: k == "fall", press), cmd("le.Test.AutoRun 2")))

    def coyote_done():
        cmd("le.Test.AutoRun 0")
        STATE["sampler"] = None
        s = STATE["flow"]["s"]
        note("  Space just after running off an edge: jumped %s (max up speed %.0f)" % (max(x[2].z for x in s) > 300, max(x[2].z for x in s)))
    r.add(1.6, coyote_done)

    r.add(1.5, lambda: put(1100, -350, 0, 180, 0))

    def buf():
        flow_track(lambda l, vel, k: k == "fall" and vel.z < -100 and l.z - HH < 45, press)
        press()
    r.add(1.0, buf)

    def buf_done():
        STATE["sampler"] = None
        s = STATE["flow"]["s"]
        jumps = sum(1 for a, b in zip(s, s[1:]) if a[3] == "walk" and b[3] == "fall")
        note("  Space pressed just before landing: %d jumps from 2 presses" % jumps)
        note("  corrections in the flow stage: %d" % (corrections() - STATE["corr_f"]))
    r.add(2.2, buf_done)


def end_summary():
    cmd_any("ShowFlag.Rendering 2")
    cmd("le.Zombies.Enable 1")
    cmd("le.Test.Target 0")
    note("client corrections during the test: %d" % (corrections() - STATE.get("corr0", 0)))


def main():
    global RUNNER
    STATE["slow"] = globals().get("SLOW", 0)  # runpy init_globals: {"SLOW": 4.0} on a busy machine
    r = Runner()
    RUNNER = r
    r.add(0.0, begin_play)
    r.add(4.0, start_pie)
    r.add(30.0, gym_setup)
    basics_stage(r)
    flow_stage(r)
    parkour_feel_stage(r)
    if globals().get("ONLY") == "flow":
        r.add(0.5, end_summary)
        r.add(0.1, lambda: cmd("le.Cheat.NoDamage 0"))
        r.handle = unreal.register_slate_post_tick_callback(r.tick)
        return
    view_stage(r)
    stairs_stage(r)
    sprint_parapet_stage(r)
    air_mantle_stage(r)
    facade_stage(r)
    window_vault_stage(r)
    glass_stage(r)
    ladder_stage(r)
    elevator_stage(r)
    bridge_stage(r)
    barricade_stage(r)
    r.add(0.5, end_summary)
    r.add(0.1, lambda: cmd("le.Cheat.NoDamage 0"))
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
