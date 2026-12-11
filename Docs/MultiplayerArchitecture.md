# Multiplayer Architecture

Model: **server-authoritative**, listen server first (`ServerDefaultMap = L_City_Graybox`), designed so a dedicated
server needs no gameplay changes.

## What replicates
| Data | Owner | Replication | Notes |
|---|---|---|---|
| Match phase, phase end time, winner, num teams, zone ref | `ALEGameState` | all clients | `OnRep_MatchPhase` → `OnMatchPhaseChanged` |
| Team id, life state, extracted, approx location | `ALEPlayerState` | all clients | approx location updated at 2 Hz by the server |
| Movement (walk/sprint/crouch/slide/traversal) | `ULECharacterMovementComponent` | CMC prediction + correction | sprint `FLAG_Custom_0`, slide `FLAG_Custom_1` |
| Abilities, tags, montages | `ULEAbilitySystemComponent` on the player state | Mixed mode | LocalPredicted movement abilities; montages replicate to other players |
| Health, MaxHealth / Stamina, MaxStamina | `ULEAttributeSet` | all / owner only | changed only by gameplay effects on the server |
| Motion-warp targets | `UMotionWarpingComponent` | replicated | other players see the same warped traversal |
| Last traversal (type, height, counter) | `ULEParkourComponent` | `COND_SkipOwner` | legacy animation trigger |
| Helicopter state, calling team, arrival time | `ALEExtractionZone` | always relevant | descent animated locally |

## RPCs
| RPC | Direction | Validation |
|---|---|---|
| Traversal ability activation (GAS event with `FLETraversalTargetData`) | owner → server | server re-scans (+120 cm reach); same family, front ledge within 60 cm; else cancel + rollback |
| `ULEParkourComponent::Server_RequestTraversal` | owner → server | legacy path when no ability system is present |
| `ALEPlayerController::Server_SendTeamMessage` | owner → server | length clamp 200, routed only to same team |
| `ALEPlayerController::Client_ReceiveTeamMessage` | server → teammates | – |

## Server-only decisions
Team assignment, spawn choice, phase transitions, extraction calls/aborts/victory, login cap
(`PreLogin` rejects when `NumPlayers ≥ NumTeams × PlayersPerTeam`).

## Predicted traversal and the move stream
The ability RPC and the movement RPCs arrive separately. The server therefore starts its copy of a client's traversal on
the first client move made with it running, trusts the client's position only along the validated path, and ends the
traversal after the move on which the client left it, with the same exit velocity on both sides. Measured with
`NetEmulation.PktLag 120`: a full lane (vault, 2 mantles, climb, window vault) with **0 corrections**; a forged
traversal request is rejected and corrected. Details: MovementSystem.md.

## Testing (listen server)
* **In editor**: Play ▸ Number of Players = 2, Net Mode = *Play As Listen Server*. Each window is a different
  team (balanced assignment) and spawns at its team corner.
* **Two machines / packaged**: host runs `open L_City_Graybox?listen`; client runs `open <host-ip>`.
* Lag: `NetEmulation.PktLag 120` in the console. Repeatable runs: `le.Test.*` commands (MovementSystem.md).

## Known gaps
* Approximate location is replicated to everyone (not just teammates). A per-team replication condition or
  the Replication Graph is planned before public tests.
* No online subsystem / sessions yet (direct IP only).
