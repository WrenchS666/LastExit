# Technical Architecture

Engine: **Unreal Engine 5.8.2** (launcher build at `Documents/UE_5.8`). Language: C++ core, Blueprint-exposed.
Single runtime module `LastExit` (`Source/LastExit`). No third-party code plugins. Engine plugins enabled:
`GameplayAbilities` and `MotionWarping` (runtime), `PythonScriptPlugin`, `EditorScriptingUtilities`,
`ModelingToolsEditorMode` (editor-only). Module dependencies add `GameplayAbilities`, `GameplayTags`,
`GameplayTasks`, `MotionWarping`. Enhanced Input is engine-default.

## Source layout
```
Source/LastExit/
  Core/      LETypes (enums, traversal data, log), LEGameMode, LEGameState, LEPlayerState (owns the ASC),
             LEPlayerController, LETeamSpawnPoint, LEGameInstance (InitGlobalData)
  Abilities/ Core/      LEAbilitySystemComponent, LEAttributeSet, LEGameplayEffects, LEGameplayTags,
                        LEGameplayAbility (base), LETraversalTargetData (net-serialized event payload)
             Movement/  GA_Sprint, GA_Jump, GA_Crouch, GA_Slide (LEMovementAbilities),
                        GA_Landing, GA_FallRecovery (LELandingAbilities)
             Traversal/ GA_LowVault, GA_Vault, GA_HighVault, GA_Mantle, GA_Climb (LETraversalAbilities)
  Animation/ LETraversalAnimSet (montage table), LETraversalWarping (warp windows, distance matching)
  Player/    LECharacter, LEBodycamComponent
  Movement/  LECharacterMovementComponent, LEParkourComponent, LETraversalRootMotion (fallback only)
  Match/     LEExtractionZone
  UI/        LEHUD (canvas, asset-free)
Tools/build_graybox.py        editor-Python city level + lens material generator
Tools/build_movement_gym.py   editor-Python movement test map
Tools/setup_parkour_animation.py  editor-Python: compatible skeletons, root-motion settings, AM_LE_* montages, report
Tools/inspect_env_pack.py     editor-Python: read-only report of an environment pack (Saved/LE_EnvReport.txt)
Tools/build_postapo_city.py   editor-Python: L_City_PostApo, triplanar materials, pack collision fixes (Environment.md)
```

## Responsibilities
| Class | Responsibility | Authority |
|---|---|---|
| `ALEGameMode` | Teams, spawn selection, match phase machine, victory, team-message routing | server only |
| `ALEGameState` | Replicated phase, phase end time, winner, team count, extraction zone ref | server writes |
| `ALEPlayerState` | Team id, life state, extracted flag, approximate location, ability system + attributes | server writes |
| `ALEPlayerController` | Teammate queries (client), team message RPCs | owner |
| `ALECharacter` | Input → ability system, components (bodycam, parkour, motion warping), ability grants, test driver | server-authoritative movement |
| `ULECharacterMovementComponent` | Sprint/crouch/slide simulation, montage-traversal state, client-move synchronisation | predicted + server-validated |
| `ULEParkourComponent` | Obstacle scan, traversal events, server re-validation | owner + server |
| Gameplay abilities | Movement rules: activation, blocking/cancel tags, costs, montages, warp targets | LocalPredicted |
| `ALEExtractionZone` | Extraction rules, helicopter state | server decides, clients animate |
| `ALEHUD` | Prototype UI | local |

## Design rules followed
* **Event-driven over Tick**: game mode uses a 0.5 s timer, the extraction zone a 0.25 s timer; the parkour component
  and game state never tick. The character ticks only for the locomotion play-rate fix and the (non-shipping) test
  driver; the bodycam ticks on the local player only.
* **GAS for rules, CMC for physics**: abilities decide *whether* and *how* a move happens; the movement component
  performs it inside the predicted simulation. Traversal is montage root motion + motion warping, never a teleport.
* **Cosmetics separated from simulation**: camera effects are additive view offsets on the local player only.
* **Data from config**: match values are `Config` properties (`DefaultGame.ini`), all gameplay numbers are
  `EditAnywhere` so Blueprint children can tune them.
* **Soft references** for content (body mesh, anim BP, lens material) so missing assets never break loading.
* **Input without assets**: default Enhanced Input actions/mapping are created at runtime; assign assets on a
  Blueprint child to override.

## Default controls
WASD move · Mouse look · Space jump / vault / mantle · Left Shift sprint · Left Ctrl or C crouch (slide when fast)
· `~` console → `TeamSay hello`.

## Content used
Epic template content copied from the engine's template resources (licensed for use in Unreal Engine projects):
`/Game/Characters/Mannequins` (body mesh, `ABP_Unarmed`, locomotion anims) and `/Game/LevelPrototyping`
(grid materials). Traversal, slide and landing animations: 42 assets migrated from Epic's Game Animation Sample
(see ThirdPartyAssets.md); project montages in `/Game/LastExit/Animation/Montages`. Generated: `/Game/LastExit/Maps/L_City_Graybox`, `/Game/LastExit/Maps/L_MovementGym`,
`/Game/LastExit/PostProcess/M_BodycamLens`.

## Build notes
* Header changes need a full editor rebuild (close the editor, reopen the `.uproject`, accept *Rebuild*). Live Coding
  (Ctrl+Alt+F11) is fine for `.cpp`-only edits, but changed `UPROPERTY` defaults do not reach existing components.

## Future: dedicated servers
`Source/LastExitServer.Target.cs` exists. Building it requires a source-built engine. Nothing in game code assumes a
local player on the server (HUD/bodycam are guarded by `IsLocallyControlled`).
