"""
LAST EXIT - AI teammate test in the city (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_companion_test.py"

Listen server + 1 client (PIE, NetEmulation.PktLag 100). Each player gets an AI teammate at spawn. Checks: both
teammates exist next to their leaders; the client's teammate follows a running / sprinting client; orders from the
client (le.Companion.Order = keys 1-4, sent through the server RPC): 1 move here -> waits -> comes back, 2 hold
(stays while the client walks away; 2 again releases it), 3 regroup, 4 distract (a zombie 20 m away investigates the
noise); the order state the client's HUD shows (replicated). Results: Saved/LE_CompanionTest.txt.
"""

import math
import os
import time

import unreal

_city = os.path.join(unreal.Paths.project_dir(), "Tools", "run_zombie_city_test.py")
with open(_city) as _f:
    exec(compile(_f.read().rsplit("\nmain()", 1)[0], _city, "exec"), globals())

OUT = "LE_CompanionTest.txt"
ORDERS = ["FOLLOW", "MOVE_HERE", "HOLD", "REGROUP", "DISTRACT", "RETURNING"]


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


def mates(world):
    out = []
    for c in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character):
        try:
            if c.get_companion_leader() is not None:
                out.append(c)
        except Exception:
            pass
    return out


def mate_of(leader, world):
    for m in mates(world):
        l = m.get_companion_leader()
        if l and (l.get_actor_location() - leader.get_actor_location()).length() < 1.0 or l == leader:
            return m
    return None


def dist(a, b):
    la, lb = a.get_actor_location(), b.get_actor_location()
    return math.hypot(la.x - lb.x, la.y - lb.y)


def order_name(c):
    try:
        v = int(c.get_companion_order_state().value) if hasattr(c.get_companion_order_state(), "value") else int(c.get_companion_order_state())
        return ORDERS[v] if 0 <= v < len(ORDERS) else str(v)
    except Exception:
        return ename(c.get_companion_order_state())


def client_mate():
    """The client's copy of the client's teammate."""
    sm = STATE["mate"]
    best, bd = None, 1e9
    for m in mates(STATE["client_world"]):
        d = (m.get_actor_location() - sm.get_actor_location()).length()
        if d < bd:
            best, bd = m, d
    return best if bd < 300 else None


def status(tag):
    m = STATE["mate"]
    cm = client_mate()
    v = m.get_velocity()
    note("  %s: teammate %.1f m from the client, speed %.0f, server order %s, client HUD order %s, at %s" % (
        tag, dist(m, STATE["client"]) / 100.0, math.hypot(v.x, v.y), order_name(m), order_name(cm) if cm else "?",
        fmt(m.get_actor_location())))


def setup_mates():
    sm = mates(STATE["world"])
    note("teammates on the server: %d %s" % (len(sm), [(m.get_name(), m.get_companion_leader().get_name()) for m in sm]))
    for m in sm:
        note("  %s next to %s: %.1f m" % (m.get_name(), m.get_companion_leader().get_name(), dist(m, m.get_companion_leader()) / 100.0))
    STATE["mate"] = [m for m in sm if m.get_companion_leader() == STATE["client"]][0]
    STATE["host_mate"] = [m for m in sm if m.get_companion_leader() == STATE["host"]][0]
    note("client world teammates: %d" % len(mates(STATE["client_world"])))
    cmd("le.Zombies.Enable 0")
    director().despawn_all()
    cmd("le.Test.Target 2")
    STATE["mate_spawn_dist"] = dist(STATE["mate"], STATE["client"])


class Follow(object):
    def __init__(self):
        self.d = []

    def __call__(self):
        self.d.append(dist(STATE["mate"], STATE["client"]) / 100.0)


