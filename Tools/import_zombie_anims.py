"""LAST EXIT - imports SourceArt/Generated/ZombieAnims/*.fbx (Tools/zombie/export_anims.py) to /Game/LastExit/Characters/Zombies/Own/Anims."""
import os

import unreal

EAL = unreal.EditorAssetLibrary
P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC, DST = os.path.join(P, "SourceArt", "Generated", "ZombieAnims"), "/Game/LastExit/Characters/Zombies/Own/Anims"
skeleton = EAL.load_asset("/Game/LastExit/Characters/Zombies/Mixamo/SK_Warzombie").get_editor_property("skeleton")
unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
tasks, out = [], []
for f in sorted(os.listdir(SRC)):
    if not f.endswith(".fbx"):
        continue
    ui = unreal.FbxImportUI()
    for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_ANIMATION, import_as_skeletal=True, import_mesh=False, import_animations=True, import_materials=False, import_textures=False, skeleton=skeleton).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("anim_sequence_import_data")
    for k, v in dict(animation_length=unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME, use_default_sample_rate=False, custom_sample_rate=30, import_uniform_scale=1.0, remove_redundant_keys=False).items():
        try:
            d.set_editor_property(k, v)
        except Exception as e:
            out.append("option %s: %s" % (k, e))
    t = unreal.AssetImportTask()
    for k, v in dict(filename=os.path.join(SRC, f), destination_path=DST, destination_name=f[:-4], replace_existing=True, automated=True, save=False, options=ui).items():
        t.set_editor_property(k, v)
    tasks.append(t)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
LIB = unreal.AnimationLibrary
for t in tasks:
    n = t.get_editor_property("destination_name"); a = EAL.load_asset(DST + "/" + n)
    if not a:
        out.append("MISSING " + n); continue
    EAL.save_loaded_asset(a)
    names = [str(b) for b in LIB.get_animation_track_names(a)]
    hips = next((b for b in names if b.lower().endswith("hips")), None)
    p = LIB.get_bone_pose_for_time(a, hips, 0.0, False) if hips else None
    out.append("%-20s %.2fs %d tracks hips %s scale %s" % (n, a.get_play_length(), len(names), tuple(round(x, 1) for x in p.translation.to_tuple()) if p else None, tuple(round(x, 2) for x in p.scale3d.to_tuple()) if p else None))

open(os.path.join(P, "Saved", "LE_ZombieAnims.txt"), "w").write("\n".join(out))
