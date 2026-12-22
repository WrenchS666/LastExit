"""
LAST EXIT - graybox city builder (Unreal Editor Python).

Run inside the Unreal Editor (Output Log -> Cmd -> type):
    py "<ProjectDir>/Tools/build_graybox.py"

What it does
  * Creates /Game/LastExit/PostProcess/M_BodycamLens (barrel-distortion post-process material) if missing.
  * Creates /Game/LastExit/Maps/L_City_Graybox if missing, otherwise loads it and REPLACES ONLY the actors it
    generated earlier (tagged "LE_Generated"). Hand-placed actors are never touched.
  * Builds a 26 x 26 m-per-cell, 5 x 5 cell city: apartments with enterable floors, stairs, window openings and
    fire escapes; a shop row; an industrial block (warehouse, container stacks); streets with abandoned vehicles
    and barricades; rooftop bridges; a central plaza with the helicopter extraction zone; 4 x 3 team spawns.

Gameplay rules encoded in geometry (see Docs/MovementSystem.md):
  * <= 125 cm and thin  -> vault       (barricades, car bonnets, window sills, parapets)
  * <= 210 cm           -> mantle      (dumpsters, containers from crates, fire-escape landings 200 cm apart)
  * <= 320 cm + tag "Climbable" -> climb (marked facades / bus / stacked containers)
  * tag "NoParkour"     -> never traversable (tall fences)
"""

import math
import random

import unreal

MAP_PATH = "/Game/LastExit/Maps/L_City_Graybox"  # retired: the game plays on L_OldQuarter (Tools/oldquarter); only the lens material is still used
LENS_DIR = "/Game/LastExit/PostProcess"
LENS_NAME = "M_BodycamLens"
GEN_TAG = "LE_Generated"
SEED = 7331

CELL = 5200.0          # distance between block centres
STREET = 1400.0        # street width
BLOCK = CELL - STREET  # usable block size (3800)
FLOOR_H = 400.0        # storey height
WALL_T = 30.0
SLAB_T = 30.0

rng = random.Random(SEED)
actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAL = unreal.EditorAssetLibrary

CUBE = EAL.load_asset("/Engine/BasicShapes/Cube")
CYL = EAL.load_asset("/Engine/BasicShapes/Cylinder")


def _mat(path, fallback="/Engine/BasicShapes/BasicShapeMaterial"):
    m = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
    return m or EAL.load_asset(fallback)


M_WALL = _mat("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray")
M_FLOOR = _mat("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray_02")
M_ROOF = _mat("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_TopDark")
M_PROP = _mat("/Game/LevelPrototyping/Materials/MI_DefaultColorway")
M_GROUND = _mat("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray_02")

stats = {"actors": 0}


# ---------------------------------------------------------------------------------------------------------------
# Spawning helpers
# ---------------------------------------------------------------------------------------------------------------

def box(label, cx, cy, cz, sx, sy, sz, mat=None, yaw=0.0, pitch=0.0, folder="Graybox", tags=()):
    """Axis-aligned (or yaw/pitch rotated) box. (cx,cy,cz) is the centre, (sx,sy,sz) the full size in cm."""
    if sx <= 1 or sy <= 1 or sz <= 1:
        return None
    actor = actor_sub.spawn_actor_from_object(CUBE, unreal.Vector(cx, cy, cz), unreal.Rotator(roll=0.0, pitch=pitch, yaw=yaw))
    if actor is None:
        return None
    actor.set_actor_scale3d(unreal.Vector(sx / 100.0, sy / 100.0, sz / 100.0))
    actor.static_mesh_component.set_material(0, mat or M_WALL)
    actor.set_folder_path(folder)
    actor.set_actor_label(label)
    actor.set_editor_property("tags", [unreal.Name(GEN_TAG)] + [unreal.Name(t) for t in tags])
    stats["actors"] += 1
    return actor


