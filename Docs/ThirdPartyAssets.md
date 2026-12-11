# Third-party assets and licences

| Asset | Source | Licence | Used for |
|---|---|---|---|
| Mannequins (Manny/Quinn), `ABP_Unarmed`, locomotion anims | UE 5.8 template resources (`Templates/TemplateResources/High/Characters`) | Unreal Engine EULA — usable in UE projects; do not redistribute outside UE projects | Third-person body |
| LevelPrototyping meshes/materials | UE 5.8 template resources (`.../LevelPrototyping`) | Unreal Engine EULA | Graybox materials |
| Engine BasicShapes | Engine content | Unreal Engine EULA | Graybox geometry |
| Game Animation Sample (GASP), 42 assets: traversal Hurdle/Vault/Mantle/Climb montages and sequences, slide and jump/land sequences, `SK_UEFN_Mannequin`, `ABP_FP_Copy`, `CtrlRig_FPWarp` | Epic Games, free sample (Fab / Epic launcher) | Epic content, **UE-only**: commercial use and modification allowed in Unreal Engine products; do not use in other engines or redistribute the source assets outside UE projects (keep the repository private) | Parkour, slide, landing animations |
| JustBStudios `PostApo` pack + `BP_Rope`, `BP_Spline`, `BP_RandomisedSpline` (`Content/JustBStudios`) | Added to the project by the owner | **Not yet verified** — to be checked before use (Phase 2 environment pass) | Not used yet |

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
