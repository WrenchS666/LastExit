"""
LAST EXIT - scripted 2-player test of the GASP (Game Animation Sample) movement (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_gasp_net_test.py"

Needs the PIE settings "Play As Listen Server", 2 players, "Run Under One Process". Opens
/Game/LastExit/Maps/L_MovementGym, starts PIE, adds 120 ms of simulated lag and drives the host (lane 1) and the client
(lane 2) with the le.Test.* commands:

  locomotion  open ground: run forward, strafe, backwards, sprint, stop, 90 degree turn while running
  obstacles   each lane obstacle on its own: 90 cm barricade, car, 180 cm block, 290 cm climbable wall, window, 400 cm wall
  landing     launched 900 cm/s up from the server
  slide       sprint + crouch
  cheat       client asks the server for a traversal onto a ledge that does not exist (must be rejected)

After every stage it logs le.Test.Report (motion-matching database and animation, movement mode, GASP gait, montage,
corrections) and checks the retargeted body: the distance between the hidden GASP driver's bones and the visible
body's bones (near zero = retarget works; large = the visible body is not following). Results:
Saved/LE_GASPNetTest.txt. Nothing in the project is modified.
"""

import os
import time

import unreal

MAP = "/Game/LastExit/Maps/L_MovementGym"
X0 = -1500.0
LANE_Y = (-900.0, -300.0)  # host, client
Z = 100.0
LINES = []
STATE = {}


def note(msg):
    LINES.append(msg)
    unreal.log("[LE GASPTest] " + msg)


def cmd(c):
    unreal.SystemLibrary.execute_console_command(STATE["world"], c)


def fmt(v):
    return "(%.0f, %.0f, %.0f)" % (v.x, v.y, v.z)


def server_world():
    worlds = []
    try:
        worlds = list(unreal.EditorLevelLibrary.get_pie_worlds(False))
    except Exception:
        pass
    for w in worlds:
        if w is None:
            continue
        chars = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Character)
        if chars and all(c.has_authority() for c in chars):
            return w, chars, worlds
    return None, [], worlds


def place(char, x, y, yaw):
    char.set_actor_location_and_rotation(unreal.Vector(x, y, Z), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), False, True)
    char.get_editor_property("character_movement").set_editor_property("velocity", unreal.Vector(0, 0, 0))


def body_check(tag):
    """Driver (hidden GASP mannequin) vs visible body: bone distance, anim classes, visibility."""
    for w in STATE["worlds"]:
        for c in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Character):
            comps = c.get_components_by_class(unreal.SkeletalMeshComponent)
            driver = c.get_editor_property("mesh")
            body = [m for m in comps if m.get_name() == "VisibleBody"]
            if not body:
                note("%s %s: no VisibleBody" % (tag, c.get_name()))
                continue
            body = body[0]
            dists = []
            for bone in ("hand_r", "foot_l", "head", "pelvis"):
                a = driver.get_socket_location(bone)
                b = body.get_socket_location(bone)
                dists.append("%s %.1f" % (bone, (a - b).length()))
            da = driver.get_anim_instance()
            ba = body.get_anim_instance()
            note("%s %s [%s %s] class %s driver anim %s body anim %s | driver->body cm: %s | body mesh %s" % (
                tag, c.get_name(), "server" if c.has_authority() else "client",
                "local" if c.is_locally_controlled() else "other", c.get_class().get_name(),
                da.get_class().get_name() if da else None, ba.get_class().get_name() if ba else None,
                ", ".join(dists), body.get_editor_property("skeletal_mesh_asset").get_name() if body.get_editor_property("skeletal_mesh_asset") else None))


class Runner(object):
    def __init__(self):
        self.t0 = time.time()
        self.steps = []
        self.handle = None
        self.at = 0.0

    def add(self, delay, fn):
        self.at += delay
        self.steps.append((self.at, fn))

    def tick(self, dt):
        try:
            now = time.time() - self.t0
            while self.steps and self.steps[0][0] <= now:
                _, fn = self.steps.pop(0)
                fn()
            if not self.steps:
                self.finish()
        except Exception as exc:
            note("ERROR %r" % (exc,))
            self.steps = []
            self.finish()

    def finish(self):
        if self.handle is not None:
            unreal.unregister_slate_post_tick_callback(self.handle)
            self.handle = None
        try:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        except Exception:
            pass
        out = os.path.join(unreal.Paths.project_saved_dir(), "LE_GASPNetTest.txt")
        with open(out, "w") as f:
            f.write("\n".join(LINES) + "\n")
        note("done, results in " + out)

    def start(self):
        self.handle = unreal.register_slate_post_tick_callback(self.tick)


def open_map():
    note("loading " + MAP)
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)


def play_settings():
    """2 players, listen server, one process (LEGraphTools.configure_play_in_editor, editor module LastExitEditor)."""
    try:
        note("play settings: " + unreal.LEGraphTools.configure_play_in_editor(2, True))
    except Exception as exc:
        note("play settings failed: %r" % (exc,))


def begin_play():
    play_settings()
    note("PIE start (listen server + 1 client)")
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()


def setup():
    world, chars, worlds = server_world()
    note("server world %s, %d characters, %d PIE worlds" % (world.get_name() if world else None, len(chars), len(worlds)))
    host = [c for c in chars if c.is_locally_controlled()]
    remote = [c for c in chars if not c.is_locally_controlled()]
    if not host or not remote:
        raise RuntimeError("need a host and a client character (got %d / %d)" % (len(host), len(remote)))
    STATE.update(world=world, worlds=worlds, host=host[0], client=remote[0])
    # Lighter rendering for the two PIE viewports (this editor has had D3D12 GPU crashes during long PIE runs).
    for c in ("t.MaxFPS 60", "r.ScreenPercentage 60", "NetEmulation.PktLag 120", "le.ParkourDebug 1", "le.Test.AutoRun 0", "le.Test.AutoRunYaw 0", "le.Test.Target 0"):
        cmd(c)
    body_check("SPAWN")


