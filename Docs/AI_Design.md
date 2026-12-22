# AI Design

## Zombies (implemented, `Source/LastExit/AI/`)
Server-authoritative: health, damage, AI decisions, spawning and hit reactions are decided on the server; clients see
replicated movement and a few bytes of state (see "Replication").

| Class | Role |
|---|---|
| `ALEZombieCharacter` | Mixamo "Warzombie" mesh, types Walker / Runner (see "Movement and attacks"), health 100, attacks in three phases (wind-up / strike / recovery), body-part hit reactions, stagger, knockdown + get-up, player collision (slide = knockdown, sprint = shove), scream, death (corpse removed after 15 s). Per-zombie variety from one replicated seed: scale 0.84–0.97, speeds inside the type's range, walk cycle, idle clip, animation phase. Team 254. |
| `ULEZombieAnimInstance` | native animation graph (no Anim Blueprint): `Life(Flinch(Lean(Action(UpperBody(Locomotion, upper clip), one-shot))))`. Locomotion = idle / turn-in-place blended with walk → jog → run by speed, all on one stride clock (the same foot leads in every clip, `FLEGaitClip::Measure`; a stride covers the ground the blend covers). Upper-body layer (from Spine up, mesh-space rotation) for hits and alerts while the legs keep walking; one-shot player with chaining (fall → get-up) and early stop; lean into turns and accelerations; procedural flinch (`FLEAnimNode_HitFlinch`); `FLEAnimNode_ZombieLife`: posture, limp and twitches per zombie (seed), head and arms towards its prey (local, cosmetic), fades between unrelated poses. |
| Models | four of our own (`Tools/zombie/make_zombies.py` -> `to_fbx.py` -> `Tools/import_zombies.py`): civilian, bare-chested, hospital patient, road worker; picked by seed, skin and cloth tint in custom primitive data. |
| `ALEZombieAIController` | AI perception: sight (26 m, 120° cone, players only) and hearing (40 m, 60 m for investigators). Event-driven state machine (perception callbacks) plus a timer whose rate follows the zombie's LOD: Idle → Wander → Investigate (noise) → Chase (sight, alerts zombies within 15 m, 35 % scream) → Attack → Search (last known position, 8 s) → Idle → back to its behaviour. Ignores downed players. Nav mesh only: zombies cannot vault, mantle or climb, so parkour is the escape. |
| `ALEZombieSpawnZone` | a box in the map owning part of the resident population (area type, initial population, per-zone maximum, behaviour mix, respawn delay / count, leash). |
| `ALEHordeDirector` | server-only population manager spawned by the game mode: zones, ambient roamers, extraction horde, one actor budget, LOD for every zombie, load-test scenario. |
| `ULEZombieSubsystem` | per world: zombie registry (alerts), client visual LOD, performance sampling (`le.Zombies.PerfLog`, `le.Zombies.PerfRun`). |

### Population and streaming (`ALEHordeDirector` + `ALEZombieSpawnZone`)
`Tools/place_zombie_zones.py` reads the generated city (`L_City_PostApo`) and places **629 zones**: one per storey of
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
* **Budget**: `MaxActive` 32 actors at once (zones + 4 ambient roamers between the zones); during an extraction the
  budget is × 1.5 (48) and up to 16 extra "horde" zombies converge on the extraction zone.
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
* **Rendering**: `SK_Warzombie` has 4 LODs (9378 / 2783 / 1591 / 912 vertices, engine reduction,
  `Tools/optimize_zombie_assets.py`); one opaque default-lit material; Nanite skinning off (small mesh, no gain);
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
* **Root motion handled properly**: falls, get-ups and heavy reactions travel up to 2.8 m in the original clips.
  `Tools/zombie_anim_prep.py` makes `_InPlace` copies (the smoothed hips path removed) and writes the path out
  (`LEZombieClipDrift.h`); the server moves the capsule along it via movement input, so the body never pops back to the
  capsule and walls still stop it. Locomotion clips are in-place too (walk A/B, jog).
* Locomotion clips and their measured authored speeds: walks 110 / 54 / 34 cm/s (a zombie only gets a walk whose
  speed range covers its wander speed), jog 299, run 450; turn-in-place clip ~90 °/s (left turns shuffle).
* Idle variety: 6 standing idles (+2 feeding), one per zombie.

