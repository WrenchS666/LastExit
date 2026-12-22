"""
LAST EXIT - pistol test and captures (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_pistol_test.py"

L_TraversalGym, listen server + 1 client with 100 ms lag. The client: handles the gun (hip, aim, turn, wall, sprint, slide),
fires, runs dry and reloads, knocks a zombie down, knocks the host (other team) down, shoots its own AI teammate (no
effect) and a window; then the host knocks the client down. Numbers: Saved/LE_PistolTest.txt; frames: Saved/PistolShots.
"""
import math
import os
import time

import unreal

_t = os.path.join(unreal.Paths.project_dir(), "Tools", "capture_movement_anims.py")
with open(_t) as _f:
    exec(compile(_f.read().split("\ndef main():")[0], _t, "exec"), globals())

OUT = "LE_PistolTest.txt"
SHOTS = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()), "PistolShots")
LOG = {"t0": 0.0, "on": False, "last": 0.0}


CAP["size"] = (800, 450)


def gun(c):
    return c.get_editor_property("pistol")


def cam_of(world):
    m = unreal.GameplayStatics.get_player_camera_manager(world, 0)
    return m.get_camera_location(), m.get_camera_rotation(), m.get_fov_angle()


def frame():
    """Eye (the real player camera, recoil and free aim included) and a side view of CAP['who'] in the client world."""
    now = time.time()
    if LOG["on"] and now - LOG["last"] >= LOG["step"]:
        LOG["last"] = now
        LOG["fn"](now - LOG["t0"])
    stage = CAP["on"]
    if not stage or now - CAP["last"] < CAP["step"] or CAP["n"] >= CAP["max"]:
        return
    CAP["last"] = now
    base = "%s_%02d" % (stage, CAP["n"])
    CAP["n"] += 1
    who = CAP.get("who") or STATE["client_local"]
    l = who.get_actor_location()
    a = math.radians(who.get_actor_rotation().yaw + CAP.get("side", 90.0))
    d = CAP.get("dist", 230.0)
    p = unreal.Vector(l.x + d * math.cos(a), l.y + d * math.sin(a), l.z + CAP.get("up", 45))
    side, eye = CAP["cams"]["AnimSide"], CAP["cams"]["AnimEye"]
    side.set_actor_location_and_rotation(p, unreal.MathLibrary.find_look_at_rotation(p, unreal.Vector(l.x, l.y, l.z + CAP.get("look", 25))), False, True)
    loc, rot, fov = cam_of(STATE["client_world"])
    eye.set_actor_location_and_rotation(loc, rot, False, True)
    eye.get_component_by_class(unreal.SceneCaptureComponent2D).set_editor_property("fov_angle", fov)
    for tag, act in (("side", side), ("eye", eye)):
        if tag in CAP.get("only", "side eye"):
            comp = act.get_component_by_class(unreal.SceneCaptureComponent2D)
            comp.capture_scene()
            unreal.RenderingLibrary.export_render_target(STATE["client_world"], comp.get_editor_property("texture_target"), SHOTS, base + "_" + tag + ".png")


def track(step, fn):
    LOG.update(on=True, step=step, fn=fn, t0=time.time(), last=0.0)


def untrack():
    LOG["on"] = False


def twin_in(world, actor):
    best, bd = None, 300.0
    for c in unreal.GameplayStatics.get_all_actors_of_class(world, actor.get_class()):
        d = (c.get_actor_location() - actor.get_actor_location()).length()
        if d < bd:
            best, bd = c, d
    return best


def pelvis(c):
    m = c.get_editor_property("visible_body") if "LE_Character" in c.get_class().get_name() else c.get_editor_property("mesh")
    b = bone(m, ("mixamorig:Hips", "mixamorig_Hips", "Hips"))
    return b.z - (c.get_actor_location().z - 92.0) if b else -1.0


