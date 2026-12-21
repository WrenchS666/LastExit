"""
LAST EXIT - zombie population / hit reaction / performance test in the real city (Unreal Editor Python).

    py "<ProjectDir>/Tools/run_zombie_city_test.py"

Opens /Game/LastExit/Maps/L_City_PostApo, starts PIE as listen server + 1 client (one process, 100 ms simulated lag)
and runs, with the real horde director and the population zones from Tools/place_zombie_zones.py:

  population   both players walk through the districts (downtown, industrial, shanty, shops, plaza); every 6 s the
               director counters, the zones that hold actors and every zombie are recorded. Each spawned zombie is
               checked: on the nav mesh, not overlapping static geometry, inside its zone, in the playable area.
  navigation   zombies are sampled over 30 s: how far each moved, how many stayed in Wander/Chase without moving
               (stuck), how many path requests were made / skipped, and the stuck recoveries of the AI.
  perception   a zombie behind the client (facing away) must investigate when the client sprints; a zombie in front
               of the host must chase him.
  hit reactions  server applies point damage to a zombie from the front, back, left, right, in the head and a heavy
               hit, while it idles, walks, chases and attacks: the client must play the same reaction (serial, side,
               flags), the head bone must move along the hit direction, the AI state must be unchanged afterwards
               and the zombie must move / attack again.
  load         le.Zombies.PerfRun-like stages driven from here: 8, 16, 24, 32 zombies and 48 with extraction pressure
               attacking the gathered players (no player damage); per stage both worlds capture frame times, AI and
               director cost, path requests, network traffic and memory (one process: the frame time is shared).
Results: Saved/LE_ZombieCityTest.txt.
"""

import math
import os
import re
import time

import unreal

MAP = "/Game/LastExit/Maps/L_City_PostApo"
LINES = []
STATE = {"samples": {}}


def note(msg):
    LINES.append(msg)
    unreal.log("[LE CityTest] " + msg)


def fmt(v):
    return "(%.0f, %.0f, %.0f)" % (v.x, v.y, v.z)


def cmd(c, world=None):
    unreal.SystemLibrary.execute_console_command(world or STATE["world"], c)


def worlds():
    try:
        return [w for w in unreal.EditorLevelLibrary.get_pie_worlds(False) if w]
    except Exception:
        return []


def zcls():
    return unreal.load_class(None, "/Script/LastExit.LEZombieCharacter")


def zombies(world):
    return [z for z in unreal.GameplayStatics.get_all_actors_of_class(world, zcls())] if zcls() else []


def director():
    cls = unreal.load_class(None, "/Script/LastExit.LEHordeDirector")
    found = unreal.GameplayStatics.get_all_actors_of_class(STATE["world"], cls)
    return found[0] if found else None


def players(world):
    """Player pawns (AI teammates excluded)."""
    out = []
    for c in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character):
        if "LE_Character" not in c.get_class().get_name():
            continue
        try:
            if c.get_companion_leader() is not None:
                continue
        except Exception:
            pass
        out.append(c)
    return out


def ename(value):
    """'<LEZoneArea.APARTMENT: 3>' -> 'APARTMENT'."""
    text = str(value)
    m = re.search(r"\.(\w+)", text)
    return m.group(1) if m else text


def state_of(z):
    ctrl = z.get_controller()
    if ctrl and hasattr(ctrl, "get_state"):
        try:
            return ename(ctrl.get_state())
        except Exception:
            return "?"
    return ""


def client_twin(server_zombie):
    """The client's copy of a server zombie (closest one, replication lag tolerated)."""
    best, best_d = None, 1e9
    loc = server_zombie.get_actor_location()
    for z in zombies(STATE["client_world"]):
        d = (z.get_actor_location() - loc).length()
        if d < best_d:
            best, best_d = z, d
    return best if best_d < 250 else None


def place(char, x, y, yaw, z=150.0):
    char.set_actor_location_and_rotation(unreal.Vector(x, y, z), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), False, True)


