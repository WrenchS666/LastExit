# Multiplayer Architecture

Model: **server-authoritative**, listen server first (`ServerDefaultMap = L_Grayhollow`), designed so a dedicated
server needs no gameplay changes.

## What replicates
| Data | Owner | Replication | Notes |
|---|---|---|---|
| Match phase, phase end time, winner, num teams, zone ref | `ALEGameState` | all clients | `OnRep_MatchPhase` → `OnMatchPhaseChanged` |
| Team id, life state, extracted, approx location | `ALEPlayerState` | all clients | approx location updated at 2 Hz by the server |
| Movement (walk/sprint/crouch/slide/traversal) | `ULECharacterMovementComponent` | CMC prediction + correction | sprint `FLAG_Custom_0`, slide `FLAG_Custom_1` |
| GASP animation inputs | `ALECharacter` | from replicated movement (+ `p.EnableCharacterAccelerationReplication=1`) | every machine runs the GASP Anim Blueprint locally from the same movement data |
| Health / Stamina | `ULEVitalsComponent` | all clients | changed only on the server (sprint drain, fall damage, zombie hits) |
| Zombies: movement, type + variant seed (initial only), death state (1 byte), idle pose, last hit reaction (4 bytes: serial, direction, flags incl. body part / upper body / knockdown, variant), current attack (3 bytes: serial, index, cancelled) | `ALEZombieCharacter` | clients within 130 m | health stays on the server; hit reactions and attacks are replicated state (every client plays each one, late joiners do not replay); scream / alert are unreliable multicasts; knockdown and heavy-hit travel move the capsule on the server (replicated movement); net update 20 / 10 / 5 / 2 Hz by LOD; idle motionless zombies are network dormant; AI runs on the server only |
| Motion-warp targets | `UMotionWarpingComponent` | replicated | other players see the same warped traversal |
| Last traversal (type, GASP montage, start time, ledge points, counter) | `ULEParkourComponent` | `COND_SkipOwner` | simulated proxies play the same warped montage |
| Helicopter state, calling team, arrival time | `ALEExtractionZone` | always relevant | descent animated locally |

## RPCs
| RPC | Direction | Validation |
|---|---|---|
| `ULEParkourComponent::Server_RequestTraversal` (scan data, GASP montage, start time) | owner → server | server re-scans (+120 cm reach); same family, front ledge within 60 cm; montage must be a root-motion montage from the GASP traversal folder; else rejected + corrected |
| `ALEPlayerController::Server_SendTeamMessage` | owner → server | length clamp 200, routed only to same team; in the lobby to everybody |
| `ALEPlayerController::Server_JoinTeam / Server_SetReady` | owner → server | only in the lobby, squad must have a free place |
| `ALEPlayerController::Server_ToggleStart / Server_Kick` | owner → server | accepted only from the host's own controller |
| `ALEPlayerController::Client_ReceiveTeamMessage` | server → teammates | – |

## Server-only decisions
Team assignment, spawn choice, phase transitions, extraction calls/aborts/victory, login cap
(`PreLogin` rejects when `NumPlayers ≥ NumTeams × PlayersPerTeam`).

## Predicted traversal and the move stream
The traversal RPC and the movement RPCs arrive separately. The server therefore starts its copy of a client's traversal on
the first client move made with it running, trusts the client's position only along the validated path, and ends the
traversal after the move on which the client left it, with the same exit velocity on both sides. Measured with
`NetEmulation.PktLag 120`: a full lane (vault, 2 mantles, climb, window vault) with **0 corrections**; a forged
traversal request is rejected and corrected. Details: MovementSystem.md.

## Testing (listen server)
* **In editor**: Play ▸ Number of Players = 2, Net Mode = *Play As Listen Server*. Each window is a different
  team (balanced assignment) and spawns at its team corner.
* **Two machines / packaged**: main menu, HOST MATCH on one, JOIN MATCH on the other (Interface.md).
* **Whole menu flow with two games in one editor**: `Tools/run_menu_test.py`.
* Lag: `NetEmulation.PktLag 120` in the console. Repeatable runs: `le.Test.*` commands (MovementSystem.md).

## Known gaps
* Approximate location is replicated to everyone (not just teammates). A per-team replication condition or
  the Replication Graph is planned before public tests.

## Lessons from the first match over Steam (24 Dec 2026)
* `SteamSocketsNetDriver` does not inherit the `IpNetDriver` rates: unset it means 15 KB/s per player, `RelevantTimeout` 0 and
  `SpawnPrioritySeconds` 0. `DefaultEngine.ini` sets them now ("Client netspeed is ..." in the host's log shows the result).
* Never keep a loaded asset or Blueprint struct in a plain `static` pointer: it is collected on the way to the next map
  (crash in `EvaluateTraversalChooser` on the first jump of the second match). Hold it in a `UPROPERTY`.
