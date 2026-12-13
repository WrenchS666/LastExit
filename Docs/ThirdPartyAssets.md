# Third-party assets and licences

| Asset | Source | Licence | Used for |
|---|---|---|---|
| Mannequins (Manny/Quinn), `ABP_Unarmed`, locomotion anims | UE 5.8 template resources (`Templates/TemplateResources/High/Characters`) | Unreal Engine EULA — usable in UE projects; do not redistribute outside UE projects | Fallback player body |
| LevelPrototyping meshes/materials | UE 5.8 template resources (`.../LevelPrototyping`) | Unreal Engine EULA | Graybox materials |
| Engine BasicShapes | Engine content | Unreal Engine EULA | Graybox geometry |
| Game Animation Sample (GASP) **5.8**: 1,362 packages migrated from a separate `GASP_Reference` project (Fab, free) by `Tools/migrate_gasp.py`: `SandboxCharacter_CMC_ABP` and its interfaces/structs/enums, Pose Search databases and schemas (Dense / Sparse / Extreme_Sparse), chooser tables, UEFN mannequin animations (locomotion, traversal, jump/land, crouch), `SKM_UEFN_Mannequin`, `IK_UEFN_Mannequin`, `RTG_UEFN_to_UE5_Mannequin`, foley sounds/MetaSounds, gameplay tags and data-driven console variables (copied into `Config/`) | Epic Games, free sample (Fab / Epic launcher) | Epic content, **UE-only**: commercial use and modification allowed in Unreal Engine products; do not use in other engines or redistribute the source assets outside UE projects (keep the repository private) | The whole player animation system (motion matching, traversal) |
| Mixamo "Warzombie F Pedroso" character + "Scary Zombie Pack" (12 animations) + in-place "Zombie Walk", "Zombie Run" + hit reactions "Standing React Small From Front/Back/Left/Right", "Standing React Large From Front/Back" (downloaded on the Warzombie, no skin, 12 Dec 2026) | mixamo.com (Adobe), downloaded with the owner's Adobe account on 12 Dec 2026 at the owner's request | Mixamo terms: free, royalty-free use of characters and animations in personal and commercial projects (games included); the characters/animations may not be redistributed as stand-alone files. Raw FBX files stay outside the repository (Downloads / `Saved/MixamoImport`, ignored); only the imported `.uasset`s inside the private project | Zombies (`/Game/LastExit/Characters/Zombies/Mixamo`) |
| Mixamo "Gas Mask" survivor character (`Ch35_nonPBR`) | mixamo.com (Adobe), same account, 12 Dec 2026 | Mixamo terms (as above) | Player character model (`/Game/LastExit/Characters/Player/Mixamo`, retargeted from GASP at runtime) |
| JustBStudios "Modular Post Apocalyptic Desert Environment" (`Content/JustBStudios`, 93 meshes, 8 building blueprints, textures) | Fab listing, added to the project by the owner | Fab licence of the owner's purchase. The listing is marked **NoAI** ("allow use with AI: no"); the owner reviewed this and decided to use the pack, taking responsibility (11 Dec 2026). Collision/Nanite settings of some meshes were changed for gameplay (Docs/Environment.md). Not committed to Git yet — owner's decision | `L_City_PostApo` dressing, buildings, interior props, grunge decals, materials |

## Inventory found on this machine (not imported yet)
* `Documents/Megascans Library/Downloaded` — local Megascans library exists (contents not yet reviewed).
* Fab plugin cache present (`AppData/Local/FabPlugins`).
* Other UE projects in `Documents/Unreal Projects` (EyeSightfps, fps, Maze, Maze2, UnrealMCP_Test) — not reused
  without checking each asset's origin and licence.

## Rules
1. Record every imported pack here with its licence before committing it.
2. Never assume a pack is free or redistributable; Fab "Standard" licence allows use in projects, not redistribution of
   source assets — keep the repository private.
3. No purchases without the owner's explicit approval.