class Runner(object):
    def __init__(self):
        self.t0 = time.time()
        self.steps = []
        self.at = 0.0
        self.handle = None
        self.wait_until = None

    def add(self, delay, fn):
        self.at += delay
        self.steps.append((self.at, fn))

    def postpone(self, seconds):
        """Shift every remaining step (used while waiting for something, e.g. the client world)."""
        self.steps = [(t + seconds, fn) for (t, fn) in self.steps]

    def tick(self, dt):
        try:
            if STATE.get("sampler"):
                try:
                    STATE["sampler"]()
                except Exception:
                    STATE["sampler"] = None
            now = time.time() - self.t0
            while self.steps and self.steps[0][0] <= now:
                self.steps.pop(0)[1]()
            if not self.steps:
                self.finish()
        except Exception as exc:
            import traceback
            note("ERROR %r %s" % (exc, traceback.format_exc()))
            self.steps = []
            self.finish()

    def finish(self):
        if self.handle is not None:
            unreal.unregister_slate_post_tick_callback(self.handle)
            self.handle = None
        try:
            unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        except Exception:
            pass
        with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_ZombieCityTest.txt"), "w") as f:
            f.write("\n".join(LINES) + "\n")
        note("done")


# ---------------------------------------------------------------------------------------------------------------

def begin_play():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
    note("play settings: " + unreal.LEGraphTools.configure_play_in_editor(2, True))


def start_pie():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()


def setup():
    ws = worlds()
    ready = len(ws) >= 2 and all(players(w) for w in ws)
    if not ready and STATE.get("setup_tries", 0) < 40:
        STATE["setup_tries"] = STATE.get("setup_tries", 0) + 1
        RUNNER.postpone(3.0)
        RUNNER.steps.insert(0, (time.time() - RUNNER.t0 + 3.0, setup))
        return
    note("both worlds ready after %d extra checks" % STATE.get("setup_tries", 0))
    try:
        perf = unreal.get_default_object(unreal.load_class(None, "/Script/UnrealEd.EditorPerformanceSettings"))
        for name in ("throttle_cpu_when_not_foreground", "bThrottleCPUWhenNotForeground", "ThrottleCPUWhenNotForeground"):
            try:
                STATE["throttle"] = perf.get_editor_property(name)
                perf.set_editor_property(name, False)
                STATE["throttle_name"] = name
                break
            except Exception:
                continue
        note("editor background throttling off via %s (was %s)" % (STATE.get("throttle_name"), STATE.get("throttle")))
    except Exception as exc:
        note("could not turn off background throttling: %r" % (exc,))
    server = None
    for w in ws:
        chars = players(w)
        if chars and all(c.has_authority() for c in chars):
            server = w
    STATE["world"] = server
    STATE["worlds"] = ws
    STATE["client_world"] = [w for w in ws if w != server][0]
    chars = players(server)
    STATE["host"] = [c for c in chars if c.is_locally_controlled()][0]
    STATE["client"] = [c for c in chars if not c.is_locally_controlled()][0]
    note("%d PIE worlds, players %s" % (len(ws), [c.get_name() for c in chars]))
    for c in ("r.ScreenPercentage 70", "NetEmulation.PktLag 100", "le.Zombies.Debug 0", "le.Cheat.NoDamage 1"):
        cmd(c)
    d = director()
    note("director: %s" % (d.get_stats() if d else "MISSING"))
    pop = unreal.LEZombieStatics.describe_population(STATE["world"]).split("\n")
    note("population at start: " + pop[0])
    STATE["zone_lines"] = pop[1:]


def wait_nav(r):
    d = director()
    note("nav ready: %s | %s" % (d.is_nav_ready() if d else None, d.get_stats() if d else ""))


# ---------------------------------------------------------------------------------------------------------------
# Population / validity

def zone_bounds(zone):
    o, e = zone.get_actor_bounds(False)
    return o, e


