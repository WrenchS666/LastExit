# AI Design (planned — not implemented yet)

Nothing in this document is in the build yet. It is the design for Phase 4/5 and the companion phase, written
against the architecture that already exists (`IGenericTeamAgentInterface` on `ALECharacter`, NavMeshBoundsVolume
in the map, extraction-zone events).

## Zombies (Phase 5)
**States**: Idle → Wander → Investigate (sound) → Chase (sight) → Attack → Search (last known location) → Wander.
**Senses** (AIPerception): sight (cone 70°, 25 m, reduced at night/fog), hearing via `ReportNoiseEvent`:
gunshot 60 m, sprint footsteps 12 m, landing/vault 10 m, slide 8 m. Team id 254 (hostile to all players).
**Scalability**: no hundreds of independent agents. Plan:
1. A server-side *Horde Director* owns spawn budgets per area and despawns out-of-sight zombies.
2. Distant zombies use a cheap "crowd" update (timer-driven, 2–4 Hz, no perception), near ones get full AI.
3. Significance-based animation update rates; pooled actors.
4. Extraction call (`OnExtractionStateChanged`) raises the director's budget around the plaza (zombie pressure).
**Parkour interaction**: zombies cannot mantle above 125 cm; vertical routes are the escape. Fast zombies can vault.

## AI companion (Phase 3/4)
One per player (configurable), same team, server-controlled `AAIController` + StateTree/Behavior Tree.
**Commands** (enum + optional target, sent via the same server-routed command path as team messages):
FOLLOW, HOLD POSITION, MOVE HERE, REGROUP, HELP ME, ATTACK ZOMBIES, STAY QUIET, REVIVE ME, GO TO EXTRACTION,
DEFEND THIS AREA. Input layer: quick keys, a command wheel, and text (`Companion follow`) — voice later through the
same command enum. No external AI service is needed for basic behaviour.
**Autonomy**: follows sprinting owner, picks nav links for parkour routes (smart links on fire escapes/vaults),
reacts to threats, revives the owner, moves to extraction when it starts.
**Limits**: never teleports during play, never damages its owner/team (team check in damage), not invulnerable,
cannot complete extraction alone (counts only alongside its owner).
