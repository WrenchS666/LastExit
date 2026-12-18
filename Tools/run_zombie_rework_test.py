"""
LAST EXIT - zombie animation & gameplay rework test in the real city (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_zombie_rework_test.py"

Reuses the PIE setup of Tools/run_zombie_city_test.py (L_City_PostApo, listen server + 1 client in one process,
NetEmulation.PktLag 100, no player damage) and checks, on the server and on the client's copies:

  locomotion   walkers / runners chase the client: gait weights, animated ground speed vs real speed (foot sliding),
               turn-in-place, acceleration (no speed jumps), idle variety across a group
  attacks      wind-up -> strike -> recovery timeline, the client plays the same clip, no rotation snaps (yaw rate),
               a sidestep during the wind-up dodges the blow, runner lunge speed
  interrupt    heavy hit in the wind-up cancels the attack on both machines (blow never lands)
  body parts   leg hit -> limp (lower max speed), arm hit, upper-body clip on a moving zombie, heavy leg hit ->
               knockdown -> get-up on both machines, AI resumes
  noise        a gunshot (ULEZombieStatics::ReportNoise) 25 m away: idle zombie investigates at chase speed
  collision    client sprints + slides into a zombie: knockdown / shove
  crowd        24 zombies on the two players: melee slots (<= 3 per player), ring holders, stuck recoveries,
               zombies closer than 50 cm to each other (blobs)
  parkour      client on a roof the nav mesh cannot reach: zombies wait below, then give up (Search)
  extraction   48 zombies with extraction pressure: attack stats, server / client frame time
Results: Saved/LE_ZombieReworkTest.txt.
"""

import math
import os
import time

import unreal

_city = os.path.join(unreal.Paths.project_dir(), "Tools", "run_zombie_city_test.py")
with open(_city) as _f:
    _src = _f.read()
exec(compile(_src.rsplit("\nmain()", 1)[0], _city, "exec"), globals())

OUT = "LE_ZombieReworkTest.txt"


def _finish(self):
    if self.handle is not None:
        unreal.unregister_slate_post_tick_callback(self.handle)
        self.handle = None
    try:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
    except Exception:
        pass
    with open(os.path.join(unreal.Paths.project_saved_dir(), OUT), "w") as f:
        f.write("\n".join(LINES) + "\n")
    note("done")


Runner.finish = _finish


def anim_of(z):
    try:
        return z.get_editor_property("mesh").get_anim_instance()
    except Exception:
        return None


def describe(z):
    return unreal.LEZombieStatics.describe_zombie(z)


def spawn(x, y, runner=False, yaw=0.0, hp=1000.0):
    z = director().spawn_zombie_at(unreal.Vector(x, y, 150), runner)
    if z:
        z.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), False)
        z.set_health_for_test(hp)
    return z


def bone_hit(label, z, side, bone, amount):
    """Point damage on a named bone (the city test's hit() only knows the head)."""
    look_at(z)
    fwd = z.get_actor_forward_vector()
    right = z.get_actor_right_vector()
    loc = z.get_actor_location()
    offs = {"front": fwd * 800.0, "back": fwd * -800.0, "left": right * -800.0, "right": right * 800.0}[side]
    unreal.LEZombieStatics.damage_zombie(STATE["world"], z, amount, loc + offs + unreal.Vector(0, 0, 40), unreal.Name(bone), None)


def find_bone(z, part):
    mesh = z.get_editor_property("mesh")
    for i in range(mesh.get_num_bones()):
        n = str(mesh.get_bone_name(i))
        if n.split(":")[-1].replace("mixamorig_", "") == part:
            return n
    return "mixamorig:" + part


# ---------------------------------------------------------------------------------------------------------------
# Samplers: record per tick on server and client copies