def check_zombie(z):
    """Validity of one server zombie: nav mesh, overlap with static geometry, inside its zone, inside the map."""
    world = STATE["world"]
    loc = z.get_actor_location()
    problems = []
    nav_ok = unreal.NavigationSystemV1.project_point_to_navigation(world, loc - unreal.Vector(0, 0, 90), None, None, unreal.Vector(60, 60, 150))
    if isinstance(nav_ok, tuple):
        nav_ok = nav_ok[0] if nav_ok else None
    if nav_ok is None or (hasattr(nav_ok, "x") and abs(nav_ok.z - (loc.z - 90)) > 120):
        problems.append("off-nav")
    hits = unreal.SystemLibrary.capsule_overlap_actors(world, loc, 34.0, 80.0, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1], None, [z])
    if isinstance(hits, tuple):
        hits = hits[-1]
    hits = [h for h in (hits or []) if h and "Zone" not in h.get_class().get_name()]
    if hits:
        problems.append("inside " + ",".join(h.get_actor_label() if hasattr(h, "get_actor_label") else h.get_name() for h in hits[:2]))
    if abs(loc.x) > 20000 or abs(loc.y) > 20000:
        problems.append("outside map")
    zone = z.get_spawn_zone()
    area = "ambient"
    if zone:
        area = ename(zone.get_editor_property("area"))
        o, e = zone_bounds(zone)
        if abs(loc.x - o.x) > e.x + 2500 or abs(loc.y - o.y) > e.y + 2500:
            problems.append("far from zone")
    return area, problems


def population_sample(tag):
    d = director()
    zs = [z for z in zombies(STATE["world"]) if not z.is_dead()]
    by_area, by_state, by_behaviour, bad = {}, {}, {}, []
    for z in zs:
        area, problems = check_zombie(z)
        by_area[area] = by_area.get(area, 0) + 1
        s = state_of(z)
        by_state[s] = by_state.get(s, 0) + 1
        b = ename(z.get_behavior())
        by_behaviour[b] = by_behaviour.get(b, 0) + 1
        key = z.get_name()
        if key not in STATE["samples"]:
            STATE["samples"][key] = {"first": z.get_actor_location(), "area": area, "problems": problems}
        if problems:
            bad.append("%s %s %s" % (key[-8:], fmt(z.get_actor_location()), "/".join(problems)))
        STATE["samples"][key]["last"] = z.get_actor_location()
        STATE["samples"][key]["state"] = s
    client_zs = [z for z in zombies(STATE["client_world"]) if not z.is_dead()]
    client_count = len(client_zs)
    missing = []
    cpos = STATE["client"].get_actor_location()
    for z in zs:
        loc = z.get_actor_location()
        if not any((c.get_actor_location() - loc).length() < 300 for c in client_zs):
            missing.append("%.0fm %s %s" % ((loc - cpos).length() / 100.0, ename(z.get_lod()), ename(z.get_editor_property("net_dormancy"))))
    if missing:
        STATE.setdefault("missing_notes", []).append("%s: %s" % (tag, "; ".join(missing[:12])))
    moving = sum(1 for z in zs if z.get_velocity().length() > 20)
    note("%s: server zombies %d (client sees %d, moving now %d) areas %s states %s behaviours %s | %s" % (
        tag, len(zs), client_count, moving, by_area, by_state, by_behaviour, d.get_stats() if d else ""))
    if bad:
        note("  INVALID: " + "; ".join(bad[:10]))
    if missing:
        note("  not on client (distance to client, LOD, dormancy): " + "; ".join(missing[:12]))
    STATE.setdefault("invalid", set()).update(b.split(" ")[0] for b in bad)


def population_stage(r):
    # Districts on the street grid (x, y): downtown NW, industrial NE, shanty SW, shops SE, plaza.
    route = [("downtown", (-5000, 7500), (-7500, 5000)),
             ("industrial", (10000, 7500), (7500, 10000)),
             ("shanty", (-10000, -7500), (-7500, -10000)),
             ("shops", (5000, -7500), (7500, -5000)),
             ("plaza", (0, -2800), (2800, 0))]
    for (name, h, c) in route:
        r.add(1.0, lambda name=name, h=h, c=c: (note("STAGE population: host %s %s, client %s" % (name, h, c)),
                                                 place(STATE["host"], h[0], h[1], 0.0), place(STATE["client"], c[0], c[1], 180.0)))
        for k in range(3):
            r.add(6.0, lambda name=name, k=k: population_sample("pop_%s_%d" % (name, k)))
    r.add(0.5, lambda: note("population zones after the tour:\n  " + "\n  ".join(
        l for l in unreal.LEZombieStatics.describe_population(STATE["world"]).split("\n") if "(active 0," not in l or "TOTAL" in l)))


