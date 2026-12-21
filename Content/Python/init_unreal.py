# LAST EXIT editor script runner written by Claude for the zombie population session. While the editor is open it checks
# Saved/LE_AutoRun.txt every 2 seconds and runs the listed Saved/LE_Scripts/<name>.py scripts once (then deletes the
# flag). The step "le_cleanup" deletes this file. Not part of the game; safe to delete.
import os, runpy, sys, time
import unreal

_saved = os.path.abspath(unreal.Paths.project_saved_dir())
_flag = os.path.join(_saved, "LE_AutoRun.txt")
_dir = os.path.join(_saved, "LE_Scripts")
_here = os.path.abspath(__file__)
_state = {"start": time.time(), "last": 0.0}

def _tick(dt):
    now = time.time()
    if now - _state["start"] < 25.0 or now - _state["last"] < 2.0:
        return
    _state["last"] = now
    if not os.path.exists(_flag):
        return
    try:
        with open(_flag) as f:
            steps = f.read().split()
        os.remove(_flag)
    except OSError:
        return
    for step in steps:
        if step == "le_cleanup":
            try:
                os.remove(_here)
                unreal.log("[LE AutoRun] runner removed")
            except OSError:
                pass
            continue
        try:
            unreal.log("[LE AutoRun] " + step)
            sys.argv = [step]
            runpy.run_path(os.path.join(_dir, step + ".py"), run_name="__main__")
        except Exception as exc:
            unreal.log_error("[LE AutoRun] %s failed: %r" % (step, exc))
        with open(os.path.join(_saved, "LE_AutoRun_done.txt"), "a") as f:
            f.write("%s %s\n" % (time.strftime("%H:%M:%S"), step))

unreal.register_slate_post_tick_callback(_tick)
unreal.log("[LE AutoRun] watcher active")
