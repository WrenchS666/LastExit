# Movement System

Code: `Source/LastExit/Movement/` and `Source/LastExit/Player/`.

## Components
| Class | Role | Runs on |
|---|---|---|
| `ULECharacterMovementComponent` | Sprint, slide, landing recovery, traversal execution (root motion) | owner (predicted), server (authoritative), sim proxies (replicated result) |
| `ULEParkourComponent` | Obstacle scan, traversal request/validation RPC, replicated event for animation | owner + server; sim proxies get `OnParkourAction` |
| `ULEBodycamComponent` | Camera feel only | local player only |
| `ALECharacter` | Input → movement calls; hooks camera feedback | all |

## Network model
* **Sprint** is stored in saved moves (`FLAG_Custom_0`). The server re-simulates it, so speed hacks are impossible and
  there is no rubber-banding when sprinting.
* **Slide** is a custom movement mode entered *inside the move simulation* (crouch + horizontal speed ≥
  `SlideEnterMinSpeed`), so client and server agree without an extra RPC.
* **Vault / mantle / climb**: the owning client scans and immediately starts the move (prediction). It sends the
  scan result to the server, which **re-scans** and accepts only if its own result has the same type and an end
  point within `ServerValidationTolerance` (60 cm). The move itself is an engine `FRootMotionSource_MoveToForce`
  with a runtime path-offset curve, which the character movement component predicts and reconciles. A rejected
  request is simply corrected by normal movement reconciliation.
* **Hard landing**: computed in `ProcessLanded` inside the simulation; speed penalty is deterministic on both sides.

## Traversal rules (cm, all configurable on `ULEParkourComponent`)
| Obstacle height above feet | Depth | Action |
|---|---|---|
| < 45 | – | none (step up / jump) |
| 45 – 125 | top ends within 200 and ground beyond; parts may rise to 185 (car cabin) — the path clears the tallest point | **Vault** (over and past, keeps momentum) |
| 45 – 210 | otherwise | **Mantle** (onto top) |
| 210 – 320 | surface or actor tagged `Climbable` | **Climb** (slower mantle) |
| any | actor tagged `NoParkour` | none |

Scan: tall capsule sweep forward (`ReachDistance` 85) → facing check (wall normal within ~60°) → down-trace 15 cm
behind the face for a walkable top → depth probes every 15 cm for vaults (tracking the tallest point crossed) → up to three landing spots tried for mantles → capsule-clearance overlap tests at the
rise, cross and end points. No teleporting: the capsule is swept along the path, collisions stop it.

Path shapes: rise straight up near the wall, then cross; vault adds a crossing point above the far edge and then
drops (ends in Falling so the landing is physical).

Triggers: pressing **Jump** in front of a valid obstacle (also mid-air → ledge catch), or simply **sprinting into it**
(`bAutoTraverseWhenSprinting`, scans at most every 0.2 s when movement is blocked). Otherwise a normal jump.

The move is a custom root-motion source, `FLERootMotionSource_Traversal` (waypoint polyline: start → rise → [cross] →
end). It is plain data with its own `NetSerialize`, so it replicates with the character's root-motion state.

## Debugging and verification
* Console: `le.ParkourDebug 1` draws every scan and logs the result and the reason for any rejection, tagged
  `[Client]` / `[Server]`.
* `L_MovementGym` (built by `Tools/build_movement_gym.py`): one lane per team with barricade, car, 180 cm block,
  290 cm climbable wall, window and a 400 cm blocked wall.
* Verified on 2-player listen server (client lane): barricade → Vault, car → Mantle onto the roof, block → Mantle,
  climbable wall → Climb, 400 cm wall → rejected ("no walkable top surface"); the server re-scanned and accepted every
  client request.

## Tunables (defaults)
Walk 420, sprint 720 (forward ±60°), crouch 220, jump Z 520, air control 0.35.
Slide: enter ≥ 550, exit < 250, impulse 250, friction 0.8, braking 400, slope gravity 4000, cooldown 0.6 s.
Hard landing: ≥ 900 cm/s impact → 35 % speed for 0.5–1.5 s (scales with impact).
Traversal timing: vault 0.55 s; mantle 0.55 s + 0.3 s/m; climb ×1.6.

## Animation hooks
* `ULEParkourComponent::OnParkourAction(Type, Height)` fires on every machine → play vault/mantle montages.
* `ULECharacterMovementComponent::OnHardLanding(Speed)` → landing camera/anim/sound.
* Movement state queries (`IsSprinting`, `IsSliding`, `IsTraversing`, `GetActiveTraversalType`) are BlueprintPure
  for animation blueprints. The body currently uses Epic's `ABP_Unarmed` (locomotion + jump/fall).

## Level-design contract
Sill 90 (vault), parapet 100 (vault), shop sill 60, dumpster 130 / car 110 (mantle), fire-escape step 200 (mantle),
window opening 220 tall (fits the standing capsule), storey 400 (needs stairs, a fire escape or a climb mark).

## Known limitations / next steps
* Window traversal needs openings ≥ 220 cm tall; crouched traversal through small windows is not implemented.
* No wall-run, ladder or ledge-shimmy yet (roadmap Phase 7).
* Traversal animations: no first-person arm animations yet; camera jolt only.
