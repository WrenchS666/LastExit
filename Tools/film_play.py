"""
LAST EXIT - one uncut run through Grayhollow as the player sees it, HUD included (runs inside UnrealEditor.exe -game).

The game is stepped at 60 steps a second whatever the machine manages; every second step the window is saved with
"le.UI shot". The player is driven with the game's own inputs (le.Test.*): woods, white house, a horde, the clock tower and
its generator. Frames, state for the sound mix: Saved/Trailer/play; log: Saved/LE_FilmPlay.txt.
"""
import json
import math
import os
import random
import time
import traceback

import unreal

P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
DIR = os.path.join(P, "Saved", "Trailer", "play").replace("\\", "/")
D = json.load(open(os.path.join(P, "SourceArt", "Generated", "ForestCity", "fc_level.json")))
V3, GS, SL = unreal.Vector, unreal.GameplayStatics, unreal.SystemLibrary
S = dict(ph=0, wait=0, yaw=0.0, pitch=0.0, ty=0.0, tp=0.0, speed=6.0, mode=None, n=0, k=0, t=0.0, mag=15, z=[], state=[], events=[], safe=False, wall=time.time(), sway=1.0)
LINES, LIMIT = [], 140.0
os.makedirs(DIR, exist_ok=True)
for _f in os.listdir(DIR):
    if _f.startswith("f_") or _f.endswith((".mp4", ".json")):
        os.remove(os.path.join(DIR, _f))


def note(x):
    LINES.append("%6.1f  %s" % (S["t"], x))
    open(os.path.join(P, "Saved", "LE_FilmPlay.txt"), "w").write("\n".join(LINES) + "\n")


def con(x): SL.execute_console_command(S.get("w"), x)
def press(a, hold=0.08): con("le.Test.Press %s %.2f" % (a, hold))
def event(n): S["events"].append([round(S["t"], 3), n])
def wrap(a): return (a + 180.0) % 360.0 - 180.0
def loc(): return S["me"].get_actor_location()
def feet(): return loc().z - 92.0
def health(): return S["me"].get_component_by_class(unreal.LEVitalsComponent).get_health()


def frame(mesh, k=0):
    it = [i for i in D["items"] if i["mesh"] == "SM_FC_" + mesh][k]; a = math.radians(it["yaw"]); c, s = math.cos(a), math.sin(a)
    return lambda x, y, z=0.0: (it["x"] + x * c - y * s, it["y"] + x * s + y * c, it["z"] + z)


def look(yaw=None, pitch=None, speed=None):
    if yaw is not None: S["ty"] = yaw
    if pitch is not None: S["tp"] = pitch
    if speed is not None: S["speed"] = speed


def move(mode, world_yaw=None):
    if S["mode"] != mode:
        con("le.Test.AutoRun %d" % mode); S["mode"] = mode
    con("le.Test.AutoRunYaw %.1f" % (wrap(world_yaw - S["yaw"]) if world_yaw is not None else 0.0))


def bearing(p):
    l = loc(); return math.degrees(math.atan2(p[1] - l.y, p[0] - l.x))


def seen(q):
    a, b = S["me"].get_component_by_class(unreal.CameraComponent).get_world_location(), q.get_actor_location()
    return not SL.line_trace_single(S["w"], a, V3(b.x, b.y, b.z + 40), unreal.TraceTypeQuery.ECC_VISIBILITY, False, [S["me"], q], unreal.DrawDebugTrace.NONE, True)


def zombies(far=2500.0):
    """Standing ones, nearest first."""
    if S["k"] % 6 == 0 or not S["z"]:
        S["z"] = list(GS.get_all_actors_of_class(S["w"], unreal.LEZombieCharacter))
    l, out = loc(), []
    for q in S["z"]:
        try:
            d = (q.get_actor_location() - l).length()
            if d < far and not q.is_dead() and not q.is_knocked_down(): out.append((d, q))
        except Exception: pass
    return sorted(out, key=lambda p: p[0])


def threat(far, cone=180.0):
    for d, q in zombies(far):
        p = q.get_actor_location()
        if abs(p.z - loc().z) < 220 and abs(wrap(bearing((p.x, p.y)) - S["yaw"])) < cone and seen(q): return d, q
    return None


