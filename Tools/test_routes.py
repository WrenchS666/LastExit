"""
LAST EXIT - plays Chinatown's ways in the real game (runs inside UnrealEditor.exe -game): every bridge, girder, plank, deck,
stair and ladder with the player's own movement, the subway, the fallen houses, the leaps; where the dead can walk; a whole match
from the spawn to the helicopter; the frame time in every quarter. Stepped at 60 a second. Log: Saved/LE_RouteTest.txt, pictures: Saved/LE_Shots/r_*.jpg
"""
import os

import unreal

_Q = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
_t = open(os.path.join(_Q, "Tools", "film_play.py"), encoding="utf-8").read().replace("ForestCity", "Chinatown").replace("fc_level", "ct_level").replace("Grayhollow", "Chinatown").replace("LE_FilmPlay", "LE_RouteTest").replace('"Trailer", "play"', '"LE_Shots"').replace('_f.startswith("f_") or _f.endswith((".mp4", ".json"))', '_f.startswith("r_")')
_a, _b, _c = _t.index("def play():"), _t.index("# ------------------------------------------------------------------------------------------------ the camera"), _t.index('S["h"] = unreal.register')
exec(compile(_t[:_a] + _t[_b:_c], "film_play.py", "exec"), globals())
LIMIT = 2400.0
RES = {}


def step():
    S["k"] += 1; S["t"] = S["k"] / 60.0
    try: next(S["bot"])
    except StopIteration: end("done"); return
    k = 1 - math.exp(-S["speed"] / 60); S["yaw"] += max(-9, min(9, wrap(S["ty"] - S["yaw"]) * k)); S["pitch"] += (S["tp"] - S["pitch"]) * k
    GS.get_player_controller(S["w"], 0).set_control_rotation(unreal.Rotator(roll=0, pitch=S["pitch"], yaw=S["yaw"]))
    if S["t"] > LIMIT or time.time() - S["wall"] > 1500: note("time limit"); summary(); end("time limit")


def goto(x, y, z, yaw, pitch=-4):
    move(0); con("le.UI goto %.1f %.1f %.1f %.1f %.1f" % (x, y, z + 95, yaw, pitch)); S["yaw"] = S["ty"] = yaw; S["pitch"] = S["tp"] = pitch; S["mode"] = None
    yield from wait(.35)


def shot(n): con("le.UI shot %s/r_%s.jpg" % (DIR, n))


def picture(n, p, q, t=2.5):
    d = math.hypot(q[0] - p[0], q[1] - p[1]); yield from goto(p[0], p[1], p[2], math.degrees(math.atan2(q[1] - p[1], q[0] - p[0])), math.degrees(math.atan2(q[2] - p[2] - 165, d))); yield from wait(t); shot(n); yield from wait(.1)


def tally(kind, ok, text):
    r = RES.setdefault(kind, [0, 0]); r[0] += ok; r[1] += 1
    if not ok: l = loc(); note("  FAILED %s: %s | now at %.0f %.0f %.0f" % (kind, text, l.x, l.y, feet()))


def cross(kind, pts, z, zend, mode=1, t=9.0, text=""):
    """Twice at most: what stops the runner once and not again was somebody in the way, not the way."""
    for k in (1, 2):
        ok = yield from cross_once(pts, z, zend, mode, t)
        if ok: break
        l = loc(); near = sorted((round(math.hypot(a.get_actor_location().x - l.x, a.get_actor_location().y - l.y)), a.get_name()) for a in GS.get_all_actors_of_class(S["w"], unreal.Character) if a != S["me"])[:2]; v = S["me"].get_velocity(); note("  try %d of %s stopped at %.0f %.0f %.0f, speed %.0f, nearest %s" % (k, kind, l.x, l.y, feet(), math.hypot(v.x, v.y), near))
    tally(kind, ok, text or str([tuple(round(v) for v in p) for p in (pts[0], pts[-1])]) + " z %.0f -> %.0f" % (z, zend))
    return ok


def cross_once(pts, z, zend, mode, t):
    """From the first point to the last; arrived when the feet are at zend there."""
    yield from goto(pts[0][0], pts[0][1], z, bearing_of(pts[0], pts[1])); q = pts[-1]; e = S["t"] + t; ok = False; i = 1; h0 = health()
    while S["t"] < e:
        l = loc(); p = pts[i]
        if math.hypot(p[0] - l.x, p[1] - l.y) < 42:
            if i == len(pts) - 1:
                if abs(feet() - zend) < 45: ok = True; break
            else: i += 1; p = pts[i]
        look(bearing(p), -6, 14); move(mode, bearing(p)); yield
    move(0); yield from wait(.1)
    return ok


def bearing_of(a, b): return math.degrees(math.atan2(b[1] - a[1], b[0] - a[0]))