def navigation_stage(r):
    def start():
        note("STAGE navigation: 30 s of normal play around the host in downtown")
        place(STATE["host"], -5000, 12500, 0.0)
        place(STATE["client"], -5000, 12000, 0.0)

    def capture():
        unreal.LEZombieStatics.begin_perf_capture(STATE["world"])
        STATE["nav_start"] = {z.get_name(): z.get_actor_location() for z in zombies(STATE["world"])}

    def end():
        moved, still_moving_states, stuck = 0, 0, []
        dists = []
        for z in zombies(STATE["world"]):
            start_loc = STATE["nav_start"].get(z.get_name())
            if start_loc is None or z.is_dead():
                continue
            dist = (z.get_actor_location() - start_loc).length()
            dists.append(dist)
            s = state_of(z)
            if dist > 100:
                moved += 1
            if s in ("WANDER", "CHASE", "INVESTIGATE"):
                still_moving_states += 1
                if dist < 50:
                    stuck.append("%s %s %s" % (z.get_name()[-8:], s, fmt(z.get_actor_location())))
        note("navigation: %d zombies tracked 30 s, %d moved > 1 m, %d in a moving state, %d of them did not move: %s" % (
            len(STATE["nav_start"]), moved, still_moving_states, len(stuck), "; ".join(stuck[:8])))
        dists.sort()
        if dists:
            note("navigation: distance walked in 30 s (m): min %.1f median %.1f max %.1f" % (dists[0] / 100, dists[len(dists) // 2] / 100, dists[-1] / 100))
        note("navigation cost: " + unreal.LEZombieStatics.end_perf_capture(STATE["world"]))

    r.add(1.0, start)
    r.add(8.0, capture)
    for k in range(5):
        r.add(6.0, lambda k=k: population_sample("nav_%d" % k))
    r.add(0.5, end)


# ---------------------------------------------------------------------------------------------------------------
# Perception

def perception_stage(r):
    def setup_hearing():
        note("STAGE perception: zones off, one zombie 12 m behind the client facing away, client sprints")
        cmd("le.Zombies.Debug 1")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["host"], 10000, -2500, 0.0)
        place(STATE["client"], -5000, 7000, 90.0)      # street x = -5000, looking north
        z = director().spawn_zombie_at(unreal.Vector(-5000, 6000, 150), False)
        if z:
            z.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0), False)   # facing south, away
            z.get_controller().stop_movement()
        STATE["listener"] = z

    def sprint():
        note("hearing before sprint: %s at %s" % (state_of(STATE["listener"]), fmt(STATE["listener"].get_actor_location())))
        cmd("le.Test.Target 2")
        cmd("le.Test.AutoRun 2")

    def stop():
        cmd("le.Test.AutoRun 0")
        cmd("le.Test.Target 0")

    def check_hearing():
        z = STATE["listener"]
        note("hearing after sprint: zombie state %s at %s (client at %s)" % (state_of(z), fmt(z.get_actor_location()), fmt(STATE["client"].get_actor_location())))

    def setup_sight():
        director().despawn_all()
        place(STATE["client"], -5000, 6000, 90.0)
        z = director().spawn_zombie_at(unreal.Vector(-5000, 7400, 150), False)
        if z:
            z.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=-90.0), False)   # facing the client
        STATE["seer"] = z

    def transitions(z):
        try:
            with open(os.path.join(unreal.Paths.project_log_dir(), "LastExit.log"), "r", encoding="utf-8", errors="ignore") as f:
                return [l.split("[Server] ")[-1].strip() for l in f if z.get_name() + ":" in l and "->" in l]
        except Exception as exc:
            return ["log unreadable %r" % (exc,)]

    def check_sight():
        note("hearing zombie transitions: " + " | ".join(transitions(STATE["listener"])[-4:]))
        z = STATE["seer"]
        target = z.get_controller().get_target() if z and z.get_controller() else None
        note("sight: zombie 14 m in front of the client -> state %s, target %s; transitions: %s" % (
            state_of(z), target.get_name() if target else None, " | ".join(transitions(z)[-3:])))
        cmd("le.Zombies.Debug 0")

    r.add(1.0, setup_hearing)
    r.add(1.0, sprint)
    r.add(2.5, stop)
    r.add(1.0, check_hearing)
    r.add(2.0, check_hearing)
    r.add(1.0, setup_sight)
    r.add(2.5, check_sight)


# ---------------------------------------------------------------------------------------------------------------
# Hit reactions

