"""
LAST EXIT - Grayhollow test (Unreal Editor Python):  py "<ProjectDir>/Tools/run_grayhollow_test.py"

PIE listen server + 1 client on L_Grayhollow. The client is driven with the input test driver through the whole way up the
hospital (stairs, scaffold ladders, shaft ladder, beams, crates, roof ladder), a sample of the city's ladders, three
generators with the interact key, the gates and the extraction phase; nav mesh paths from every spawn to the gates and
generators; frame times with rendering on. Results: Saved/LE_GrayhollowTest.txt.
"""
import json
import math
import os
import random

import unreal

_t = os.path.join(unreal.Paths.project_dir(), "Tools", "run_traversal_gym_test.py")
with open(_t) as _f:
    exec(compile(_f.read().rsplit("\nmain()", 1)[0], _t, "exec"), globals())

MAP = "/Game/LastExit/Maps/L_Grayhollow"
OUT = "LE_GrayhollowTest.txt"
H = 340.0
D = json.load(open(os.path.join(unreal.Paths.project_dir(), "SourceArt", "Generated", "ForestCity", "fc_level.json")))
RES = []


def h(x, y):
    return x - 1200.0, y - 1200.0  # hospital plan -> world


def run_case(r, label, start, expect, run, press=(), inside=None, mode=1):
    """start: (x, y, feet z, yaw); expect: feet z afterwards; press: (delay after start, 'Jump 0.2')"""
    def go():
        cmd("le.Test.AutoRun 0")
        put(*start)
    r.add(0.3, go)
    r.add(0.7, lambda: cmd("le.Test.AutoRun %d" % mode))
    t = 0.0
    for at, a in press:
        r.add(at - t, lambda a=a: cmd("le.Test.Press " + a))
        t = at
    r.add(run - t, lambda: cmd("le.Test.AutoRun 0"))

    def check():
        p = STATE["client_local"].get_actor_location()
        z = p.z - HH
        ok = (abs(z - expect) < 30 or (press and 0 < z - expect < 115))  # still in the last jump: arrived and (inside is None or inside(p.x, p.y))
        RES.append((label, bool(ok)))
        note("%s %s: feet %.0f (expect %.0f) at %.0f %.0f" % ("ok  " if ok else "FAIL", label, z, expect, p.x, p.y))
    r.add(0.6, check)


def hospital(r):
    r.add(0.5, lambda: note("HOSPITAL ROUTE"))
    for name, (sx, sy), f in (("F0-F1", (2110, 220), 0), ("F1-F2", (2110, 220), 1), ("F5-F6", (50, 260), 5), ("F6-F7", (2110, 1760), 6)):
        x, y = h(sx, sy)
        run_case(r, "stairs %s lower" % name, (x + 60, y - 60, f * H, 90), f * H + H / 2, 1.9)
        run_case(r, "stairs %s upper" % name, (x + 180, y + 360, f * H + H / 2, -90), (f + 1) * H, 1.9)
    x, y = h(150, 1200)
    run_case(r, "door to the scaffold", (x, y, 2 * H, 180), 2 * H, 1.0, inside=lambda a, b: a < -1200)
    x, y = h(-105, 1170)
    run_case(r, "scaffold ladder F2-F3", (x, y, 2 * H, -90), 3 * H, 4.5)
    x, y = h(-105, 1400)
    run_case(r, "scaffold ladder F3-F4", (x, y, 3 * H, 90), 4 * H, 4.5)
    x, y = h(-105, 1650)
    run_case(r, "scaffold into F4", (x, y, 4 * H, 0), 4 * H, 1.0, inside=lambda a, b: a > -1190)
    x, y = h(1200, 900)
    run_case(r, "shaft ladder F4-F6", (x, y, 4 * H, 90), 6 * H, 7.0, press=((0.18, "Jump 0.2"),), inside=lambda a, b: b > 100)
    for i, by in enumerate((1240, 1640, 2050)):
        x, y = h(1370, by)
        run_case(r, "beam %d over the hole" % (i + 1), (x, y, 6 * H, 0), 6 * H, 2.2, inside=lambda a, b: a > 830)
    x, y = h(405, 1340)
    run_case(r, "crates F7-F8", (x, y, 7 * H, 90), 8 * H, 4.6, press=tuple((0.25 + 0.55 * i, "Jump 0.3") for i in range(7)))
    x, y = h(700, 120)
    run_case(r, "door to the south platform", (x, y, 8 * H, -90), 8 * H, 0.7, inside=lambda a, b: b < -1200)
    x, y = h(900, -115)
    run_case(r, "roof ladder", (x, y, 8 * H, 90), 9 * H, 5.0)


