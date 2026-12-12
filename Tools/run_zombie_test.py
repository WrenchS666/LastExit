"""
LAST EXIT - scripted 2-player zombie test (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_zombie_test.py"

Rebuilds L_MovementGym (with its nav mesh), starts PIE (listen server + 1 client, 120 ms lag), turns the automatic horde
off and checks, with zombies spawned on purpose:
  escape        the host stands on the 180 cm block, zombies below: they cannot climb or reach him
  hearing       a zombie behind a wall, out of sight: the client sprints nearby, the zombie must investigate
  chase+attack  3 zombies near the standing host: they must find, chase and hit him (server damage, host HP drops)
  client view   the client must see the same zombies, moving, with attack/scream animations (one-shot actions) playing
  death         le.Zombies.KillAll: zombies die on both machines and are removed after their corpse time
  horde         le.Zombies.Enable 1, Max 6: the director must keep 6 zombies around the players
Results: Saved/LE_ZombieTest.txt.
"""

import os
import runpy
import time

import unreal

MAP = "/Game/LastExit/Maps/L_MovementGym"
LINES = []
STATE = {}


def note(msg):
    LINES.append(msg)
    unreal.log("[LE ZombieTest] " + msg)


def fmt(v):
    return "(%.0f, %.0f, %.0f)" % (v.x, v.y, v.z)


def cmd(c):
    unreal.SystemLibrary.execute_console_command(STATE["world"], c)


def worlds():
    try:
        return [w for w in unreal.EditorLevelLibrary.get_pie_worlds(False) if w]
    except Exception:
        return []


def zombies(world):
    cls = unreal.load_class(None, "/Script/LastExit.LEZombieCharacter")
    return list(unreal.GameplayStatics.get_all_actors_of_class(world, cls)) if cls else []


def vitals_hp(char):
    cls = unreal.load_class(None, "/Script/LastExit.LEVitalsComponent")
    comp = char.get_component_by_class(cls) if cls else None
    return comp.get_health() if comp else -1


def snapshot(tag):
    for w in STATE["worlds"]:
        server = w == STATE["world"]
        zs = zombies(w)
        parts = []
        for z in zs:
            ctrl = z.get_controller()
            state = ""
            if ctrl and hasattr(ctrl, "get_state"):
                try:
                    state = str(ctrl.get_state()).split(".")[-1]
                except Exception:
                    state = "?"
            anim = z.get_editor_property("mesh").get_anim_instance()
            action = anim.get_one_shot_name() if anim and hasattr(anim, "get_one_shot_name") else ""
            parts.append("%s %s spd %.0f hp %.0f dead %s%s%s" % (z.get_name()[-6:], fmt(z.get_actor_location()), z.get_velocity().length(),
                                                             z.get_health(), z.is_dead(), " " + state if state else "", (" ACTION " + action) if action else ""))
        players = ["%s %s hp %.0f" % (c.get_name()[-3:], fmt(c.get_actor_location()), vitals_hp(c))
                   for c in unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Character) if "LE_Character" in c.get_class().get_name()]
        note("%s [%s] zombies %d: %s | players: %s" % (tag, "server" if server else "client", len(zs), "; ".join(parts), "; ".join(players)))


class Runner(object):
    def __init__(self):
        self.t0 = time.time()
        self.steps = []
        self.at = 0.0
        self.handle = None

    def add(self, delay, fn):
        self.at += delay
        self.steps.append((self.at, fn))

    def tick(self, dt):
        try:
            now = time.time() - self.t0
            while self.steps and self.steps[0][0] <= now:
                self.steps.pop(0)[1]()
            if not self.steps:
                self.finish()
        except Exception as exc:
            import traceback
            note("ERROR %r %s" % (exc, traceback.format_exc()))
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
        with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_ZombieTest.txt"), "w") as f:
            f.write("\n".join(LINES) + "\n")
        note("done")


def rebuild_gym():
    runpy.run_path(os.path.join(unreal.Paths.project_dir(), "Tools", "build_movement_gym.py"), run_name="__main__")
    note("gym rebuilt")


def begin_play():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
    note("play settings: " + unreal.LEGraphTools.configure_play_in_editor(2, True))


def start_pie():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()