class Track(object):
    def __init__(self, zs, label):
        self.zs = zs
        self.label = label
        self.rows = {}
        self.last = {}
        self.t0 = time.time()

    def __call__(self):
        now = time.time()
        for z in self.zs:
            if not z or z.is_dead():
                continue
            key = z.get_name()
            row = self.rows.setdefault(key, {"max_yaw_rate": 0.0, "max_speed_step": 0.0, "slide": [], "gaits": set(),
                                             "turn_peak": 0.0, "actions": set(), "upper": set(), "max_speed": 0.0,
                                             "client_actions": set(), "phases": set(), "client_slide": []})
            yaw = z.get_actor_rotation().yaw
            v = z.get_velocity()
            speed = math.hypot(v.x, v.y)
            if key in self.last:
                lt, lyaw, lspeed = self.last[key]
                dt = max(now - lt, 1e-3)
                dyaw = abs(((yaw - lyaw) + 180.0) % 360.0 - 180.0)
                if dt < 0.2:
                    row["max_yaw_rate"] = max(row["max_yaw_rate"], dyaw / dt)
                    row["max_speed_step"] = max(row["max_speed_step"], abs(speed - lspeed) / dt)
            self.last[key] = (now, yaw, speed)
            row["max_speed"] = max(row["max_speed"], speed)
            row["phases"].add(z.get_attack_phase())
            a = z.get_current_action_name()
            if a:
                row["actions"].add(a)
            twin = client_twin(z)
            if twin:
                ta = anim_of(twin)
                if ta:
                    tv = twin.get_velocity()
                    tspeed = math.hypot(tv.x, tv.y)
                    if tspeed > 60 and not ta.is_playing_one_shot():
                        row["client_slide"].append(abs(ta.get_animated_ground_speed() - tspeed) / tspeed)
                    g = ta.get_gait_weights()
                    dom = max((g.x, "walk"), (g.y, "jog"), (g.z, "run"))
                    if tspeed > 60:
                        row["gaits"].add(dom[1])
                    row["turn_peak"] = max(row["turn_peak"], ta.get_turn_alpha())
                    n = ta.get_one_shot_name()
                    if n:
                        row["client_actions"].add(n)
                    u = ta.get_upper_body_name()
                    if u:
                        row["upper"].add(u)

    def report(self):
        for key, r in self.rows.items():
            sl = sorted(r["client_slide"])
            med = sl[len(sl) // 2] if sl else None
            p90 = sl[int(len(sl) * 0.9)] if sl else None
            note("  %s %s: max speed %.0f, max yaw rate %.0f deg/s, max speed change %.0f cm/s2, gaits %s, turn alpha peak %.2f, "
                 "foot/ground mismatch median %s p90 %s, attack phases %s, server actions %s, client one-shots %s, client upper-body %s" % (
                     self.label, key, r["max_speed"], r["max_yaw_rate"], r["max_speed_step"], sorted(r["gaits"]), r["turn_peak"],
                     ("%.0f%%" % (med * 100)) if med is not None else "n/a", ("%.0f%%" % (p90 * 100)) if p90 is not None else "n/a",
                     sorted(r["phases"]), sorted(r["actions"]), sorted(r["client_actions"]), sorted(r["upper"])))


def track(zs, label):
    t = Track(zs, label)
    STATE["track"] = t
    STATE["sampler"] = t
    return t


def end_track():
    t = STATE.get("track")
    STATE["sampler"] = None
    if t:
        t.report()


# ---------------------------------------------------------------------------------------------------------------

BASE = (-5000.0, 6000.0)   # open street used by the city hit test


def locomotion_stage(r):
    def setup():
        note("STAGE locomotion")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["host"], 10000, -2500, 0.0)
        place(STATE["client"], BASE[0], BASE[1] - 2600, 90.0)
        zs = [spawn(BASE[0] - 300 + i * 150, BASE[1] + 900, runner=False, yaw=-90.0) for i in range(5)]
        zs.append(spawn(BASE[0] + 600, BASE[1] + 1200, runner=True, yaw=-90.0))
        STATE["loco"] = [z for z in zs if z]

    def idles():
        names = []
        for z in STATE["loco"]:
            tw = client_twin(z)
            a = anim_of(tw) if tw else None
            names.append(a.get_idle_name() if a else "?")
        note("idle clips on the client copies: %s (%d distinct of %d)" % (names, len(set(names)), len(names)))
    r.add(1.0, setup)
    r.add(2.0, idles)
    r.add(0.5, lambda: track(STATE["loco"], "chase"))
    # The client walks into sight: they start chasing; then the client backs off (they follow at chase speed).
    r.add(0.5, lambda: place(STATE["client"], BASE[0], BASE[1] - 1400, 90.0))
    r.add(6.0, lambda: place(STATE["client"], BASE[0], BASE[1] - 3200, 90.0))
    r.add(6.0, lambda: [note("  " + z.get_name() + " " + describe(z)) for z in STATE["loco"]])
    r.add(0.1, end_track)


