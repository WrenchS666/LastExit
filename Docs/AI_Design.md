# AI Design

## Zombies (implemented, `Source/LastExit/AI/`)
Server-authoritative; clients see replicated movement, health/death state and multicast actions.

| Class | Role |
|---|---|
| `ALEZombieCharacter` | Mixamo "Warzombie" mesh (scaled 0.9), types Walker / Runner (wander 90, chase 230 / 560 cm/s), health 100, melee attack (range 150 cm, 12 / 8 damage, 2.2 s cooldown; the hit lands after 0.55 s only if the player is still in reach and in front), hit reaction, scream, death (random death animation, corpse removed after 15 s). Team 254. |
| `ULEZombieAnimInstance` | native animation graph (no Anim Blueprint): idle / walk / run blended by speed with speed-matched play rates, plus a one-shot player for attack, neck bite, scream, hit and death (death holds its last frame). |
| `ALEZombieAIController` | AI perception: sight (26 m, 120° cone) and hearing (40 m). State machine at 5 Hz: Idle → Wander → Investigate (noise) → Chase (sight, alerts zombies within 15 m, 35 % scream) → Attack → Search (last known position, 8 s) → Idle. Ignores downed players. Nav mesh only: zombies cannot vault, mantle or climb, so parkour is the escape. |
| `ALEHordeDirector` | server-only population manager spawned by the game mode: keeps `MaxAlive` (16) zombies 22–45 m from living players, out of their view, 25 % runners; removes zombies more than 80 m from every player; extraction raises the budget × 1.75 and spawns half of them around the zone. Builds the runtime nav mesh at match start. |

**Noise** (`ALECharacter::ReportMovementNoise`, server): sprint footsteps 14 m every 0.35 s, running 6 m, landing
6–22 m (by impact speed), traversal 9 m, slide 8 m. Walking and crouching are silent.

**Downed players**: at 0 HP the player is down (crawl 70 cm/s, no sprint/jump/parkour, life state Downed); zombies
move on to other players. Revive comes with the combat phase.

**Commands**: `le.Zombies.Enable 0/1`, `le.Zombies.Max N`, `le.Zombies.Spawn N [min] [max]`, `le.Zombies.KillAll`,
`le.Zombies.Debug 1`. Scripted test: `Tools/run_zombie_test.py`.

**Test (2-player listen server, 120 ms lag, 12 Dec 2026)**: zombies chase and attack (host 100 → 0 HP with 3 zombies,
attack/neck-bite animations on both machines), switch to the other player when one is down, cannot reach a player on
the 180 cm block, investigate a sprint heard behind a wall, die with their death animation on both machines and are
removed after 15 s; the director keeps 6 alive around the players.

**Not yet**: crowd LOD for distant zombies (timer-only update without perception), significance-based animation
rates, pooling, gunshot noise (no pistol yet), fast zombies vaulting low obstacles.

## AI companion (next)
One per player (configurable), same team, server-controlled `AAIController`. It can reuse `ALECharacter` (GASP
animation, retargeted body) with an AI controller and the traversal scan for nav links.
**Commands** (enum + optional target, server-routed like team messages): FOLLOW, HOLD POSITION, MOVE HERE, REGROUP,
HELP ME, ATTACK ZOMBIES, STAY QUIET, REVIVE ME, GO TO EXTRACTION, DEFEND THIS AREA. Input: quick keys, a command
wheel, text (`Companion follow`).
**Autonomy**: follows a sprinting owner, uses parkour routes through smart links (fire escapes, vaults), reacts to
threats, revives the owner, moves to extraction when it starts.
**Limits**: never teleports during play, never damages its team, not invulnerable, cannot extract alone.
