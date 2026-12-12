"""
Copy the Game Animation Sample's CMC animation stack into LAST EXIT (run in GASP_Reference's editor).
Uses the editor's Migrate (dependencies included, existing files overwritten so LAST EXIT gets the 5.8 versions).
Logs the dependency list first to Saved/GASP_MigrateList.txt.
"""
import os
import unreal

DEST = "C:/Users/Arhan/Documents/Unreal Projects/LastExit/Content"
ROOTS = [
    "/Game/Blueprints/SandboxCharacter_CMC_ABP",
    "/Game/Blueprints/BPI_SandboxCharacter_Pawn",
    "/Game/Blueprints/BPI_SandboxCharacter_ABP",
    "/Game/Characters/UEFN_Mannequin/Animations/Traversal/CHT_TraversalMontages_CMC",
    "/Game/Characters/UEFN_Mannequin/Meshes/SKM_UEFN_Mannequin",
    "/Game/Characters/UE5_Mannequins/Rigs/RTG_UEFN_to_UE5_Mannequin",
    "/Game/Blueprints/Data/S_CHT_TraversalMontages_IN",
    "/Game/Blueprints/Data/S_CHT_TraversalMontages_OUT",
    "/Game/Blueprints/Data/S_TraversalCheckResult",
    "/Game/Blueprints/Data/E_TraversalActionType",
]

AR = unreal.AssetRegistryHelpers.get_asset_registry()
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                             include_searchable_names=False, include_soft_management_references=False,
                                             include_hard_management_references=False)
seen, stack = set(), list(ROOTS)
while stack:
    p = stack.pop()
    if p in seen or not p.startswith("/Game"):
        continue
    seen.add(p)
    for d in AR.get_dependencies(unreal.Name(p), opts) or []:
        d = str(d)
        if d.startswith("/Game") and d not in seen:
            stack.append(d)

saved = os.path.abspath(unreal.Paths.project_saved_dir())
proj_content = os.path.abspath(unreal.Paths.project_content_dir())
total = 0
lines = []
for p in sorted(seen):
    f = os.path.join(proj_content, p[len("/Game/"):] + ".uasset")
    if not os.path.exists(f):
        f = f[:-7] + ".umap"
    size = os.path.getsize(f) if os.path.exists(f) else -1
    total += max(size, 0)
    lines.append("%10d %s" % (size, p))
with open(os.path.join(saved, "GASP_MigrateList.txt"), "w") as fh:
    fh.write("packages %d, bytes %d\n" % (len(seen), total))
    fh.write("\n".join(lines))
unreal.log("GASP migrate: %d packages, %.1f MB" % (len(seen), total / 1e6))

mo = unreal.MigrationOptions()
mo.set_editor_property("prompt", False)
mo.set_editor_property("ignore_dependencies", False)
mo.set_editor_property("asset_conflict", unreal.AssetMigrationConflict.OVERWRITE)
unreal.AssetToolsHelpers.get_asset_tools().migrate_packages([unreal.Name(r) for r in ROOTS], DEST, mo)
unreal.log("GASP migrate: done -> " + DEST)
with open(os.path.join(saved, "GASP_MigrateList.txt"), "a") as fh:
    fh.write("\nmigrate call returned\n")