def head_bone(mesh):
    try:
        for i in range(mesh.get_num_bones()):
            n = str(mesh.get_bone_name(i))
            if n.lower().endswith("head") and "top" not in n.lower():
                return n
    except Exception:
        pass
    return "mixamorig:Head"


def look_at(z):
    """Client camera at the zombie (zombies that are not rendered do not update their animation: by design)."""
    try:
        pc = unreal.GameplayStatics.get_player_controller(STATE["client_world"], 0)
        twin = client_twin(z)
        pawn = pc.get_controlled_pawn() if pc else None
        if pc and twin and pawn:
            d = twin.get_actor_location() - pawn.get_actor_location()
            yaw = math.degrees(math.atan2(d.y, d.x))
            pc.set_control_rotation(unreal.Rotator(roll=0.0, pitch=-5.0, yaw=yaw))
    except Exception as exc:
        note("look_at: %r" % (exc,))


def hit(label, z, side, amount=20.0, head=False, track=True):
    """Server: point damage on z from `side` (front/back/left/right relative to its facing)."""
    look_at(z)
    fwd = z.get_actor_forward_vector()
    right = z.get_actor_right_vector()
    loc = z.get_actor_location()
    offs = {"front": fwd * 800.0, "back": fwd * -800.0, "left": right * -800.0, "right": right * 800.0}[side]
    shot_from = loc + offs + unreal.Vector(0, 0, 60)
    mesh = z.get_editor_property("mesh")
    bone = head_bone(mesh) if head else ""
    twin = client_twin(z)
    STATE["hit"] = {"label": label, "z": z, "twin": twin, "side": side, "state_before": state_of(z),
                    "serial_before": z.get_hit_react_serial(), "client_played_before": twin.get_hit_reacts_played() if twin else -1,
                    "travel": (loc - shot_from), "head_before": twin.get_editor_property("mesh").get_socket_location(head_bone(twin.get_editor_property("mesh"))) if twin else None,
                    "loc_before": twin.get_actor_location() if twin else None}
    STATE["hit"]["max_flinch"] = 0.0
    STATE["hit"]["max_along"] = None
    STATE["hit"]["server_max_flinch"] = 0.0

    def sample():
        h = STATE["hit"]
        tw = h["twin"]
        if tw and not tw.is_dead():
            mesh = tw.get_editor_property("mesh")
            anim = mesh.get_anim_instance()
            h["max_flinch"] = max(h["max_flinch"], anim.get_flinch_angle() if anim else 0.0)
            if h["head_before"] is not None:
                d = mesh.get_socket_location(head_bone(mesh)) - h["head_before"] - (tw.get_actor_location() - h["loc_before"])
                t = h["travel"]
                n = max(math.hypot(t.x, t.y), 1.0)
                along = (d.x * t.x + d.y * t.y) / n
                if h["max_along"] is None or abs(along) > abs(h["max_along"]):
                    h["max_along"] = along
        sz = h["z"]
        if sz and not sz.is_dead():
            sanim = sz.get_editor_property("mesh").get_anim_instance()
            h["server_max_flinch"] = max(h["server_max_flinch"], sanim.get_flinch_angle() if sanim else 0.0)
    STATE["sampler"] = sample if track else None
    unreal.LEZombieStatics.damage_zombie(STATE["world"], z, amount, shot_from, unreal.Name(bone) if bone else unreal.Name(""), None)


def check_hit(expect_side, expect_flags=()):
    STATE["sampler"] = None
    h = STATE["hit"]
    z, twin = h["z"], h["twin"]
    if not z or z.is_dead():
        note("hit %s: zombie died" % h["label"])
        return
    srv = z.get_last_hit_react_description()
    cli = twin.get_last_hit_react_description() if twin else "NO CLIENT COPY"
    played = twin.get_hit_reacts_played() if twin else -1
    along = h["max_along"]
    ok_side = srv.startswith(expect_side) and cli.startswith(expect_side)
    ok_flags = all(f in srv and f in cli for f in expect_flags)
    ok = ok_side and ok_flags and played == h["client_played_before"] + 1 and h["max_flinch"] > 3.0 and (along or 0) > 1.0
    h["result"] = ok
    STATE.setdefault("hit_results", []).append((h["label"], ok))
    note("hit %-20s server: %-44s | client: %-44s | client reactions %d->%d | state %s -> %s | client head moved %s cm along the hit | peak flinch client %.1f / server %.1f deg | %s" % (
        h["label"], srv, cli, h["client_played_before"], played, h["state_before"], state_of(z),
        ("%.1f" % along) if along is not None else "n/a", h["max_flinch"], h["server_max_flinch"], "OK" if ok else "CHECK"))


