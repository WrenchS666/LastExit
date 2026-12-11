# Movement System (GAS parkour)

Code: `Source/LastExit/Abilities/`, `Source/LastExit/Movement/`, `Source/LastExit/Animation/`, `Source/LastExit/Player/`.

Every movement action is a **Gameplay Ability** (Gameplay Ability System, C++). The abilities own the rules (who may
start what, what cancels what, costs, montages, motion warping); the **character movement component** owns the
physics and the network prediction (saved moves, corrections). Abilities never teleport the character: traversal is
montage root motion warped onto the measured obstacle, slide/sprint/crouch are movement-component states carried in
saved moves.

## Ability system layout
| Piece | Where | Notes |
|---|---|---|
| `ULEAbilitySystemComponent` | on `ALEPlayerState` (survives respawn), owner/avatar = player state / character | replication mode *Mixed*, player state net update 100 Hz |
| `ULEAttributeSet` | player state | Health / MaxHealth (everyone), Stamina / MaxStamina (owner only), clamped |
| Gameplay effects (C++) | `LEGameplayEffects` | `GE_StaminaRegen` (+3 every 0.25 s), `GE_StaminaCost` (SetByCaller.Stamina), `GE_FallDamage` (SetByCaller.Damage) |
| Native tags | `LEGameplayTags` | `Ability.Movement.*`, `State.Movement.*` (Sprinting, Sliding, Crouching, Traversing, Landing, Recovering…), `Event.Traversal.*`, `Event.Movement.LandingImpact` |
| Default grants | `ALECharacter::DefaultAbilities`, granted once on the server | input IDs: Jump 1, Sprint 2, Crouch 3 |

Input goes to the ASC (`AbilityLocalInputPressed/Released`). **Space** first asks the parkour component for a traversal
(`TryTraversal`); only if there is none does the Jump ability run.

## Abilities
| Ability | Trigger | Rules |
|---|---|---|
| `GA_Sprint` | Shift (held) | Stamina cost 22/s (server timer), ends on release or low stamina; blocked while Sliding / Traversing / Recovering; cancels Crouch |
| `GA_Jump` | Space when no traversal | ends on landing |
| `GA_Crouch` | Ctrl/C (held) | cancels Sprint; on release re-enables Sprint if Shift is still held |
| `GA_Slide` | Ctrl/C while running ≥ 550 cm/s | sets the slide flag (saved-move flag `FLAG_Custom_1`); `PhysSlide` runs on client and server; Enter → Loop → Exit montages; ends when the movement leaves the slide or the key is released, then hands over to Crouch or Sprint |
| `GA_LowVault`, `GA_Vault`, `GA_HighVault` | `Event.Traversal.*` from the parkour scan | hurdle montages, end in Falling |
| `GA_Mantle`, `GA_Climb` | `Event.Traversal.*` | mantle 1 m / climb-up 2.5 m montages, end Walking |
| `GA_Landing` | `Event.Movement.LandingImpact` ≥ 450 cm/s | light/heavy landing montage, heavy adds `State.Movement.Landing` |
| `GA_FallRecovery` | landing ≥ 1300 cm/s | roll / stumble, cancels Sprint and Slide; fall damage applied on the server (`GE_FallDamage`) |

Traversal abilities are **LocalPredicted**: the client starts at once; the server re-validates.

## Obstacle detection (`ULEParkourComponent::ScanForTraversal`)
Capsule sweep forward → wall facing check → top trace for a walkable top → depth probes (tallest point crossed,
back ledge, floor behind) → room-to-land and capsule-clearance tests along the path. The top trace starts at the top
of the traversal band and steps down 15 cm at a time until its start is outside any geometry, so it finds a window
sill under a lintel (or a ledge under a beam) whatever part of the opening the sweep hit first. (The earlier version
traced up from the sweep's impact point; when that point was inside the sill or the lintel of a merged building mesh,
windows could not be vaulted.) It measures
obstacle **height, depth, front ledge, back ledge, landing floor, collisions behind the obstacle, and free space**.

| Height above feet | Depth | Result |
|---|---|---|
| < 45 | – | none (step / jump) |
| 45 – 95 | ≤ 110 and clear landing | **LowVault** |
| 95 – 125 | ≤ 110 and clear landing | **Vault** |
| 125 – 160 | ≤ 110 and clear landing | **HighVault** |
| 45 – 210 | deeper, or no landing | **Mantle** |
| 210 – 320 | tagged `Climbable` | **Climb** |
| any | tagged `NoParkour` | none |

## Animation and motion warping
* Montages come from Epic's **Game Animation Sample** (GASP, UE-only licence, see ThirdPartyAssets.md), referenced by
  `ULETraversalAnimSet` (C++ defaults, preloaded). Vault and HighVault use the *Hurdle* montages: GASP's *Vault*
  montages end in a 5–12 m drop and do not fit a street-level vault.