def climb(kind, x, y, z, yaw, h):
    a = math.radians(yaw); yield from goto(x - 62 * math.cos(a), y - 62 * math.sin(a), z, yaw, 10); e = S["t"] + h / 260 + 4; ok = False
    while S["t"] < e:
        look(yaw, 10, 14); move(1, yaw); l = loc(); f = (l.x - x) * math.cos(a) + (l.y - y) * math.sin(a)
        if f > 45 and feet() > z + h - 125: ok = True; break
        yield
    move(0); tally(kind, ok, "%.0f %.0f %.0f, %.0f high" % (x, y, z, h)); yield from wait(.15)


def path(a, b):
    p = unreal.NavigationSystemV1.find_path_to_location_synchronously(S["w"], V3(*a), V3(*b)); return (p.is_valid() and not p.is_partial(), p.get_path_length() / 100, [(q.x, q.y, q.z) for q in p.path_points]) if p else (False, 0, [])


def walk(target, t=90.0, mode=2, name=""):
    """Along the nav mesh, in three dimensions, over what stands in the way."""
    e = S["t"] + t
    for _ in range(5):
        l = loc(); ok, m, pts = path((l.x, l.y, feet() + 10), target)
        if not ok: note("  %s: no full path (%.0f m of it)" % (name, m))
        i, best, since = 1, 1e9, S["t"]
        while i < len(pts) and S["t"] < e:
            l = loc(); p = pts[i]; d = math.hypot(p[0] - l.x, p[1] - l.y)
            if d < 60 and abs(feet() - p[2]) < 110: i += 1; best, since = 1e9, S["t"]; continue
            if d < best - 8: best, since = d, S["t"]
            if S["t"] - since > 1.2:
                press("Jump", .2); S["jam"] = S.get("jam", 0) + 1; best, since = 1e9, S["t"]
                if S["jam"] % 4 == 0: break
            look(bearing(p), -4, 9); move(mode if d > 250 else 1, bearing(p)); yield
        l = loc()
        if math.hypot(target[0] - l.x, target[1] - l.y) < 130 and abs(feet() - target[2]) < 150: move(0); return True
        if S["t"] > e: break
    move(0); l = loc(); note("  %s: stopped at %.0f %.0f %.0f, wanted %.0f %.0f %.0f" % (name, l.x, l.y, feet(), *target)); return False


def bench(n, p, yaw):
    """Real frame time, the clock not stepped."""
    yield from goto(*p, yaw); con("t.OverrideFPS 0"); f, t0 = 0, time.time() + 2.0; w = []; last = None
    while time.time() < t0 + 4.0:
        now = time.time()
        if now > t0 and last: w.append(now - last)
        last = now; yield
    con("t.OverrideFPS 60"); w.sort(); note("frame time %s: mean %.1f ms (%.0f fps), slowest 1%% %.1f ms" % (n, 1000 * sum(w) / len(w), len(w) / sum(w), 1000 * w[int(len(w) * .99)]))


def summary():
    for k, (a, b) in sorted(RES.items()): note("RESULT %-10s %d of %d" % (k, a, b))
    a, b = sum(v[0] for v in RES.values()), sum(v[1] for v in RES.values()); note("RESULT all %d of %d, %s" % (a, b, "GOOD" if b and a >= .85 * b else "BAD"))


def quiet(on=True):
    d = GS.get_all_actors_of_class(S["w"], unreal.LEHordeDirector)
    if d: d[0].set_editor_property("surges", not on)
    if on: con("le.Zombies.Max 0"); con("le.Zombies.KillAll")


