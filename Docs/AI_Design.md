# AI Design

## Zombies (implemented, `Source/LastExit/AI/`)
Server-authoritative: health, damage, AI decisions, spawning and hit reactions are decided on the server; clients see
replicated movement and a few bytes of state (see "Replication").

| Class | Role |
|---|---|
| `ALEZombieCharacter` | Mixamo "Warzombie" mesh, types Walker / Runner (see "Movement and attacks"), health 100, attacks in three phases (wind-up / strike / recovery), body-part hit reactions, stagger, knockdown + get-up, player collision (slide = knockdown, sprint = shove), scream, death (corpse removed after 15 s). Per-zombie variety from one replicated seed: scale 0.84–0.97, speeds inside the type's range, walk cycle, idle clip, animation phase. Team 254. |
| `ULEZombieAnimInstance` | native animation graph (no Anim Blueprint): `Life(Flinch(Lean(Action(UpperBody(Locomotion, upper clip), one-shot))))`; every change of clip is inertialized in `Life`: the difference to the pose on screen keeps its momentum and dies away on a critically damped spring (half-life 35 ms for a blow, 130 ms back to walking), so nothing cross-fades or pops. One-shots are placed by the world clock: a zombie that comes into view is where the server has it. Locomotion = idle / turn-in-place blended with walk → jog → run by speed, all on one stride clock (the same foot leads in every clip, `FLEGaitClip::Measure`; a stride covers the ground the blend covers). Upper-body layer (from Spine up, mesh-space rotation) for hits and alerts while the legs keep walking; one-shot player with chaining (fall → get-up) and early stop; own clips for turning left and right; lean into turns and accelerations; procedural flinch (`FLEAnimNode_HitFlinch`); `FLEAnimNode_ZombieLife`: posture, limp and twitches per zombie (seed), head and arms towards its prey (local, cosmetic), fades between unrelated poses. |
| Models | four of our own (`Tools/zombie/make_zombies.py` -> `to_fbx.py` -> `Tools/import_zombies.py`): civilian, bare-chested, hospital patient, road worker; picked by seed, skin and cloth tint in custom primitive data. |
| `ALEZombieAIController` | AI perception: sight (21 m, 120° cone, players only) and hearing (40 m, 60 m for investigators). Event-driven state machine (perception callbacks) plus a timer whose rate follows the zombie's LOD: Idle → Wander → Investigate (noise) → Chase (sight, alerts zombies within 8 m, 35 % scream) → Attack → Search (last known position, 8 s) → Idle → back to its behaviour. Ignores downed players. Nav mesh only: zombies cannot vault, mantle or climb, so parkour is the escape. |
| `ALEZombieSpawnZone` | a box in the map owning part of the resident population (area type, initial population, per-zone maximum, behaviour mix, respawn delay / count, leash). |
| `ALEHordeDirector` | server-only population manager spawned by the game mode: zones, ambient roamers, extraction horde, one actor budget, LOD for every zombie, load-test scenario. |
| `ULEZombieSubsystem` | per world: zombie registry (alerts), client visual LOD, performance sampling (`le.Zombies.PerfLog`, `le.Zombies.PerfRun`). |

### Population and streaming (`ALEHordeDirector` + `ALEZombieSpawnZone`)
`Tools/forestcity/build_map.py` places the zones that `layout.py` planned: one per storey of
every apartment building (170), apartment roofs (48), shop floors and upstairs corridors (48), warehouse floors and
mezzanines (20), container yards (10), alleys between the two buildings of an apartment block (24), shanty blocks (14),
every street segment (108) and intersection (48), wrecked-car clusters ("Parking", 123), the extraction plaza (4) and
guard posts at the plaza overwatch tower, the plaza container fort and every warehouse loading dock (12). No zone is
placed in the corner spawn yards, and zones within 30 m of a team spawn get no population.

* **Resident population**: 895 authored, scaled per area by `AreaDensity` (apartments 0.8, roofs 0.6, others 1.0) and
  `PopulationScale` → **≈720 zombies** live in the city at match start (719 in the last test run; the per-zone rounding
  is random). Each zone keeps a head count: killed zombies are replaced after the zone's `RespawnDelay` (60–240 s),
  at most `MaxRespawns` times (0–4 by area).
* **Streaming**: only zones within `ActivationDistance` (90 m) of a living player turn part of their head count into
  actors — nearest zones first, `SpawnsPerUpdate` (3) every 0.5 s, never closer than `MinSpawnDistance` (25 m) to a
  player, never in a player's view, never within 30 m of a team spawn. Zone zombies further than
  `DeactivationDistance` (115 m) from every player that nobody sees and that are not fighting go back into their zone's
  head count, so a cleared building stays cleared and a full one stays full.