def follow_stage(r, mode, secs, label):
    def start():
        note("STAGE follow (%s)" % label)
        STATE["fol"] = Follow()
        cmd("le.Test.AutoRun %d" % mode)

    def tick():
        STATE["fol"]()
    r.add(0.5, start)
    for i in range(int(secs * 2)):
        r.add(0.5, tick)
    r.add(0.0, lambda: cmd("le.Test.AutoRun 0"))

    def end():
        d = STATE["fol"].d
        note("  while moving: teammate distance avg %.1f m, max %.1f m" % (sum(d) / len(d), max(d)))
    r.add(0.1, end)
    r.add(3.0, lambda: status("3 s after stopping"))


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    r.add(0.0, begin_play)
    r.add(4.0, start_pie)
    r.add(45.0, setup)
    r.add(5.0, lambda: wait_nav(r))
    r.add(0.5, setup_mates)
    # Street x = -5000, client looking north.
    r.add(0.5, lambda: (place(STATE["client"], -5000, 1500, 90.0), cmd("le.Test.Face 90")))
    r.add(3.0, lambda: status("client moved 260 m away: teammate catching up (no teleports in play)"))
    # Test only: put the teammate next to the client for the follow measurements.
    r.add(0.2, lambda: place(STATE["mate"], -5150, 1300, 90.0))
    r.add(2.0, lambda: status("test: teammate placed next to the client"))
    follow_stage(r, 1, 4.0, "run")
    r.add(0.5, lambda: (place(STATE["client"], -5000, 1500, 90.0), cmd("le.Test.Face 90")))
    r.add(6.0, lambda: status("back at the start"))
    follow_stage(r, 2, 4.0, "sprint")

    # 1 MOVE HERE (looking north along the street)
    r.add(0.5, lambda: (note("STAGE order 1 move here"), cmd("le.Test.Face 90"), cmd("le.Companion.Order 1")))
    r.add(1.5, lambda: status("1.5 s after order 1"))
    r.add(4.0, lambda: status("5.5 s"))
    r.add(5.0, lambda: status("10.5 s"))
    r.add(6.0, lambda: status("16.5 s"))
    # 2 HOLD, client walks away
    r.add(0.5, lambda: (note("STAGE order 2 hold"), cmd("le.Companion.Order 2")))

    def hold_mark():
        STATE["hold_at"] = STATE["mate"].get_actor_location()
        cmd("le.Test.Face 270")
        cmd("le.Test.AutoRun 1")
    r.add(1.0, hold_mark)
    r.add(3.0, lambda: (cmd("le.Test.AutoRun 0"), status("client walked away for 3 s")))
    r.add(0.1, lambda: note("  teammate moved %.0f cm while holding" % (STATE["mate"].get_actor_location() - STATE["hold_at"]).length()))
    r.add(0.5, lambda: (cmd("le.Companion.Order 2"), note("  order 2 again (release)")))
    r.add(4.0, lambda: status("4 s after release"))
    # 2 HOLD then 3 REGROUP
    r.add(0.5, lambda: (note("STAGE order 3 regroup"), cmd("le.Companion.Order 2")))
    r.add(0.5, lambda: (cmd("le.Test.Face 90"), cmd("le.Test.AutoRun 2")))
    r.add(2.5, lambda: (cmd("le.Test.AutoRun 0"), status("held while the client sprinted 2.5 s")))
    r.add(0.2, lambda: cmd("le.Companion.Order 3"))
    r.add(1.0, lambda: status("1 s after regroup"))
    r.add(4.0, lambda: status("5 s after regroup"))

    # 4 DISTRACT: an idle zombie 20 m beyond the point the client looks at
    def distract():
        note("STAGE order 4 distract")
        place(STATE["client"], -5000, 3200, 90.0)
        cmd("le.Test.Face 90")
    r.add(0.5, distract)
    r.add(5.0, lambda: status("teammate before the order"))

    def order4():
        m = STATE["mate"]
        z = director().spawn_zombie_at(unreal.Vector(-5000, 10200, 150), False)  # ~18 m beyond the looked-at point
        STATE["dz"] = z
        cmd("le.Companion.Order 4")
    r.add(1.0, order4)
    for t in (3, 6, 9, 12):
        r.add(3.0, lambda t=t: (status("%d s after order 4" % t), note("    zombie: %s" % (unreal.LEZombieStatics.describe_zombie(STATE["dz"]) if STATE.get("dz") else "spawn failed"))))
    r.add(3.0, lambda: status("15 s after order 4"))
    r.add(0.5, lambda: status("host's teammate (host never moved)") if False else note("  host teammate %.1f m from host, order %s" % (dist(STATE["host_mate"], STATE["host"]) / 100.0, order_name(STATE["host_mate"]))))
    r.add(0.5, lambda: (cmd("le.Test.Target 0"), cmd("le.Zombies.Enable 1"), cmd("le.Cheat.NoDamage 0")))
    r.add(0.1, restore_throttle)
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
