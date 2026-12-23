"""LAST EXIT - imports SourceArt/Generated/UI/*.png to /Game/LastExit/UI/Textures (Unreal Editor Python; made by Tools/make_ui_textures.py)."""
import os

import unreal

P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC, DST = os.path.join(P, "SourceArt", "Generated", "UI"), "/Game/LastExit/UI/Textures"
tasks = []
for f in sorted(os.listdir(SRC)):
    if f.endswith(".png"):
        t = unreal.AssetImportTask()
        for k, v in dict(filename=os.path.join(SRC, f), destination_path=DST, destination_name=f[:-4], replace_existing=True, automated=True, save=False).items():
            t.set_editor_property(k, v)
        tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
out = []
for t in tasks:
    x = unreal.EditorAssetLibrary.load_asset(DST + "/" + t.get_editor_property("destination_name"))
    if not x:
        out.append("MISSING " + t.get_editor_property("destination_name")); continue
    two = all(n & (n - 1) == 0 for n in (x.blueprint_get_size_x(), x.blueprint_get_size_y()))
    x.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    x.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    x.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE if two and x.blueprint_get_size_x() > 8 else unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    x.set_editor_property("never_stream", True)
    unreal.EditorAssetLibrary.save_loaded_asset(x)
    out.append("%s %dx%d" % (x.get_name(), x.blueprint_get_size_x(), x.blueprint_get_size_y()))
open(os.path.join(P, "Saved", "LE_UITextures.txt"), "w").write("\n".join(out))
