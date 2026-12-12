"""
LAST EXIT - debug: which inputs make the Game Animation Sample's traversal chooser (CHT_TraversalMontages_CMC) answer.

    py "<ProjectDir>/Tools/run_chooser_sweep.py"

Opens L_MovementGym, starts PIE, runs le.Debug.ChooserSweep on the host (logs "SWEEP" lines: input -> montage) and
stops PIE. Nothing in the project is modified.
"""
import time

import unreal

STATE = {"t0": time.time(), "step": 0, "handle": None}


def world():
    for w in unreal.EditorLevelLibrary.get_pie_worlds(False) or []:
        if w:
            return w
    return None


def tick(dt):
    t = time.time() - STATE["t0"]
    step = STATE["step"]
    if step == 0:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/LastExit/Maps/L_MovementGym")
        STATE["step"] = 1
    elif step == 1 and t > 8:
        unreal.LEGraphTools.configure_play_in_editor(1, True)
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_begin_play()
        STATE["step"] = 2
    elif step == 2 and t > 40:
        w = world()
        unreal.SystemLibrary.execute_console_command(w, "le.Test.Target 0")
        unreal.SystemLibrary.execute_console_command(w, "le.Debug.ChooserSweep")
        STATE["step"] = 3
    elif step == 3 and t > 45:
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        unreal.unregister_slate_post_tick_callback(STATE["handle"])
        unreal.log("[LE Sweep] done")


STATE["handle"] = unreal.register_slate_post_tick_callback(tick)
