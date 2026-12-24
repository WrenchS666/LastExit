"""
LAST EXIT - test reel of the hits (runs inside UnrealEditor.exe -game, Chinatown): a zombie shot in every place, kicked, getting
up again; then the gas, the way up a fire escape on foot, the roof breaker. Stepped at 60 a second like film_play.py, whose
camera and inputs it uses. Frames: Saved/Trailer/hits; log: Saved/LE_FilmHits.txt.
"""
import json
import math
import os

import unreal

_P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
_s = open(os.path.join(_P, "Tools", "film_play.py"), encoding="utf-8").read()
for _a, _b in (('"Grayhollow" in o.get_path_name()', '"Chinatown" in o.get_path_name()'), ('"Trailer", "play")', '"Trailer", "hits")'), ("LE_FilmPlay.txt", "LE_FilmHits.txt"), ("LINES, LIMIT = [], 140.0", "LINES, LIMIT = [], 190.0")):
    assert _s.count(_a) >= 1, _a
    _s = _s.replace(_a, _b)
exec(compile(_s, "film_play.py", "exec"), globals())
C = json.load(open(os.path.join(_P, "SourceArt", "Generated", "Chinatown", "ct_level.json")))


def eye(): return S["me"].get_component_by_class(unreal.CameraComponent).get_world_location()


def bone(q, name):
    m = q.get_component_by_class(unreal.SkeletalMeshComponent)
    for i in range(m.get_num_bones()):
        b = m.get_bone_name(i)
        if str(b).lower().endswith(name.lower()): return m.get_socket_location(b)
    return q.get_actor_location()


def aim(p, speed=14.0):
    a = eye(); look(math.degrees(math.atan2(p.y - a.y, p.x - a.x)), math.degrees(math.atan2(p.z - a.z, math.hypot(p.x - a.x, p.y - a.y))), speed)


def mid(q, a, b, t=.5): p, r = bone(q, a), bone(q, b); return V3(p.x + (r.x - p.x) * t, p.y + (r.y - p.y) * t, p.z + (r.z - p.z) * t)


def victim(ahead, side=0, runner=0):
    con("le.Zombies.KillAll"); yield from wait(.12)
    for q in GS.get_all_actors_of_class(S["w"], unreal.LEZombieCharacter):
        try: q.destroy_actor()
        except Exception: pass
    look(S["base"], 0, 10); yield from wait(.35); con("le.Zombies.Place %d %d %d" % (ahead, side, runner)); yield from wait(.1)
    z = [q for q in GS.get_all_actors_of_class(S["w"], unreal.LEZombieCharacter) if not q.is_dead()]
    S["v"] = z[0] if z else None
    if not z: note("no zombie")


def follow(points, mode=1, near=60.0, limit=5.0):
    """On foot from point to point; says where it got stuck."""
    for i, (x, y) in enumerate(points):
        e = S["t"] + limit
        while math.hypot(x - loc().x, y - loc().y) > near:
            a = bearing((x, y)); look(a, -6, 9.0); move(mode, a)
            if S["t"] > e: note("STUCK before point %d of %d: %.0f cm away, feet %.0f" % (i, len(points), math.hypot(x - loc().x, y - loc().y), feet())); break
            yield
    move(0); yield from wait(.2)