def hit_stage(r):
    def setup():
        note("STAGE hit reactions")
        cmd("le.Zombies.Enable 0")
        director().despawn_all()
        place(STATE["host"], 10000, -2500, 0.0)          # far away: the target zombie idles / wanders
        place(STATE["client"], -5000, 3600, 90.0)        # client watches from 34 m: outside the 26 m sight radius, inside replication range
        z = director().spawn_zombie_at(unreal.Vector(-5000, 7000, 150), False)
        z.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0), False)  # facing +X: client is on its right
        z.set_health_for_test(1000.0)
        STATE["target"] = z

    r.add(1.0, setup)
    r.add(3.0, lambda: note("target zombie: state %s, client copy %s" % (state_of(STATE["target"]), client_twin(STATE["target"]))))
    # Procedural flinch alone (clips off): the head must move along each hit's direction.
    r.add(0.5, lambda: (cmd("le.Zombies.HitClips 0"), note("flinch only (le.Zombies.HitClips 0):")))
    for side, expect in (("front", "Front"), ("back", "Back"), ("left", "Left"), ("right", "Right")):
        r.add(1.2, lambda side=side: (STATE["target"].get_controller().stop_movement(), hit("flinch_" + side, STATE["target"], side, 5.0)))
        r.add(0.7, lambda expect=expect: check_hit(expect))
    r.add(1.2, lambda: (STATE["target"].get_controller().stop_movement(), hit("flinch_head_back", STATE["target"], "back", 5.0, True)))
    r.add(0.7, lambda: check_hit("Back", ("Head",)))
    r.add(0.5, lambda: (cmd("le.Zombies.HitClips 1"), note("with full-body clips (le.Zombies.HitClips 1):")))
    # Standing / wandering zombie, every direction (client is to the side: it does not see the shots' origin).
    for side, expect in (("front", "Front"), ("back", "Back"), ("left", "Left"), ("right", "Right")):
        r.add(1.0, lambda: STATE["target"].get_controller().stop_movement())
        r.add(0.5, lambda side=side: hit("idle_" + side, STATE["target"], side))
        r.add(0.7, lambda expect=expect: check_hit(expect))
    r.add(1.0, lambda: STATE["target"].get_controller().stop_movement())
    r.add(0.5, lambda: hit("idle_head_front", STATE["target"], "front", 20.0, True))
    r.add(0.7, lambda: check_hit("Front", ("Head",)))
    r.add(1.0, lambda: STATE["target"].get_controller().stop_movement())
    r.add(0.5, lambda: hit("idle_heavy_back", STATE["target"], "back", 40.0))
    r.add(0.7, lambda: check_hit("Back", ("Heavy",)))
    r.add(0.0, lambda: note("right after heavy: staggered %s, state %s" % (STATE["target"].is_staggered(), state_of(STATE["target"]))))
    r.add(1.0, lambda: note("1 s after heavy: staggered %s, state %s" % (STATE["target"].is_staggered(), state_of(STATE["target"]))))

    # Chasing zombie (the client becomes visible), hit from the left while running.
    def chase_setup():
        z = STATE["target"]
        z.set_health_for_test(1000.0)
        place(STATE["client"], -5000, 5300, 90.0)
    r.add(1.0, chase_setup)
    r.add(3.0, lambda: note("chase setup: state %s speed %.0f" % (state_of(STATE["target"]), STATE["target"].get_velocity().length())))
    r.add(0.2, lambda: hit("chase_left", STATE["target"], "left"))
    r.add(0.7, lambda: check_hit("Left"))
    r.add(1.2, lambda: note("chase after hit: state %s speed %.0f" % (state_of(STATE["target"]), STATE["target"].get_velocity().length())))

    # Attacking zombie: light hit must not cancel the swing, heavy hit must (stagger), then it attacks again.
    def attack_setup():
        z = STATE["target"]
        loc = z.get_actor_location()
        f = z.get_actor_forward_vector()
        place(STATE["client"], loc.x + f.x * 110, loc.y + f.y * 110, 180.0 + z.get_actor_rotation().yaw, loc.z + 10)
    r.add(0.5, attack_setup)
    r.add(1.0, lambda: note("attack setup: state %s attacking %s" % (state_of(STATE["target"]), STATE["target"].is_attacking())))
    r.add(0.1, lambda: hit("attack_light_front", STATE["target"], "front"))
    r.add(0.7, lambda: check_hit("Front"))
    r.add(0.1, lambda: note("light hit during attack: attacking still %s" % STATE["target"].is_attacking()))
    r.add(1.6, lambda: note("before heavy: attacking %s" % STATE["target"].is_attacking()))
    r.add(0.0, lambda: hit("attack_heavy_right", STATE["target"], "right", 45.0))
    r.add(0.0, lambda: note("heavy during attack: attacking now %s, staggered %s" % (STATE["target"].is_attacking(), STATE["target"].is_staggered())))
    r.add(0.7, lambda: check_hit("Right", ("Heavy",)))
    r.add(2.5, lambda: note("after stagger: staggered %s state %s speed %.0f" % (STATE["target"].is_staggered(), state_of(STATE["target"]), STATE["target"].get_velocity().length())))
    r.add(0.5, lambda: hit("kill", STATE["target"], "front", 5000.0, track=False))
    r.add(1.5, lambda: note("death: server dead %s, client copy dead %s" % (STATE["target"].is_dead(), [z.is_dead() for z in zombies(STATE["client_world"])])))
    r.add(0.1, lambda: note("HIT SUMMARY: %d/%d reactions OK on both machines: %s" % (
        sum(1 for (_, ok) in STATE.get("hit_results", []) if ok), len(STATE.get("hit_results", [])),
        ", ".join("%s %s" % (l, "OK" if ok else "CHECK") for (l, ok) in STATE.get("hit_results", [])))))