def ladders(r):
    r.add(0.2, lambda: note("CITY LADDERS"))
    pick = [l for l in D["ladders"] if math.hypot(l[0] - D["stations"][0]["x"], l[1] - D["stations"][0]["y"]) < 700]
    pick += random.Random(3).sample([l for l in D["ladders"] if abs(l[0]) > 3000 or abs(l[1]) > 3000], 14)
    for i, (x, y, z, yaw, height) in enumerate(pick):
        a = math.radians(yaw)
        run_case(r, "ladder %d (%.0f cm) at %.0f %.0f" % (i, height, x, y), (x - 75 * math.cos(a), y - 75 * math.sin(a), z, yaw), z + height, 2.0 + height / 130.0)


def generators(r):
    r.add(0.2, lambda: note("GENERATORS"))

    def state():
        gs = unreal.GameplayStatics.get_game_state(STATE["client_world"])
        return "client: %s, power %d/%d" % (gs.get_match_phase() if hasattr(gs, "get_match_phase") else "?", gs.get_power_running(), gs.get_power_required())
    r.add(0.1, lambda: note("  before: " + state()))
    for i, s in enumerate(D["stations"][:3]):
        def go(s=s):
            a = math.radians(s["yaw"])
            best = None
            for k in range(8):  # stand on the side that has floor and a free view
                b = a + k * math.pi / 4
                x, y = s["x"] + 105 * math.cos(b), s["y"] + 105 * math.sin(b)
                hit = unreal.SystemLibrary.line_trace_single(STATE["world"], unreal.Vector(x, y, s["z"] + 150), unreal.Vector(x, y, s["z"] - 40), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
                free = not unreal.SystemLibrary.line_trace_single(STATE["world"], unreal.Vector(x, y, s["z"] + 150), unreal.Vector(s["x"], s["y"], s["z"] + 130), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
                if hit and free:
                    best = (x, y, math.degrees(b) + 180)
                    break
            if not best:
                note("  %s: NO free side" % s["name"])
                best = (s["x"] + 105, s["y"], 180)
            put(best[0], best[1], s["z"], best[2], -28)
        r.add(0.5, go)
        r.add(1.2, lambda: cmd("le.Test.Press Interact"))
        r.add(1.0, lambda s=s: note("  %s pressed: %s" % (s["name"], nearest(STATE["client_world"], "LEPowerStation", s["x"], s["y"], s["z"]).get_power_state())))
    r.add(15.0, lambda: note("  after spin-up: " + state()))

    def gates():
        for w, n in ((STATE["world"], "server"), (STATE["client_world"], "client")):
            z = [round(g.get_editor_property("body").get_world_location().z) for g in actors(w, "LEMechanism")]
            note("  gates %s at z %s" % (n, z))
        gs = unreal.GameplayStatics.get_game_state(STATE["client_world"])
        RES.append(("generators open the gates", gs.get_power_running() == 3 and min(z) > 300))
    r.add(8.0, gates)
    run_case(r, "walk through the north gate", (0, -3500, 5, 90), 0, 1.6, inside=lambda a, b: b > -2900)


def nav(r):
    """Long searches run out of nodes, so every way is asked in legs of at most ~90 m: spawn - main street - town - goal."""
    def go():
        note("NAV MESH")
        N = unreal.NavigationSystemV1
        w = STATE["world"]

        def on_nav(x, y, z):
            q = N.project_point_to_navigation(w, unreal.Vector(x, y, z), None, None, unreal.Vector(250, 250, 200))
            q = q[-1] if isinstance(q, tuple) else q
            return q if q and (abs(q.x) + abs(q.y)) > 1 else None

        def leg(p, q):
            if not p or not q:
                return "off the mesh"
            f = N.find_path_to_location_synchronously(w, p, q)
            if not f or not f.is_valid():
                return "none"
            e = f.get_editor_property("path_points")[-1]
            return ("PARTIAL, ends at %.0f %.0f %.0f" % (e.x, e.y, e.z)) if f.is_partial() else "%.0f m" % (f.get_path_length() / 100)

        def quarter(k, X, Y):
            x, y = -14000 + X * 100, 3400 + Y * 100
            for _ in range(k):
                x, y = -y, x
            return x, y
        for k in range(4):
            way = [quarter(k, 8, 95), quarter(k, 20, 60), quarter(k, 44, 32.5), quarter(k, 92, 32.5)]
            pts = [on_nav(x, y, h_) for (x, y), h_ in zip(way, (150, 20, 10, 10))]
            out = [leg(p, q) for p, q in zip(pts, pts[1:])]
            gy = min((-3300, 3300), key=lambda g: abs(pts[-1].y - g)) if pts[-1] else 3300
            out.append(leg(pts[-1], on_nav(0, gy, 10)))
            st = min(D["stations"], key=lambda q: math.hypot(q["x"] - way[-1][0], q["y"] - way[-1][1]))
            out2 = leg(pts[-1], on_nav(st["x"], st["y"], st["z"]))
            note("  quarter %d: spawn %s | street %s | town %s | gate %s ; %s (z %.0f) %s" % (k + 1, out[0], out[1], out[2], out[3], st["name"], st["z"], out2))
            RES.append(("nav quarter %d" % (k + 1), all(o.endswith(" m") for o in out)))
    r.add(0.5, go)


def perf(r):
    def on():
        note("FRAME TIMES (2 views in one process)")
        cmd_any("ShowFlag.Rendering 2")
        cmd("le.Zombies.Enable 1")
    r.add(0.5, on)
    for name, x, y, z, yaw in (("main street", -9600, 6650, 12, 0), ("town", -4800, 6640, 12, 0), ("forest", -13200, 13000, 170, -35), ("roof", 850, 850, 3075, -135)):
        r.add(0.5, lambda a=(x, y, z, yaw): put(*a))
        r.add(5.0, lambda: STATE.update(fr=(unreal.SystemLibrary.get_frame_count(), time.time())))
        r.add(5.0, lambda n=name: note("  %s: %.1f fps" % (n, (unreal.SystemLibrary.get_frame_count() - STATE["fr"][0]) / (time.time() - STATE["fr"][1]))))


def spawns(r):
    def go():
        for c in players(STATE["world"]):
            l = c.get_actor_location()
            d = min(math.hypot(l.x - s["x"], l.y - s["y"]) for s in D["spawns"])
            note("  %s spawned at %.0f %.0f %.0f, %.0f cm from a team spawn" % (c.get_name(), l.x, l.y, l.z, d))
            RES.append(("spawn " + c.get_name(), d < 200 and l.z > 80))
    r.add(0.1, go)


def weather(r):
    def start():
        STATE["flash"] = []
        note("STORM AND TORCH")
        for w in worlds():
            s = actors(w, "LEStormWeather")
            t = [(c.get_name(), c.get_flashlight().is_on()) for c in players(w)]
            note("  %s: storms %d, torches %s" % (w.get_path_name()[-30:], len(s), t))
        STATE["storm"] = actors(STATE["client_world"], "LEStormWeather")[0]
        STATE["torch0"] = STATE["client"].get_flashlight().is_on()
        cmd("le.Test.Press Flashlight")
    r.add(0.5, start)
    r.add(1.0, lambda: RES.append(("torch key reaches the server", STATE["client"].get_flashlight().is_on() != STATE["torch0"])))
    for _ in range(1100):
        r.add(0.04, lambda: STATE["flash"].append(STATE["storm"].get_editor_property("lightning").get_editor_property("intensity") if STATE["storm"].get_editor_property("lightning").is_visible() else 0.0))

    def done():
        f = STATE["flash"]
        n = sum(1 for a, b in zip(f, f[1:]) if a == 0 and b > 0)
        note("  44 s: %d lightning flashes, strongest %.2f lux" % (n, max(f)))
        RES.append(("lightning", n >= 1))
    r.add(0.1, done)


def sounds(r):
    def host():
        for c in players(STATE["world"]):
            if c != STATE["client"]:
                c.set_actor_location(unreal.Vector(-7500, 6500, 100), False, True)
    r.add(0.1, lambda: (cmd("le.Zombies.Enable 1"), put(-7600, 6650, 12, 0), host()))
    r.add(4.0, lambda: cmd("le.Test.AutoRun 1"))
    r.add(4.0, lambda: cmd("le.Test.AutoRun 0"))
    r.add(14.0, lambda: None)

    def go():
        note("SOUNDS (voices played, steps played, assets loaded)")
        for o in unreal.ObjectIterator(unreal.LEWorldSoundSubsystem):
            if "UEDPIE" not in o.get_path_name():
                continue
            n = o.get_counts()
            note("  %s: %d %d %d" % (o.get_path_name()[-60:], n.x, n.y, n.z))
            RES.append(("sounds play", n.x > 0 and n.z > 0))
    r.add(0.5, go)


def extraction(r):
    def phase():
        return str(unreal.GameplayStatics.get_game_state(STATE["client_world"]).get_match_phase()).split(".")[-1].split(":")[0]

    def go():
        note("EXTRACTION ON THE ROOF")
        put(0, 300, 9 * H + 16, 90)
    r.add(0.1, lambda: cmd("le.Zombies.Enable 0"))  # nobody may be eaten while waiting
    r.add(95.0, go)  # the unlock delay (120 s from the start of the match) must be over as well
    r.add(6.0, lambda: (note("  6 s on the helipad: " + phase()), RES.append(("helicopter called", "IN_PROGRESS" in phase() and "EXTRACTION" in phase()))))
    r.add(43.0, lambda: (note("  49 s: " + phase()), RES.append(("team extracted", "COMPLETED" in phase()))))


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    r.add(0.0, begin_play)
    r.add(8.0, start_pie)
    r.add(40.0, gym_setup)
    r.add(1.0, lambda: note("start"))
    only = globals().get("ONLY") or ("spawns", "nav", "hospital", "ladders", "generators", "weather", "perf", "sounds", "extraction")
    for n in only:
        globals()[n](r)
    r.add(0.5, end_summary)
    r.add(0.1, lambda: (cmd("le.Cheat.NoDamage 0"), note("RESULT %d of %d ok; failed: %s" % (sum(o for _, o in RES), len(RES), [n for n, o in RES if not o]))))
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
