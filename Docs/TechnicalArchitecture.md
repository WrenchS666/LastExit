# Technical Architecture

Engine: **Unreal Engine 5.8.2** (launcher build at `Documents/UE_5.8`). Language: C++ core, Blueprint-exposed.
Single runtime module `LastExit` (`Source/LastExit`). No third-party plugins; engine plugins enabled:
`PythonScriptPlugin`, `EditorScriptingUtilities`, `ModelingToolsEditorMode` (all editor-only). Enhanced Input is
engine-default.

## Source layout
```
Source/LastExit/
  Core/      LETypes (enums, traversal data, log), LEGameMode, LEGameState, LEPlayerState,
             LEPlayerController, LETeamSpawnPoint
  Player/    LECharacter, LEBodycamComponent
  Movement/  LECharacterMovementComponent, LEParkourComponent, LETraversalRootMotion
  Match/     LEExtractionZone
  UI/        LEHUD (canvas, asset-free)
Tools/build_graybox.py        editor-Python city level + lens material generator
Tools/build_movement_gym.py   editor-Python movement test map
```

## Responsibilities
| Class | Responsibility | Authority |
|---|---|---|
| `ALEGameMode` | Teams, spawn selection, match phase machine, victory, team-message routing | server only |
| `ALEGameState` | Replicated phase, phase end time, winner, team count, extraction zone ref | server writes |
| `ALEPlayerState` | Team id, life state, extracted flag, approximate location | server writes |
| `ALEPlayerController` | Teammate queries (client), team message RPCs | owner |
| `ALECharacter` | Input, components, team interface | server-authoritative movement |
| `ALEExtractionZone` | Extraction rules, helicopter state | server decides, clients animate |
| `ALEHUD` | Prototype UI | local |

## Design rules followed
* **Event-driven over Tick**: game mode uses a 0.5 s timer, the extraction zone a 0.25 s timer; the character,
  parkour component and game state never tick. Only the bodycam (local player) and the helicopter descent
  (while arriving) tick.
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
(grid materials). Generated: `/Game/LastExit/Maps/L_City_Graybox`, `/Game/LastExit/Maps/L_MovementGym`,
`/Game/LastExit/PostProcess/M_BodycamLens`.

## Build notes
* Header changes need a full editor rebuild (close the editor, reopen the `.uproject`, accept *Rebuild*). Live Coding
  (Ctrl+Alt+F11) is fine for `.cpp`-only edits, but changed `UPROPERTY` defaults do not reach existing components.

## Future: dedicated servers
`Source/LastExitServer.Target.cs` exists. Building it requires a source-built engine. Nothing in game code assumes a
local player on the server (HUD/bodycam are guarded by `IsLocallyControlled`).
