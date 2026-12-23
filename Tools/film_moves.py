"""
LAST EXIT - parkour / gun handling captures: player's eye and side view, fixed time step. Run through film_trailer.py with
SHOT_FILE = "film_moves.py", FILM_MAP = the gym, PACK = True. Numbers per frame: Saved/<FILM_LOG>.
"""
GYM = "Gym" in MAP


def watch(n):
    c = me()
    l, v = c.get_actor_location(), c.get_velocity()
    cam = unreal.GameplayStatics.get_player_camera_manager(S["w"], 0)
    e, r = cam.get_camera_location(), cam.get_camera_rotation()
    m = c.get_editor_property("mesh").get_anim_instance()
    mon = m.get_current_active_montage() if m else None
    mode = str(c.get_editor_property("character_movement").get_editor_property("movement_mode")).split(".")[-1].split(":")[0]
    note("  %03d at %.0f %.0f %.0f v %.0f/%.0f %s eye %.0f %.0f %.0f rot p%.0f y%.0f r%.0f | %s | %s" % (n, l.x, l.y, l.z - 92, math.hypot(v.x, v.y), v.z, mode, e.x - l.x, e.y - l.y, e.z - l.z + 92,
         r.pitch, r.yaw, r.roll, mon.get_name() if mon else "-", c.get_editor_property("pistol").describe()[:42]))


def watch_zombies(n):
    """Feet against ground, and what each zombie does with its head and arms."""
    rows = []
    for q in S["z"]:
        try:
            a, v = q.get_editor_property("mesh").get_anim_instance(), q.get_velocity()
            sp, g = math.hypot(v.x, v.y), a.get_gait_weights()
            rows.append("%s v%.0f feet%.0f gait %.1f/%.1f/%.1f look%.1f reach%.1f %s" % (q.get_editor_property("mesh").get_skeletal_mesh_asset().get_name()[5:], sp, a.get_animated_ground_speed(), g.x, g.y, g.z,
                        a.get_look_alpha(), a.get_reach_alpha(), a.get_one_shot_name()[2:]))
        except Exception as exc:
            rows.append("?%s" % exc)
    note("  %03d %s" % (n, " | ".join(rows)))


def simple(setup, acts, yaw=None, pitch=None):
    """acts: [(time, function)]"""
    def make():
        setup()
        todo = list(acts)

        def f(t):
            while todo and t >= todo[0][0]:
                todo.pop(0)[1]()
        return f
    return make


run, walk, stop = (lambda: con("le.Test.AutoRun 2")), (lambda: con("le.Test.AutoRun 1")), (lambda: con("le.Test.AutoRun 0"))
jump = lambda h=0.1: (lambda: press("Jump", h))
MOVES = {}


def move_shot(name, make, rec, side, **kw):
    MOVES[name] = dict(name=name, make=make, rec=rec, pre=0.8, side=side, watch=kw.pop("watch", watch), every=kw.pop("every", 4), **kw)


if GYM:
    tb = GL.building("Tower")
    lx, ly = world_of("Tower", 150, tb["d"] + 5 + 120)
    move_shot("vault", simple(lambda: tele(300, -560, 0, 90, -8), [(0.0, run), (0.76, jump()), (1.7, stop)]), 1.9, 0)
    move_shot("mantle", simple(lambda: tele(2650, -900, 0, 90, -5), [(0.0, run), (0.42, jump())]), 1.8, 0)
    move_shot("climbstand", simple(lambda: tele(2650, -640, 0, 90, 10), [(0.2, walk), (0.3, jump(0.5))]), 2.2, 0)
    move_shot("gymladder", simple(lambda: tele(lx, ly, 0, -90, 5), [(0.0, walk)]), 2.6, 180)
    move_shot("slide", simple(lambda: tele(-1200, -420, 0, 0, -6), [(0.0, run), (0.9, lambda: press("Crouch", 0.15))]), 2.8, 90)
    move_shot("aim", simple(lambda: tele(-1200, -420, 0, 0, 0), [(0.5, lambda: press("Aim", 1.4)), (1.2, lambda: press("Fire", 0.05))]), 2.6, 90, dist=170.0)
    move_shot("walkgun", simple(lambda: tele(-1200, -420, 0, 0, 0), [(0.0, walk), (1.4, run)]), 2.6, 90, dist=200.0)
    def crowd(gap, runner=False):
        def f():
            tele(-1200, -420, 0, 0, -4)
            for i in range(4):
                zombie(-1200 + gap + 40 * (i % 2), -420 + (i - 1.5) * 95, runner=runner, yaw=180)
        return f
    move_shot("zlook", simple(crowd(620), []), 5.0, 90, dist=420.0, every=10)
    move_shot("zrun", simple(crowd(1300, True), []), 3.6, 90, dist=330.0, every=6, watch=watch_zombies)
    move_shot("zwalk", simple(crowd(900), []), 7.0, 90, dist=330.0, every=12, watch=watch_zombies)
    move_shot("zshot", simple(crowd(420), [(0.2, lambda: press("Aim", 7.5))] + [(0.9 + 0.5 * i, lambda: press("Fire", 0.05)) for i in range(5)]), 8.0, 90, dist=330.0, every=8, watch=watch_zombies)
    move_shot("zbite", simple(crowd(260), []), 5.0, 90, dist=300.0, every=8, watch=watch_zombies)
    move_shot("reload", simple(lambda: tele(-1200, -420, 0, 0, 0), [(0.1, lambda: press("Fire", 0.05)), (0.5, lambda: press("Reload", 0.05))]), 2.8, 90, dist=170.0)
else:
    x, y = h(-105, 1210)
    move_shot("ladder", simple(lambda: tele(x, y, 2 * H, -90, 8), [(0.0, walk)]), 3.4, 180)

    def roof():
        tele(-7001, -11500, 1372, 90, -7)
        g = runner(90)

        def f(t):
            if t >= 0:
                if t < 0.05:
                    run()
                g(t)
        return f
    move_shot("roofrun", roof, 6.0, 0, every=5)
    move_shot("torch", simple(lambda: tele(-10300, 6530, 12, 0, -2), [(0.0, walk), (1.0, lambda: press("Aim", 1.5))]), 2.6, 90, dist=170.0)
    def night():
        tele(-10300, 6530, 12, 0, -2)
        for i in range(5):
            zombie(-9550 + 110 * i, 6530 + (-1) ** i * (45 + 12 * i), runner=i > 2)
    move_shot("znight", simple(night, [(3.2, lambda: press("Aim", 2.5))]), 5.4, 90, dist=260.0, every=8)
SHOTS = [MOVES[n] for n in (WANTED or list(MOVES))]
