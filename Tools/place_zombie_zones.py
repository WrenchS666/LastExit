"""
LAST EXIT - places the zombie population zones in the post-apocalyptic city (Unreal Editor Python).

    py "<ProjectDir>/Tools/place_zombie_zones.py"

Reads the city that Tools/build_postapo_city.py generated in /Game/LastExit/Maps/L_City_PostApo (the merged building
actors, the car wrecks, the district folders) and places ALEZombieSpawnZone boxes where zombies belong:

  Apartment   one zone per storey of every enterable apartment building (downtown NW, mixed SE)
  Rooftop     roofs of apartment buildings (reachable through the stairwells)
  Shop        shop floors and the corridors upstairs (SE)
  Industrial  warehouse floors and mezzanines (NE)
  Yard        container yards in front of the warehouses
  Alley       the 4.5 m alleys between the two buildings of an apartment block
  Shanty      the sheet-metal shanty blocks (SW)
  Street      every street segment between two intersections
  Intersection
  Parking     wrecked-car clusters on the streets and in the plaza
  Plaza       the extraction plaza (outer ring, not the pad)
  Guard       small posts at important places: plaza overwatch tower, container fort, warehouse loading docks

Every zone gets an initial population, a per-zone maximum, a behaviour mix (wanderers, idlers, groups, guards,
investigators) and respawn rules; the horde director scales them per area (ALEHordeDirector::AreaDensity) and only
turns zones near players into actors. Zones are not placed in the corner spawn yards (team spawns). Nothing else in the
level is touched: actors tagged "LE_ZombieZone" are replaced on every run. Report: Saved/LE_ZombieZones.txt.
"""

import math
import os
import random
import re

import unreal

MAP_PATH = "/Game/LastExit/Maps/L_City_PostApo"
TAG = "LE_ZombieZone"
CELL = 5000.0
STREET = 1400.0
BLOCK = CELL - STREET
FLOOR_H = 400.0
SEED = 777

actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
rng = random.Random(SEED)
REPORT = []
COUNTS = {}
POP = {}

# Behaviour mixes (wanderer, idler, group, guard, investigator) per area.
MIX = {
    "Street": (0.40, 0.20, 0.30, 0.0, 0.10),
    "Intersection": (0.30, 0.15, 0.45, 0.0, 0.10),
    "Alley": (0.20, 0.60, 0.0, 0.0, 0.20),
    "Apartment": (0.35, 0.50, 0.0, 0.0, 0.15),
    "Shop": (0.40, 0.45, 0.0, 0.0, 0.15),
    "Industrial": (0.35, 0.30, 0.25, 0.0, 0.10),
    "Yard": (0.40, 0.25, 0.25, 0.0, 0.10),
    "Parking": (0.25, 0.65, 0.0, 0.0, 0.10),
    "Rooftop": (0.40, 0.60, 0.0, 0.0, 0.0),
    "Shanty": (0.40, 0.30, 0.20, 0.0, 0.10),
    "Plaza": (0.35, 0.25, 0.30, 0.0, 0.10),
    "Guard": (0.0, 0.0, 0.0, 1.0, 0.0),
}
# Respawn delay (s) and how many kills a zone replaces in a match.
RESPAWN = {
    "Street": (75.0, 3), "Intersection": (75.0, 3), "Plaza": (60.0, 4), "Parking": (90.0, 2), "Alley": (120.0, 1),
    "Apartment": (180.0, 1), "Shop": (150.0, 1), "Industrial": (120.0, 2), "Yard": (90.0, 2), "Rooftop": (240.0, 0),
    "Shanty": (90.0, 2), "Guard": (150.0, 1),
}


def log(msg):
    REPORT.append(str(msg))
    unreal.log("Zombie zones: " + str(msg))


def area_enum(name):
    return getattr(unreal.LEZoneArea, re.sub(r"(?<!^)(?=[A-Z])", "_", name).upper())