* **Budget** (23 Dec 2026, less pressure): `BaseActive` 6 + `ActivePerPlayer` 4 for every living player (AI teammates count), at most
  `MaxActive` 32; x 1.25 and up to 8 extra during an extraction. `PopulationScale` 0.55, half the respawns at twice the delay.
* **Pressure on one player**: at most `le.Zombies.MaxChasers` 5 are after a player, `MaxAttackers` 2 strike. The others notice but do not
  join. Those waiting their turn walk up to ~4 m and stand there watching. A zombie that was shot or kicked down forgets its target and is
  dazed for 6 s after it gets up; after giving up on a player on a roof it ignores them for 20 s unless they come down.
* **Valid spawn points**: a random point in the zone box is projected onto the nav mesh with a vertical extent limited
  to the zone's storey (an interior zone never spawns on the roof or the street), must stay inside the box, the
  zombie's capsule (slightly enlarged) must be free of walls, props, cars and other zombies, and nothing may be right
  above the head.
* **Behaviours** (`ELEZombieBehavior`, mixed per area): *Wanderer* (walks around its home inside its leash),
  *Idler* (stands or feeds over a body — kneeling feeding idles by cars and in streets; shuffles now and then),
  *Group* (packs of 3–5 around a leader in streets and intersections), *Guard* (posts, short patrols),
  *Investigator* (wanders, hears 1.5× further). After a chase idlers and guards walk back to their post.

### Performance (what runs how often)
| | Near (< 25 m or in combat) | Mid (< 50 m) | Far (< 80 m) | Dormant (≥ 80 m) |
|---|---|---|---|---|
| AI think timer | 5 Hz | 2.9 Hz | 1.25 Hz | 0.7 Hz |
| Sight sense | on | on | off (no player can be inside 26 m) | off |
| Hearing | on | on | on | on |
| Movement component tick | every frame | every frame | 20 Hz | 10 Hz |
| Net update frequency | 20 Hz | 10 Hz | 5 Hz | 2 Hz |

* **Perception**: players are the only sight stimuli (`bAutoRegisterAllPawnsAsSources=False` for sight; players
  register through a `UAIPerceptionStimuliSourceComponent`), so 48 zombies never trace against each other.
  `AutoSuccessRangeFromLastSeenLocation` 3 m saves traces on a target that has not moved.
* **Path requests** are de-duplicated: a chase is one `MoveToActor` (the path follows the actor), a new request is only
  made when the goal really changed (> 1.5 m) or the previous one finished / failed (with a 0.75 s back-off). Stuck
  detection: moving for 5 s without covering 60 cm drops the path and picks a new goal.
* **No Behavior Tree, no Tick**: the zombie character and the director do not tick; the AI is a timer + perception
  events; alerts use the subsystem's registry instead of iterating actors.
* **Replication**: ~6 bytes of zombie state; idle, motionless zombies go **network dormant** (no replication cost
  until they move or something they replicate changes); net cull distance 130 m.
* **Animation**: no Anim Blueprint VM (native graph); update-rate optimisation on; animation not ticked when not
  rendered (one-shots included); fixed skeletal bounds (physics asset) instead of per-bone bounds.
* **Rendering**: `SK_Warzombie` has 4 LODs (9378 / 2783 / 1591 / 912 vertices, engine reduction);
  one opaque default-lit material; Nanite skinning off (small mesh, no gain);
  clients turn zombie shadows off beyond `le.Zombies.ShadowDistance` (35 m) and cull zombies beyond
  `le.Zombies.DrawDistance` (120 m).

### Movement and attacks (animation & gameplay rework, 18 Dec 2026)
Built for fast parkour extraction: zombies are pressure, not walls. Player run 600 / sprint 700 cm/s.

| | Walker | Runner |
|---|---|---|
| Wander speed (per zombie) | 45–110 cm/s | 110–140 cm/s |
| Chase speed (per zombie) | 250–330 cm/s (a jog: slower than a running player) | 500–600 cm/s (slower than a sprint) |
| Acceleration / braking / turn rate | 500 / 650 cm/s² / 220 °/s | 1100 / 1300 cm/s² / 360 °/s |
| Attacks (clip, wind-up until the blow, start range) | swipe 1.3 s, claw 1.1 s, punch 0.5 s, headbutt 1.3 s (only on a slow target), 1.7–2.0 m | lunging swipe / claw from 3.3–3.6 m, the lunge (600–650 cm/s) starts just early enough to close to ~1.2 m by the blow |