def box_minmax(label, x0, y0, z0, x1, y1, z1, mat=None, folder="Graybox", tags=()):
    return box(label, (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2, abs(x1 - x0), abs(y1 - y0), abs(z1 - z0), mat, folder=folder, tags=tags)


def spawn_class(class_path, x, y, z, yaw=0.0, folder="Gameplay", label=None):
    cls = unreal.load_class(None, class_path)
    if cls is None:
        unreal.log_error("LastExit: class not found %s (compile the C++ project first)" % class_path)
        return None
    actor = actor_sub.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    if actor:
        actor.set_folder_path(folder)
        if label:
            actor.set_actor_label(label)
        actor.set_editor_property("tags", list(actor.tags) + [unreal.Name(GEN_TAG)])
        stats["actors"] += 1
    return actor


# ---------------------------------------------------------------------------------------------------------------
# Architecture pieces
# ---------------------------------------------------------------------------------------------------------------

def wall(label, ax, ay, bx, by, z0, height, openings, folder):
    """Straight axis-aligned wall from A to B with openings.
    openings: list of (offset_along_wall_centre, width, sill, open_height)."""
    horizontal = abs(by - ay) < 1.0
    length = abs(bx - ax) if horizontal else abs(by - ay)
    start = min(ax, bx) if horizontal else min(ay, by)
    fixed = ay if horizontal else ax

    def piece(s0, s1, zz0, zz1, tag_label):
        if s1 - s0 < 2 or zz1 - zz0 < 2:
            return
        if horizontal:
            box_minmax(tag_label, start + s0, fixed - WALL_T / 2, zz0, start + s1, fixed + WALL_T / 2, zz1, M_WALL, folder)
        else:
            box_minmax(tag_label, fixed - WALL_T / 2, start + s0, zz0, fixed + WALL_T / 2, start + s1, zz1, M_WALL, folder)

    cursor = 0.0
    for (centre, width, sill, oh) in sorted(openings):
        o0 = max(0.0, centre - width / 2)
        o1 = min(length, centre + width / 2)
        if o0 <= cursor:
            continue
        piece(cursor, o0, z0, z0 + height, label + "_W")
        piece(o0, o1, z0, z0 + sill, label + "_Sill")
        piece(o0, o1, z0 + sill + oh, z0 + height, label + "_Lintel")
        cursor = o1
    piece(cursor, length, z0, z0 + height, label + "_W")


def slab_with_hole(label, x0, y0, x1, y1, z_top, hole, mat, folder):
    """Floor slab (top surface at z_top) with an optional rectangular hole (hx0, hy0, hx1, hy1)."""
    zb = z_top - SLAB_T
    if not hole:
        box_minmax(label, x0, y0, zb, x1, y1, z_top, mat, folder)
        return
    hx0, hy0, hx1, hy1 = hole
    box_minmax(label + "_S", x0, y0, zb, x1, hy0, z_top, mat, folder)
    box_minmax(label + "_N", x0, hy1, zb, x1, y1, z_top, mat, folder)
    box_minmax(label + "_W", x0, hy0, zb, hx0, hy1, z_top, mat, folder)
    box_minmax(label + "_E", hx1, hy0, zb, x1, hy1, z_top, mat, folder)


def ramp(label, x_start, y_start, z_start, run, rise, width, folder, yaw=0.0):
    """Straight stair ramp. Its top surface rises from (x_start, y_start, z_start) by `rise` over `run` cm in the
    direction given by yaw (0 = +X, 90 = +Y). 400 over 700 cm is ~30 degrees, inside the walkable limit."""
    length = math.hypot(run, rise)
    angle = math.degrees(math.atan2(rise, run))
    dx, dy = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    cx = x_start + dx * run / 2
    cy = y_start + dy * run / 2
    cz = z_start + rise / 2 - 10
    box(label, cx, cy, cz, length, width, 20, M_FLOOR, yaw=yaw, pitch=angle, folder=folder)


def parapet(label, x0, y0, x1, y1, z, folder, gap=320.0, height=100.0):
    """Roof edge, 100 cm high (vaultable), with a gap in the middle of each side for bridges/landings."""
    mx, my = (x0 + x1) / 2, (y0 + y1) / 2
    for (ax, ay, bx, by) in ((x0, y0, x1, y0), (x0, y1, x1, y1)):
        box_minmax(label + "_P", ax, ay - 15, z, mx - gap / 2, ay + 15, z + height, M_WALL, folder)
        box_minmax(label + "_P", mx + gap / 2, ay - 15, z, bx, ay + 15, z + height, M_WALL, folder)
    for (ax, ay, bx, by) in ((x0, y0, x0, y1), (x1, y0, x1, y1)):
        box_minmax(label + "_P", ax - 15, ay, z, ax + 15, my - gap / 2, z + height, M_WALL, folder)
        box_minmax(label + "_P", ax - 15, my + gap / 2, z, ax + 15, by, z + height, M_WALL, folder)


def fire_escape(label, x, y0, y1, top_z, side, folder):
    """Landings every 200 cm, alternating along a facade at X=x (side=+1 east face, -1 west face).
    Each landing is a mantle (<=210 cm) from the previous one: a deliberate vertical route to the roof."""
    depth = 160.0
    width = 240.0
    z = 200.0
    i = 0
    while z <= top_z + 1:
        yc = y0 + width / 2 + (0 if i % 2 == 0 else width + 40)
        if yc + width / 2 > y1:
            yc = y0 + width / 2
        px0 = x if side > 0 else x - depth
        px1 = x + depth if side > 0 else x
        box_minmax("%s_Landing%d" % (label, i), px0, yc - width / 2, z - 20, px1, yc + width / 2, z, M_PROP, folder)
        z += 200.0
        i += 1


def building(label, cx, cy, sx, sy, floors, folder, door_sides=("S",), shop_front=False, escape_side=1, climbable_face=False):
    """Hollow, enterable building with floors, window openings, an interior stair ramp per floor and a roof hatch."""
    x0, x1 = cx - sx / 2, cx + sx / 2
    y0, y1 = cy - sy / 2, cy + sy / 2
    height = floors * FLOOR_H

    # Stairwell in the south-west corner: two side-by-side lanes. The ramp of storey f uses lane f % 2 and the
    # slab above it is open only over that lane, so the next ramp always starts on solid floor.
    run = 700.0
    sw_x0 = x0 + WALL_T + 210
    sw_y0 = y0 + WALL_T + 60
    lanes = [(sw_x0, sw_y0, sw_x0 + run + 60, sw_y0 + 260), (sw_x0, sw_y0 + 300, sw_x0 + run + 60, sw_y0 + 560)]

    def hole_above(storey):
        return lanes[storey % 2]

    for f in range(floors):
        z0 = f * FLOOR_H
        # Floor slab (ground floor sits on the street).
        if f == 0:
            box_minmax(label + "_F0", x0, y0, 0, x1, y1, 10, M_FLOOR, folder)
        else:
            slab_with_hole("%s_F%d" % (label, f), x0, y0, x1, y1, z0, hole_above(f - 1), M_FLOOR, folder)

        # Walls with windows: sill 90, opening 220 high (fits the standing capsule for window vaults).
        def openings_for(length, side):
            ops = []
            spacing = 520.0
            n = max(1, int((length - 200) // spacing))
            first = (length - (n - 1) * spacing) / 2
            for k in range(n):
                ops.append((first + k * spacing, 230.0, 90.0, 220.0))
            if f == 0:
                if side in door_sides:
                    ops = [o for o in ops if abs(o[0] - length / 2) > 300]
                    ops.append((length / 2, 200.0, 0.0, 250.0))
                if shop_front and side == "S":
                    ops = [(length / 2, length - 300.0, 60.0, 260.0)]  # broken shop window, low sill (vault)
            return ops

        wall("%s_S%d" % (label, f), x0, y0, x1, y0, z0, FLOOR_H, openings_for(sx, "S"), folder)
        wall("%s_N%d" % (label, f), x0, y1, x1, y1, z0, FLOOR_H, openings_for(sx, "N"), folder)
        wall("%s_W%d" % (label, f), x0, y0, x0, y1, z0, FLOOR_H, openings_for(sy, "W"), folder)
        wall("%s_E%d" % (label, f), x1, y0, x1, y1, z0, FLOOR_H, openings_for(sy, "E"), folder)

        # Stair ramp from this floor to the next (the last one leads through the roof hatch).
        lane = hole_above(f)
        ramp("%s_Stair%d" % (label, f), lane[0] + 30, (lane[1] + lane[3]) / 2, z0 + (10 if f == 0 else 0), run, FLOOR_H, 220, folder)

    # Roof with hatch and parapet.
    slab_with_hole(label + "_Roof", x0, y0, x1, y1, height, hole_above(floors - 1), M_ROOF, folder)
    parapet(label, x0, y0, x1, y1, height, folder)

    # Exterior fire escape on one facade (a second route to the roof that avoids the interior).
    if escape_side:
        fx = x1 if escape_side > 0 else x0
        fire_escape(label + "_Escape", fx, y0 + 200, y1 - 200, height, escape_side, folder)

    # A climbable (marked) facade section: drainpipe/scaffold stand-in.
    # From its top (300) the first-floor window sills (490) are a 190 cm mantle: a street-to-interior shortcut.
    if climbable_face:
        box_minmax(label + "_Scaffold", x0 + 400, y0 - 220, 0, x0 + 700, y0 - WALL_T / 2, 300, M_PROP, folder, tags=("Climbable",))

    return (x0, y0, x1, y1, height)


# ---------------------------------------------------------------------------------------------------------------
# Props
# ---------------------------------------------------------------------------------------------------------------

def car(x, y, yaw, folder="Graybox/Vehicles"):
    a = math.radians(yaw)
    box("Car_Body", x, y, 70, 450, 190, 80, M_PROP, yaw=yaw, folder=folder)       # 110 cm top: vault/mantle
    box("Car_Cabin", x - 30 * math.cos(a), y - 30 * math.sin(a), 135, 240, 170, 50, M_PROP, yaw=yaw, folder=folder)


def bus(x, y, yaw, folder="Graybox/Vehicles"):
    box("Bus_Burnt", x, y, 160, 1100, 260, 280, M_PROP, yaw=yaw, folder=folder, tags=("Climbable",))


def barricade(x, y, yaw, length=300, folder="Graybox/Props"):
    box("Barricade", x, y, 45, length, 60, 90, M_PROP, yaw=yaw, folder=folder)       # vault


def dumpster(x, y, yaw, folder="Graybox/Props"):
    box("Dumpster", x, y, 65, 200, 120, 130, M_PROP, yaw=yaw, folder=folder)         # mantle


def crate(x, y, z=0.0, size=120, folder="Graybox/Props"):
    box("Crate", x, y, z + size / 2, size, size, size, M_PROP, folder=folder)


def container(x, y, z, yaw, climbable=False, folder="Graybox/Industrial"):
    tags = ("Climbable",) if climbable else ()
    box("Container", x, y, z + 130, 600, 240, 260, M_PROP, yaw=yaw, folder=folder, tags=tags)


def fence(x0, y0, x1, y1, folder="Graybox/Props"):
    box_minmax("Fence_Tall", min(x0, x1), min(y0, y1), 0, max(x0, x1) + 10, max(y0, y1) + 10, 260, M_WALL, folder, tags=("NoParkour",))


def street_clutter(cx, cy):
    """Abandoned vehicles and barricades on the streets around a block."""
    half = CELL / 2
    for (sx, sy, yaw) in ((cx + half, cy, 90.0), (cx, cy + half, 0.0)):
        for _ in range(rng.randint(1, 3)):
            off = rng.uniform(-BLOCK / 2 + 300, BLOCK / 2 - 300)
            lane = rng.uniform(-350, 350)
            px = sx + (lane if yaw == 90.0 else off)
            py = sy + (off if yaw == 90.0 else lane)
            if abs(px) < 2200 and abs(py) < 2200:
                continue  # keep the plaza clear
            car(px, py, yaw + rng.uniform(-25, 25))
        if rng.random() < 0.5:
            barricade(sx + rng.uniform(-200, 200), sy + rng.uniform(-200, 200), yaw + 90 + rng.uniform(-15, 15), 400)


# ---------------------------------------------------------------------------------------------------------------
# Blocks
# ---------------------------------------------------------------------------------------------------------------

def apartment_block(i, j, cx, cy):
    folder = "Graybox/Apartments/A_%d_%d" % (i, j)
    floors = 3 if (i + j) % 2 == 0 else 4
    alley = 450.0
    w = (BLOCK - alley) / 2 - 100
    d = BLOCK - 600
    west = building("Apt_%d_%d_W" % (i, j), cx - (w + alley) / 2, cy, w, d, floors, folder,
                    door_sides=("S", "E"), escape_side=-1, climbable_face=(i % 2 == 0))
    east = building("Apt_%d_%d_E" % (i, j), cx + (w + alley) / 2, cy, w, d, floors, folder,
                    door_sides=("N", "W"), escape_side=1)
    # Alley: dumpsters, crates, and a rooftop plank bridge between the two buildings.
    dumpster(cx, cy - d / 4, 90)
    crate(cx + 60, cy + d / 4)
    roof_z = floors * FLOOR_H
    box_minmax("Apt_%d_%d_RoofBridge" % (i, j), west[2] - 20, cy - 60, roof_z - 15, east[0] + 20, cy + 60, roof_z, M_PROP, folder + "/Bridges")
    return roof_z


def shop_block(i, j, cx, cy):
    folder = "Graybox/Shops/S_%d_%d" % (i, j)
    n = 3
    w = (BLOCK - 200) / n
    for k in range(n):
        bx = cx - BLOCK / 2 + 100 + w * (k + 0.5)
        building("Shop_%d_%d_%d" % (i, j, k), bx, cy, w - 120, BLOCK * 0.55, 2, folder,
                 door_sides=("N",), shop_front=True, escape_side=(1 if k == n - 1 else 0))
    # Low awning/kiosk route: barricade -> kiosk (mantle) -> shop roof (mantle via fire escape).
    box_minmax("Kiosk_%d_%d" % (i, j), cx - 200, cy - BLOCK * 0.4, 0, cx + 200, cy - BLOCK * 0.4 + 250, 200, M_PROP, folder)
    return 2 * FLOOR_H


def industrial_block(i, j, cx, cy):
    folder = "Graybox/Industrial/I_%d_%d" % (i, j)
    # Warehouse: tall single volume with big loading doors and a mezzanine.
    wx0, wx1 = cx - 1400, cx + 1400
    wy0, wy1 = cy - 900, cy + 900
    h = 900.0
    box_minmax("Warehouse_Floor", wx0, wy0, 0, wx1, wy1, 10, M_FLOOR, folder)
    wall("Warehouse_S", wx0, wy0, wx1, wy0, 0, h, [(700, 500, 0, 520), (2100, 500, 0, 520), (1400, 600, 620, 200)], folder)
    wall("Warehouse_N", wx0, wy1, wx1, wy1, 0, h, [(1400, 500, 0, 520), (500, 600, 620, 200), (2300, 600, 620, 200)], folder)
    wall("Warehouse_W", wx0, wy0, wx0, wy1, 0, h, [(900, 400, 0, 450)], folder)
    wall("Warehouse_E", wx1, wy0, wx1, wy1, 0, h, [(900, 900, 620, 220)], folder)
    # Mezzanine at 400 along the north wall + ramp; high windows on east wall reachable from it.
    box_minmax("Mezzanine", wx0 + 30, wy1 - 400, 370, wx1 - 30, wy1 - 30, 400, M_FLOOR, folder)
    ramp("Mezzanine_Ramp", wx0 + 600, wy1 - 400 - 700, 0, 700, 400, 220, folder, yaw=90.0)
    box_minmax("Mezzanine_Rail", wx0 + 800, wy1 - 415, 400, wx1 - 30, wy1 - 400, 500, M_WALL, folder)
    # Roof (reachable via stacked crates on the mezzanine through a skylight hole).
    slab_with_hole("Warehouse_Roof", wx0, wy0, wx1, wy1, h, (cx - 200, wy1 - 380, cx + 200, wy1 - 60), M_ROOF, folder)
    parapet("Warehouse", wx0, wy0, wx1, wy1, h, folder)
    # Crate stack under the skylight: mezzanine 400 -> 600 -> 800, then a 100 cm mantle onto the roof (900).
    box_minmax("Skylight_Crates_A", cx - 190, wy1 - 370, 400, cx - 10, wy1 - 200, 600, M_PROP, folder)
    box_minmax("Skylight_Crates_B", cx + 10, wy1 - 370, 400, cx + 190, wy1 - 200, 800, M_PROP, folder)
    # Container yard: crates -> container (260) -> stacked container (520, climbable) -> warehouse roof edge.
    yard_y = wy0 - 700
    for k, x in enumerate((cx - 1200, cx - 400, cx + 400, cx + 1200)):
        container(x, yard_y, 0, 0)
        if k % 2 == 0:
            container(x, yard_y, 260, 0, climbable=True)
        crate(x - 370, yard_y)  # 120 step, then a 140 cm mantle onto the container
    # Climbable loading-dock annex (300 cm, marked).
    box_minmax("LoadingDock_Annex", wx1, wy0 + 200, 0, wx1 + 400, wy0 + 800, 300, M_WALL, folder, tags=("Climbable",))
    return h


def plaza(cx, cy):
    folder = "Graybox/Plaza"
    box_minmax("Plaza_Paving", cx - BLOCK / 2, cy - BLOCK / 2, 0, cx + BLOCK / 2, cy + BLOCK / 2, 8, M_FLOOR, folder)
    # Ring of cover around the helipad; pressure point for the extraction hold.
    for k in range(8):
        ang = k * 45 + 22.5
        r = 1400
        barricade(cx + r * math.cos(math.radians(ang)), cy + r * math.sin(math.radians(ang)), ang + 90, 350, folder)
    bus(cx - 1500, cy + 1500, 35, folder)
    container(cx + 1500, cy - 1500, 0, 20, folder=folder)
    crate(cx + 1100, cy - 1500)
    dumpster(cx - 1600, cy - 1300, 10, folder)
    # Elevated overwatch platform (mantle chain) next to the pad.
    box_minmax("Overwatch_Step1", cx + 1500, cy + 1200, 0, cx + 1700, cy + 1400, 120, M_PROP, folder)
    box_minmax("Overwatch_Step2", cx + 1500, cy + 1400, 0, cx + 1900, cy + 1800, 320, M_PROP, folder)


def spawn_corner(i, j, cx, cy):
    """Corner cells: low 2-storey buildings, open yards. Team spawns are placed in the surrounding streets."""
    folder = "Graybox/Outskirts/O_%d_%d" % (i, j)
    building("Outskirt_%d_%d_A" % (i, j), cx - 700, cy - 600, 1600, 1400, 2, folder, door_sides=("N", "E"), escape_side=1)
    building("Outskirt_%d_%d_B" % (i, j), cx + 900, cy + 900, 1200, 1200, 1, folder, door_sides=("S",), escape_side=0)
    fence(cx - 1800, cy + 1700, cx + 200, cy + 1700, folder)
    barricade(cx + 500, cy - 1200, 0, 400, folder)
    dumpster(cx - 1500, cy + 900, 90, folder)


# ---------------------------------------------------------------------------------------------------------------
# Lens material
# ---------------------------------------------------------------------------------------------------------------

LENS_HLSL = """
float2 c = VUV - 0.5;
float r2 = dot(c, c);
float2 suv = 0.5 + c * (1.0 + K * r2) / (1.0 + K * 0.5);
float2 buv = ViewportUVToBufferUV(suv);
return SceneTextureLookup(buv, 14, false).rgb;
"""


def ensure_lens_material():
    path = LENS_DIR + "/" + LENS_NAME
    if EAL.does_asset_exist(path):
        unreal.log("LastExit: lens material exists, leaving it unchanged.")
        return
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = tools.create_asset(LENS_NAME, LENS_DIR, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    try:
        mat.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    except Exception as exc:  # enum name differs between versions; default location also works
        unreal.log_warning("LastExit: could not set blendable location (%s)" % exc)

    MEL = unreal.MaterialEditingLibrary
    screen = MEL.create_material_expression(mat, unreal.MaterialExpressionScreenPosition, -700, 0)
    param = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -700, 200)
    param.set_editor_property("parameter_name", "Distortion")
    param.set_editor_property("default_value", 0.25)
    scene = MEL.create_material_expression(mat, unreal.MaterialExpressionSceneTexture, -700, 400)
    scene.set_editor_property("scene_texture_id", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)

    custom = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -300, 100)
    custom.set_editor_property("code", LENS_HLSL)
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    inputs = []
    for name in ("VUV", "K", "Dummy"):
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    custom.set_editor_property("inputs", inputs)

    MEL.connect_material_expressions(screen, "ViewportUV", custom, "VUV")
    MEL.connect_material_expressions(param, "", custom, "K")
    MEL.connect_material_expressions(scene, "Color", custom, "Dummy")
    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(mat)
    EAL.save_loaded_asset(mat)
    unreal.log("LastExit: created %s" % path)


# ---------------------------------------------------------------------------------------------------------------
# Level
# ---------------------------------------------------------------------------------------------------------------

def open_or_create_map():
    if EAL.does_asset_exist(MAP_PATH):
        level_sub.load_level(MAP_PATH)
        removed = 0
        for a in actor_sub.get_all_level_actors():
            if unreal.Name(GEN_TAG) in a.tags:
                actor_sub.destroy_actor(a)
                removed += 1
        unreal.log("LastExit: reloaded %s, removed %d previously generated actors" % (MAP_PATH, removed))
    else:
        if not level_sub.new_level(MAP_PATH):
            raise RuntimeError("Could not create " + MAP_PATH)
        unreal.log("LastExit: created " + MAP_PATH)


def _try_set(obj, prop, value):
    try:
        obj.set_editor_property(prop, value)
    except Exception as exc:
        unreal.log_warning("LastExit: could not set %s (%s)" % (prop, exc))


def environment():
    folder = "Environment"
    half = CELL * 2.5 + 2000
    ground = box("Ground", 0, 0, -50, half * 2, half * 2, 100, M_GROUND, folder=folder)

    sun = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 3000), unreal.Rotator(roll=0.0, pitch=-18.0, yaw=135.0))
    sun.set_folder_path(folder)
    sun.set_editor_property("tags", [unreal.Name(GEN_TAG)])
    lc = sun.get_component_by_class(unreal.DirectionalLightComponent)
    _try_set(lc, "intensity", 2.5)
    _try_set(lc, "light_color", unreal.Color(r=255, g=200, b=160, a=255))
    _try_set(lc, "atmosphere_sun_light", True)

    for cls in (unreal.SkyAtmosphere, unreal.SkyLight, unreal.ExponentialHeightFog):
        a = actor_sub.spawn_actor_from_class(cls, unreal.Vector(0, 0, 0), unreal.Rotator())
        a.set_folder_path(folder)
        a.set_editor_property("tags", [unreal.Name(GEN_TAG)])
        if cls == unreal.SkyLight:
            sl = a.get_component_by_class(unreal.SkyLightComponent)
            _try_set(sl, "real_time_capture", True)
            _try_set(sl, "intensity", 0.6)
        if cls == unreal.ExponentialHeightFog:
            fog = a.get_component_by_class(unreal.ExponentialHeightFogComponent)
            _try_set(fog, "fog_density", 0.035)
            _try_set(fog, "volumetric_fog", True)
            _try_set(fog, "fog_inscattering_luminance", unreal.LinearColor(0.25, 0.27, 0.3, 1.0))

    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0), unreal.Rotator())
    ppv.set_folder_path(folder)
    ppv.set_editor_property("tags", [unreal.Name(GEN_TAG)])
    ppv.set_editor_property("unbound", True)
    settings = ppv.get_editor_property("settings")
    _try_set(settings, "override_auto_exposure_bias", True)
    _try_set(settings, "auto_exposure_bias", 0.5)
    _try_set(settings, "override_color_saturation", True)
    _try_set(settings, "color_saturation", unreal.Vector4(0.75, 0.75, 0.75, 1.0))
    ppv.set_editor_property("settings", settings)

    nav = actor_sub.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(0, 0, 1000), unreal.Rotator())
    nav.set_folder_path(folder)
    nav.set_editor_property("tags", [unreal.Name(GEN_TAG)])
    nav.set_actor_scale3d(unreal.Vector(half / 100.0, half / 100.0, 25.0))


