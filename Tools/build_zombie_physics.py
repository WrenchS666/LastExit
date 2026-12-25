"""LAST EXIT - SourceArt/Generated/Zombies/z_body.json (Tools/zombie/physics_body.py) -> PA_Zombie, the physics asset of all our zombies (editor Python)."""
import os
import unreal

P = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
DST = "/Game/LastExit/Characters/Zombies/Own"
meshes = [unreal.EditorAssetLibrary.load_asset("%s/SK_Z_%s" % (DST, n)) for n in ("Civil", "Bare", "Patient", "Worker")]
RESULT = unreal.LEGraphTools.build_physics_body(meshes, DST + "/PA_Zombie", os.path.join(P, "SourceArt", "Generated", "Zombies", "z_body.json"))
unreal.log("[LE] " + RESULT)
if not RESULT.startswith("ok"): raise RuntimeError(RESULT)
unreal.EditorAssetLibrary.save_asset(DST + "/PA_Zombie", False)
for m in meshes: unreal.EditorAssetLibrary.save_loaded_asset(m, False)