def attack_stage(r):
    def setup(runner):
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["client"], BASE[0], BASE[1], 90.0)
        z = spawn(BASE[0], BASE[1] + (380 if runner else 260), runner=runner, yaw=-90.0)
        STATE["atk"] = z
        STATE["atk_stats0"] = z.get_attack_stats()
        track([z], "attack-" + ("runner" if runner else "walker"))
    note_ = lambda: note("  %s stats (started, landed, dodged) %s -> %s | %s" % (
        STATE["atk"].get_name(), STATE["atk_stats0"], STATE["atk"].get_attack_stats(), describe(STATE["atk"])))
    r.add(1.0, lambda: note("STAGE attacks (client stands still: blows land, no damage via le.Cheat.NoDamage)"))
    r.add(0.5, lambda: setup(False))
    r.add(7.0, note_)
    r.add(0.1, end_track)
    r.add(0.5, lambda: setup(True))
    r.add(7.0, note_)
    r.add(0.1, end_track)

    # Dodge: as soon as the wind-up starts the client steps 3 m to the side.
    def dodge_setup():
        note("  dodge test: client sidesteps 3 m when the wind-up starts")
        setup(False)
        STATE["dodge_done"] = False

        def watch():
            STATE["track"]()
            z = STATE["atk"]
            if not STATE["dodge_done"] and z.get_attack_phase() == 1:
                STATE["dodge_done"] = True
                loc = STATE["client"].get_actor_location()
                place(STATE["client"], loc.x + 300, loc.y, 90.0, loc.z)
                note("  wind-up seen (%s): client moved" % z.get_current_action_name())
        STATE["sampler"] = watch
    r.add(0.5, dodge_setup)
    r.add(4.0, note_)
    r.add(0.1, end_track)


def interrupt_stage(r):
    def setup():
        note("STAGE attack interruption (heavy hit during the wind-up)")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["client"], BASE[0], BASE[1], 90.0)
        z = spawn(BASE[0], BASE[1] + 230, yaw=-90.0)
        STATE["int"] = z
        STATE["int_done"] = False
        STATE["int_stats0"] = z.get_attack_stats()

        def watch():
            if not STATE["int_done"] and z.get_attack_phase() == 1:
                STATE["int_done"] = True
                tw = client_twin(z)
                before = anim_of(tw).get_one_shot_name() if tw else "?"
                bone_hit("int", z, "front", find_bone(z, "Spine1"), 45.0)
                STATE["int_info"] = (before, z.is_attacking(), z.is_staggered())
        STATE["sampler"] = watch
    r.add(1.0, setup)

    def check():
        z = STATE["int"]
        tw = client_twin(z)
        info = STATE.get("int_info")
        note("  client one-shot before the hit %s; server right after: attacking %s staggered %s; now client one-shot %s, "
             "client reaction %s; stats %s -> %s (a cancelled blow adds neither landed nor dodged)" % (
                 info[0] if info else "NO WIND-UP SEEN", info[1] if info else "-", info[2] if info else "-",
                 anim_of(tw).get_one_shot_name() if tw else "?", tw.get_last_hit_react_description() if tw else "?",
                 STATE["int_stats0"], z.get_attack_stats()))
    r.add(4.0, check)
    r.add(3.0, lambda: note("  3 s later: %s" % describe(STATE["int"])))