# ---------------------------------------------------------------------------------------------------------------
# Load

def load_stage(r):
    stages = [(8, False), (16, False), (24, False), (32, False), (48, True)]

    def run(count, extraction):
        cmd("le.Zombies.Enable 1")
        director().run_scenario(count, extraction)

    def begin():
        for w in STATE["worlds"]:
            unreal.LEZombieStatics.begin_perf_capture(w)

    def end(count, extraction):
        for w in STATE["worlds"]:
            line = unreal.LEZombieStatics.end_perf_capture(w)
            note("LOAD %2d%s %s" % (count, " extraction" if extraction else "", line))
        d = director()
        note("     director %s" % d.get_stats())

    r.add(1.0, lambda: note("STAGE load (one process: server and client share the frame)"))
    for (count, extraction) in stages:
        r.add(1.0, lambda count=count, extraction=extraction: run(count, extraction))
        r.add(8.0, begin)
        r.add(15.0, lambda count=count, extraction=extraction: end(count, extraction))
    r.add(1.0, lambda: director().end_scenario())


def summary():
    total = len(STATE["samples"])
    invalid = len(STATE.get("invalid", set()))
    areas = {}
    for s in STATE["samples"].values():
        areas[s["area"]] = areas.get(s["area"], 0) + 1
    note("SUMMARY: %d distinct zombies spawned during the tour, %d with a validity problem; spawned per area: %s" % (total, invalid, areas))


RUNNER = None


def restore_throttle():
    if "throttle_name" in STATE:
        unreal.get_default_object(unreal.load_class(None, "/Script/UnrealEd.EditorPerformanceSettings")).set_editor_property(STATE["throttle_name"], STATE["throttle"])


def main():
    global RUNNER
    r = Runner()
    RUNNER = r
    r.add(0.0, begin_play)
    r.add(4.0, start_pie)
    r.add(45.0, setup)
    r.add(5.0, lambda: wait_nav(r))
    if globals().get("ONLY") != "hits":
        population_stage(r)
        navigation_stage(r)
        r.add(0.5, summary)
        perception_stage(r)
    else:
        r.add(0.5, lambda: (cmd("le.Zombies.Enable 0"), director().despawn_all()))
    hit_stage(r)
    load_stage(r)
    r.add(1.0, lambda: cmd("le.Cheat.NoDamage 0"))
    r.add(0.1, restore_throttle)
    r.handle = unreal.register_slate_post_tick_callback(r.tick)


main()
