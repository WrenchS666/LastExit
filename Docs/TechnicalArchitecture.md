# Technical Architecture

Engine: **Unreal Engine 5.8.2** (launcher build at `Documents/UE_5.8`). Language: C++ core, Blueprint-exposed.
Runtime module `LastExit` (`Source/LastExit`) and editor module `LastExitEditor` (`Source/LastExitEditor`: Blueprint
graph tools and PIE settings for the editor scripts). No third-party code plugins. Engine plugins enabled: the Game
Animation Sample set (`PoseSearch`, `Chooser`, `AnimationWarping`, `AnimationLocomotionLibrary`, `IKRig`,
`CurveExpression`, `DrawDebugLibrary`, `AnimationLayering`, `MovieSceneAnimMixer`, `BlendStack`, `Mover`),
`MotionWarping`, `PythonScriptPlugin`, `EditorScriptingUtilities`, `ModelingToolsEditorMode`. Module dependencies:
`AIModule`, `GameplayTasks`, `NavigationSystem`, `GameplayTags`, `MotionWarping`, `PoseSearch`, `Chooser`, `IKRig`,
`AnimGraphRuntime`. The Gameplay Ability System is no longer used. Enhanced Input is engine-default.

## Source layout
```
Source/LastExit/
  Core/      LETypes (enums, traversal data, log), LEGameMode (spawns the horde director), LEGameState,
             LEPlayerState, LEPlayerController, LETeamSpawnPoint, LEGameInstance
  Animation/ LEGASPBridge (reflection helpers for GASP's Blueprint structs/enums), LERetargetAnimInstance
             (native runtime retarget onto the visible body), LETraversalWarping (warp windows)
  Player/    LECharacter (GASP driver + visible body, noise, downed), LEBodycamComponent, LEVitalsComponent
  Movement/  LECharacterMovementComponent, LEParkourComponent (scan + GASP traversal chooser), LETraversalRootMotion
  AI/        LEZombieCharacter, LEZombieAnimInstance (+ LEAnimNode_HitFlinch, LEZombieClipDrift.h generated root paths), LEZombieAIController, LEHordeDirector,
             LEZombieSpawnZone, LEZombieSubsystem (registry, client visual LOD, perf sampling), LEZombieTypes
Source/LastExitEditor/  LEGraphTools (implement a Blueprint interface with variables, compile, PIE settings)
  Match/     LEExtractionZone
  UI/        LEHUD (canvas, asset-free)
Tools/build_graybox.py        editor-Python city level + lens material generator
Tools/build_movement_gym.py   editor-Python movement test map
Tools/setup_parkour_animation.py  editor-Python: compatible skeletons, root-motion settings, AM_LE_* montages, report
Tools/inspect_env_pack.py     editor-Python: read-only report of an environment pack (Saved/LE_EnvReport.txt)
Tools/build_postapo_city.py   editor-Python: L_City_PostApo, triplanar materials, pack collision fixes (Environment.md)
Tools/migrate_gasp.py         editor-Python (run in a GASP 5.8 project): migrates the sample's animation system
Tools/setup_gasp_character.py editor-Python: ABP_LE_GASP (child of the GASP ABP) + BP_LE_Character interface variables
Tools/import_mixamo.py        editor-Python: Mixamo zombie/player meshes, animations, IK rig + retargeter
Tools/run_gasp_net_test.py, run_zombie_test.py, run_chooser_sweep.py   scripted PIE tests
Tools/place_zombie_zones.py     editor-Python: zombie population zones from the generated city
Tools/optimize_zombie_assets.py editor-Python: zombie mesh LODs, material / Nanite report
Tools/run_zombie_city_test.py   scripted 2-player PIE test in L_City_PostApo (population, nav, perception, hits, load)
Tools/run_zombie_perf.py        standalone server + client processes, le.Zombies.PerfRun load stages
```

## Responsibilities
| Class | Responsibility | Authority |
|---|---|---|
| `ALEGameMode` | Teams, spawn selection, match phase machine, victory, team-message routing | server only |
| `ALEGameState` | Replicated phase, phase end time, winner, team count, extraction zone ref | server writes |
| `ALEPlayerState` | Team id, life state (Alive / Downed), extracted flag, approximate location | server writes |
| `ALEPlayerController` | Teammate queries (client), team message RPCs | owner |
| `ALECharacter` | Input, GASP property bridge, components (bodycam, parkour, vitals, motion warping), noise for AI, downed state, test driver | server-authoritative movement |
| `ULEVitalsComponent` | Health, stamina (sprint drain/regen), fall damage | server writes, replicated |
| `ALEZombieCharacter` / `ALEZombieAIController` / `ALEHordeDirector` / `ALEZombieSpawnZone` | Zombies, their perception and state machine, zone population and streaming, LOD | server only (clients see replicated state) |
| `ULEZombieSubsystem` | per-world zombie registry, client visual LOD (shadows, draw distance), performance sampling | every machine |
| `ULECharacterMovementComponent` | Sprint/crouch/slide simulation, montage-traversal state, client-move synchronisation | predicted + server-validated |
| `ULEParkourComponent` | Obstacle scan, traversal events, server re-validation | owner + server |
| `ALEExtractionZone` | Extraction rules, helicopter state | server decides, clients animate |
| `ALEHUD` | Prototype UI | local |

## Design rules followed
* **Event-driven over Tick**: game mode uses a 0.5 s timer, the extraction zone a 0.25 s timer; the parkour component
  and game state never tick. The character ticks only for the locomotion play-rate fix and the (non-shipping) test
  driver; the bodycam ticks on the local player only.
* **GASP for animation, CMC for physics**: GASP's motion matching and traversal chooser decide the animation; the
  movement component simulates and predicts. Traversal is montage root motion + motion warping, never a teleport.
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