# ------------------------------------------------------------------------------------------------ what a player does
def wait(s):
    e = S["t"] + s
    while S["t"] < e: yield


def glance(yaw, pitch, s, speed=3.2):
    look(yaw, pitch, speed); yield from wait(s)


def reload():
    press("Reload"); event("reload"); S["mag"] = 15; S["busy"] = S["t"] + 2.3


def engage(q, d):
    """One step of fighting a zombie: turn, shoot, kick when it is close."""
    a, b = S["me"].get_component_by_class(unreal.CameraComponent).get_world_location(), q.get_actor_location()
    look(math.degrees(math.atan2(b.y - a.y, b.x - a.x)), math.degrees(math.atan2(b.z + 28 - a.z, math.hypot(b.x - a.x, b.y - a.y))), 9.0)
    on = abs(wrap(S["ty"] - S["yaw"])) < 2.5 and abs(S["tp"] - S["pitch"]) < 3
    if S["t"] < S.get("busy", 0): return
    if d < 175 and S["t"] > S.get("kick", 0) and abs(wrap(S["ty"] - S["yaw"])) < 14:
        press("Kick"); event("kick"); S["kick"] = S["t"] + 1.9; S["busy"] = S["t"] + .7; return
    if S["mag"] <= 0: reload(); return
    if on and S["t"] > S.get("fire", 0) and d < 1300:
        press("Fire", .05); event("shot"); S["mag"] -= 1; S["fire"] = S["t"] + random.uniform(.34, .60)


def fight(s, home, back=None):
    """Holds a place against whatever comes for s seconds."""
    e = S["t"] + s; sweep = 0
    while S["t"] < e:
        q = threat(1800)
        if q:
            engage(q[1], q[0]); sweep = S["t"]
            p = q[1].get_actor_location(); away = bearing((p.x, p.y)) + 180
            l = loc(); off = math.hypot(l.x - home[0], l.y - home[1])
            move(1 if q[0] < 330 and off < 420 else 0, away + 25 * math.sin(S["t"]))
        else:
            move(0); look(back + 38 * math.sin((S["t"] - sweep) * .8) if back is not None else None, -2, 3)
            if S["mag"] < 9 and S["t"] > S.get("busy", 0): reload()
        yield
    move(0)


def follow(pts, mode=1, near=60.0, last=45.0, pitch=-3.0, guard=True):
    """Along points (x, y[, feet z]); looks ahead like somebody who knows where he goes and deals with who stands in the way."""
    i, best, stuck = 0, 1e9, S["t"]
    while i < len(pts):
        l, q = loc(), pts[i]; d = math.hypot(q[0] - l.x, q[1] - l.y); high = len(q) < 3 or abs(feet() - q[2]) < 75
        if d < (last if i == len(pts) - 1 else near) and high: i += 1; best, stuck = 1e9, S["t"]; continue
        if d < best - 8: best, stuck = d, S["t"]
        if S["t"] - stuck > 1.3: press("Jump", .2); event("jump"); best, stuck = 1e9, S["t"] - .4; S["jam"] = S.get("jam", 0) + 1
        if S.get("jam", 0) > 7: note("stuck at %.0f %.0f %.0f before %s" % (l.x, l.y, feet(), q)); S["jam"] = 0; return False
        t = threat(260 if mode == 2 else 420, 70) if guard else None
        if t:
            engage(t[1], t[0]); move(0 if t[0] > 150 else 1, bearing(q) if t[0] > 150 else S["yaw"] + 180); stuck = S["t"]; yield; continue
        a, r = q, d                                         # the view leads: a point some metres further on
        for w in pts[i + 1:]:
            if r > (420 if mode == 2 else 230): break
            r += math.hypot(w[0] - a[0], w[1] - a[1]); a = w
        v = bearing(a) if math.hypot(a[0] - l.x, a[1] - l.y) > 60 else S["ty"]; dz = (a[2] - feet()) if len(a) > 2 else 0
        look(v + 2.5 * math.sin(S["t"] * .9), pitch + max(-16, min(20, math.degrees(math.atan2(dz, max(r, 150))) * .7)) + 1.5 * math.sin(S["t"] * 1.3), 4.2)
        move(mode, bearing(q)); yield
    S["jam"] = 0
    return True


