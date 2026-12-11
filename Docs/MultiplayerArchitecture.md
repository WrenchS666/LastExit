# Multiplayer Architecture

Model: **server-authoritative**, listen server first (`ServerDefaultMap = L_City_Graybox`), designed so a dedicated
server needs no gameplay changes.

## What replicates
| Data | Owner | Replication | Notes |
|---|---|---|---|
| Match phase, phase end time, winner, num teams, zone ref | `ALEGameState` | all clients | `OnRep_MatchPhase` → `OnMatchPhaseChanged` |
| Team id, life state, extracted, approx location | `ALEPlayerState` | all clients | approx location updated at 2 Hz by the server |
| Movement (walk/sprint/slide/traversal) | `ULECharacterMovementComponent` | CMC prediction + correction | sprint in saved-move flags |
| Last traversal (type, height, counter) | `ULEParkourComponent` | `COND_SkipOwner` | animation trigger for others |
| Helicopter state, calling team, arrival time | `ALEExtractionZone` | always relevant | descent animated locally |

## RPCs
| RPC | Direction | Validation |
|---|---|---|
| `ULEParkourComponent::Server_RequestTraversal` | owner → server | server re-scans; type + end-point tolerance |
| `ALEPlayerController::Server_SendTeamMessage` | owner → server | length clamp 200, routed only to same team |
| `ALEPlayerController::Client_ReceiveTeamMessage` | server → teammates | – |

## Server-only decisions
Team assignment, spawn choice, phase transitions, extraction calls/aborts/victory, login cap
(`PreLogin` rejects when `NumPlayers ≥ NumTeams × PlayersPerTeam`).

## Testing (listen server)
* **In editor**: Play ▸ Number of Players = 2, Net Mode = *Play As Listen Server*. Each window is a different
  team (balanced assignment) and spawns at its team corner.
* **Two machines / packaged**: host runs `open L_City_Graybox?listen`; client runs `open <host-ip>`.

## Known gaps
* Approximate location is replicated to everyone (not just teammates). A per-team replication condition or
  the Replication Graph is planned before public tests.
* No online subsystem / sessions yet (direct IP only).