def say(tag):
    note("  %s: %s" % (tag, gun(STATE["client_local"]).describe()))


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
        g = gun(STATE["client_local"])
        note("gun on the client: %s" % (g.describe() if g else "MISSING"))
    r.add(2.0, ready)
    back = lambda: put(-300, -420, 0, 180, 0)
    press = lambda a: (lambda: cmd("le.Test.Press " + a))

    # ---- handling
    sun = lambda: put(-1200, -420, 0, 0, 0)
    r.add(0.5, sun)
    r.add(1.5, lambda: (say("hip, standing"), begin("hip", 0.3, 2)))
    r.add(0.8, press("Aim 1.6"))
    r.add(0.7, lambda: (say("aiming"), begin("aim", 0.3, 2)))
    r.add(1.4, lambda: note("STAGE turn: 20 degrees at once (free aim)"))
    r.add(0.1, lambda: (cmd("le.Test.Face 20 0"), track(0.05, lambda t: say("  t %.2f" % t)), begin("turn", 0.06, 8)))
    r.add(0.9, untrack)
    r.add(0.3, lambda: (cmd("le.Test.Face 0 40"), None))
    r.add(0.8, lambda: (say("looking up 40"), begin("up", 0.2, 1)))
    r.add(0.4, lambda: cmd("le.Test.Face 0 -50"))
    r.add(0.8, lambda: (say("looking down 50"), begin("down", 0.2, 1)))
    r.add(0.5, lambda: (cmd("le.Test.Face 0 0"), cmd("le.Test.AutoRun 1")))
    r.add(0.7, lambda: begin("walk", 0.12, 5))
    r.add(0.8, lambda: cmd("le.Test.AutoRun 2"))
    r.add(0.6, lambda: (say("sprinting"), begin("sprint", 0.1, 6)))
    r.add(0.8, lambda: cmd("le.Test.AutoRun 0"))

    # ---- shooting: frames of one shot, then empty the magazine
    r.add(0.4, sun)
    r.add(1.2, lambda: (note("STAGE fire"), begin("fire", 0.0, 9), cmd("le.Test.Press Fire 0.05"), track(0.03, lambda t: say("  t %.2f" % t))))
    r.add(0.6, untrack)
    for i in range(14):
        r.add(0.22, press("Fire 0.05"))
    r.add(0.6, lambda: say("after 15 shots"))
    r.add(0.1, lambda: note("  server: ammo %d accepted %d rejected %d" % (gun(STATE["client"]).get_ammo(), gun(STATE["client"]).get_shots_accepted(), gun(STATE["client"]).get_shots_rejected())))
    r.add(0.1, lambda: (begin("reload", 0.13, 16), cmd("le.Test.Press Fire 0.05")))
    r.add(2.8, lambda: (say("after the reload"), note("  server ammo %d" % gun(STATE["client"]).get_ammo())))

    # ---- wall
    r.add(0.1, lambda: put(300, -92, 0, 90, 0))
    r.add(1.2, lambda: (say("against the barrier / wall"), begin("wall", 0.2, 1)))
    r.add(0.4, lambda: put(420, 555, 0, 90, 0))
    r.add(1.2, lambda: (say("against the house wall"), begin("wall2", 0.2, 1)))
    r.add(0.5, press("Fire 0.05"))
    r.add(0.5, lambda: say("fire at the wall (blocked when pushed up)"))

    # ---- zombie
    def zombie(tag, dist, runner):
        def go():
            director().despawn_all()
            back()
            z = director().spawn_zombie_at(unreal.Vector(-300 - dist, -420, 120), runner)
            STATE["z"] = z
            note("STAGE zombie %s %s" % (tag, z.get_name() if z else "SPAWN FAILED"))
            if z:
                z.set_actor_rotation(unreal.Rotator(roll=0, pitch=0, yaw=0), False)
        r.add(0.6, go)

        def shoot():
            z = STATE["z"]
            s = STATE["client_local"].get_actor_location()
            zc = twin_in(STATE["client_world"], z) or z
            l = zc.get_actor_location()
            yaw = math.degrees(math.atan2(l.y - s.y, l.x - s.x))
            cmd("le.Test.Face %.2f -3" % yaw)
            STATE["zc"] = zc
            CAP["who"] = zc
            begin("z" + tag, 0.12, 14, side=60.0)
            CAP["dist"] = 330.0
            track(0.25, lambda t: note("    t %.2f zombie server %s down %s hp %.0f v %.0f pelvis %.0f | client %s pelvis %.0f" % (
                t, state_of(z), z.is_knocked_down(), z.get_health(), z.get_velocity().length(), pelvis(z), zc.get_current_action_name(), pelvis(zc))))
        r.add(1.3, shoot)
        r.add(0.35, press("Fire 0.05"))
        r.add(10.5, lambda: (untrack(), CAP.update(who=None, dist=230.0), director().despawn_all()))
    zombie("walker", 550, False)
    zombie("runner", 1100, True)

    # ---- the other team's player (host), then the own AI teammate
    def pvp():
        back()
        place(STATE["host"], -900, -420, 0, 95)
        note("STAGE enemy player: teams client %d host %d" % (STATE["client"].get_team_id(), STATE["host"].get_team_id()))
    r.add(0.5, pvp)

    def shoot_host():
        h = twin_in(STATE["client_world"], STATE["host"])
        STATE["hc"] = h
        CAP["who"] = h
        CAP["dist"] = 300.0
        begin("pvp", 0.14, 28, side=70.0)
        track(0.3, lambda t: note("    t %.2f host knocked server %s client copy %s pelvis %.0f / %.0f hp %.0f" % (
            t, STATE["host"].is_knocked_down(), h.is_knocked_down(), pelvis(STATE["host"]), pelvis(h), STATE["host"].get_vitals().get_health())))
        cmd("le.Test.Press Fire 0.05")
    r.add(1.4, shoot_host)
    r.add(0.9, press("Fire 0.05"))
    r.add(6.0, lambda: (untrack(), CAP.update(who=None, dist=230.0)))

    def mate():
        m = [c for c in unreal.GameplayStatics.get_all_actors_of_class(STATE["world"], unreal.Character)
             if "LE_Character" in c.get_class().get_name() and c.get_companion_leader() and c.get_companion_leader().get_name() == STATE["client"].get_name()]
        note("STAGE own AI teammate: %s" % [x.get_name() for x in m])
        if m:
            STATE["m"] = m[0]
            place(STATE["host"], 3600, -2000, 0, 150)
            place(m[0], -700, -420, 0, 95)
    r.add(0.1, mate)
    r.add(0.5, press("Fire 0.05"))
    r.add(0.8, lambda: note("  teammate knocked down: %s" % (STATE["m"].is_knocked_down() if "m" in STATE else "-")))

    # ---- glass
    def glass():
        panes = [g for g in actors(STATE["world"], "LEBreakableGlass") if not g.is_broken() and g.get_actor_location().z < 330]
        g = panes[0] if panes else None
        STATE["g"] = g
        if not g:
            note("STAGE glass: no intact pane")
            return
        o, e = g.get_actor_bounds(False)
        n = unreal.Vector(1, 0, 0) if e.x < e.y else unreal.Vector(0, 1, 0)
        side = -1 if e.x >= e.y else 1
        p = o + n * (350.0 * side)
        yaw = math.degrees(math.atan2(o.y - p.y, o.x - p.x))
        put(p.x, p.y, 0, yaw, math.degrees(math.atan2(o.z - 145.0, 350.0)))
        note("STAGE glass %s at %s from %s" % (g.get_name(), fmt(o), fmt(p)))
    r.add(0.3, glass)
    r.add(1.4, lambda: begin("glass", 0.1, 5))
    r.add(0.05, press("Fire 0.05"))
    r.add(0.9, lambda: note("  pane broken: %s" % (STATE["g"].is_broken() if STATE.get("g") else "-")))

    # ---- the client goes down: first-person view of it
    def down():
        note("STAGE client knocked down by the host")
        begin("down1p", 0.14, 30, side=90.0)
        STATE["client"].apply_knockdown(unreal.Vector(1, 0, 0), 1.6)
        track(0.25, lambda t: note("    t %.2f knocked %s / %s pelvis %.0f eye %.0f roll %.0f gun %s" % (
            t, STATE["client"].is_knocked_down(), STATE["client_local"].is_knocked_down(), pelvis(STATE["client_local"]),
            cam_of(STATE["client_world"])[0].z, cam_of(STATE["client_world"])[1].roll, "%.2f" % gun(STATE["client_local"]).get_ready_alpha())))
    r.add(0.8, back)
    r.add(1.2, down)
    r.add(6.5, untrack)
    r.add(0.1, lambda: note("  server: accepted %d rejected %d" % (gun(STATE["client"]).get_shots_accepted(), gun(STATE["client"]).get_shots_rejected())))
    r.add(0.5, end_summary)
    r.add(0.1, lambda: cmd("le.Cheat.NoDamage 0"))
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