### Hit reactions
* **Body parts** (from the hit bone, or the height in the capsule): head, arm, leg, torso. Leg hits make the zombie
  limp (60 % speed, 3 s, 4.5 s when heavy); heavy leg hits knock it down (60 %), heavy head hits 30 %, explosions
  always. Knockdown = fall + matching get-up (pose-matched pairs: Death→StandUp_B, Dying→StandUp_C,
  Stumble→StandUp_A; chosen by the push direction), ~5–7.5 s on the ground, then the AI continues.
* **Moving zombies** play light reactions on the upper body only (legs keep walking); standing zombies play the
  full-body clip; heavy hits always play a full-body clip (variety: 3 front clips) and stagger for as long as the
  clip shows it (≤ 1.8 s).
* **Every hit** (point, radial or generic damage, server only) sets a replicated `FLEZombieHitReact` (serial,
  quantised direction relative to the zombie's facing, head / heavy / clip flags). Every machine — the listen server
  directly, clients in `OnRep` — plays the same reaction; late joiners do not replay old ones.
* **Procedural flinch** (`FLEAnimNode_HitFlinch`): bends Spine → Spine1 → Spine2 → Neck → Head away from the hit
  (axis = up × hit direction, so every direction blends continuously), with a shoulder twist on side hits; head hits
  put most of the bend in the neck and head; heavy hits bend further and longer. It is additive on the live pose, so a
  walking, running or attacking zombie reacts without stopping.
* **Full-body clips** (Mixamo, downloaded on the Warzombie): `A_Zombie_Hit_Front/Back/Left/Right` (small reactions)
  and `A_Zombie_Hit_Heavy_Front/Back` (large). A clip plays for heavy hits and for light hits on a zombie that stands
  still and is not attacking or screaming, at most every 0.8 s; side heavy hits use the side clip. No head-shot clip
  is imported (Mixamo's holds a bow): head hits use the head-weighted flinch plus the front/back clip.
* **Heavy hits** (≥ 35 damage or radial): cancel a swing in progress (its damage never lands), stagger 0.7 s (path
  following paused, no attacks), then the zombie continues in the same AI state. Light hits never interrupt an attack
  or a scream.
* The AI state itself is not changed by a reaction; the existing rule "turn on whoever shot me" still applies.
* There is no player weapon yet: reactions are triggered by standard UE damage (`ULEZombieStatics::DamageZombie` in
  tests), so the pistol only needs to apply point damage with the hit bone.

**Noise** (`ALECharacter::ReportMovementNoise`, server): sprint footsteps 14 m every 0.35 s, running 6 m, landing
6–22 m (by impact speed), traversal 9 m, slide 8 m. Walking and crouching are silent.

**Downed players**: at 0 HP the player is down (crawl 70 cm/s, no sprint/jump/parkour, life state Downed); zombies
move on to other players. Revive comes with the combat phase.

**Commands**: `le.Zombies.Enable 0/1`, `le.Zombies.Max N`, `le.Zombies.Zones 0/1`, `le.Zombies.Ambient N`,
`le.Zombies.Spawn N [min] [max]`, `le.Zombies.KillAll`, `le.Zombies.Stats`, `le.Zombies.Debug 1`,
`le.Zombies.HitClips 0/1`, `le.Zombies.ShadowDistance`, `le.Zombies.DrawDistance`, `le.Zombies.PerfLog 1`,
`le.Zombies.PerfRun [counts]`, `le.Zombies.PerfRunAuto N`, `le.Zombies.MaxAttackers N`, `le.Zombies.Crowd 0/1`,
`le.Cheat.NoDamage 1`.
Tools: `Tools/place_zombie_zones.py`, `Tools/optimize_zombie_assets.py`, `Tools/run_zombie_city_test.py` (2-player
PIE in the city), `Tools/run_zombie_rework_test.py` (locomotion / attacks / body parts / crowd / roof / extraction),
`Tools/zombie_anim_prep.py` (imports the zombie pack, makes in-place clips, measures clips), `Tools/run_zombie_perf.py`
(standalone server + client processes), `Tools/run_zombie_test.py` (gym).

### Rework test results (18 Dec 2026, `Tools/run_zombie_rework_test.py`, 2-player PIE in the city, 100 ms lag)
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
* Standalone server + client (`Tools/run_zombie_perf.py`), 48 zombies with extraction pressure: server 83.3 fps (game
  thread 11.0 ms; before the rework 89.5 fps / 12.4 ms), client 79 fps (before 84.7), net out 14 KB/s, stuck
  recoveries 0 (before 11). Zombie AI 0.06 ms per server frame.

### Test results (12 Dec 2026, this PC, `L_City_PostApo`)
**2-player listen server in PIE** (`Tools/run_zombie_city_test.py`, 100 ms simulated lag, players take no damage):
* Population: 629 zones, 706–719 residents per match (random rounding). Touring downtown, industrial, shanty, shops
  and the plaza, 149 different zombies were spawned in apartments (31), streets (36), car wrecks (18), intersections
  (11), shops (9), shanty (9), roofs (7), alleys (6), warehouses / yards (6) plus 16 ambient roamers. **0 invalid**
  spawns (all on the nav mesh, none overlapping static geometry, all inside their zone, all inside the map). The
  32-actor budget filled from the nearest zones; zombies left behind went back into their zones.
* Navigation (30 s around the host): 20 of 32 zombies walked (median 6.6 m, max 28 m; idlers stand by design), 1
  wanderer did not move in that window; no stuck recovery was needed at normal densities (11–19 when 48 zombies crowd
  two players).
* Replication: the client had every zombie within 130 m (the only missing ones were 230–250 m away, outside the net
  cull distance, by design).
* Perception: a zombie 10 m behind the client, facing away, went Idle → **Investigate** → Chase when the client
  sprinted; a zombie in front went Idle → Chase on sight.
* Hit reactions: 14 hits (front, back, left, right, head, heavy; standing, walking, chasing, attacking): **14/14 played
  the same reaction on the client** (side, head / heavy flags, clip, one reaction per hit); the client's head bone
  moved along the hit direction in 12/14 (the other two were dominated by the zombie's own turn / attack swing); peak
  flinch 14° (light), 22° (head), 25–26° (heavy). The AI state never changed; a heavy hit cancelled an attack in
  progress and staggered for 0.7 s, a light hit did not interrupt the attack; the zombie then attacked again.
* Load in PIE (one process, both players' views rendered at 70 % resolution): 8 → 56.4 fps, 16 → 53.0, 24 → 49.5,
  32 → 47.1, 48 with extraction → 41.4 fps (p99 20.6 / 22.5 / 23.7 / 24.2 / 28.1 ms).

**Standalone server + client processes** (`Tools/run_zombie_perf.py`, 960×540 each, both rendering on the same GPU,
editor open in the background; zombies attacking the two players):

| Zombies | Server fps (avg / p99 ms) | Zombie AI + director (ms per frame) | Server net out | Client fps (avg / p95 ms) | Client net in |
|---|---|---|---|---|---|
| 8 | 89.1 (11.2 / 21.8) | 0.006 + 0.002 | 3.2 KB/s | 90.9 (12.8 / 25.2)* | 2.6 KB/s |
| 16 | 66.9 (15.0 / 23.1) | 0.007 + 0.003 | 5.1 KB/s | 113.3 (8.8 / 10.5) | 5.3 KB/s |
| 24 | 67.9 (14.7 / 21.5) | 0.009 + 0.002 | 6.8 KB/s | 115.8 (8.6 / 10.1) | 7.1 KB/s |
| 32 | 72.3 (13.8 / 19.8) | 0.010 + 0.002 | 9.9 KB/s | 106.2 (9.4 / 11.7) | 10.4 KB/s |
| 48 + extraction | 89.5 (11.2 / 14.6) | 0.012 + 0.002 | 16.6 KB/s | 84.7 (11.8 / 14.3) | 16.9 KB/s |

\* includes the client's map load. Process memory ≈ 2.6–2.8 GB on both sides at every count. The zombie code itself
costs about 0.01 ms per server frame even at 48; the server's frame time here is dominated by rendering its own view
while sharing the GPU with the client (the plaza stage at 48 renders a cheaper view than the street stages, hence the
higher fps). A dedicated server would not render at all.

## AI companion (next)
One per player (configurable), same team, server-controlled `AAIController`. It can reuse `ALECharacter` (GASP
animation, retargeted body) with an AI controller and the traversal scan for nav links.
**Commands** (enum + optional target, server-routed like team messages): FOLLOW, HOLD POSITION, MOVE HERE, REGROUP,
HELP ME, ATTACK ZOMBIES, STAY QUIET, REVIVE ME, GO TO EXTRACTION, DEFEND THIS AREA. Input: quick keys, a command
wheel, text (`Companion follow`).
**Autonomy**: follows a sprinting owner, uses parkour routes through smart links (fire escapes, vaults), reacts to
threats, revives the owner, moves to extraction when it starts.
**Limits**: never teleports during play, never damages its team, not invulnerable, cannot extract alone.
