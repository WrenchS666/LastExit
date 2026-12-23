"""LAST EXIT - imports SourceArt/Generated/Audio/*.wav to /Game/LastExit/Audio (Unreal Editor Python; sounds made by Tools/make_world_sounds.py)."""
import os

import unreal

P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC, DST = os.path.join(P, "SourceArt", "Generated", "Audio"), "/Game/LastExit/Audio"
tasks = []
for f in sorted(os.listdir(SRC)):
    if f.endswith(".wav"):
        t = unreal.AssetImportTask()
        for k, v in dict(filename=os.path.join(SRC, f), destination_path=DST + ("/UI" if f.startswith("S_UI_") else ""), destination_name=f[:-4], replace_existing=True, automated=True, save=False).items():
            t.set_editor_property(k, v)
        tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
done = 0
for t in tasks:
    w = unreal.EditorAssetLibrary.load_asset(t.get_editor_property("destination_path") + "/" + t.get_editor_property("destination_name"))
    if w:
        w.set_editor_property("looping", w.get_name() == "S_Forest_Wind")
        unreal.EditorAssetLibrary.save_loaded_asset(w)
        done += 1
open(os.path.join(P, "Saved", "LE_Sounds.txt"), "w").write("imported %d of %d" % (done, len(tasks)))
