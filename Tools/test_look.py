"""
LAST EXIT - pictures and frame times of Grayhollow in the real game (runs inside UnrealEditor.exe -game, map 1). Log: Saved/LE_LookTest.txt, pictures: Saved/LE_Shots/g_*.jpg
"""
import os

import unreal

_Q = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
_r = open(os.path.join(_Q, "Tools", "test_routes.py"), encoding="utf-8").read()
_r = _r.replace('.replace("ForestCity", "Chinatown").replace("fc_level", "ct_level").replace("Grayhollow", "Chinatown")', "").replace("LE_RouteTest", "LE_LookTest").replace('"r_"', '"g_"').replace("%s/r_%s.jpg", "%s/g_%s.jpg")
exec(compile(_r[:_r.rindex('S["h"] = unreal.register')], "test_routes.py", "exec"), globals())


def play():
    con("le.Cheat.NoDamage 1"); quiet()
    s = D["spawns"][0]; yield from picture("spawn", (s["x"], s["y"], s["z"] - 95), (-7000, 6650, 200))
    street = [z for z in D["zones"] if z["area"] == "Street"]
    for i, z in enumerate(street[:6]):
        q = min((o for o in street if o is not z), key=lambda o: abs(math.hypot(o["x"] - z["x"], o["y"] - z["y"]) - 3800)); p = (z["x"], z["y"], z["z"] - 130)
        yield from picture("street%d" % i, p, (q["x"], q["y"], q["z"] + 60)); yield from bench("street%d" % i, p, S["yaw"])
    q = D["stations"][0]; a = math.radians(q["yaw"]); yield from picture("station", (q["x"] + 420 * math.cos(a), q["y"] + 420 * math.sin(a), q["z"]), (q["x"], q["y"], q["z"] + 120))
    note("FINISHED")


S["h"] = unreal.register_slate_post_tick_callback(tick)
note("waiting for the game")
