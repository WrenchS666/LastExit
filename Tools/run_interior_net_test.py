"""
LAST EXIT - scripted 2-player interior parkour test (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_interior_net_test.py"

Needs the PIE settings "Play As Listen Server", 2 players, "Run Under One Process" (Editor Preferences > Level
Editor > Play) and the map /Game/LastExit/Maps/L_City_PostApo open. The script starts PIE, adds 120 ms of
simulated lag, then moves the host and the client through fixed spots in block (-2, 1) of the generated city
(the server teleports the pawns) and drives them with the le.Test.* commands (sprinting into a sill vaults automatically):

  1 host: sprint in through the south door of Apt_-2_1_W         client: sprint up the stairs of Apt_-2_1_E
  2 host: sprint up the west stairs of Apt_-2_1_W                client: vault out of a ground-floor window (E side)
  3 host: vault out of a ground-floor window of Apt_-2_1_W       client: vault out of the window under the
          (west side)                                                    lowest fire-escape landing

After every stage it logs "[LE NetTest]" lines and le.Test.Report (position, movement mode, corrections of every
character, as seen by the server and by the client). PIE stops by itself when the run is done. Results are
also written to Saved/LE_InteriorNetTest.txt. Nothing in the project is modified.
"""

import os
import time

import unreal

CELL, BLOCK, FLOOR_H, WALL_T = 5000.0, 3600.0, 400.0, 30.0
Z = 120.0  # capsule centre above the ground floor


def _block_buildings(i, j):
    cx, cy = (i + 0.5) * CELL, (j + 0.5) * CELL
    alley = 450.0
    w = (BLOCK - alley) / 2 - 100
    d = BLOCK - 600
    west = (cx - (w + alley) / 2 - w / 2, cy - d / 2, cx - (w + alley) / 2 + w / 2, cy + d / 2)
    east = (cx + (w + alley) / 2 - w / 2, cy - d / 2, cx + (w + alley) / 2 + w / 2, cy + d / 2)
    return west, east


W, E = _block_buildings(-2, 1)
W_MID_X = (W[0] + W[2]) / 2
WINDOW_Y = [E[1] + (3000 - 4 * 520) / 2 + k * 520 for k in range(5)]  # ground-floor window centres (5 per side)

# Each stage: (name, host spot (x, y, yaw), client spot, seconds of sprinting). Sprinting into a sill auto-vaults
# (ULEParkourComponent::bAutoTraverseWhenSprinting), so no jump press is needed.
STAGES = [
    ("door_and_stairs",
     (W_MID_X, W[1] - 350, 90.0), (E[0] + WALL_T + 80, E[1] + WALL_T + 190, 0.0), 3.0),
    ("west_stairs_and_window",
     (W[0] + WALL_T + 60 + 130, W[1] + WALL_T + 90, 90.0), (E[2] - 330, WINDOW_Y[4], 0.0), 2.5),
    ("window_vaults",
     (W[0] + 330, WINDOW_Y[2], 180.0), (E[2] - 330, WINDOW_Y[0], 0.0), 2.5),
]

LINES = []


def note(msg):
    LINES.append(msg)
    unreal.log("[LE NetTest] " + msg)


def cmd(c):
    # Needs a world context: a None context trips an engine assertion (GetWorldFromContextObject).
    unreal.SystemLibrary.execute_console_command(STATE["world"], c)


def server_world():
    worlds = []
    try:
        worlds = list(unreal.EditorLevelLibrary.get_pie_worlds(False))
    except Exception:
        pass
    if not worlds:
        try:
            worlds = [unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_game_world()]
        except Exception:
            worlds = []
    for w in worlds:
        if w is None:
            continue
        chars = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Character)
        if chars and all(c.has_authority() for c in chars):
            return w, chars
    return None, []


def place(char, spot):
    x, y, yaw = spot
    char.set_actor_location_and_rotation(unreal.Vector(x, y, Z), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), False, True)
    char.get_editor_property("character_movement").set_editor_property("velocity", unreal.Vector(0, 0, 0))


def describe(char):
    p = char.get_actor_location()
    return "(%.0f, %.0f, %.0f)" % (p.x, p.y, p.z)


class Runner(object):
    def __init__(self):
        self.t0 = time.time()
        self.steps = []
        self.handle = None
        self.at = 0.0

    def add(self, delay, fn, label=""):
        self.at += delay
        self.steps.append((self.at, fn, label))

    def tick(self, dt):
        try:
            now = time.time() - self.t0
            while self.steps and self.steps[0][0] <= now:
                _, fn, label = self.steps.pop(0)
                fn()
            if not self.steps:
                self.finish()
        except Exception as exc:  # never leave the callback registered after an error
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
        out = os.path.join(unreal.Paths.project_saved_dir(), "LE_InteriorNetTest.txt")
        with open(out, "w") as f:
            f.write("\n".join(LINES) + "\n")
        note("done, results in " + out)

    def start(self):
        self.handle = unreal.register_slate_post_tick_callback(self.tick)


STATE = {}


def begin_play():
    note("PIE start (listen server + 1 client expected)")
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()


def setup():
    world, chars = server_world()
    note("server world %s, %d characters" % (world.get_name() if world else None, len(chars)))
    host = [c for c in chars if c.is_locally_controlled()]
    remote = [c for c in chars if not c.is_locally_controlled()]
    if not host or not remote:
        raise RuntimeError("need a host and a client character (got %d / %d)" % (len(host), len(remote)))
    STATE["world"], STATE["host"], STATE["client"] = world, host[0], remote[0]
    for c in ("NetEmulation.PktLag 120", "le.NetDebug 1", "le.AbilityDebug 1", "le.ParkourDebug 1", "le.Test.AutoRun 0",
              "le.Test.Target 0"):
        cmd(c)


def stage_steps(runner, name, host_spot, client_spot, run_s):
    def teleport():
        note("STAGE %s: host -> %s, client -> %s" % (name, host_spot, client_spot))
        place(STATE["host"], host_spot)
        place(STATE["client"], client_spot)

    def face():
        cmd("le.Test.Target 1")
        cmd("le.Test.Face %.1f" % host_spot[2])
        cmd("le.Test.Target 2")
        cmd("le.Test.Face %.1f" % client_spot[2])
        cmd("le.Test.Target 0")
        cmd("le.Test.Report")

    def go():
        note("STAGE %s: run" % name)
        cmd("le.Test.AutoRun 2")

    def stop():
        cmd("le.Test.AutoRun 0")

    def report():
        note("STAGE %s: end host %s client %s" % (name, describe(STATE["host"]), describe(STATE["client"])))
        cmd("le.Test.Report")

    runner.add(1.0, teleport)
    runner.add(1.5, face)
    runner.add(0.5, go)
    runner.add(run_s, stop)
    runner.add(1.5, report)


def run():
    runner = Runner()
    runner.add(0.0, begin_play)
    runner.add(30.0, setup)
    for (name, h, c, run_s) in STAGES:
        stage_steps(runner, name, h, c, run_s)
    runner.add(1.0, lambda: note("all stages finished"))
    runner.start()
    return runner


if __name__ == "__main__":
    RUNNER = run()
