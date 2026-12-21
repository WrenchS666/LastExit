"""
LAST EXIT - traversal gym layout (pure Python, shared by the Blender kit and the Unreal level builder).

All values are Unreal units (cm). A building's local frame: origin at the front-left corner on the ground, +X along
the front facade, +Y into the building, front facade faces -Y. See Docs/LevelDesign_FinalsStyle.md for the rules.

    blender  : Tools/blender/build_gym_kit.py  -> SourceArt/Generated/Gym/SM_Gym_<name>.fbx
    unreal   : Tools/build_traversal_gym.py     -> /Game/LastExit/Maps/L_TraversalGym
"""

FLOOR_H = 340.0      # floor to floor: sill to sill is one jump + climb
WALL_T = 30.0
SLAB_T = 25.0
SILL_Z = 90.0
WINDOW_W = 120.0
WINDOW_TOP = 300.0   # opening 210: a standing capsule fits in it
DOOR_W = 110.0
DOOR_TOP = 220.0
SILL_PROJ = 8.0      # sill board sticks out of the facade
PARAPET_H = 100.0
PARAPET_T = 25.0
STAIR_W = 120.0      # one flight
STAIR_RISERS = 10    # per flight (2 flights per floor, 17 cm risers)
STAIR_TREAD = 28.0
LANDING_D = 120.0


def stair_origin(b):
    """Front-left corner of the stairwell (x0, y0): on the left of the entrance hallway, seen from the door."""
    return (b["w"] - WALL_T - 2 * STAIR_W - 10.0, 300.0)


def stairwell(b):
    x0, y0 = stair_origin(b)
    return (x0, y0, x0 + 2 * STAIR_W, y0 + STAIR_RISERS * STAIR_TREAD + LANDING_D)


def roof_hatch(b):
    """Hole in the roof slab above the top floor, with a ladder on its far edge (x0, y0, x1, y1)."""
    x0, y0 = stair_origin(b)
    y = y0 + STAIR_RISERS * STAIR_TREAD + LANDING_D + 20.0
    return (x0, y, x0 + STAIR_W, y + 100.0)


def house(name, w, d, floors, front_cols, glass=None, back_cols=None, left_windows=None, right_windows=None,
          parapet_gaps=None, exit_door_y=None):
    """A building following the house rule: entrance in the middle of the front facade, stairs on the left of the
    hallway (two flights per floor), exit door in the right side wall, roof hatch with a ladder above the stairs."""
    glass = glass or {}
    openings = {"front": [], "back": [], "left": [], "right": []}
    mid = w * 0.5
    for f in range(floors):
        for x in front_cols:
            if f == 0 and abs(x - mid) < 1.0:
                openings["front"].append({"floor": f, "c": x, "kind": "door"})
            else:
                openings["front"].append({"floor": f, "c": x, "kind": "window", "glass": (x, f) in glass.get("front", ())})
        for x in (back_cols or []):
            openings["back"].append({"floor": f, "c": x, "kind": "window", "glass": (x, f) in glass.get("back", ())})
        for y in (left_windows or []):
            if f == 0 and exit_door_y is not None and abs(y - exit_door_y) < 1.0:
                continue
            openings["left"].append({"floor": f, "c": y, "kind": "window", "glass": False})
        for y in (right_windows or []):
            openings["right"].append({"floor": f, "c": y, "kind": "window", "glass": False})
    if exit_door_y is not None:
        openings["left"].append({"floor": 0, "c": exit_door_y, "kind": "door"})
    if not any(abs(x - mid) < 1.0 for x in front_cols):
        openings["front"].append({"floor": 0, "c": mid, "kind": "door"})
    return {"name": name, "w": w, "d": d, "floors": floors, "openings": openings,
            "parapet_gaps": parapet_gaps or [], "height": floors * FLOOR_H}


# Parapet gaps: (side, from, to) along that side's axis (front/back: x, left/right: y).
BUILDINGS = [
    # Facade house: three window columns - A open (climb), B glass, C mixed.
    house("FacadeHouse", 1000, 1200, 4, front_cols=[200, 500, 800],
          glass={"front": {(500, 1), (500, 2), (500, 3), (800, 0), (800, 2)}},
          back_cols=[200, 800], left_windows=[300, 900], right_windows=[250],
          parapet_gaps=[("right", 500, 700)], exit_door_y=900),
    house("StreetHouse", 1000, 1200, 3, front_cols=[200, 500, 800], back_cols=[200, 800],
          left_windows=[300, 900], right_windows=[300, 900], exit_door_y=900),
    house("LowHouse", 800, 1200, 2, front_cols=[150, 400, 650], back_cols=[150, 650],
          left_windows=[300, 900], right_windows=[300, 900], exit_door_y=900),
    house("AlleyHouse", 1000, 1200, 4, front_cols=[200, 500, 800], back_cols=[200, 800],
          left_windows=[250], right_windows=[300, 900], parapet_gaps=[("left", 500, 700)], exit_door_y=900),
    house("Tower", 800, 1000, 5, front_cols=[150, 400, 650], back_cols=[400],
          left_windows=[150], right_windows=[150, 650],
          parapet_gaps=[("left", 250, 550), ("back", 100, 200)], exit_door_y=800),
]

# World placement: (building, x, y, yaw). Street along X between y = -600 and 600.
PLACEMENTS = [
    ("FacadeHouse", 0.0, 600.0, 0.0),
    ("AlleyHouse", 1800.0, 600.0, 0.0),
    ("StreetHouse", 1000.0, -600.0, 180.0),
    ("LowHouse", 2300.0, -600.0, 180.0),
    ("Tower", -1600.0, 600.0, 0.0),
]

ELEVATOR = {"x0": -1900.0, "x1": -1605.0, "y0": 850.0, "y1": 1150.0, "top": 5 * FLOOR_H}
BRIDGE = {"hinge_x": 1000.0, "y": 1200.0, "z": 4 * FLOOR_H, "length": 800.0, "width": 200.0}
BARRICADE = {"x": -450.0, "y": 0.0, "width": 450.0, "height": 250.0}


def building(name):
    for b in BUILDINGS:
        if b["name"] == name:
            return b
    raise KeyError(name)