* Warp targets `FrontLedge`, `BackLedge`, `BackFloor` are set from the scan (rotation faces into the wall).
  `SK_Mannequin` has no `attach` bone, so `LETraversalWarping::MakeGameWarpTarget` pre-applies the root offset that the
  engine would otherwise take from that bone.
* Start time is **distance-matched** (`ComputeStartTime`, 24 samples) so a running approach does not replay the
  run-up; the exit time comes from the montage data (`ComputeExitTime`).
* During a traversal the character is in Flying mode, ignores only the obstacle it is crossing, and moves by root
  motion — there is no parallel scripted movement (no double movement).
* Landing / slide / fall-recovery sequences have root motion disabled (`Tools/setup_parkour_animation.py`); their
  montages are `AM_LE_*` in `/Game/LastExit/Animation/Montages`.

## Network model
* **Sprint / crouch / slide**: flags in saved moves; the server re-simulates them (no speed hacks).
* **Traversal**: client predicts; server re-scans with `ServerExtraReach` 120 cm and accepts the same family
  (vault types are interchangeable) with the front ledge within 60 cm, otherwise it cancels and the client is rolled
  back by normal movement correction (`le.Test.FakeTraversal` proves it).
* **Synchronising the montage with the move stream** (`ULECharacterMovementComponent`):
  * the server starts its copy on the first client move made with the traversal running
    (`SetPendingServerTraversal`), and ends it **after the move** on which the client left it (`MoveAutonomous`);
  * during the traversal the server accepts the client's position only while it lies within
    `TraversalPathTolerance` (200 cm) of the validated start→end path — anything else is corrected;
  * at the end both sides hand back the same exit velocity (`TraversalExitSpeedVault/Climb`) and disable the rest of
    the montage's root motion, then the server settles sub-35 cm differences for 0.3 s;
  * if the client's EndAbility arrives before its moves, the server keeps trusting the path until the moves catch up
    (max 0.75 s).

## Bodycam
Head-bone follow during traversal (weight 0.75) and landing (0.45), clamped to 55 cm; sphere sweep (r 10) on the
camera channel stops the camera entering walls; slide lowers the view 8 cm extra. Comfort slider scales all motion.

## Testing tools (cheat console commands, PIE only)
`le.Test.AutoRun 0/1/2` (run / run+sprint), `le.Test.Target 0/1/2` (all / host / clients), `le.Test.Face <yaw> [pitch]`,
`le.Test.Press <Jump|Sprint|Crouch> [hold]`, `le.Test.Slide <yaw> [run] [hold]`, `le.Test.Launch <up> [fwd]`,
`le.Test.FakeTraversal`, `le.Test.Report`; debug `le.AbilityDebug 1`, `le.NetDebug 1`, `le.ParkourDebug 1`.
`Tools/run_interior_net_test.py` chains these into a repeatable PIE test on the city map (run it with `py` from the
editor's Output Log; it needs the 2-player listen-server PIE settings).

## Test results (2-player listen server in PIE, `NetEmulation.PktLag 120`)
| Test | Result |
|---|---|
| Client lane run: LowVault 90 cm, Mantle car, Mantle 180 cm block, Climb 290 cm wall, LowVault through window | all accepted, **0 corrections**, final positions identical on client and server |
| Host + client lanes at the same time | both complete, 0 corrections |
| Reverse run (window from behind, wall climbed from the back side) | accepted, 0 corrections |
| Fake Mantle request (`le.Test.FakeTraversal`) | server rejects, cancels, client rolled back |
| Sprint 1 s → slide (host and client) | slide 0.7 s from 820 → 195 cm/s, identical on both, 0 corrections |
| Server launch 950 / 1500 cm/s | heavy landing / fall recovery (roll), 28 fall damage replicated; corrections only from the server-side launch itself |
| Full rebuild | `Result: Succeeded`, no compiler warnings |
| City interiors (`Tools/run_interior_net_test.py`, `L_City_PostApo`): doors, both stair layouts, 3 window vaults, 1 street vault | all accepted, 0 movement corrections in the final run (one 45 cm correction at a vault exit with a short drop in the run before) |

## Known limitations
* Animations are third-person GASP mocap on the UE mannequin; there are **no first-person arm animations** and no
  dedicated wall-climb loop, ladder, ledge shimmy, wall-run or crouched window vault.
* The light landing / fall-recovery set is limited to GASP's land, roll and stumble clips.
* The slide is short (≈0.7 s on flat ground); tune `SlideFriction` / `SlideBrakingDeceleration`.
* PIE at ~12 fps (two windows on this machine) was the test condition; no packaged or two-machine test yet.
* Sprint locomotion play rate uses an estimated run speed (`LocomotionRunAnimSpeed` 500) because the blend space has
  no speed axis.
