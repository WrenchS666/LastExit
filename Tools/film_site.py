"""
LAST EXIT - clips for the portfolio page, on L_Grayhollow. Run through film_trailer.py with SHOT_FILE = "film_site.py".
Places are given in the frames of the buildings (frame() of run_grayhollow_test.py), so they survive a new layout.
"""


def follow(pts, mode=1, pitch=-2.0, speed=7.0, start_yaw=None, centre=None, ahead=0, light=None):
    """Runs along points (x, y, feet z), looking ahead or a little towards a centre."""
    def make():
        yaw = math.degrees(math.atan2(pts[1][1] - pts[0][1], pts[1][0] - pts[0][0]))
        tele(*pts[0], yaw if start_yaw is None else start_yaw, pitch)
        st = {"i": 1}
        if light:
            torch(light)

        def f(t):
            if t < 0:
                return
            l = me().get_actor_location()
            q = pts[st["i"]]
            if math.hypot(l.x - q[0], l.y - q[1]) < 62 and abs(feet_z() - q[2]) < 70 and st["i"] < len(pts) - 1:
                st["i"] += 1
                q = pts[st["i"]]
            d = math.hypot(q[0] - l.x, q[1] - l.y)
            if d < 60 and st["i"] == len(pts) - 1:
                move(0)
                return
            w = math.degrees(math.atan2(q[1] - l.y, q[0] - l.x))
            e = pts[min(len(pts) - 1, st["i"] + ahead)]
            v = math.degrees(math.atan2(e[1] - l.y, e[0] - l.x))
            if centre:
                v += wrap(math.degrees(math.atan2(centre[1] - l.y, centre[0] - l.x)) - v) * .32
            look(v, pitch + max(-14, min(20, math.degrees(math.atan2(q[2] - feet_z(), max(d, 120))) * .6)), speed)
            move(mode, w)
        return f
    return make


def s_kick():
    tele(-9600, 6650, 12, 0, -4)
    for s in (-62, 38):
        zombie(-9600 + 330, 6650 + s)
    st = {}

    def f(t):
        if t > .1 and alive() and not st.get("k"):
            d = aim(alive()[0], 10, 7)
            if d < 165:
                st["k"] = 1
                press("Kick"); event("kick")
        elif st.get("k"):
            look(0, -22 if t < 3 else -4, 4)
    return f


def s_hook():
    v = None
    for px, py in ((-9600, 6650), (-7600, 6650), (-5200, 6650)):
        for k in range(24):
            a, p = math.radians(k * 15), math.radians(24)
            d = V3(math.cos(a) * math.cos(p), math.sin(a) * math.cos(p), math.sin(p)); s = V3(px, py, 170)
            q = unreal.SystemLibrary.line_trace_single(S["w"], s, s + d * 2600.0, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
            if q and 1100 < q.to_tuple()[3] < 2400 and abs(q.to_tuple()[7].z) < .3:
                v = v or (px, py, k * 15)
    tele(v[0], v[1], 12, v[2], 2)
    st = {}

    def f(t):
        if t > .25:
            look(v[2], 24 if t < 2.2 else 6, 8)
        if t > .9 and not st.get("h"):
            st["h"] = 1
            press("Grapple"); event("hook")
    return f


def s_power():
    s = [q for q in D["stations"] if q["name"] == "Factory"][0]; a = math.radians(s["yaw"])
    x, y = s["x"] + 330 * math.cos(a) + 60 * math.sin(a), s["y"] + 330 * math.sin(a) - 60 * math.cos(a); w = s["yaw"] + 180
    tele(x, y, s["z"], w, -4)
    st = {}

    def f(t):
        if t < 0:
            return
        l = me().get_actor_location(); d = math.hypot(s["x"] - l.x, s["y"] - l.y); b = math.degrees(math.atan2(s["y"] - l.y, s["x"] - l.x))
        look(b, -14 if d < 170 else -5, 5)
        move(1 if d > 125 else 0, b)
        if d <= 130 and not st.get("p"):
            st["p"] = 1
            press("Interact"); event("generator")
    return f


_, _c = frame("ClockTower")
_, _e = frame("FireEscape", 0)
_k = [(85, 615), (615, 615), (615, 85), (85, 85)]
_esc = [_e(-300, -131)]
for _l in range(4):
    _esc += [_e(-240, -131, _l * H), _e(258, -131, (_l + 1) * H), _e(258, -50, (_l + 1) * H)] + ([_e(-262, -50, (_l + 1) * H), _e(-265, -131, (_l + 1) * H)] if _l < 3 else [])
_esc += [_e(66, -45, 4 * H + 90), _e(66, 260, 4 * H)]
_cx, _cy, _ = _c(350, 350)


def s_town():
    tele(-13000, 12000, 12, 0)
    storm(2.4)
    return path(((_cx - 2350, _cy - 2750, 620, 50, 17), (_cx - 2050, _cy - 2450, 900, 50, 13)), 4.0)


def s_hosp():
    tele(-13000, 12000, 12, 0)
    storm(2.4)
    return path(((-4900, 3900, 1500, -39, 6), (-3600, 2900, 2650, -39, 3)), 4.0)


def s_look(mesh, x, y, z, tx, ty, pitch):
    def make():
        _, q = frame(mesh); a, b = q(x, y, z), q(tx, ty, z)
        tele(*a, math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])), pitch)
        torch(45)
        return lambda t: None
    return make


SHOTS = [dict(name=n, make=m, rec=r, pre=p) for n, m, r, p in (
    ("street", follow([(-11050, 6560, 12), (-6200, 6600, 12)], 2, -3), 3.0, .8), ("tower", follow([_c(350, -160), _c(350, 70), _c(85, 85)] + [_c(*_k[k % 4], (k + 1) * 215.0) for k in range(8)], 1, 3, 7, None, _c(350, 350), 0, 45), 5.0, 1.0),
    ("bells", follow([_c(615, 85, 1505), _c(85, 85, 1720), _c(120, 500, 1720)], 1, 0, 6), 2.6, .8), ("escape", follow(_esc[6:], 1, 2, 8), 5.6, .8),
    ("power", s_power, 3.6, 1.0), ("kick", s_kick, 3.4, .4), ("hook", s_hook, 3.4, .8), ("hospital", s_hosp, 3.4, 1.4), ("city", s_town, 5.5, 1.4), ("dial", s_look("ClockTower", -500, -900, 0, 350, 350, 38), 1.5, 2.5),
    ("clock", s_look("ClockTower", 90, 180, 1290, 420, 420, -6), .6, 2.5), ("bell", s_look("ClockTower", 100, 600, 1720, 420, 300, 4), .6, 2.5)) if not WANTED or n in WANTED]