def setup():
    ws = worlds()
    server = None
    for w in ws:
        chars = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.Character)
        if chars and all(c.has_authority() for c in chars):
            server = w
    STATE["world"] = server
    STATE["worlds"] = ws
    chars = [c for c in unreal.GameplayStatics.get_all_actors_of_class(server, unreal.Character) if "LE_Character" in c.get_class().get_name()]
    STATE["host"] = [c for c in chars if c.is_locally_controlled()][0]
    STATE["client"] = [c for c in chars if not c.is_locally_controlled()][0]
    note("%d PIE worlds, players %s" % (len(ws), [c.get_name() for c in chars]))
    for c in ("t.MaxFPS 60", "r.ScreenPercentage 60", "NetEmulation.PktLag 120", "le.Zombies.Enable 0", "le.Zombies.Debug 1", "le.Zombies.KillAll"):
        cmd(c)
    body = STATE["host"].get_components_by_class(unreal.SkeletalMeshComponent)
    for m in body:
        if m.get_name() == "VisibleBody":
            asset = m.get_editor_property("skeletal_mesh_asset")
            anim = m.get_anim_instance()
            note("host visible body %s, anim %s" % (asset.get_name() if asset else None, anim.get_class().get_name() if anim else None))


def place(char, x, y, yaw):
    char.set_actor_location_and_rotation(unreal.Vector(x, y, 100), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), False, True)


def chase_stage(r):
    r.add(1.0, lambda: note("STAGE chase+attack: 3 zombies around the standing host"))
    r.add(0.0, lambda: (place(STATE["host"], -2200, 1500, 0.0), place(STATE["client"], -2200, 2600, 0.0)))
    r.add(0.5, lambda: cmd("le.Zombies.Spawn 3 700 1000"))
    for k in range(6):
        r.add(2.0, lambda k=k: snapshot("chase_%d" % k))


def escape_stage(r):
    # Block_180 of lane 1 is at x -1500+1700 = 200 .. 500, y -900 +-200. Put the host on top, zombies below.
    r.add(1.0, lambda: note("STAGE escape: host on top of the 180 cm block, zombies must stay below"))
    r.add(0.0, lambda: place(STATE["host"], 350, -900, 0.0))
    r.add(0.0, lambda: place(STATE["client"], -2600, 2600, 0.0))
    r.add(0.5, lambda: [spawn_one(unreal.Vector(x, y, 100)) for (x, y) in ((-150, -900), (-100, -800), (-150, -1000))])
    for k in range(4):
        r.add(2.5, lambda k=k: snapshot("escape_%d" % k))


def hearing_stage(r):
    r.add(1.0, lambda: note("STAGE hearing: kill all, one zombie behind the 400 cm wall of lane 2, client sprints on the other side"))
    r.add(0.0, lambda: cmd("le.Zombies.KillAll"))
    r.add(0.5, lambda: place(STATE["host"], -2600, -2600, 0.0))
    # Wall_400 of lane 2 (y -300) is at x 2300..2330. Zombie behind it at x 2600; client sprints toward it from x 1300.
    r.add(0.0, lambda: place(STATE["client"], 1300, -300, 0.0))

    r.add(0.2, lambda: STATE.update(behind=spawn_one(unreal.Vector(2650, -300, 100))))
    r.add(1.0, lambda: snapshot("hearing_before"))
    r.add(0.0, lambda: cmd("le.Test.Target 2"))
    r.add(0.0, lambda: cmd("le.Test.AutoRun 2"))
    r.add(1.2, lambda: cmd("le.Test.AutoRun 0"))
    r.add(0.0, lambda: cmd("le.Test.Target 0"))
    for k in range(3):
        r.add(1.5, lambda k=k: snapshot("hearing_%d" % k))


def director():
    cls = unreal.load_class(None, "/Script/LastExit.LEHordeDirector")
    found = unreal.GameplayStatics.get_all_actors_of_class(STATE["world"], cls)
    return found[0] if found else None


def spawn_one(location, runner=False):
    d = director()
    z = d.spawn_zombie_at(location, runner) if d else None
    note("spawned %s at %s" % (z.get_name() if z else None, fmt(location)))
    return z


def death_and_horde(r):
    r.add(1.0, lambda: note("STAGE death: kill all"))
    r.add(0.0, lambda: cmd("le.Zombies.KillAll"))
    r.add(1.0, lambda: snapshot("dead_1s"))
    r.add(16.0, lambda: snapshot("dead_17s"))
    r.add(0.5, lambda: note("STAGE horde: director on, max 6"))
    r.add(0.0, lambda: (place(STATE["host"], -2200, 1500, 0.0), place(STATE["client"], -2200, 2100, 0.0)))
    r.add(0.0, lambda: cmd("le.Zombies.Max 6"))
    r.add(0.0, lambda: cmd("le.Zombies.Enable 1"))
    for k in range(3):
        r.add(5.0, lambda k=k: snapshot("horde_%d" % k))
    r.add(0.0, lambda: cmd("le.Zombies.Enable 0"))


def main():
    r = Runner()
    r.add(0.0, rebuild_gym)
    r.add(2.0, begin_play)
    r.add(6.0, start_pie)
    r.add(30.0, setup)
    escape_stage(r)
    hearing_stage(r)
    r.add(1.0, lambda: cmd("le.Zombies.KillAll"))
    chase_stage(r)
    death_and_horde(r)
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
