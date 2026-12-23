"""
LAST EXIT - abilities and zombie pressure (Unreal Editor Python):  py "<ProjectDir>/Tools/run_abilities_test.py"

2 players on L_Grayhollow. The client hooks itself up a wall, kicks a group of zombies, then stands in the main street and keeps firing for a
minute while the number of zombies after it is counted. Results: Saved/LE_AbilitiesTest.txt.
"""
import math
import os

import unreal

_t = os.path.join(unreal.Paths.project_dir(), "Tools", "run_traversal_gym_test.py")
with open(_t) as _f:
    exec(compile(_f.read().rsplit("\nmain()", 1)[0], _t, "exec"), globals())

MAP = "/Game/LastExit/Maps/L_Grayhollow"
OUT = "LE_AbilitiesTest.txt"
RES = []


def ok(name, good, text=""):
    RES.append((name, bool(good)))
    note("%s %s %s" % ("ok  " if good else "FAIL", name, text))


def pos(who="client_local"):
    return STATE[who].get_actor_location()


def move():
    return STATE["client_local"].get_component_by_class(unreal.LECharacterMovementComponent)


def zombies():
    return [z for z in actors(STATE["world"], "LEZombieCharacter") if not z.is_dead()]


def after_client():
    n = 0
    for z in zombies():
        ai = z.get_controller()
        if ai and ai.get_target() == STATE["client"]:
            n += 1
    return n


def wall_view(x, y):
    """A facade 8 to 24 m away with something to hook 5 m up, seen from x, y: (yaw, pitch, distance)."""
    w = STATE["world"]
    for k in range(24):
        yaw = k * 15
        a, p = math.radians(yaw), math.radians(22)
        d = unreal.Vector(math.cos(a) * math.cos(p), math.sin(a) * math.cos(p), math.sin(p))
        s = unreal.Vector(x, y, 170)
        h = unreal.SystemLibrary.line_trace_single(w, s, s + d * 2600.0, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        if h and 900 < h.to_tuple()[3] < 2400 and abs(h.to_tuple()[7].z) < 0.3:
            return yaw, 22, h.to_tuple()[3]
    return None


def hook(r):
    def aim():
        note("GRAPPLE HOOK")
        cmd("le.Zombies.Enable 0")
        STATE["view"] = wall_view(-9600, 6650)
        note("  view %s" % (STATE["view"],))
        yaw, pitch, _ = STATE["view"] or (0, 22, 0)
        put(-9600, 6650, 12, yaw, pitch)
        STATE["track"] = []
    r.add(0.5, aim)

    def fire():
        STATE["corr"] = corrections()
        STATE["p0"] = pos()
        cmd("le.Test.Press Grapple")
    r.add(1.5, fire)
    for _ in range(40):
        r.add(0.05, lambda: STATE["track"].append((pos(), pos("client"), move().is_grappling())))

    def done():
        t, a = STATE["track"], STATE["p0"]
        far = max((p - a).length() for p, _, _ in t)
        up = max(p.z - a.z for p, _, _ in t)
        apart = max((p - q).length() for p, q, _ in t)
        ok("hook pulls the player", any(g for _, _, g in t) and far > 500, "moved %.0f cm, up %.0f cm, client and server at most %.0f cm apart, corrections %d" % (far, up, apart, corrections() - STATE["corr"]))
        ok("hook cooldown runs", move().get_grapple_cooldown_remaining() > 1.0, "%.1f s" % move().get_grapple_cooldown_remaining())
    r.add(0.2, done)


def kick(r):
    def setup():
        note("KICK")
        put(-9600, 6650, 12, 0)
        cmd("le.Zombies.Enable 1")
        d = actors(STATE["world"], "LEHordeDirector")[0]
        STATE["mine"] = [z for z in (d.spawn_zombie_at(unreal.Vector(-9600 + 150, 6650 + s, 110), False) for s in (-70, 40)) if z]
    r.add(6.5, setup)
    r.add(0.4, lambda: cmd("le.Test.Press Kick"))
    r.add(0.7, lambda: ok("kick knocks zombies down", sum(z.is_knocked_down() for z in STATE["mine"]) >= 1, "%d of %d" % (sum(z.is_knocked_down() for z in STATE["mine"]), len(STATE["mine"]))))


def pressure(r):
    def start():
        note("PRESSURE: 60 s in the main street, a shot every 4 s")
        cmd("le.Zombies.KillAll")
        put(-7600, 6650, 12, 0)
        STATE["n"], STATE["active"] = [], []
    r.add(0.5, start)
    for i in range(60):
        def tick(i=i):
            STATE["n"].append(after_client())
            STATE["active"].append(len(zombies()))
            if i % 4 == 0:
                cmd("le.Test.Press Fire")
        r.add(1.0, tick)

    def done():
        n, a = STATE["n"], STATE["active"]
        ok("at most 6 zombies after one player", max(n) <= 6, "after the client: most %d, on average %.1f; zombies in the world: most %d" % (max(n), sum(n) / len(n), max(a)))
        ok("there still are zombies", max(a) >= 4)
    r.add(0.1, done)


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    r.add(0.0, begin_play)
    r.add(8.0, start_pie)
    r.add(40.0, gym_setup)
    r.add(1.0, lambda: note("start"))
    for n in (globals().get("ONLY") or ("hook", "kick", "pressure")):
        globals()[n](r)
    r.add(0.5, end_summary)
    r.add(0.1, lambda: (cmd("le.Cheat.NoDamage 0"), note("RESULT %d of %d ok; failed: %s" % (sum(o for _, o in RES), len(RES), [n for n, o in RES if not o]))))
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