* Speeds ramp (no instant direction or speed changes); there is no `StopMovementImmediately` anywhere except death.
* **Attack phases** are replicated as state (`FLEZombieAttackRep`: serial, index, cancelled), so every machine plays
  the same clip. Wind-up: the zombie slows down (at its braking rate) and keeps turning towards the player at its turn
  rate (no snap); a walker keeps shuffling in. Strike: damage only if the player is still within reach, in front and
  at the same height — sidestepping, sliding past, jumping onto something or vaulting away dodges it. Recovery: no
  turning, no new attack (the punish / escape window). Clip tails are cut (`EndTime`).
* **Melee slots** (`ULEZombieSubsystem::ClaimAttackSlot`, `le.Zombies.MaxAttackers` = 3): within 6 m at most three
  zombies engage one player; the others hold a ring 3.2–4.4 m around the player, facing them. A clearly closer zombie
  takes a slot over from a far one.
* **Crowd**: Detour crowd following (`UCrowdFollowingComponent`, separation, anticipated turns) instead of RVO; far
  zombies are obstacles only. `[/Script/AIModule.CrowdManager] MaxAgents=120`. `le.Zombies.Crowd 0` turns it off (A/B).
* **Noise**: sprint footsteps, landings, traversal, slides and now jumps (6–9 m). `ULEZombieStatics::ReportNoise(...,
  "Gunshot"/"Explosion")` is the hook for weapons: within 20 m the zombie chases the shooter, further away it runs
  (chase speed) to the nearest reachable spot below the noise.
* **Unreachable players** (roof, container): zombies come below and look up; without sight they search after 4 s and
  give up (`UnreachableGiveUpTime` 7 s if they keep seeing the player). Climbing stays an escape.