def play():
    w = S["w"]; d = GS.get_all_actors_of_class(w, unreal.LEHordeDirector)[0]; d.set_editor_property("surges", False); S["safe"] = True
    con("le.Cheat.NoDamage 1"); con("le.Zombies.Max 0"); con("le.Zombies.KillAll"); con("le.UI goto -8900 3000 110 8 0"); yield from wait(1.5)
    S["base"] = 8.0; S["yaw"] = S["ty"] = 8.0
    for name, p in (("head", lambda q: bone(q, "Head")), ("chest", lambda q: mid(q, "Spine1", "Neck", .55)), ("belly", lambda q: mid(q, "Hips", "Spine", .8)), ("left arm", lambda q: mid(q, "LeftArm", "LeftForeArm", .35)),
                    ("right arm", lambda q: mid(q, "RightArm", "RightForeArm", .35)), ("left leg", lambda q: mid(q, "LeftUpLeg", "LeftLeg", .75)), ("right leg", lambda q: mid(q, "RightUpLeg", "RightLeg", .75)), ("head", lambda q: bone(q, "Head"))):
        yield from victim(430); q = S["v"]
        if not q: continue
        press("Aim", 1.12); e = S["t"] + 1.0
        while S["t"] < e: aim(p(q)); yield
        s0 = q.get_hit_reacts_played(); press("Fire", .05); event("shot"); n = S["n"]
        yield from wait(.12); note("%s: frame %d, reaction %s, serial %s" % (name, n, q.get_last_hit_react_description(), q.get_hit_reacts_played() - s0))
        e = S["t"] + 2.7
        while S["t"] < e: g = bone(q, "Spine1"); aim(V3(g.x, g.y, g.z - 12), 5); yield
        g = bone(q, "Spine1"); n = S["n"]; con("le.UI goto %.0f %.0f 100 %.0f -50" % (g.x - 75, g.y - 20, 15)); S["yaw"] = S["ty"] = 15.0; aim(g, 30); yield from wait(.5); note("  close: frame %d" % n); con("le.UI goto -8900 3000 110 8 0")
    # Kick, and a fall seen to the end: down, up, on its feet, after me again.
    yield from victim(330); q = S["v"]; e = S["t"] + 4
    while q and S["t"] < e and (q.get_actor_location() - loc()).length() > 165: aim(bone(q, "Spine1")); yield
    n = S["n"]; press("Kick"); event("kick"); yield from wait(.5); note("kick: frame %d, %s" % (n, q.get_last_hit_react_description() if q else "-")); yield from wait(1.8)
    for r, a, name in ((1, 0, "head from behind"), (2, 90, "from its left"), (2, 0, "back"), (6, 180, "left leg, up again")):
        yield from victim(330); q = S["v"]
        if not q: continue
        n = S["n"]; con("le.Zombies.Hit %d %d 0.6" % (r, a)); yield from wait(.1); note("%s: frame %d, %s" % (name, n, q.get_last_hit_react_description())); e = S["t"] + (2.4 if r != 6 else 8.5)
        while S["t"] < e: g = q.get_actor_location(); aim(V3(g.x, g.y, g.z - 10), 4); yield
    con("le.Zombies.KillAll")
    # The generator is dead until its breaker is on.
    st = GS.get_all_actors_of_class(w, unreal.LEPowerStation); br = GS.get_all_actors_of_class(w, unreal.LERoofBreaker); note("generators %d, breakers %d, ways up %d" % (len(st), len(br), len(GS.get_all_actors_of_class(w, unreal.LEWayUp))))
    for s in st: b = s.get_editor_property("breaker"); note("%s: breaker %s, locked %s, start refused %s" % (s.get_name(), b.get_name() if b else None, s.is_locked(), not s.press(S["me"])))
    R = C["roofs"]["breakers"][0]; W = C["roofs"]["ways"][R["way"]]; a = math.radians(W["yaw"]); c, s = math.cos(a), math.sin(a); ox, oy = W["x"] - (-292 * c + 130 * s), W["y"] - (-292 * s - 130 * c); at = lambda x, y: (ox + x * c - y * s, oy + x * s + y * c)
    nav = unreal.NavigationSystemV1.get_navigation_system(w)
    for b in C["roofs"]["breakers"]:
        u = C["roofs"]["ways"][b["way"]]; f = math.radians(b["yaw"])
        try: p = unreal.NavigationSystemV1.find_path_to_location_synchronously(w, V3(u["x"], u["y"], 60), V3(b["x"] + 150 * math.cos(f), b["y"] + 150 * math.sin(f), b["z"] + 20)); note("zombies' way to %s: valid %s partial %s length %.0f" % (b["station"], p.is_valid(), p.is_partial(), p.get_path_length()))
        except Exception as x: note("nav %s" % x)
    x, y = at(-520, -190); con("le.UI goto %.0f %.0f 120 %.0f 4" % (x, y, bearing((R["x"], R["y"])) if False else W["yaw"])); yield from wait(1.0); S["yaw"] = S["ty"] = float(W["yaw"]); look(W["yaw"], 14, 3); yield from wait(1.5); note("at the foot, feet %.0f" % feet())
    d.set_editor_property("surges", True); d.set_editor_property("gas_warning", 9.0); d.set_editor_property("surge_size", V3(0, 0, 0)); con("le.Zombies.Surge gas"); note("gas called: frame %d" % S["n"]); con("le.Cheat.NoDamage 0"); yield from glance(W["yaw"] + 60, 6, 4); yield from glance(W["yaw"] - 20, 4, 9.0); note("in the gas: frame %d" % S["n"]); h = health(); yield from wait(5); note("5 s in the gas: health %.0f -> %.0f" % (h, health())); con("le.Cheat.NoDamage 1")
    n = S["n"]; way = [at(-292, -130)]
    for f in range(4): way += [at(275, -130), at(272, -46)] + ([at(-272, -46), at(-275, -130)] if f < 3 else [at(66, -44), at(66, 210)])
    yield from follow(way); note("on the roof %s: frames %d-%d, feet %.0f (roof %.0f), health %.0f" % (abs(feet() - W["top"]) < 60, n, S["n"], feet(), W["top"], health()))
    f = math.radians(R["yaw"]); yield from follow([(R["x"] + 150 * math.cos(f), R["y"] + 150 * math.sin(f))]); S["yaw"] = S["yaw"]; look(R["yaw"] + 180, 2, 5); yield from wait(1.6); note("before the breaker, frame %d" % S["n"])
    press("Interact"); yield from wait(1.5); note("breaker on: %s, locked now: %s" % ([b.is_on() for b in br], [s.is_locked() for s in st])); yield from glance(R["yaw"] + 180, 30, 2); yield from glance(R["yaw"], -24, 3.5)
    note("DONE")