def parts_stage(r):
    def setup():
        note("STAGE body parts")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["client"], BASE[0], BASE[1] - 1500, 90.0)
        z = spawn(BASE[0], BASE[1] + 300, yaw=-90.0)
        STATE["part"] = z
    r.add(1.0, setup)
    r.add(2.0, lambda: note("  chasing: %s" % describe(STATE["part"])))

    def leg():
        z = STATE["part"]
        STATE["speed_before"] = z.get_editor_property("character_movement").get_editor_property("max_walk_speed")
        bone_hit("leg", z, "front", find_bone(z, "LeftLeg"), 10.0)
    r.add(0.2, leg)
    r.add(0.6, lambda: note("  leg hit: max speed %.0f -> %.0f | client %s" % (
        STATE["speed_before"], STATE["part"].get_editor_property("character_movement").get_editor_property("max_walk_speed"),
        client_twin(STATE["part"]).get_last_hit_react_description() if client_twin(STATE["part"]) else "?")))
    r.add(0.8, lambda: bone_hit("arm", STATE["part"], "left", find_bone(STATE["part"], "LeftArm"), 10.0))
    r.add(0.5, lambda: note("  arm hit while moving: server %s | client %s | client upper-body clip %s alpha %.2f" % (
        STATE["part"].get_last_hit_react_description(), client_twin(STATE["part"]).get_last_hit_react_description(),
        anim_of(client_twin(STATE["part"])).get_upper_body_name(), anim_of(client_twin(STATE["part"])).get_upper_body_alpha())))

    def knock():
        z = STATE["part"]
        z.set_editor_property("heavy_leg_knockdown_chance", 1.0)
        track([z], "knockdown")
        bone_hit("legheavy", z, "front", find_bone(z, "RightUpLeg"), 45.0)
        STATE["kd_t0"] = time.time()
    r.add(1.5, knock)
    r.add(0.6, lambda: note("  heavy leg hit: server knocked down %s | client %s / one-shot %s" % (
        STATE["part"].is_knocked_down(), client_twin(STATE["part"]).get_last_hit_react_description(),
        anim_of(client_twin(STATE["part"])).get_one_shot_name())))
    r.add(2.0, lambda: note("  +2.6 s: client one-shot %s, server %s" % (anim_of(client_twin(STATE["part"])).get_one_shot_name(), describe(STATE["part"]))))
    r.add(3.0, lambda: note("  +5.6 s: client one-shot %s, server %s" % (anim_of(client_twin(STATE["part"])).get_one_shot_name(), describe(STATE["part"]))))
    r.add(3.0, lambda: note("  +8.6 s: %s" % describe(STATE["part"])))
    r.add(0.1, end_track)


def noise_stage(r):
    def setup():
        note("STAGE gunshot noise")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["client"], 10000, -2500, 0.0)
        cmd("le.Zombies.Debug 1")
        z = spawn(BASE[0], BASE[1] + 300, yaw=-90.0)
        STATE["noise"] = z
        note("  noise zombie spawned: %s" % (z.get_name() if z else "SPAWN FAILED"))
    r.add(1.0, setup)
    r.add(2.0, lambda: note("  before: %s" % describe(STATE["noise"])))
    r.add(0.1, lambda: unreal.LEZombieStatics.report_noise(STATE["world"], STATE["noise"].get_actor_location() + unreal.Vector(-2500, 0, 0), 4000.0, STATE["host"], unreal.Name("Gunshot")))
    r.add(1.5, lambda: note("  1.5 s after a gunshot 25 m away: %s" % describe(STATE["noise"])))
    r.add(2.5, lambda: (note("  4 s after: %s" % describe(STATE["noise"])), cmd("le.Zombies.Debug 0")))