* **Player collision** (`NotifyHit` on the server when a player's move hits the zombie): a slide faster than 450 cm/s
  knocks it down, a sprint barge faster than 520 cm/s shoves it (heavy reaction, attack cancelled).
* **Clips**: all of them are our own, authored in `Tools/zombie/clips.py` (poses as channels, limbs as IK, so planted feet stay planted)
  and exported by `export_anims.py`. Falls, get-ups and staggers cover ground: the clip stays on the spot, its path is written to
  `LEZombieClipDrift.h`, and the server moves the capsule along it via movement input, so walls still stop the body.
* Gaits and the speeds they are made for: walks 108 / 54 / 34 cm/s (a zombie only gets a walk whose
  speed range covers its wander speed), jog 295, run 450; turn-in-place clip ~90 °/s (left turns shuffle).
* Idle variety: 4 standing idles (+2 feeding), one per zombie.

### Hit reactions
A pistol shot or a kick throws a zombie down (`Stun`, no health damage). **How** it goes down depends on where it was hit and from
which side (`ALEZombieCharacter::Knockdowns`, chosen on the server, replicated as one byte in `FLEZombieHitReact`):

| Hit | From the front | From behind | From the side |
|---|---|---|---|
| Head | `Fall_Head`: the skull snaps back, the body drops after it like a plank | `Fall_HeadB`: chin on the chest, flat on its face | as from the front |
| Chest | `Fall_Chest` (two steps back, too late) or `Fall_Back` | `Fall_Spine` (bent like a bow) or `Fall_Front` | `Fall_Side` / `Fall_SideR` |
| Belly | `Fall_Gut`: folds, both hands on the hole, knees, over | `Fall_Spine` | `Fall_Gut` |
| Arm, shoulder | `Fall_ShoulderL` / `R`: torn round, over backwards | `Fall_Front` | `Fall_Side` / `Fall_SideR` |
| Leg | `Fall_LegL` / `R`: down on that knee, over on that side | the same | the same |
| Kick | `Fall_Kick`: off its feet, lands 1.6 m further | `Fall_Spine` | `Fall_Side` / `Fall_SideR` |

* **Where** (`ClassifyHit`): the bone the bullet hit; on the upper trunk also how far off the middle (more than 14 cm: the shoulder);
  without a bone the height.
* Every fall ends in the first pose of one of four get-ups (back, face, left, right side), so lying, getting up and walking off is one
  movement. Pushes without a place (a player sliding into it) pick the fall whose body travels most along the push.
* **What stays**: a shot leg limps (60 % speed for 12 s, uneven steps), a shot arm hangs and no longer reaches, a head stays on one side,
  a belly stoops (`ULEZombieAnimInstance::Wound`, on every machine).
* Standard UE damage (`TakeDamage`, not used by the players' weapons): procedural flinch, a directional clip (upper body only while it
  walks), a stagger from 35 damage on, which cancels a swing.
* `FLEAnimNode_HitFlinch` bends the spine away from such a hit, on top of whatever it is doing.

**Noise** (`ALECharacter::ReportMovementNoise`, server): sprint footsteps 14 m every 0.35 s, running 6 m, landing
6–22 m (by impact speed), traversal 9 m, slide 8 m. Walking and crouching are silent.

**Downed players**: at 0 HP the player is down (crawl 70 cm/s, no sprint/jump/parkour, life state Downed); zombies
move on to other players. Revive comes with the combat phase.

**Commands**: `le.Zombies.Enable 0/1`, `le.Zombies.Max N`, `le.Zombies.Zones 0/1`, `le.Zombies.Ambient N`,
`le.Zombies.Spawn N [min] [max]`, `le.Zombies.KillAll`, `le.Zombies.Stats`, `le.Zombies.Debug 1`,
`le.Zombies.HitClips 0/1`, `le.Zombies.Place <cm ahead>`, `le.Zombies.Hit <region 1-8> [direction] [seconds]`, `le.Zombies.Surge [gas]`, `le.Zombies.ShadowDistance`, `le.Zombies.DrawDistance`, `le.Zombies.PerfLog 1`,
`le.Zombies.PerfRun [counts]`, `le.Zombies.PerfRunAuto N`, `le.Zombies.MaxAttackers N`, `le.Zombies.Crowd 0/1`,
`le.Cheat.NoDamage 1`.
Tools: `Tools/run_zombie_city_test.py` (2-player
PIE in the city), `Tools/run_grayhollow_test.py` (the whole map),
`Tools/zombie/*` (bodies, clips).

### Rework test results (18 Dec 2026, 2-player PIE in the city, 100 ms lag)
* Locomotion (6 zombies chasing the client): foot / ground speed mismatch on the client median 0–6 %, p90 2–17 %
  (was ~110 % for the walker playing its walk at 2.1×); speed changes ≤ 510–1250 cm/s² for walkers; yaw rate capped
  at 220–230 °/s (walker) / 180 °/s (runner); 3–4 different idles among 6 zombies; turn-in-place alpha reached 1.0.
* Attacks: a walker facing a standing player landed 3 of 3; runners landed after the lunge fix; when the client stepped
  3 m aside at the start of the wind-up the blow missed (reason logged: out of range). Client played the same clips.
* Interruption: a heavy hit in the wind-up cancelled the attack (no damage, client played the heavy clip instead), the
  zombie attacked again 3 s later.
* Body parts: leg hit → max speed 259 → 155; arm hit while walking → upper-body side clip on both machines (alpha 1.0);
  heavy leg hit → knockdown Death→StandUp_B on both machines, back to Chase after 8 s.
* Crowd (24 zombies on 2 players): at most 3 slot holders per player, 0 pairs of zombies closer than 50 cm.
* Roof: a gunshot from the roof made 3 zombies chase; they waited below and switched to Search after ~4 s.
* Standalone server + client, 48 zombies with extraction pressure: server 83.3 fps (game
  thread 11.0 ms; before the rework 89.5 fps / 12.4 ms), client 79 fps (before 84.7), net out 14 KB/s, stuck
  recoveries 0 (before 11). Zombie AI 0.06 ms per server frame.

## AI companion (next)
One per player (configurable), same team, server-controlled `AAIController`. It can reuse `ALECharacter` (GASP
animation, retargeted body) with an AI controller and the traversal scan for nav links.
**Commands** (enum + optional target, server-routed like team messages): FOLLOW, HOLD POSITION, MOVE HERE, REGROUP,
HELP ME, ATTACK ZOMBIES, STAY QUIET, REVIVE ME, GO TO EXTRACTION, DEFEND THIS AREA. Input: quick keys, a command
wheel, text (`Companion follow`).
**Autonomy**: follows a sprinting owner, uses parkour routes through smart links (fire escapes, vaults), reacts to
threats, revives the owner, moves to extraction when it starts.
**Limits**: never teleports during play, never damages its team, not invulnerable, cannot extract alone.

## Body physics (`ULEZombieBody`, `Tools/build_zombie_physics.py`)
A hit pushes the place it meets (Struck), a lost balance makes the body limp with muscles that follow the fall clip of the wound
(Limp), then it lies (Still) and gets up from the way it lies. `PA_Zombie`: 17 bodies. The server decides damage, balance and
falls (`Posture` is replicated); bones are simulated on every machine by itself. Limits: `le.Zombies.MaxRagdolls` 12, `le.Zombies.MaxCorpses` 16.
