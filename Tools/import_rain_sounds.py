"""LAST EXIT - puts the rain of Tools/make_rain_sounds.py in place of the old one (UnrealEditor-Cmd -run=pythonscript, no editor window)."""
import os

import unreal

P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC, DST = os.path.join(P, "SourceArt", "Generated", "ForestCity", "snd"), "/Game/LastExit/Environment/ForestCity/Sounds"
out = []
for n in ("S_Rain_Outside", "S_Rain_Inside"):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.join(SRC, n + ".wav"), destination_path=DST, destination_name=n, replace_existing=True, automated=True, save=False).items():
        t.set_editor_property(k, v)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t])
    w = unreal.EditorAssetLibrary.load_asset(DST + "/" + n)
    w.set_editor_property("looping", True)
    ok = unreal.EditorAssetLibrary.save_loaded_asset(w, False)
    out.append("%s saved %s %s" % (n, ok, w.get_editor_property("looping")))
open(os.path.join(P, "Saved", "LE_Sounds.txt"), "w").write("\n".join(out) + "\nRAIN%s\n" % ("OK" if all("saved True" in o for o in out) else "FAIL"))