def play():
    w = S["w"]; con("le.Cheat.NoDamage 1"); start = loc(); note("start %.0f %.0f %.0f" % start.to_tuple())
    zs = list(GS.get_all_actors_of_class(w, unreal.LEZombieCharacter)); note("zombies in the town at the start: %d, on roofs %d, in the subway %d" % (len(zs), sum(z.get_actor_location().z > 900 for z in zs), sum(z.get_actor_location().z < -60 for z in zs)))
    for n, p, yaw in (("market", (-9000, 6400, 0), 0), ("works", (-6400, -3000, 0), 90), ("quarantine", (3000, -6400, 0), 180), ("fire", (6400, 1500, 0), 90), ("hotel", (0, 3900, 0), 270), ("roof", (-2180, 4600, 2740), 200)): yield from bench(n, p, yaw)
    quiet()
    # ---- can the dead get there
    for t in range(4):
        s = [q for q in D["spawns"] if q["team"] == t][0]; a = (s["x"], s["y"], 20)
        for q in (q for q in D["stations"] if q["z"] < 100): ok, m, _p = path(a, (q["x"] + 90 * math.cos(math.radians(q["yaw"])), q["y"] + 90 * math.sin(math.radians(q["yaw"])), q["z"] + 20)); tally("nav gen", ok, "spawn %d to %s" % (t, q["name"])) if t == 0 else None
        ok, m, _p = path(a, (*[(600, 3250), (-3250, 600), (-600, -3250), (3250, -600)][t], 20)); tally("nav hotel", ok, "spawn %d" % t); note("  spawn %d to the wall of the hotel: %.0f m" % (t, m))
    for it in D["items"]:
        if it["mesh"] == "SM_CT_Subway":
            r = math.radians(it["yaw"]); f = lambda x, y, z: (it["x"] + x * math.cos(r) - y * math.sin(r), it["y"] + x * math.sin(r) + y * math.cos(r), z); ok, m, _p = path(f(0, -120, 20), f(0, 2300, -340)); tally("nav subway", ok, "%.0f" % it["yaw"])
            ok = yield from cross("subway", [f(0, -110, 0), f(0, 2500, 0), f(0, 5110, 0)], 5, 0, 2, 16)
            if it["yaw"] in (0, 180): yield from picture("subway%d" % it["yaw"], f(-60, 1300, -340), f(20, 2700, -230)); yield from picture("shaft%d" % it["yaw"], f(-420, 2560, -340), f(140, 2800, -200))
    # ---- every way over the roofs
    for l in D["links"]:
        if l["kind"] == "open": continue
        p, d = (l["x"], l["y"]), l["d"]; s = (-d[1], d[0]); at = lambda a, b=0: (p[0] + d[0] * a + s[0] * b, p[1] + d[1] * a + s[1] * b)
        if l["kind"] == "bridge": yield from cross("bridge", [at(-215), at(l["gap"] + 215)], l["z"], l["z2"])
        if l["kind"] == "landing": yield from cross("landing", [at(-215), at(l["gap"] - 100)], l["z"], l["z"] + 101)
        if l["kind"] == "stair": yield from cross("stair", [at(-77, -45), at(-77, 670), at(190, 670)], l["z"], l["z2"], 1, 12)
        if l["kind"] == "beam": yield from cross("beam", [at(-55), at(l["gap"] + 55)], l["z"] + 104, l["z"] + 102)
        if l["kind"] == "plank": yield from cross("plank", [at(-15), at(315)], l["z"] + 100, l["z"] + 98)
    yield from picture("roofs", (-2180, 4600, 2740), (-6000, 6500, 1200))
    # ---- ladders: all that belong to the ways, some of the old ones
    for i, q in enumerate(D["ladders"]):
        if q[4] < 1000 or q[2] < 0 or q[4] > 2200 or i % 6 == 0: yield from climb("shaft" if q[2] < 0 else "ladder", *q)
    for it in D["items"]:
        n = it["mesh"][6:]; r = math.radians(it["yaw"]); g = lambda x, y: (it["x"] + x * math.cos(r) - y * math.sin(r), it["y"] + x * math.sin(r) + y * math.cos(r))
        if n.startswith("Ruin"): yield from cross("ruin", [g(*p) for p in ((840, -150), (840, 700), (930, 745), (930, 850), (300, 850), (345, 600), (345, 215), (115, 215), (115, 840))], 5, 1032, 1, 26)
        if n.startswith("Frame"):
            pts = [g(500, 100)]
            x0 = float(n[5:]) - 285
            yield from picture("frame", (*g(500, -500), 0), (*g(500, 300), 900))
        if n.startswith("Scaffold"):                          # hand over hand
            h = float(n[8:]); yield from goto(*g(180, -230), 12, it["yaw"] + 90, 15); e = S["t"] + 45; side = 0; last = S["t"]; top = feet()
            while S["t"] < e and feet() < h - 100 + 12:
                look(it["yaw"] + 90, 12, 12); move(1, it["yaw"] + 90)
                if S["t"] - last > 1.5: press("Jump", .2); last = S["t"]; top = max(top, feet())
                yield
            move(0); note("  scaffold %s: got %.0f of %.0f cm without steering" % (n, max(top, feet()), h))
        if n.startswith("Crane"):
            H, J = (float(v) for v in n[5:].split("_")); c = g(110, 0); e = g(J - 20, 0); yield from cross("crane", [c, e], H, H, 2, 14); yield from picture("crane", (*g(J - 300, 0), H), (*g(0, 0), H - 200)); yield from picture("crane_down", (*c, H), (0, 0, 300))
            yield from goto(*g(J - 60, 0), H, it["yaw"]); h0 = health(); con("le.Cheat.NoDamage 0"); z0 = feet(); move(1, S["yaw"]); yield from wait(1.8); move(0); con("le.Cheat.NoDamage 1"); note("  leap off the jib: fell %.0f cm, health %.0f -> %.0f" % (z0 - feet(), h0, health()))
    # ---- leaps between roofs of one height over an alley, at a run
    yield from picture("market", (-9300, 6250, 0), (-4000, 6600, 300)); yield from picture("quarantine", (2600, -6100, 0), (0, -6450, 180)); yield from picture("tents", (4300, -6300, 0), (2300, -6420, 170)); yield from picture("fire", (6300, 9300, 0), (6500, 5000, 260))
    r = [i for i in D["items"] if "Ruin1100" in i["mesh"]][-1]; a = math.radians(r["yaw"]); yield from picture("ruin", (r["x"] + 500 * math.cos(a) + 650 * math.sin(a), r["y"] + 500 * math.sin(a) - 650 * math.cos(a), 0), (r["x"] + 500 * math.cos(a), r["y"] + 500 * math.sin(a), 500))
    # ---- the match: breakers, generators, gate, hotel, helicopter
    yield from goto(start.x, start.y, start.z - 92, 0); U = D["roofs"]; done = 0
    B = {str(b.get_name()): b for b in GS.get_all_actors_of_class(w, unreal.LERoofBreaker)}; G = list(GS.get_all_actors_of_class(w, unreal.LEPowerStation)); t0 = S["t"]
    order = sorted((i for i in range(4) if D["stations"][i]["z"] < 100), key=lambda i: math.hypot(D["stations"][i]["x"] - start.x, D["stations"][i]["y"] - start.y))[:3]
    for i in order:
        s = D["stations"][i]; b = next(b for b in U["breakers"] if b["station"] == s["name"]); f = math.radians(b["yaw"]); ba = min(B.values(), key=lambda q: math.hypot(q.get_actor_location().x - b["x"], q.get_actor_location().y - b["y"])); ga = min(G, key=lambda q: math.hypot(q.get_actor_location().x - s["x"], q.get_actor_location().y - s["y"]))
        ok = yield from walk((b["x"] + 100 * math.cos(f), b["y"] + 100 * math.sin(f), b["z"]), 110, 2, "breaker " + s["name"])
        look(bearing((b["x"], b["y"])), -14, 14); yield from wait(.8); press("Interact"); yield from wait(.8); tally("breaker", ok and ba.is_on(), s["name"])
        if not ba.is_on(): ba.press(S["me"])
        f = math.radians(s["yaw"]); ok = yield from walk((s["x"] + 95 * math.cos(f), s["y"] + 95 * math.sin(f), s["z"]), 110, 2, "generator " + s["name"])
        look(bearing((s["x"], s["y"])), -14, 14); yield from wait(.8); press("Interact"); yield from wait(.8); on = "OFF" not in str(ga.get_power_state()).upper(); tally("generator", ok and on, "%s, state %s" % (s["name"], ga.get_power_state()))
        if not on: ga.press(S["me"])
        note("  %s after %.0f s" % (s["name"], S["t"] - t0))
    gs = GS.get_game_state(w); e = S["t"] + 200
    while S["t"] < e and "AVAILABLE" not in str(gs.get_match_phase()).upper(): yield
    note("  phase %s after %.0f s, power %d of %d" % (gs.get_match_phase(), S["t"] - t0, gs.get_power_running(), gs.get_power_required())); yield from wait(8)
    x = D["extraction"]; g = min(D["gates"], key=lambda q: math.hypot(q["x"] - loc().x, q["y"] - loc().y)); ok = yield from walk((g["x"] * .8, g["y"] * .8, 0), 60, 2, "gate"); tally("gate", ok, "%.0f %.0f" % (g["x"], g["y"]))
    ok, m, _p = path((g["x"] * .8, g["y"] * .8, 20), (x["x"] + 500, x["y"], 3080)); note("  path through the hotel to its roof: %s, %.0f m" % (ok, m)); ok = yield from walk((x["x"] + 500, x["y"], 3080), 120, 1, "roof of the hotel"); tally("hotel", ok, "")
    yield from goto(x["x"], x["y"], x["z"] - 385, 0); yield from wait(3); zone = GS.get_all_actors_of_class(w, unreal.LEExtractionZone)[0]; note("  on the pad: helicopter %s" % zone.get_helicopter_state()); shot("pad"); e = S["t"] + 150
    while S["t"] < e and "COMPLETED" not in str(gs.get_match_phase()).upper():
        if int(S["t"] * 60) % 1200 == 0: note("  helicopter %s, phase %s" % (zone.get_helicopter_state(), gs.get_match_phase()))
        yield
    note("  the end: helicopter %s, phase %s, %.0f s after the start" % (zone.get_helicopter_state(), gs.get_match_phase(), S["t"] - t0)); shot("end"); summary(); note("FINISHED")


S["h"] = unreal.register_slate_post_tick_callback(tick)
note("waiting for the game")