def collision_stage(r):
    def setup():
        note("STAGE player collision (client sprints and slides into a zombie)")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["client"], BASE[0], 3400, 90.0)
        pc = unreal.GameplayStatics.get_player_controller(STATE["client_world"], 0)
        if pc:
            pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=90.0))
        z = spawn(BASE[0], 3850, yaw=90.0)   # facing away, 4.5 m ahead of the client
        STATE["col"] = z
        note("  collision zombie: %s at %s" % (z.get_name() if z else "SPAWN FAILED", z.get_actor_location() if z else None))
        track([z], "collision")
    r.add(1.0, setup)
    # Client: run ~1.1 s north at sprint speed, then crouch = slide into the zombie 12 m ahead.
    r.add(1.0, lambda: (cmd("le.Test.Target 2", STATE["client_world"]), cmd("le.Test.Slide 90 0.35 0.9", STATE["client_world"])))
    r.add(2.8, lambda: note("  client slide reached the zombie: %s | client copy %s | client at %s" % (
        describe(STATE["col"]), client_twin(STATE["col"]).get_last_hit_react_description() if client_twin(STATE["col"]) else "?",
        STATE["client"].get_actor_location())))
    r.add(0.1, end_track)


def crowd_stage(r):
    def setup():
        note("STAGE crowd: 24 zombies on the two players")
        cmd("le.Zombies.Enable 1")
        director().despawn_all()
        place(STATE["host"], BASE[0] - 300, BASE[1], 0.0)
        place(STATE["client"], BASE[0] + 300, BASE[1], 180.0)
        director().run_scenario(24, False)
        STATE["crowd_samples"] = []
    r.add(1.0, setup)

    def sample():
        zs = [z for z in zombies(STATE["world"]) if not z.is_dead()]
        close = 0
        locs = [z.get_actor_location() for z in zs]
        for i in range(len(locs)):
            for j in range(i + 1, len(locs)):
                if math.hypot(locs[i].x - locs[j].x, locs[i].y - locs[j].y) < 50.0:
                    close += 1
        desc = [describe(z) for z in zs]
        slots = sum(1 for d in desc if "slot=1" in d)
        attacking = sum(1 for d in desc if "attacking=1" in d)
        near = {}
        for p in (STATE["host"], STATE["client"]):
            pl = p.get_actor_location()
            near[p.get_name()] = sum(1 for l in locs if math.hypot(l.x - pl.x, l.y - pl.y) < 250.0)
        STATE["crowd_samples"].append((len(zs), slots, attacking, close, near))
    for k in range(6):
        r.add(4.0, sample)
    r.add(0.1, lambda: [note("  alive %d, slot holders %d (max 3 per player = 6), attacking %d, pairs < 50 cm %d, within 2.5 m of each player %s" % s)
                        for s in STATE["crowd_samples"]])
    r.add(0.1, lambda: note("  director: %s" % director().get_stats()))


def find_roof():
    """A flat roof 4-12 m above the street near BASE (trace grid), with nav mesh below it."""
    world = STATE["world"]
    best = None
    for dx in range(-3000, 3001, 400):
        for dy in range(-3000, 3001, 400):
            x, y = BASE[0] + dx, BASE[1] + dy
            hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 5000), unreal.Vector(x, y, -500),
                                                         unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            if not hit:
                continue
            loc = hit.to_tuple()[4] if hasattr(hit, "to_tuple") else hit.location
            if 400.0 < loc.z < 1200.0:
                if best is None or abs(dx) + abs(dy) < abs(best[0] - BASE[0]) + abs(best[1] - BASE[1]):
                    best = (x, y, loc.z)
    return best