def zone(label, area, cx, cy, cz, ex, ey, ez, pop, max_z, folder=None, leash=0.0, yaw=0.0):
    cls = unreal.load_class(None, "/Script/LastExit.LEZombieSpawnZone")
    if cls is None:
        raise RuntimeError("LEZombieSpawnZone class not found: compile the C++ project first")
    actor = actor_sub.spawn_actor_from_class(cls, unreal.Vector(cx, cy, cz), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    actor.set_actor_label("ZZ_%s_%s" % (area, label))
    actor.set_folder_path("Gameplay/ZombieZones/" + (folder or area))
    actor.set_editor_property("tags", [unreal.Name(TAG)])
    try:
        actor.set_editor_property("is_spatially_loaded", False)  # the server's director must see every zone
    except Exception:
        pass
    box = actor.get_editor_property("bounds")
    box.set_box_extent(unreal.Vector(ex, ey, ez), False)
    actor.set_editor_property("area", area_enum(area))
    actor.set_editor_property("initial_population", int(pop))
    actor.set_editor_property("max_zombies", int(max_z))
    w, i, g, gu, inv = MIX[area]
    mix = actor.get_editor_property("behaviors")
    for prop, value in (("wanderer", w), ("idler", i), ("group", g), ("guard", gu), ("investigator", inv)):
        mix.set_editor_property(prop, value)
    actor.set_editor_property("behaviors", mix)
    delay, count = RESPAWN[area]
    actor.set_editor_property("respawn_delay", delay)
    actor.set_editor_property("max_respawns", count)
    if leash > 0:
        actor.set_editor_property("leash_radius", leash)
    if area == "Street":
        actor.set_editor_property("group_size_min", 3)
        actor.set_editor_property("group_size_max", 4)
    COUNTS[area] = COUNTS.get(area, 0) + 1
    POP[area] = POP.get(area, 0) + int(pop)
    return actor


def bounds(actor):
    origin, extent = actor.get_actor_bounds(False)
    return (origin.x - extent.x, origin.y - extent.y, origin.z - extent.z, origin.x + extent.x, origin.y + extent.y, origin.z + extent.z)


def is_spawn_yard(i, j):
    return i in (-4, 3) and j in (-4, 3)


def in_plaza(x, y):
    return abs(x) < 4300 and abs(y) < 4300


def main():
    level_sub.load_level(MAP_PATH)
    try:
        wpbl = unreal.WorldPartitionBlueprintLibrary
        wpbl.load_actors([d.get_editor_property("guid") for d in wpbl.get_actor_descs()])
    except Exception as exc:
        log("could not load all World Partition actors: %r" % (exc,))
    actors = actor_sub.get_all_level_actors()
    removed = 0
    for a in actors:
        if unreal.Name(TAG) in a.tags:
            actor_sub.destroy_actor(a)
            removed += 1
    log("removed %d old zones" % removed)
    actors = [a for a in actor_sub.get_all_level_actors() if unreal.Name("LE_Generated") in a.tags]
    log("%d generated city actors" % len(actors))

    by_label = {}
    for a in actors:
        by_label.setdefault(a.get_actor_label(), []).append(a)

    # ---- Apartment buildings (merged actor per building) ----
    apt = {}
    for label, items in by_label.items():
        m = re.match(r"^Apt_(-?\d+)_(-?\d+)_(W|E)$", label)
        if m:
            apt[(int(m.group(1)), int(m.group(2)), m.group(3))] = bounds(items[0])
    log("apartment buildings found: %d" % len(apt))
    for (i, j, side), (x0, y0, z0, x1, y1, z1) in sorted(apt.items()):
        floors = max(1, int(round((z1 - 100.0) / FLOOR_H)))
        # Inset: the fire escape and parapet stick out of the footprint.
        ix0, ix1, iy0, iy1 = x0 + 260, x1 - 260, y0 + 160, y1 - 160
        cx, cy = (ix0 + ix1) / 2, (iy0 + iy1) / 2
        ex, ey = (ix1 - ix0) / 2, (iy1 - iy0) / 2
        if ex < 200 or ey < 200:
            continue
        for f in range(floors):
            zf = f * FLOOR_H
            zone("Apt_%d_%d_%s_F%d" % (i, j, side, f), "Apartment", cx, cy, zf + 150, ex, ey, 160, 1 + (rng.random() < 0.25), 3,
                 folder="Apartment/A_%d_%d" % (i, j), leash=max(ex, ey))
        zone("Apt_%d_%d_%s_Roof" % (i, j, side), "Rooftop", cx, cy, floors * FLOOR_H + 150, ex, ey, 160, 1, 2,
             folder="Rooftop", leash=max(ex, ey))
    # Alleys between the W and E building of each apartment block.
    for (i, j, side), (x0, y0, z0, x1, y1, z1) in sorted(apt.items()):
        if side != "W" or (i, j, "E") not in apt:
            continue
        e = apt[(i, j, "E")]
        ax0, ax1 = x1, e[0]
        if ax1 - ax0 < 200:
            continue
        zone("Alley_%d_%d" % (i, j), "Alley", (ax0 + ax1) / 2, (y0 + y1) / 2, 150, (ax1 - ax0) / 2 - 20, (y1 - y0) / 2 - 200, 160,
             1 + (rng.random() < 0.4), 3, leash=900)

    # ---- Shops ----
    shops = 0
    for label, items in by_label.items():
        m = re.match(r"^Shop_(-?\d+)_(-?\d+)_(\d)$", label)
        if not m:
            continue
        x0, y0, z0, x1, y1, z1 = bounds(items[0])
        ix0, ix1, iy0, iy1 = x0 + 200, x1 - 200, y0 + 160, y1 - 160
        cx, cy, ex, ey = (ix0 + ix1) / 2, (iy0 + iy1) / 2, (ix1 - ix0) / 2, (iy1 - iy0) / 2
        zone("%s_Floor" % label, "Shop", cx, cy, 150, ex, ey, 160, 2, 3, folder="Shop", leash=max(ex, ey))
        zone("%s_Upstairs" % label, "Shop", cx, cy, FLOOR_H + 150, ex, ey, 160, 1, 2, folder="Shop", leash=max(ex, ey))
        shops += 1
    log("shop buildings found: %d" % shops)

    # ---- Warehouses, yards, loading docks ----
    whs = 0
    for label, items in by_label.items():
        m = re.match(r"^Warehouse_(-?\d+)_(-?\d+)$", label)
        if not m:
            continue
        i, j = int(m.group(1)), int(m.group(2))
        x0, y0, z0, x1, y1, z1 = bounds(items[0])
        cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
        zone("WH_%d_%d_Floor" % (i, j), "Industrial", cx, cy, 150, (x1 - x0) / 2 - 150, (y1 - y0) / 2 - 150, 160, 4, 6, leash=1300)
        zone("WH_%d_%d_Mezzanine" % (i, j), "Industrial", cx + 300, y1 - 240, FLOOR_H + 150, (x1 - x0) / 2 - 500, 150, 160, 1, 2, leash=900)
        zone("WH_%d_%d_Yard" % (i, j), "Yard", cx, y0 - 650, 150, 1500, 350, 160, 2 + (rng.random() < 0.5), 4, leash=1500)
        zone("WH_%d_%d_Dock" % (i, j), "Guard", x1 + 650, y0 + 500, 150, 250, 300, 160, 2, 2, leash=400)
        whs += 1
    log("warehouses found: %d" % whs)

    # ---- Shanty blocks (folder City/Shanty/H_i_j) ----
    shanty = set()
    for a in actors:
        m = re.match(r"^City/Shanty/H_(-?\d+)_(-?\d+)", str(a.get_folder_path()))
        if m:
            shanty.add((int(m.group(1)), int(m.group(2))))
    for (i, j) in sorted(shanty):
        cx, cy = (i + 0.5) * CELL, (j + 0.5) * CELL
        zone("Shanty_%d_%d" % (i, j), "Shanty", cx, cy, 150, BLOCK / 2 - 150, BLOCK / 2 - 150, 160, 4, 6, leash=1600)
    log("shanty blocks found: %d" % len(shanty))

    # ---- Streets and intersections (grid lines x, y = k * CELL) ----
    for k in range(-3, 4):
        for m in range(-4, 4):
            # vertical street x = k*CELL between y = m*CELL and (m+1)*CELL, and the horizontal one y = k*CELL
            for (name, x, y, ex, ey) in (("V_%d_%d" % (k, m), k * CELL, (m + 0.5) * CELL, STREET / 2 - 120, BLOCK / 2 - 50),
                                         ("H_%d_%d" % (m, k), (m + 0.5) * CELL, k * CELL, BLOCK / 2 - 50, STREET / 2 - 120)):
                if in_plaza(x, y):
                    continue
                zone(name, "Street", x, y, 150, ex, ey, 160, 1 + (rng.random() < 0.5), 4, leash=1800)
    for k in range(-3, 4):
        for m in range(-3, 4):
            x, y = k * CELL, m * CELL
            if in_plaza(x, y):
                continue
            zone("X_%d_%d" % (k, m), "Intersection", x, y, 150, STREET / 2 - 50, STREET / 2 - 50, 160, 1 + (rng.random() < 0.6), 5, leash=2000)

    # ---- Parking: wrecked-car clusters ----
    cars = []
    for a in actors:
        if a.get_actor_label().startswith("Car") and ("Vehicles" in str(a.get_folder_path()) or "Plaza" in str(a.get_folder_path())):
            loc = a.get_actor_location()
            cars.append((loc.x, loc.y))
    clusters = []
    for (x, y) in cars:
        for c in clusters:
            if math.hypot(c[0] - x, c[1] - y) < 900:
                c[2].append((x, y))
                break
        else:
            clusters.append([x, y, [(x, y)]])
    parking = 0
    for c in clusters:
        xs = [p[0] for p in c[2]]
        ys = [p[1] for p in c[2]]
        cx, cy = sum(xs) / len(xs), sum(ys) / len(ys)
        ext = 450 + 150 * (len(c[2]) - 1)
        zone("Cars_%d" % parking, "Parking", cx, cy, 150, ext, ext, 160, 1 + (len(c[2]) > 1), 3, leash=700)
        parking += 1
    log("car wrecks: %d in %d clusters" % (len(cars), parking))

    # ---- Plaza (extraction) and guard posts ----
    for (name, cx, cy, ex, ey) in (("N", 0, 3300, 3800, 700), ("S", 0, -3300, 3800, 700), ("E", 3300, 0, 700, 2600), ("W", -3300, 0, 700, 2600)):
        zone("Plaza_%s" % name, "Plaza", cx, cy, 150, ex, ey, 160, 2, 4, leash=2000)
    zone("Overwatch", "Guard", 2100, 2700, 150, 500, 350, 160, 2, 3, leash=450)
    zone("ContainerFort", "Guard", 2800, 600, 150, 400, 300, 160, 2, 3, leash=450)

    total = sum(POP.values())
    log("zones per area: %s" % ", ".join("%s %d" % (k, v) for k, v in sorted(COUNTS.items())))
    log("authored population per area: %s" % ", ".join("%s %d" % (k, v) for k, v in sorted(POP.items())))
    log("TOTAL %d zones, authored population %d (before the director's per-area density)" % (sum(COUNTS.values()), total))
    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    log("saved")


try:
    main()
except Exception as exc:
    import traceback
    log("ERROR %r\n%s" % (exc, traceback.format_exc()))
with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_ZombieZones.txt"), "w") as f:
    f.write("\n".join(REPORT) + "\n")