def report(tag):
    def fn():
        note("REPORT " + tag)
        cmd("le.Test.Report")
    return fn


def put_both(x, yaw):
    def fn():
        place(STATE["host"], x, LANE_Y[0], yaw)
        place(STATE["client"], x, LANE_Y[1], yaw)
    return fn


def face(yaw):
    return lambda: cmd("le.Test.Face %.1f" % yaw)


def run(mode, yaw_offset=0.0):
    def fn():
        cmd("le.Test.AutoRunYaw %.1f" % yaw_offset)
        cmd("le.Test.AutoRun %d" % mode)
    return fn


def locomotion(r):
    # Open ground behind the spawns (x -2200..-900); run along +Y would hit lane dividers, so use the area at y 1500+.
    def put_open():
        place(STATE["host"], -2200, 1500, 0.0)
        place(STATE["client"], -2200, 2100, 0.0)
    for name, mode, off, secs in (("run_forward", 1, 0.0, 1.6), ("strafe_right", 1, 90.0, 1.4),
                                  ("backwards", 1, 180.0, 1.4), ("sprint", 2, 0.0, 1.8)):
        r.add(1.0, lambda: note("STAGE locomotion"))
        r.add(0.0, put_open)
        r.add(0.5, face(0.0))
        r.add(0.4, run(mode, off))
        r.add(0.35, report(name + "_start"))
        r.add(secs - 0.35, report(name))
        r.add(0.0, lambda: body_check("MOVING"))
        r.add(0.0, run(0))
        r.add(0.25, report(name + "_stop"))
        r.add(1.2, report(name + "_idle"))
    # Turn while running.
    r.add(0.5, put_open)
    r.add(0.5, face(0.0))
    r.add(0.3, run(1))
    r.add(1.0, face(90.0))
    r.add(0.3, report("turn_90_while_running"))
    r.add(0.8, run(0))


OBSTACLES = (  # (name, obstacle front x, expected)
    ("barricade_90x40", X0 + 400, "hurdle"),
    ("car", X0 + 1000, "mantle onto the cabin"),
    ("block_180", X0 + 1700, "mantle"),
    ("wall_250_climbable", X0 + 2400, "climb (2.5 m)"),
    ("window", X0 + 3100, "hurdle through the window"),
    ("wall_400", X0 + 3800, "nothing"),
)


def obstacles(r):
    for name, front, expected in OBSTACLES:
        r.add(1.0, lambda n=name, e=expected: note("STAGE obstacle %s (expected %s)" % (n, e)))
        r.add(0.0, put_both(front - 450, 0.0))
        r.add(0.5, face(0.0))
        r.add(0.3, run(2))
        for k in range(4):
            r.add(0.35, report("%s_%d" % (name, k)))
        r.add(0.0, run(0))
        r.add(1.2, report(name + "_after"))
        r.add(0.0, lambda n=name: note("STAGE %s end host %s client %s" % (n, fmt(STATE["host"].get_actor_location()), fmt(STATE["client"].get_actor_location()))))
    # Jump press in front of the block (not sprint auto-traversal): walking up and pressing Jump.
    r.add(1.0, lambda: note("STAGE jump press at block_180"))
    r.add(0.0, put_both(X0 + 1700 - 160, 0.0))
    r.add(0.5, face(0.0))
    r.add(0.3, lambda: cmd("le.Test.Press Jump"))
    r.add(0.4, report("jump_press_block"))
    r.add(1.5, report("jump_press_block_after"))


def landing_slide_cheat(r):
    r.add(1.0, lambda: note("STAGE landing"))
    r.add(0.0, lambda: (place(STATE["host"], -2200, 1500, 0.0), place(STATE["client"], -2200, 2100, 0.0)))
    r.add(0.5, lambda: cmd("le.Test.Launch 900 0"))
    r.add(0.6, report("airborne"))
    r.add(1.3, report("landed"))
    r.add(1.0, lambda: note("STAGE slide"))
    r.add(0.0, lambda: (place(STATE["host"], -2200, 1500, 0.0), place(STATE["client"], -2200, 2100, 0.0)))
    r.add(0.5, lambda: cmd("le.Test.Slide 0 1.2 0.9"))
    r.add(1.5, report("sliding"))
    r.add(1.5, report("after_slide"))
    r.add(1.0, lambda: note("STAGE cheat: client fakes a traversal"))
    r.add(0.0, lambda: cmd("le.Test.Target 2"))
    r.add(0.1, lambda: cmd("le.Test.FakeTraversal"))
    r.add(0.1, lambda: cmd("le.Test.Target 0"))
    r.add(1.5, report("after_fake"))


def rebuild_gym():
    note("rebuilding the movement gym (Tools/build_movement_gym.py)")
    import runpy
    runpy.run_path(os.path.join(unreal.Paths.project_dir(), "Tools", "build_movement_gym.py"), run_name="__main__")


def main():
    r = Runner()
    r.add(0.0, rebuild_gym)
    r.add(2.0, open_map)
    r.add(8.0, begin_play)
    r.add(30.0, setup)
    locomotion(r)
    obstacles(r)
    landing_slide_cheat(r)
    r.add(0.5, lambda: body_check("END"))
    r.add(0.5, lambda: note("all stages finished"))
    r.start()


main()