def parkour_stage(r):
    def setup():
        note("STAGE unreachable player (roof)")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        roof = find_roof()
        STATE["roof"] = roof
        note("  roof: %s" % (roof,))
        cmd("le.Zombies.Debug 1")
        if not roof:
            return
        place(STATE["client"], roof[0], roof[1], 90.0, roof[2] + 100)
        place(STATE["host"], 10000, -2500, 0.0)
        zs = [spawn(roof[0] + 900 + i * 150, roof[1], yaw=180.0) for i in range(3)]
        STATE["roofz"] = [z for z in zs if z]
    r.add(1.0, setup)
    # Point them at the client (the client fires from the roof).
    r.add(1.5, lambda: unreal.LEZombieStatics.report_noise(STATE["world"], STATE["client"].get_actor_location(), 3000.0, STATE["client"], unreal.Name("Gunshot")) if STATE.get("roof") else None)
    for t in (3, 6, 9, 12):
        r.add(3.0, lambda t=t: [note("  +%ds %s %s" % (t, z.get_name(), describe(z))) for z in STATE.get("roofz", [])] if STATE.get("roof") else None)


def extraction_stage(r):
    r.add(0.1, lambda: cmd("le.Zombies.Debug 0"))

    def run():
        note("STAGE extraction pressure: 48 zombies on the gathered players")
        cmd("le.Zombies.Enable 1")
        director().despawn_all()
        place(STATE["host"], BASE[0] - 200, BASE[1], 0.0)
        place(STATE["client"], BASE[0] + 200, BASE[1], 180.0)
        director().run_scenario(48, True)
    r.add(1.0, run)
    r.add(8.0, lambda: [unreal.LEZombieStatics.begin_perf_capture(w) for w in STATE["worlds"]])

    def end():
        for w in STATE["worlds"]:
            note("  perf %s" % unreal.LEZombieStatics.end_perf_capture(w))
        total = [0, 0, 0]
        for z in zombies(STATE["world"]):
            s = z.get_attack_stats()
            total[0] += s.x
            total[1] += s.y
            total[2] += s.z
        note("  attacks started %d, landed %d, dodged/missed %d; director %s" % (total[0], total[1], total[2], director().get_stats()))
        for z in zombies(STATE["world"]):
            m = z.get_last_miss_reason()
            if m:
                note("    miss %s (%s): %s" % (z.get_name(), "runner" if str(z.get_zombie_type()).lower().find("runner") >= 0 else "walker", m))
    r.add(15.0, end)
    # A/B: the same 48 with the crowd simulation off (profiling).
    r.add(0.1, lambda: (cmd("le.Zombies.Crowd 0"), note("  crowd simulation off (le.Zombies.Crowd 0):")))
    r.add(4.0, lambda: [unreal.LEZombieStatics.begin_perf_capture(w) for w in STATE["worlds"]])
    r.add(10.0, lambda: [note("  perf crowd-off %s" % unreal.LEZombieStatics.end_perf_capture(w)) for w in STATE["worlds"][:1]])
    r.add(0.1, lambda: cmd("le.Zombies.Crowd 1"))
    r.add(1.0, lambda: director().end_scenario())


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    r.add(0.0, begin_play)
    r.add(4.0, start_pie)
    r.add(45.0, setup)
    r.add(5.0, lambda: wait_nav(r))
    r.add(0.5, lambda: (cmd("le.Zombies.Enable 0"), director().despawn_all()))
    only = globals().get("ONLY")
    stages = [("loco", locomotion_stage), ("attack", attack_stage), ("interrupt", interrupt_stage), ("parts", parts_stage),
              ("noise", noise_stage), ("collision", collision_stage), ("crowd", crowd_stage), ("parkour", parkour_stage),
              ("extraction", extraction_stage)]
    for name, fn in stages:
        if not only or name in only.split(","):
            fn(r)
    r.add(1.0, lambda: cmd("le.Cheat.NoDamage 0"))
    r.add(0.1, restore_throttle)
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
