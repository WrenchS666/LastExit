"""
LAST EXIT - movement gym (Unreal Editor Python).

    py "<ProjectDir>/Tools/build_movement_gym.py"

Creates /Game/LastExit/Maps/L_MovementGym: one straight test lane per team, each starting at that team's spawn
and facing +X, with the standard traversal obstacles in order. Hold Sprint + Forward from the spawn and every
obstacle should be traversed automatically (sprint auto-traversal), or press Jump in front of each one.

Lane obstacles (distance from spawn -> expected action):
   4 m  barricade 90 cm, 40 deep            -> hurdle (GASP hurdles obstacles thinner than 60 cm)
  10 m  car (body 110 cm, cabin 160 cm, 190 deep) -> Mantle (deeper than VaultMaxDepth), run across, drop
  17 m  block 180 cm, 300 deep              -> Mantle (2.5 m climb-up animation above 150 cm)
  24 m  wall 250 cm, 300 deep, "Climbable"  -> Climb (GASP's tallest traversal is the 2.5 m climb)
  31 m  wall with window (sill 90, 230 high)-> LowVault through the window
  38 m  plain wall 400 cm                   -> nothing (blocked; not climbable)
Only actors tagged LE_Generated are replaced when the script is run again.
"""

import unreal

MAP_PATH = "/Game/LastExit/Maps/L_MovementGym"
GEN_TAG = "LE_Generated"

actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAL = unreal.EditorAssetLibrary
CUBE = EAL.load_asset("/Engine/BasicShapes/Cube")


def _mat(path):
    return EAL.load_asset(path) if EAL.does_asset_exist(path) else EAL.load_asset("/Engine/BasicShapes/BasicShapeMaterial")


M_WALL = _mat("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray")
M_FLOOR = _mat("/Game/LevelPrototyping/Materials/MI_PrototypeGrid_Gray_02")
M_PROP = _mat("/Game/LevelPrototyping/Materials/MI_DefaultColorway")


def box_minmax(label, x0, y0, z0, x1, y1, z1, mat=M_WALL, folder="Gym", tags=()):
    cx, cy, cz = (x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2
    a = actor_sub.spawn_actor_from_object(CUBE, unreal.Vector(cx, cy, cz), unreal.Rotator())
    a.set_actor_scale3d(unreal.Vector(abs(x1 - x0) / 100.0, abs(y1 - y0) / 100.0, abs(z1 - z0) / 100.0))
    a.static_mesh_component.set_material(0, mat)
    a.set_folder_path(folder)
    a.set_actor_label(label)
    a.set_editor_property("tags", [unreal.Name(GEN_TAG)] + [unreal.Name(t) for t in tags])
    return a


def spawn_class(path, loc, rot, folder):
    cls = unreal.load_class(None, path)
    a = actor_sub.spawn_actor_from_class(cls, loc, rot)
    a.set_folder_path(folder)
    a.set_editor_property("tags", list(a.tags) + [unreal.Name(GEN_TAG)])
    return a


def lane(team, y):
    f = "Gym/Lane_T%d" % (team + 1)
    w = 200.0  # half width of lane obstacles
    x0 = -1500.0
    sp = spawn_class("/Script/LastExit.LETeamSpawnPoint", unreal.Vector(x0, y, 120), unreal.Rotator(), "Gym/Spawns")
    sp.set_editor_property("team_id", team)
    sp.set_actor_label("GymSpawn_T%d" % (team + 1))

    x = x0 + 400
    box_minmax("Barricade_90", x, y - w, 0, x + 40, y + w, 90, M_PROP, f)
    x = x0 + 1000
    box_minmax("Car_Body", x, y - w, 30, x + 190, y + w, 110, M_PROP, f)
    box_minmax("Car_Cabin", x + 10, y - w + 40, 110, x + 180, y + w - 40, 160, M_PROP, f)
    x = x0 + 1700
    box_minmax("Block_180", x, y - w, 0, x + 300, y + w, 180, M_PROP, f)
    x = x0 + 2400
    box_minmax("Wall_250_Climbable", x, y - w, 0, x + 300, y + w, 250, M_WALL, f, tags=("Climbable",))
    x = x0 + 3100
    box_minmax("Window_Sill", x, y - w, 0, x + 30, y + w, 90, M_WALL, f)
    box_minmax("Window_Lintel", x, y - w, 320, x + 30, y + w, 420, M_WALL, f)
    box_minmax("Window_Left", x, y - w - 150, 0, x + 30, y - w, 420, M_WALL, f)
    box_minmax("Window_Right", x, y + w, 0, x + 30, y + w + 150, 420, M_WALL, f)
    x = x0 + 3800
    box_minmax("Wall_400_Blocked", x, y - w, 0, x + 300, y + w, 400, M_WALL, f)
    # Lane separators (tall, NoParkour) so players stay in their lane.
    # Low divider: keeps lanes separate but lets players watch each other's traversal animations.
    box_minmax("Lane_Divider", x0 - 200, y + 290, 0, x0 + 4300, y + 310, 80, M_WALL, f, tags=("NoParkour",))


def build():
    if EAL.does_asset_exist(MAP_PATH):
        level_sub.load_level(MAP_PATH)
        for a in actor_sub.get_all_level_actors():
            if unreal.Name(GEN_TAG) in a.tags:
                actor_sub.destroy_actor(a)
    else:
        level_sub.new_level(MAP_PATH)

    box_minmax("Ground", -3000, -3000, -100, 4000, 3000, 0, M_FLOOR, "Environment")
    for cls in (unreal.DirectionalLight, unreal.SkyAtmosphere, unreal.SkyLight):
        a = actor_sub.spawn_actor_from_class(cls, unreal.Vector(0, 0, 500), unreal.Rotator(roll=0.0, pitch=-45.0, yaw=30.0))
        a.set_folder_path("Environment")
        a.set_editor_property("tags", [unreal.Name(GEN_TAG)])
        if cls == unreal.SkyLight:
            a.get_component_by_class(unreal.SkyLightComponent).set_editor_property("real_time_capture", True)

    for team in range(4):
        lane(team, -900.0 + team * 600.0)

    spawn_class("/Script/LastExit.LEExtractionZone", unreal.Vector(3200, 2200, 400), unreal.Rotator(), "Gameplay")

    # Nav mesh for zombies (they walk around the obstacles players vault over).
    nav = actor_sub.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(500, 0, 300), unreal.Rotator())
    nav.set_actor_scale3d(unreal.Vector(36.0, 31.0, 6.0))  # brush is 200 cm: covers the 7000 x 6000 ground
    nav.set_folder_path("Gameplay")
    nav.set_editor_property("tags", [unreal.Name(GEN_TAG)])
    level_sub.save_current_level()
    unreal.log("LastExit: movement gym saved to " + MAP_PATH)


build()
