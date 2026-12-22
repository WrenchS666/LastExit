"""
LAST EXIT - hands and flow test (Unreal Editor Python): reload in view, hands on ledges / rungs / the floor, slide speed
profile, the air step onto a roof edge.

    py "<ProjectDir>/Tools/run_hands_flow_test.py"

L_TraversalGym, listen server + 1 client with 100 ms lag. Numbers: Saved/LE_HandsFlow.txt; frames: Saved/HandShots.
"""
import math
import os
import time

import unreal

_t = os.path.join(unreal.Paths.project_dir(), "Tools", "run_pistol_test.py")
with open(_t) as _f:
    exec(compile(_f.read().split("\ndef main():")[0], _t, "exec"), globals())

OUT = "LE_HandsFlow.txt"
SHOTS = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "HandShots")


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    os.makedirs(SHOTS, exist_ok=True)
    r.add(0.0, begin_play)
    r.add(3.0, add_cameras)
    r.add(1.0, start_pie)
    r.add(30.0, gym_setup)

    def ready():
        place(STATE["host"], 3600, -2000, 0, 150)
        CAP["cams"] = cams()
        STATE["sampler"] = frame
        cmd("le.NetDebug 1")
    r.add(2.0, ready)
    press = lambda a: (lambda: cmd("le.Test.Press " + a))
    hands = lambda t: say("  t %.2f" % t)

    def speed(t):
        c = STATE["client_local"]
        v = c.get_velocity()
        l = c.get_actor_location()
        hh = c.get_editor_property("capsule_component").get_scaled_capsule_half_height()
        mode = str(c.get_editor_property("character_movement").get_editor_property("movement_mode")).split(".")[-1].split(":")[0]
        note("    t %.2f at (%.0f, %.0f) feet %.0f speed %.0f vz %.0f %s eye %.0f" % (t, l.x, l.y, l.z - hh, math.hypot(v.x, v.y), v.z, mode, cam_of(STATE["client_world"])[0].z))
    # Capturing takes ~0.1 s a frame: the stages run in slow motion, so the simulation still gets short steps.
    K = 6.0

    def slow(on):
        for w in (STATE["world"], STATE["client_world"]):
            unreal.GameplayStatics.set_global_time_dilation(w, 1.0 / K if on else 1.0)
    stop = lambda: (untrack(), cmd("le.Test.AutoRun 0"), CAP.update(on=None), slow(False))

    # ---- reload: tactical (one shot fired), then from empty
    r.add(0.5, lambda: put(-1200, -420, 0, 0, 0))
    r.add(1.5, press("Fire 0.05"))
    r.add(0.6, lambda: (begin("tac", 0.12, 16), press("Reload 0.05")(), track(0.2, hands)))
    r.add(2.2, lambda: (untrack(), say("tactical reload done")))
    for i in range(15):
        r.add(0.22, press("Fire 0.05"))
    r.add(0.6, lambda: (say("empty"), slow(True), begin("empty", 0.09 * K, 26), press("Reload 0.05")()))
    r.add(2.5 * K, lambda: (slow(False), say("reloaded"), note("  server ammo %d" % gun(STATE["client"]).get_ammo())))

    # ---- hands on obstacles
    def st(name, setup, acts, total, fn=hands, every=0.06, **kw):
        r.add(0.4, setup)
        kw["step"] = kw.get("step", 0.1) * K
        r.add(1.3, lambda: (slow(True), begin(name, **kw), track(every * K, lambda t: fn(t / K))))
        t = 0.0
        for at, f in acts:
            r.add((at - t) * K, f)
            t = at
        r.add((total - t) * K, stop)
    run = lambda: cmd("le.Test.AutoRun 2")
    st("vault", lambda: put(300, -560, 0, 90, -12), [(0.05, run), (0.76, press("Jump 0.1"))], 1.9, step=0.06, count=26, side=-90.0)
    st("mantle", lambda: put(2650, -900, 0, 90, -5), [(0.05, run), (0.42, press("Jump 0.1"))], 1.8, step=0.06, count=28, side=-90.0)
    r.add(1.5, lambda: where("after the mantle"))
    tb = GL.building("Tower")
    lx, ly = world_of("Tower", 150, tb["d"] + 5 + 120)
    st("ladder", lambda: put(lx, ly, 0, -90, 0), [(0.05, lambda: cmd("le.Test.AutoRun 1"))], 3.0, every=0.15, step=0.11, count=26, side=150.0)

    # ---- slide: tapped, sprint kept held, then steering while sliding
    back = lambda yaw=180: put(-300, -420, 0, yaw, -8)
    st("slide", back, [(0.05, run), (0.8, press("Crouch 0.15"))], 3.2, fn=speed, every=0.08, step=0.12, count=33, side=-90.0)
    st("steer", back, [(0.05, run), (0.8, press("Crouch 0.15")), (1.1, lambda: cmd("le.Test.Face 215 -8"))], 2.8, fn=speed, step=0.2, count=4)

    # ---- air step: thrown at the container's edge 25 cm too low, no key held
    def throw(low):
        def go():
            for c in (STATE["client"], STATE["client_local"]):
                c.launch_character(unreal.Vector(0, 700, 0), True, True)
        # The container's near face is at y -576, its top at 260.
        return (lambda: put(2650, -776, 260 + 46 - low, 90, -10)), go
    for low in (-10, 5, 12):
        setup, go = throw(low)
        r.add(1.0, lambda low=low: note("STAGE air step %d" % low))
        r.add(0.1, lambda setup=setup, go=go: (setup(), go(), track(0.03, speed)))
        r.add(1.3, lambda: (untrack(), where("  end (container top 260)")))

    # ---- stairs: the view (eye height) while running up
    r.add(0.5, end_summary)
    r.add(0.1, lambda: (cmd("le.NetDebug 0"), cmd("le.Cheat.NoDamage 0")))
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