def team_spawns():
    """4 teams x 3 spawns. Each team starts in its own corner, but teammates are spread ~40-60 m apart."""
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    edge = CELL * 2
    mid = CELL * 1.5
    for team, (sx, sy) in enumerate(corners):
        spots = [
            (sx * (edge + CELL / 2 - 400), sy * (edge + CELL / 2 - 400)),   # outer corner street
            (sx * mid, sy * (edge + CELL / 2 - 400)),                       # outer street, one block in
            (sx * (edge + CELL / 2 - 400), sy * mid),                       # other outer street
        ]
        for k, (x, y) in enumerate(spots):
            yaw = math.degrees(math.atan2(-y, -x))  # face the city centre
            sp = spawn_class("/Script/LastExit.LETeamSpawnPoint", x, y, 120, yaw, "Gameplay/Spawns", "TeamSpawn_T%d_%d" % (team + 1, k + 1))
            if sp:
                sp.set_editor_property("team_id", team)


def build():
    random.seed(SEED)
    ensure_lens_material()
    open_or_create_map()

    with unreal.ScopedSlowTask(30, "Building LAST EXIT graybox city") as task:
        task.make_dialog(True)
        task.enter_progress_frame(1, "Environment")
        environment()

        for i in range(-2, 3):
            for j in range(-2, 3):
                task.enter_progress_frame(1, "Block %d,%d" % (i, j))
                cx, cy = i * CELL, j * CELL
                if i == 0 and j == 0:
                    plaza(cx, cy)
                elif abs(i) == 2 and abs(j) == 2:
                    spawn_corner(i, j, cx, cy)
                elif i > 0 and j > 0:
                    industrial_block(i, j, cx, cy)
                elif abs(i) + abs(j) == 1:
                    shop_block(i, j, cx, cy)
                else:
                    apartment_block(i, j, cx, cy)
                street_clutter(cx, cy)

        task.enter_progress_frame(1, "Rooftop shortcuts")
        # Risky shortcuts: narrow beams across streets between 4-storey apartment roofs.
        for (ax, ay, bx, by) in ((-CELL, -2 * CELL, -CELL, -CELL), (CELL, -2 * CELL, CELL, -CELL), (-2 * CELL, CELL, -CELL, CELL)):
            roof_z = 4 * FLOOR_H
            box_minmax("Beam_Shortcut", min(ax, bx) - 40, min(ay, by) + BLOCK / 2 - 400, roof_z - 20,
                       max(ax, bx) + 40, max(ay, by) - BLOCK / 2 + 400, roof_z, M_PROP, "Graybox/Bridges")

        task.enter_progress_frame(1, "Gameplay actors")
        team_spawns()
        spawn_class("/Script/LastExit.LEExtractionZone", 0, 0, 400, 0, "Gameplay", "ExtractionZone")

    level_sub.save_current_level()
    unreal.log("LastExit: graybox built, %d actors. Map saved to %s" % (stats["actors"], MAP_PATH))


build()
