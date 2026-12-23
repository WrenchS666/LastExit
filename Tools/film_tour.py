"""
LAST EXIT - pictures of L_Grayhollow at eye height, with the player's torch and without. Run through film_trailer.py with
SHOT_FILE = "film_tour.py", PACK = True. Places are given in a quarter's plan (Tools/forestcity/layout.py), metres.
"""


def place(k, X, Y):
    x, y = -14000 + X * 100, 3400 + Y * 100
    for _ in range(k):
        x, y = -y, x
    return x, y


def still(name, k, X, Y, yaw, pitch=0.0, up=0.0, z=None, zs=()):
    def make():
        x, y = place(k, X, Y)
        h = unreal.SystemLibrary.line_trace_single(S["w"], V3(x, y, (z if z is not None else 400) + 60), V3(x, y, -300), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [], unreal.DrawDebugTrace.NONE, True)
        g = h.to_tuple()[4].z if h else 0.0
        tele(x, y, g + 4 + up, yaw + 90 * k, pitch)
        for (d, s, run_) in zs:
            a = math.radians(yaw + 90 * k)
            zombie(x + d * math.cos(a) - s * math.sin(a), y + d * math.sin(a) + s * math.cos(a), g, runner=run_)
        return lambda t: None
    return dict(name=name, make=make, rec=0.4, pre=2.5)


def fly(name, pts):
    def make():
        tele(*place(0, 60, 32), 20, 0)
        return path([(*place(k, X, Y), z, yaw + 90 * k, p) for (k, X, Y, z, yaw, p) in pts], 1.0)
    return dict(name=name, make=make, rec=0.4, pre=2.5)


SHOTS_ALL = [
    still("t01_spawn", 0, 8, 96, -35), still("t02_trail", 0, 20, 84, -30), still("t03_cabin", 0, 33, 76, 30, 4), still("t04_mainstreet", 0, 44, 32.5, 0, 2), still("t05_town", 0, 92, 32.4, 0, 6),
    still("t06_church", 2, 84, 60, -20, 10), still("t07_sawmill", 1, 88, 73, -60, 6), still("t08_market", 3, 88, 34, 60, 6), still("t09_tower", 0, 90, 40, 45, 14), still("t10_ring", 0, 88, 2, -60, 8),
    still("t11_fallen", 0, 74, 76, 180, 0), still("t12_zombies", 0, 60, 76, 0, 0, zs=((420, -60, False), (560, 90, False), (900, 20, True), (760, -150, False))), still("t13_yard", 0, 96, 16.5, 0, 0),
    still("t14_inside", 0, 40, 83, 90, 0, z=200), fly("t15_air", [(0, 40, 60, 2600, -25, -28), (0, 40, 60, 2600, -25, -28)]), fly("t16_air2", [(2, 60, 95, 1500, -50, -14), (2, 60, 95, 1500, -50, -14)]),
]
SHOTS = [s for s in SHOTS_ALL if not WANTED or s["name"] in WANTED]