def travel(target, mode=2, **kw):
    """Over the nav mesh."""
    for _ in range(4):
        l = loc(); p = unreal.NavigationSystemV1.find_path_to_location_synchronously(S["w"], V3(l.x, l.y, feet() + 10), V3(*target))
        pts = [(q.x, q.y) for q in p.path_points][1:] if p else []
        note("path of %d points to %.0f %.0f" % (len(pts), target[0], target[1]))
        if not pts: pts = [target[:2]]
        if (yield from follow(pts, mode, 90.0, 70.0, **kw)): return
    note("travel gave up")


def play():
    h = frame("Farm9W", 0); T = frame("ClockTower")
    yaw = S["yaw"]
    note("start at %s, health %.0f" % (tuple(round(v) for v in loc().to_tuple()), health()))
    yield from glance(yaw + 30, 2, 2.0, 1.8); yield from glance(yaw - 14, -3, 1.8, 1.8)
    f = h(450, -430, -46); yield from travel((f[0], f[1], 20), 2)
    move(0); note("house"); yield from glance(bearing(h(620, 0)), 13, 2.6, 2.4)
    yield from follow([h(450, -150, 0), h(450, 60, 0), h(450, 200, 0)], 1)
    yield from follow([h(450, 377, 0), h(300, 385, 0)], 1); move(0); note("living room")
    yield from glance(bearing(h(170, 520)), -11, 2.2, 2.6); yield from glance(bearing(h(80, 180)), -8, 2.4, 1.8)
    yield from follow([h(440, 385, 0), h(470, 240, 0), h(680, 235, 0), h(682, 420, 80), h(682, 640, 170), h(800, 640, 170), h(800, 420, 270), h(800, 235, 340), h(480, 235, 340)], 1, 45)
    note("upstairs"); yield from follow([h(450, 342, 340), h(290, 330, 340), h(190, 150, 340)], 1); move(0)
    con("le.Zombies.Surge"); event("surge"); note("surge")
    yield from glance(bearing(h(180, -400)), -14, 4.2, 3)
    yield from follow([h(290, 330, 340), h(450, 342, 340), h(480, 235, 340), h(800, 235, 340), h(800, 420, 270), h(800, 640, 170), h(682, 640, 170), h(682, 420, 80), h(680, 235, 0), h(450, 200, 0), h(450, 60, 0), h(450, -140, 0), h(450, -300, -30), h(470, -640)], 1, 48)
    note("yard, health %.0f" % health()); yield from fight(34, h(470, -640), bearing(h(470, -1500)))
    if S["mag"] < 8: reload(); yield from wait(1.2)
    note("to the tower, health %.0f" % health()); d = T(350, -170); yield from travel((d[0], d[1], 20), 2)
    c = [(85, 615), (615, 615), (615, 85), (85, 85)]; g = [q for q in D["stations"] if q["name"] == "ClockTower"][0]
    yield from follow([T(350, -120, 0), T(350, 70, 0), T(85, 85, 0)] + [T(*c[k % 4], (k + 1) * 215.0) for k in range(6)], 1, 55, pitch=0, guard=False)
    note("tower, feet %.0f" % feet())                       # landing, the gap in the rail, across the clock room to the panel
    yield from follow([T(535, 600, 1290), T(525, 500, 1290), T(520, 230, 1290), T(462, 190, 1290)], 1, 35, 30, pitch=-4, guard=False)
    move(0); yield from glance(bearing((g["x"], g["y"])), -16, 1.6, 3); l = loc(); note("at the generator: %.0f away" % math.hypot(g["x"] - l.x, g["y"] - l.y))
    press("Interact"); event("generator"); yield from wait(2.0); note("power state %s" % [q.get_power_state() for q in GS.get_all_actors_of_class(S["w"], unreal.LEPowerStation)]); yield from wait(3.0)
    yield from follow([T(525, 500, 1290), T(535, 600, 1290), T(610, 610, 1290)], 1, 35, 40, guard=False)
    yield from follow([T(*c[k % 4], (k + 1) * 215.0) for k in (6, 7)] + [T(120, 420, 1720)], 1, 55, pitch=1, guard=False)
    move(0); note("bells, feet %.0f" % feet()); yield from glance(bearing(T(-900, 420)), -9, 4.5, 2.2)


