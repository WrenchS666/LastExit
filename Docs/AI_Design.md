# AI Design

## Zombies (implemented, `Source/LastExit/AI/`)
Server-authoritative: health, damage, AI decisions, spawning and hit reactions are decided on the server; clients see
replicated movement and a few bytes of state (see "Replication").

| Class | Role |
|---|---|
| `ALEZombieCharacter` | Mixamo "Warzombie" mesh, types Walker / Runner (wander 90, chase 230 / 560 cm/s), health 100, melee attack (range 150 cm, 12 / 8 damage, 2.2 s cooldown; the hit lands after 0.55 s only if the player is still in reach and in front), directional hit reactions, stagger on heavy hits, scream, death (random death animation, corpse removed after 15 s). Per-zombie variety (scale 0.84–0.97, play rate ±12 %, idle phase) from one replicated seed. Team 254. |
| `ULEZombieAnimInstance` | native animation graph (no Anim Blueprint): idle / walk / run blended by speed with speed-matched play rates, a one-shot player (attack, neck bite, scream, full-body hit clip, death) and on top of everything the procedural hit flinch (`FLEAnimNode_HitFlinch`). Feeding idles for crouched zombies. |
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

### Hit reactions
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
`le.Zombies.PerfRun [counts]`, `le.Zombies.PerfRunAuto N`, `le.Cheat.NoDamage 1`.
Tools: `Tools/place_zombie_zones.py`, `Tools/optimize_zombie_assets.py`, `Tools/run_zombie_city_test.py` (2-player
PIE in the city), `Tools/run_zombie_perf.py` (standalone server + client processes), `Tools/run_zombie_test.py` (gym).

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
