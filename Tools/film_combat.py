"""
LAST EXIT - test reel of the fight (runs inside UnrealEditor.exe -game, Chinatown): zombies shot with the real pistol until they
reel, fall, get up and die; bullets into the dead; the boot; a crowd. Measures while it films: whether the capsule stays with
the body, whether physics ever runs wild, how long things take. Camera and helpers: film_hits.py. Log: Saved/LE_FilmHits.txt.
"""
import os

import unreal

_Q = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
_t = open(os.path.join(_Q, "Tools", "film_hits.py"), encoding="utf-8").read()
exec(compile(_t[:_t.index("def play():")], "film_hits.py", "exec"), globals())
M = {"apart": 0.0, "speed": 0.0, "low": 0.0, "jump": 0.0}
SEEN = {}


def zombies(): return GS.get_all_actors_of_class(S["w"], unreal.LEZombieCharacter)


def watch():
    """Every frame: body against capsule, speed of the hips, depth."""
    for q in zombies():
        try: b, a = q.get_body_location(), q.get_actor_location()
        except Exception: continue
        k = q.get_name(); o = SEEN.get(k); limp = q.is_limp(); n = S["n"]
        if limp:
            M["apart"] = max(M["apart"], math.hypot(a.x - b.x, a.y - b.y)); M["low"] = min(M["low"], b.z - 5)
        if o and n - o[1] == 1:
            d = (b - o[0]).length()
            if limp and o[2]: M["speed"] = max(M["speed"], d * 60)
            if limp != o[2]: M["jump"] = max(M["jump"], d)
        SEEN[k] = (b, n, limp)


def hold(t, q=None, part="Spine1", speed=6.0):
    e = S["t"] + t
    while S["t"] < e:
        watch()
        if q: g = bone(q, part); aim(V3(g.x, g.y, g.z - 6), speed)
        yield


def state(q): return "health %.0f balance %.0f %s%s | %s" % (q.get_health(), q.get_balance(), "DEAD " if q.is_dead() else "", "limp" if q.is_limp() else "up", q.get_last_hit_react_description())


def shoot(q, p, shots, gap=.34, lead=1.0):
    press("Aim", lead + shots * gap + .3); e = S["t"] + lead
    while S["t"] < e: watch(); aim(p(q)); yield
    for i in range(shots):
        press("Fire", .05); event("shot"); n = S["n"]; e = S["t"] + gap
        while S["t"] < e: watch(); aim(p(q), 9); yield
        note("  shot %d frame %d: %s" % (i + 1, n, state(q)))
        if q.is_dead(): break


def play():
    w = S["w"]; d = GS.get_all_actors_of_class(w, unreal.LEHordeDirector)[0]; d.set_editor_property("surges", False); S["safe"] = True
    con("le.Cheat.NoDamage 1"); con("le.Zombies.Max 0"); con("le.Zombies.KillAll"); con("le.UI goto -8900 3000 110 8 0"); yield from wait(1.5)
    S["base"] = 8.0; S["yaw"] = S["ty"] = 8.0
    pa = None
    parts = dict(head=lambda q: bone(q, "Head"), chest=lambda q: mid(q, "Spine1", "Neck", .5), belly=lambda q: mid(q, "Hips", "Spine", .8), larm=lambda q: mid(q, "LeftArm", "LeftForeArm", .4), rarm=lambda q: mid(q, "RightArm", "RightForeArm", .4),
                 lleg=lambda q: mid(q, "LeftUpLeg", "LeftLeg", .7), rleg=lambda q: mid(q, "RightUpLeg", "RightLeg", .7))
    # part, shots, seconds to watch it
    for name, n, t in (("chest", 1, 1.4), ("chest", 5, 2.6), ("head", 1, 2.6), ("belly", 3, 7.5), ("larm", 2, 1.6), ("rarm", 4, 6.0), ("lleg", 2, 8.0), ("rleg", 3, 3.0), ("head", 1, 2.2)):
        yield from victim(430); q = S["v"]
        if not q: continue
        if pa is None:
            pa = q.get_component_by_class(unreal.SkeletalMeshComponent).get_skeletal_mesh_asset().get_editor_property("physics_asset"); note("physics asset %s" % (pa.get_name() if pa else None))
        note("%s: frame %d" % (name, S["n"])); yield from shoot(q, parts[name], n); yield from hold(t, q); note("  after: frame %d %s" % (S["n"], state(q)))
        if q.is_dead():
            g = bone(q, "Spine2"); n0 = S["n"]; h0 = q.get_body_location(); yield from shoot(q, lambda z: bone(z, "Spine2"), 3, .3, .5); h1 = q.get_body_location(); yield from hold(.8, q); note("  corpse shot: frame %d, hips moved %.1f cm" % (n0, (h1 - h0).length()))
    for r, a, name in ((2, 0, "back"), (2, 90, "from its left"), (1, 0, "head from behind"), (3, 270, "belly from its right")):
        yield from victim(330); q = S["v"]
        if not q: continue
        note("%s: frame %d" % (name, S["n"]))
        for k in range(3):
            if not q.is_dead() and not q.is_limp(): con("le.Zombies.Hit %d %d 1 34" % (r, a))
            yield from hold(.3, q)
        yield from hold(2.4, q); note("  " + state(q))
    # The boot, and once more on the ground.
    yield from victim(330); q = S["v"]; e = S["t"] + 4
    while q and S["t"] < e and (q.get_actor_location() - loc()).length() > 165: watch(); aim(bone(q, "Spine1")); yield
    note("kick: frame %d" % S["n"]); press("Kick"); event("kick"); yield from hold(6.5, q); note("  " + state(q))
    # A crowd.
    con("le.Zombies.KillAll"); yield from wait(.2)
    for q in zombies():
        try: q.destroy_actor()
        except Exception: pass
    look(8, 0, 10); yield from wait(.3)
    for i in range(12): con("le.Zombies.Place %d %d %d" % (620 + 130 * (i // 4), (i % 4 - 1.5) * 105, i % 3 == 0)); yield from wait(.05)
    note("crowd: frame %d, %d zombies" % (S["n"], len(zombies()))); press("Aim", 14)
    e = S["t"] + 13; last = 0; c = 0
    while S["t"] < e:
        watch(); near = sorted([q for q in zombies() if not q.is_dead() and not q.is_limp()], key=lambda q: (q.get_actor_location() - loc()).length())
        if near:
            c0 = parts["chest" if c % 3 else "head"](near[0]); aim(c0, 13)
            if S["t"] - last > .42: press("Fire", .05); event("shot"); last = S["t"]; c += 1
        yield
    note("crowd over: frame %d, shots %d, dead %d, limp %d, up %d" % (S["n"], c, sum(q.is_dead() for q in zombies()), sum(q.is_limp() for q in zombies()), sum(not q.is_limp() and not q.is_dead() for q in zombies())))
    note("MEASURED capsule from hips at most %.0f cm, fastest hips %.0f cm/s, jump clip/physics %.1f cm, lowest hips %.0f" % (M["apart"], M["speed"], M["jump"], M["low"]))
    note("DONE")
