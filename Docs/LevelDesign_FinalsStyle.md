# Level design and traversal: THE FINALS as the reference

LAST EXIT takes its traversal and level design language from Embark's THE FINALS (UE5) and keeps its own bodycam
realism, zombies and extraction loop. Nothing is copied: no maps, names, assets or layouts, only design rules and
mechanics. Destruction is out of scope for now, but the rules below keep the levels ready for it.

## 1. What the reference does

### Movement (per build, in Cashout)
| | Run fwd | Sprint fwd | Health |
|---|---|---|---|
| Light | 5.5 m/s | 7.0 m/s | 150 |
| Heavy | 3.8 m/s | 5.8 m/s | 350 |

* Sprint, crouch-slide out of a sprint, jump out of the slide to keep momentum.
* Mantle onto ledges; window sills are climbable: look up at the next sill, jump and climb again, sill by sill, up a
  facade to the roof. Players dive through windows; a melee hit breaks glass panes.
* Quick melee with full stamina is a kick that pushes an opponent about 5 m (stamina back in 2.5 s).
* Arena traversal: ziplines (destructible), arena jump pads (diagonal throw across gaps), ladders, open elevators
  (one platform, button at top and bottom), enclosed multi-floor elevators, cranes reached by zipline.
* Raisable bridges and barricades are moved by a button; the button also fires when shot or caught in an explosion.
  The bridge and barricade themselves cannot be destroyed.

### Level design rules (from the map team)
* The maps are the game: they are most of what players see. A map that takes minutes to cross should still give hours
  of play, so maps stay modest in size for the player count.
* Each map explores one idea. *Porous* (dense blocks of small houses, many entries, close fights over roofs and
  stairwells) against *streamlined* (fewer, predictable routes, more verticality, a few huge buildings).
* Believable, not accurate: real places inspire the arena, landmarks may be changed, recognition is kept.
* Interiors are simpler than real ones. Many small rooms and toilets made fights confusing (too many angles), so rooms
  are large and few.
* Repeated layouts make a map learnable: about 30 houses share one interior rule (entrance -> hallway, stairs on the
  left, exit door on the right, hatch at the top of the stairs to the attic). Buildings have 1-5 floors plus an attic.
* Every wall can be opened, so what lies behind each wall must make sense, and buildings have a real structure
  (pillars, beams) so they could fall correctly.
* Readability over detail: decisions are fast; clutter (and later rubble) must not hide routes.
* Verticality is reached with mobility, not only stairs: ziplines, jump pads, ladders, elevators, sills, cranes.
* Iterate with data: heat maps of deaths and routes, closed tests, then fix hot spots.

### Environment art
* Photorealism with fully dynamic lighting in UE5 (Lumen), no baked light, because the world changes.
* Reference trips with photogrammetry of materials, decals and prop clusters; simple light rigs and let materials and
  geometry carry the light.
* Buildings come from a procedural kit (Houdini): one blockout per building, feature nodes add walls, floors, roofs,
  windows and doors; full interiors with accurate collision; destructible parts pre-fractured.

## 2. LAST EXIT rules (metric, cm)

| Element | Value | Why |
|---|---|---|
| Grid | 50 | kit pieces snap |
| Floor to floor | 340 | sill to sill = 340: one jump (apex 114) + climb (265) reaches it |
| Wall thickness | 30 | the sill you stand on |
| Window | 120 wide, sill 90, opening 210 | a standing capsule (184) fits in the opening |
| Door | 110 x 220 | |
| Hallway | >= 160 wide | two players pass |
| Stairs | 20 risers of 17, two flights with a landing, on the left of the hallway | consistent layout |
| Attic | hatch above the last flight, ladder | |
| Rooms | at most 2 per floor besides the hallway | simple interiors |
| Roof parapet | 100 | vault/mantle onto it |
| Facade affordances | sills, ledge band at 220, AC units, awnings, drainpipes | climbing routes |
| Gaps between roofs | up to 8 m at equal height with a parapet leap; more needs a bridge or zipline | measured |

Traversal set in this phase: window and ledge climbing (sill to sill), diving out of windows, breakable glass, ladders,
open elevators, button bridges and barricades. Not yet: destruction, ziplines, jump pads, kick, carriables.

Materials: CC0 photoscan textures (ambientCG, Poly Haven), downloaded only after approval and listed in
ThirdPartyAssets.md. The kit is modelled in Blender (`Tools/blender/`) and imported by script.

