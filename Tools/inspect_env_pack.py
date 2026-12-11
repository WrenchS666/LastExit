"""
LAST EXIT - environment pack inspection (Unreal Editor Python, read-only).

    py "<ProjectDir>/Tools/inspect_env_pack.py"

Writes Saved/LE_EnvReport.txt: every static mesh under /Game/JustBStudios with its size (cm), Nanite flag, triangle
count, simple-collision primitive count, collision complexity and material count, plus the components and bounds of
every Blueprint under that folder (spawned temporarily in the open level, then destroyed - nothing is saved).
"""

import os
import unreal

ROOT = "/Game/JustBStudios"
OUT = os.path.join(unreal.Paths.project_saved_dir(), "LE_EnvReport.txt")

ar = unreal.AssetRegistryHelpers.get_asset_registry()
sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
lines = []


def log(s):
    lines.append(s)


def mesh_info(mesh):
    box = mesh.get_bounding_box()
    size = box.max - box.min
    try:
        nanite = mesh.get_editor_property("nanite_settings").enabled
    except Exception:
        nanite = "?"
    try:
        tris = mesh.get_num_triangles(0)
    except Exception:
        tris = "?"
    try:
        simple = sm_sub.get_simple_collision_count(mesh)
    except Exception:
        simple = "?"
    try:
        complexity = str(sm_sub.get_collision_complexity(mesh)).split(".")[-1]
    except Exception:
        complexity = "?"
    try:
        mats = len(mesh.get_editor_property("static_materials"))
    except Exception:
        mats = "?"
    return "size %4.0f x %4.0f x %4.0f | min z %5.0f | nanite %s | tris %s | simple col %s | %s | mats %s" % (
        size.x, size.y, size.z, box.min.z, nanite, tris, simple, complexity, mats)


assets = ar.get_assets_by_path(ROOT, recursive=True)
by_class = {}
for a in assets:
    by_class.setdefault(str(a.asset_class_path.asset_name), []).append(a)

log("Asset counts under %s:" % ROOT)
for cls in sorted(by_class):
    log("  %-24s %d" % (cls, len(by_class[cls])))

log("")
log("Static meshes:")
for a in sorted(by_class.get("StaticMesh", []), key=lambda x: str(x.asset_name)):
    mesh = unreal.load_asset(str(a.package_name))
    log("  %-32s %s" % (a.asset_name, mesh_info(mesh)))

log("")
log("Blueprints (spawned temporarily):")
for a in sorted(by_class.get("Blueprint", []), key=lambda x: str(x.asset_name)):
    bp = unreal.load_asset(str(a.package_name))
    cls = bp.generated_class() if bp else None
    if not cls:
        log("  %s: no generated class" % a.asset_name)
        continue
    actor = actor_sub.spawn_actor_from_class(cls, unreal.Vector(0, 0, -50000), unreal.Rotator())
    if not actor:
        log("  %s: could not spawn" % a.asset_name)
        continue
    origin, extent = actor.get_actor_bounds(False)
    log("  %s: bounds size %.0f x %.0f x %.0f (origin z %.0f)" % (a.asset_name, extent.x * 2, extent.y * 2, extent.z * 2, origin.z + 50000))
    counts = {}
    for comp in actor.get_components_by_class(unreal.StaticMeshComponent):
        if isinstance(comp, unreal.InstancedStaticMeshComponent):
            continue
        mesh = comp.get_editor_property("static_mesh")
        name = mesh.get_name() if mesh else "None"
        counts[name] = counts.get(name, 0) + 1
    for comp in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
        mesh = comp.get_editor_property("static_mesh")
        name = (mesh.get_name() if mesh else "None") + " (ISM x%d)" % comp.get_instance_count()
        counts[name] = counts.get(name, 0) + 1
    for name in sorted(counts):
        log("      %-40s x%d" % (name, counts[name]))
    actor_sub.destroy_actor(actor)

with open(OUT, "w") as f:
    f.write("\n".join(lines))
unreal.log("LastExit: environment report written to " + OUT)
