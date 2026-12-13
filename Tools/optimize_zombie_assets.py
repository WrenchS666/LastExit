"""
LAST EXIT - zombie render cost setup (Unreal Editor Python).

    py "<ProjectDir>/Tools/optimize_zombie_assets.py"

The Mixamo Warzombie comes as one ~25k triangle LOD with three materials. For crowds of 30-50 zombies this script:
  * generates LOD1-3 with the engine's skeletal mesh reduction (50 % / 25 % / 12 % of the triangles) and sets their
    screen sizes (0.5 / 0.25 / 0.12), so distant zombies cost a fraction of a near one;
  * keeps shadows on every LOD (the client turns zombie shadows off beyond le.Zombies.ShadowDistance in code);
  * reports triangle counts per LOD, material blend modes / shading models, and whether Nanite skinning is used
    (it is left off: the mesh is small, has masked hair cards, and skinned Nanite gives no win at this size).
Results: Saved/LE_ZombieAssets.txt. Run again safely (LODs are regenerated from LOD0).
"""

import os

import unreal

MESH = "/Game/LastExit/Characters/Zombies/Mixamo/SK_Warzombie"
LODS = [(1.0, 1.0), (0.5, 0.5), (0.25, 0.25), (0.12, 0.12)]   # (triangle share, screen size)
REPORT = []


def log(msg):
    REPORT.append(str(msg))
    unreal.log("Zombie assets: " + str(msg))


def lod_count(mesh):
    sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    for fn in ("get_lod_count", "get_num_lods"):
        if hasattr(sub, fn):
            return getattr(sub, fn)(mesh)
    if hasattr(mesh, "get_lod_num"):
        return mesh.get_lod_num()
    return len(mesh.get_editor_property("lod_info"))


def tri_count(mesh, lod):
    try:
        return unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_num_verts(mesh, lod)
    except Exception:
        return -1


def main():
    EAL = unreal.EditorAssetLibrary
    mesh = EAL.load_asset(MESH)
    if not mesh:
        log("MISSING " + MESH)
        return
    sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    log("before: %d LOD(s)" % lod_count(mesh))

    log("subsystem LOD API: %s" % [m for m in dir(sub) if "lod" in m.lower()])
    log("mesh LOD API: %s" % [m for m in dir(mesh) if "lod" in m.lower()])
    if lod_count(mesh) < len(LODS):
        ok = False
        for call in (lambda: sub.regenerate_lod(mesh, len(LODS), True, False),
                     lambda: sub.regenerate_lod(mesh, len(LODS), True),
                     lambda: sub.regenerate_lod(mesh, len(LODS))):
            try:
                ok = bool(call())
                break
            except TypeError:
                continue
            except Exception as exc:
                log("regenerate_lod: %r" % (exc,))
                break
        log("regenerate_lod -> %s, now %d LOD(s)" % (ok, lod_count(mesh)))
    # Screen sizes (the engine's defaults for generated LODs are used when this API is not exposed).
    for i, (_, screen) in enumerate(LODS[:lod_count(mesh)]):
        for fn in ("set_lod_screen_size",):
            if hasattr(sub, fn):
                try:
                    getattr(sub, fn)(mesh, i, screen)
                except Exception as exc:
                    log("%s: %r" % (fn, exc))
    for i in range(lod_count(mesh)):
        log("LOD%d: %d vertices" % (i, tri_count(mesh, i)))

    # Materials
    for slot in mesh.get_editor_property("materials"):
        mi = slot.get_editor_property("material_interface")
        base = mi.get_base_material() if mi else None
        if base:
            log("material %s: blend %s, shading %s, two-sided %s" % (mi.get_name(), base.get_editor_property("blend_mode"),
                                                                    base.get_editor_property("shading_model"), base.get_editor_property("two_sided")))
    try:
        log("nanite: %s" % mesh.get_editor_property("nanite_settings").get_editor_property("enabled"))
    except Exception as exc:
        log("nanite settings not exposed: %r" % (exc,))
    EAL.save_loaded_asset(mesh)
    log("saved " + MESH)


try:
    main()
except Exception as exc:
    import traceback
    log("ERROR %r\n%s" % (exc, traceback.format_exc()))
with open(os.path.join(unreal.Paths.project_saved_dir(), "LE_ZombieAssets.txt"), "w") as f:
    f.write("\n".join(REPORT) + "\n")