## 3. Test area (L_TraversalGym)
A 120 x 120 m block to tune the rules before the city is rebuilt with them:
1. **Facade lane**: a 4-floor house, street facade tagged Climbable, three window columns (open, glass, mixed).
2. **House rule**: two houses with the standard interior (hallway, stairs left, exit right, attic hatch + ladder).
3. **Roof line**: roofs at different heights, a 5 m sprint jump, an 8 m gap with a button bridge.
4. **Tower**: a 5-floor tower with an open elevator in its courtyard and a ladder on the back.
5. **Street**: a raisable barricade with a button on each side, cover cars and barriers from the city kit.

## 4. Status (Tools/run_traversal_gym_test.py, listen server + client, 100 ms lag)
| Check | Result |
|---|---|
| Stairs, every flight ground floor -> top floor + roof hatch ladder | 6 / 6 flights, roof reached |
| Sprint into a roof parapet | stays on the roof (no auto vault) |
| Jump + push forward at a 2.6 m container | air mantle onto it (no tag needed) |
| Facade climb, window column A (look up 35, jump) | ground -> sill 90 -> 430 -> 770 -> 1110 -> parapet 1460; client and server agree (0 cm) |
| Sprint + jump at an open ground-floor window | dives into the house |
| Sprint + jump at a glass window | pane breaks on server and client, dive into the house |
| Tower back ladder (17 m) | roof reached in < 10 s, steps over onto the roof |
| Open elevator (button) | 17 m in 6 s, rider stays on, walks off onto the tower roof |
| Roof bridge (button, starts raised) | lowers in 4 s on both machines, crossed 8 m to the other roof |
| Street barricade (button) | raised in 2.5 s on both machines |

Tuning (22 Dec): gravity scale 1.7 and jump 605 cm/s give a 1.1 m jump that lands in ~0.75 s (was 1.0 s, floaty); landing
and fall-damage speeds were raised by the same factor (x1.3) so the same drop heights hurt. Stamina is unlimited
(`ULEVitalsComponent::bInfiniteStamina`). Window-to-window facade climbing is off (`bAllowFacadeClimb`): sills can be
stood on and windows entered, but a facade is climbed with ladders, ledges and affordances, not window by window.
The AI teammate spawns with every player (le.Companion.Enable 1).

Flow pass (22 Dec, momentum first):
* Speeds: run 550 / strafe 440 / back 380 (was 500 / 350 / 300), sprint 700. Air control 0.5.
* Traversal clips play faster (`VaultPlayRate` 1.9, `MantlePlayRate` 2.1): hurdle 0.9 -> 0.5 s, 2.6 m air mantle
  1.55 -> 0.74 s. A vault leaves at full entry speed, a mantle at 90 % (it used to crawl at ~100 cm/s: GASP's notifies
  stop the clip in the pose tick and its last root motion replaced the exit velocity).
* Parapet leap: a vault with a drop behind it (`bDropBehind`) entered at 300+ cm/s ends in a jump (605 up, up to 770
  forward). Parapets up to 210 above the feet are crossed in one go in the air. An 8 m roof gap is clearable at a sprint.
* Input forgiveness: `CoyoteTime` 0.12 s after an edge, `JumpBufferWindow` 0.18 s before landing, crouch held in the
  air slides on landing, a tapped crouch is enough for a full slide.
* Predicted timers (slide cooldown, landing recovery, coyote time, take-off speed) are stored in the saved moves.

Parkour rules (THE FINALS): sprint only runs; jump vaults/mantles; in the air, pushing forward (or holding jump) catches
any ledge in reach; looking up climbs onto sills instead of diving through windows. Stairs are slab steps (2.9 m+ head
room under the flights above), with walls behind the landing and beside flight A. The gym meshes are not Nanite.

How it works in code: `ULEParkourComponent` (look-up preference, standing on narrow Climbable ledges, facade climb
from inside a window up to `FacadeClimbMaxHeight` 360, holding jump catches ledges in the air), custom movement mode
`Ladder` in `ULECharacterMovementComponent`, `ALEMechanism` / `ALEButton` / `ALELadder` / `ALEBreakableGlass` in
`Source/LastExit/World/`, interact key E (gamepad X).

Known limits: no ladder or hanging animation yet (GASP has none; the body plays its idle/fall pose), the last climb
ends standing on the roof parapet (one step forward drops onto the roof), buttons react to any damage but there is no
weapon yet to shoot them, the gym uses the triplanar materials of the city until CC0 photoscans are approved.
