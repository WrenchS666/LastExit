"""
LAST EXIT - menu and multiplayer interface test (Unreal Editor Python).

Two separate games run in one editor, exactly as two people would start them: both open on the main menu, one hosts, the
other joins over 127.0.0.1, they pick squads, talk, start, play and leave. Everything goes through the same calls as the
buttons (console command le.UI). Result: Saved/LE_MenuTest.txt, pictures of every screen: Saved/LE_Shots/ui_*.png.
"""
import os
import time

import unreal

MAP = "/Game/LastExit/Maps/L_Grayhollow"
P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT = os.path.join(P, "Saved", "LE_MenuTest.txt")
SHOTS = os.path.join(P, "Saved", "LE_Shots")
PLAYERS = globals().get("PLAYERS", 2)
LINES, S = [], {"handle": None, "steps": [], "t": 0.0}


def note(m):
    LINES.append(m)
    unreal.log("LE_MENU " + m)
    open(OUT, "w", encoding="utf-8").write("\n".join(LINES) + "\n")


def worlds():
    return [w for w in unreal.EditorLevelLibrary.get_pie_worlds(False) if w]


def world(i):
    """0: the first game, 1: the second one (by the instance number in the package name)."""
    found = sorted(worlds(), key=lambda w: w.get_outermost().get_name())
    return found[i] if i < len(found) else None


def ui(i, text):
    w = world(i)
    if w:
        unreal.SystemLibrary.execute_console_command(w, "le.UI " + text)
    else:
        note("NO WORLD %d for %s" % (i, text))


def con(i, text):
    unreal.SystemLibrary.execute_console_command(world(i), text)


def facts(tag):
    for i, w in enumerate(sorted(worlds(), key=lambda w: w.get_outermost().get_name())):
        gs = unreal.GameplayStatics.get_game_state(w)
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
        pawn = pc.get_controlled_pawn() if pc else None
        line = "%s | game %d %s" % (tag, i, w.get_outermost().get_name().split("/")[-1])
        if isinstance(gs, unreal.LEGameState):
            line += " | lobby %s phase %s teams %d match '%s'" % (gs.is_in_lobby(), str(gs.get_match_phase()).split(".")[-1].split(":")[0], gs.get_num_teams(), gs.get_match_name())
            for ps in gs.get_editor_property("player_array"):
                line += " | %s team %d ready %s host %s" % (ps.get_player_name(), ps.get_team_id(), ps.is_ready(), ps.is_host())
        else:
            line += " | menu"
        note(line + " | pawn %s" % (pawn.get_name() if pawn else "-"))
        unreal.SystemLibrary.execute_console_command(w, "le.UI state")


def shot(i, name):
    ui(i, "shot " + os.path.join(SHOTS, "ui_%s.png" % name).replace("\\", "/"))


def add(wait, *fns):
    S["steps"].append((wait, fns))


def tick(dt):
    if not S["steps"]:
        return
    if S["t"] == 0.0:
        S["t"] = time.time()
    wait, fns = S["steps"][0]
    if time.time() - S["t"] < wait:
        return
    S["steps"].pop(0)
    S["t"] = time.time()
    for f in fns:
        try:
            f()
        except Exception as e:
            note("ERROR %r" % e)
    if not S["steps"]:
        unreal.unregister_slate_post_tick_callback(S["handle"])
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).editor_request_end_play()
        note("play settings back: " + unreal.LEGraphTools.configure_play_in_editor(1, False))
        note("DONE")


def main():
    os.makedirs(SHOTS, exist_ok=True)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.load_level(MAP)
    note("play settings: " + unreal.LEGraphTools.configure_play_in_editor(PLAYERS, False))
    add(1.0, les.editor_request_begin_play)
    add(14.0, lambda: facts("start"))
    globals().get("STAGES", stages)()
    S["handle"] = unreal.register_slate_post_tick_callback(tick)


def pages(i):
    """Every page of the main menu."""
    add(3.0, lambda: shot(i, "main"))
    for k, name in ((1, "host"), (2, "join"), (3, "settings 0"), (4, "settings 1"), (5, "settings 2")):
        add(1.0, lambda n=name: ui(i, "page " + n))
        add(1.5, lambda n=name: shot(i, n.replace(" ", "")))
    add(1.0, lambda: ui(i, "page main"), lambda: ui(i, "page quit"))
    add(1.0, lambda: shot(i, "quit"))
    add(1.0, lambda: ui(i, "page main"))


def stages():
    pages(0)
    # A wrong address must end in a message, not in a stuck menu.
    add(1.0, lambda: ui(1, "join bad/address"))
    add(1.5, lambda: shot(1, "badaddress"), lambda: ui(1, "page main"))
    # Host and join
    add(1.0, lambda: ui(0, "host 3"))
    add(14.0, lambda: facts("hosting"), lambda: shot(0, "lobby_host"))
    add(1.0, lambda: ui(1, "find"))
    add(7.0, lambda: facts("searched"), lambda: ui(1, "page join"))
    add(6.0, lambda: shot(1, "join_found"))
    add(1.0, lambda: ui(1, "join 127.0.0.1:%s" % globals().get("PORT", "7777")))
    add(16.0, lambda: facts("joined"))
    add(1.0, lambda: ui(1, "team 0"), lambda: ui(1, "ready"), lambda: ui(1, "say ready when you are"))
    add(2.0, lambda: ui(0, "say ok"), lambda: ui(0, "ready"))
    add(2.0, lambda: facts("lobby set"), lambda: shot(0, "lobby_two"))
    add(1.0, lambda: shot(1, "lobby_client"))
    add(1.0, lambda: ui(0, "start"))
    add(2.0, lambda: facts("counting"), lambda: shot(1, "lobby_count"))
    add(8.0, lambda: facts("playing"), lambda: con(0, "le.Cheat.NoDamage 1"), lambda: shot(0, "hud"))
    add(2.0, lambda: shot(1, "hud_client"), lambda: con(0, "le.Test.Press Draw"))
    add(2.0, lambda: ui(0, "page scores"))
    add(1.0, lambda: shot(0, "scores"))
    add(0.5, lambda: ui(0, "page scores"), lambda: ui(1, "say going for the generator"), lambda: ui(0, "page chat"))
    add(1.5, lambda: shot(0, "chat"))
    add(1.0, lambda: ui(0, "page pause"))
    add(1.5, lambda: shot(0, "pause"), lambda: ui(0, "page close"))
    # The guest leaves and comes back into the running match, then the host closes it.
    add(1.0, lambda: ui(1, "leave"))
    add(12.0, lambda: facts("guest left"))
    add(1.0, lambda: ui(1, "join 127.0.0.1:%s" % globals().get("PORT", "7777")))
    add(15.0, lambda: facts("guest back"))
    add(1.0, lambda: ui(0, "leave"))
    add(16.0, lambda: facts("host left"), lambda: shot(1, "lost"))
    add(1.0, lambda: ui(0, "page main"), lambda: ui(0, "solo"))
    for k in range(8):  # the countdown is short: several pictures, one of them shows it
        add(0.8, lambda n=k: shot(0, "count%d" % n))
    add(9.0, lambda: facts("solo"), lambda: con(0, "le.Test.Finish 0"))
    add(1.5, lambda: shot(0, "won"))
    add(24.0, lambda: facts("next match"))
    add(1.0, lambda: con(0, "le.Test.Finish 2"))
    add(1.5, lambda: shot(0, "left_behind"), lambda: ui(0, "page pause"))
    add(1.5, lambda: shot(0, "result_pause"))


main()
