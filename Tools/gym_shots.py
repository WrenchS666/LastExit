"""
LAST EXIT - screenshots of the traversal gym (Unreal Editor Python, editor world, not PIE).

    py "<ProjectDir>/Tools/gym_shots.py"

Loads L_TraversalGym and renders a few high-resolution views through temporary cameras into Saved/GymShots/.
"""

import os
import time

import unreal

MAP = "/Game/LastExit/Maps/L_TraversalGym"
OUT = os.path.join(unreal.Paths.project_saved_dir(), "GymShots")
VIEWS = [
    ("street", (-1100, -350, 250), (2, 18, 0)),
    ("facade", (500, -450, 200), (25, 90, 0)),
    ("roofs", (-2600, -2200, 3200), (-32, 42, 0)),
    ("tower_elevator", (-3200, 300, 900), (8, 15, 0)),
    ("bridge", (1400, -400, 1900), (-12, 90, 0)),
]

actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
STATE = {"i": 0, "next": 0.0, "cam": None, "handle": None}


def shoot():
    if STATE["i"] >= len(VIEWS):
        unreal.unregister_slate_post_tick_callback(STATE["handle"])
        unreal.log("[LE Shots] done")
        return
    name, loc, rot = VIEWS[STATE["i"]]
    if STATE.get("phase", 0) == 0:
        # Move the level viewport camera, let it render a few frames, then take the shot.
        unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(
            unreal.Vector(*loc), unreal.Rotator(roll=rot[2], pitch=rot[0], yaw=rot[1]))
        STATE["phase"] = 1
        STATE["next"] = time.time() + 2.5
        return
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "HighResShot 1600x900")
    unreal.log("[LE Shots] " + name)
    STATE["phase"] = 0
    STATE["i"] += 1


def tick(dt):
    now = time.time()
    if now >= STATE["next"]:
        STATE["next"] = now + 4.0
        shoot()


os.makedirs(OUT, exist_ok=True)
unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP)
STATE["next"] = time.time() + 8.0
STATE["handle"] = unreal.register_slate_post_tick_callback(tick)
