# Third-party assets and licences

| Asset | Source | Licence | Used for |
|---|---|---|---|
| Mannequins (Manny/Quinn), `ABP_Unarmed`, locomotion anims | UE 5.8 template resources (`Templates/TemplateResources/High/Characters`) | Unreal Engine EULA — usable in UE projects; do not redistribute outside UE projects | Third-person body |
| LevelPrototyping meshes/materials | UE 5.8 template resources (`.../LevelPrototyping`) | Unreal Engine EULA | Graybox materials |
| Engine BasicShapes | Engine content | Unreal Engine EULA | Graybox geometry |
| Game Animation Sample (GASP), 42 assets: traversal Hurdle/Vault/Mantle/Climb montages and sequences, slide and jump/land sequences, `SK_UEFN_Mannequin`, `ABP_FP_Copy`, `CtrlRig_FPWarp` | Epic Games, free sample (Fab / Epic launcher) | Epic content, **UE-only**: commercial use and modification allowed in Unreal Engine products; do not use in other engines or redistribute the source assets outside UE projects (keep the repository private) | Parkour, slide, landing animations |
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