# ------------------------------------------------------------------------------------------------ the camera
def find():
    for o in unreal.ObjectIterator(unreal.LECharacter):
        try:
            if "Grayhollow" in o.get_path_name() and o.is_player_controlled() and o.is_locally_controlled(): return o
        except Exception: pass
    return None


def end(why):
    note("END %s: %d frames, %.0f s real time" % (why, S["n"], time.time() - S["wall"]))
    json.dump(dict(frames=S["n"], events=S["events"], state=S["state"]), open(os.path.join(DIR, "play.json"), "w"))
    unreal.unregister_slate_post_tick_callback(S["h"]); con("t.OverrideFPS 0")
    if S.get("w"): SL.quit_game(S["w"], GS.get_player_controller(S["w"], 0), unreal.QuitPreference.QUIT, False)
    else: os._exit(0)


def step():
    S["k"] += 1; S["t"] = S["k"] / 60.0
    try: next(S["bot"])
    except StopIteration: end("done"); return
    if health() < 28 and not S["safe"]: S["safe"] = True; con("le.Cheat.NoDamage 1"); note("health %.0f: no more damage from here" % health())
    k = 1 - math.exp(-S["speed"] / 60); S["yaw"] += max(-7, min(7, wrap(S["ty"] - S["yaw"]) * k)); S["pitch"] += (S["tp"] - S["pitch"]) * k
    GS.get_player_controller(S["w"], 0).set_control_rotation(unreal.Rotator(roll=0, pitch=S["pitch"], yaw=S["yaw"]))
    if S["k"] % 2 == 0:
        con("le.UI shot %s/f_%05d.jpg" % (DIR, S["n"])); S["n"] += 1
        l, v = loc(), S["me"].get_velocity(); r = math.radians(S["yaw"]); zs = []
        for d, q in zombies(2200)[:8]:
            p = q.get_actor_location() - l; zs.append([q.get_name()[-5:] + " %d %d %d" % q.get_actor_location().to_tuple(), round(d), round((-p.x * math.sin(r) + p.y * math.cos(r)) / max(d, 1), 2), round(q.get_velocity().length())])
        roof = bool(SL.line_trace_single(S["w"], V3(l.x, l.y, l.z + 100), V3(l.x, l.y, l.z + 1500), unreal.TraceTypeQuery.ECC_VISIBILITY, False, [S["me"]], unreal.DrawDebugTrace.NONE, True))
        S["state"].append([round(S["t"], 3), round(l.x), round(l.y), round(feet()), round(math.hypot(v.x, v.y)), round(v.z), int(roof), round(health()), zs])
    if S["t"] > LIMIT: end("time limit")


def tick(_):
    if S.get("in"): return
    S["in"] = True
    try:
        if S["ph"] == 0:
            if time.time() - S["wall"] > 240: note("no player after 240 s"); end("nothing"); return
            S["wait"] += 1
            if S["wait"] % 30 == 0:
                S["me"] = find()
                if S["me"]:
                    S["w"] = S["me"].get_world(); S["ph"] = 1; S["since"] = time.time(); note("player found")
        elif S["ph"] == 1:
            if time.time() - S["since"] > 11:
                for c in ("DisableAllScreenMessages", "r.VSync 0", "t.MaxFPS 0", "t.OverrideFPS 60"): con(c)
                r = GS.get_player_controller(S["w"], 0).get_control_rotation(); S.update(yaw=r.yaw, ty=r.yaw, pitch=0.0, tp=0.0, ph=2, wait=40)
        elif S["ph"] == 2:
            S["wait"] -= 1
            if S["wait"] <= 0: random.seed(11); S["bot"] = play(); S["ph"] = 3
        else: step()
    except Exception:
        note("ERROR " + traceback.format_exc()); end("error")
    finally: S["in"] = False


S["h"] = unreal.register_slate_post_tick_callback(tick)
note("waiting for the game")
