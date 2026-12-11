# LAST EXIT — Game Design Document

> Status: living document. Sections marked **[Implemented]** exist in the build; **[Planned]** are designed but not built yet.

## 1. Pitch
A first-person bodycam PvPvE extraction game set in a dead city overrun by fast zombies. Squads spawn scattered across
the city, must find each other, and race over rooftops, through apartments and down alleys to a helicopter at the centre.
The first squad on board wins. **Movement and route choice matter more than kills.** The pistol exists to buy time.

## 2. Pillars
1. **Parkour is the main verb.** Every building is a possible route; the fastest path is vertical.
2. **Reunite under pressure.** Teammates spawn apart (40–60 m) and must regroup before extraction.
3. **Bodycam realism.** Wide, slightly distorted, hand-held view; no HUD clutter.
4. **Guns are secondary.** One pistol, limited magazine, noisy — shooting attracts zombies.
5. **Readable routes.** Heights are standardised so players learn what they can vault, mantle or climb.

## 3. Match rules
| Setting | Default | Where |
|---|---|---|
| Teams | 4 | `ALEGameMode::NumTeams` / `DefaultGame.ini` |
| Players per team | 3 | `ALEGameMode::PlayersPerTeam` |
| Max players | Teams × PlayersPerTeam (12) | computed; server rejects extra logins |
| Players to start | 1 (prototype) | `MinPlayersToStart` |
| Start countdown | 10 s | `StartCountdown` |
| Extraction unlocks after | 120 s | `ExtractionUnlockDelay` |
| Helicopter arrival | 45 s | `ALEExtractionZone::HelicopterArrivalTime` |
| Required in zone | all living teammates | `bRequireAllLivingTeammates`, `MinMembersRequired` |
| Contested zone blocks extraction | yes | `bContestBlocksExtraction` |
| Abort grace when leaving zone | 5 s | `AbortGraceTime` |
| Restart after match | 20 s | `RestartDelay` |

### Match phases **[Implemented]**
`WaitingForPlayers → Starting → InProgress → ExtractionAvailable → ExtractionInProgress → Completed`
* **ExtractionAvailable**: any team that gets its required members onto the helipad calls the helicopter.
* **ExtractionInProgress**: countdown runs; if the calling team falls below the requirement for longer than the grace
  time, the call is aborted and the phase returns to ExtractionAvailable.
* **Completed**: first team to board wins. Everyone else is left behind.

## 4. Player
* **Movement [Implemented]**: walk 420 cm/s, sprint 720 cm/s (forward only), crouch 220 cm/s, slide, jump, vault,
  mantle, climb (marked surfaces only), hard-landing slowdown. See `MovementSystem.md`.
* **Camera [Implemented]**: bodycam lens (100° FOV, barrel distortion, vignette, chromatic aberration, grain), head bob,
  strafe roll, landing kick, idle hand-held noise, arm sway. Global *MotionIntensity* comfort slider.
* **Health / Downed / Revive [Planned — Phase 4/5]**: at 0 HP → Downed (crawl only); teammates revive (configurable
  duration); zombies and enemies can finish a downed player.
* **Pistol [Planned — Phase 4]**: infinite reserve, 12-round magazine, reload, recoil, sway, hitscan, gunshot noise
  events that alert zombies.

## 5. Teams **[Implemented]**
* Balanced assignment on join (smallest team first).
* Team spawn points per team (`ALETeamSpawnPoint`), spread out so squads start apart.
* Teammate panel and world markers with distance and status (HUD).
* Teammate positions available beyond network relevancy via a 2 Hz server-updated position on the player state.
* Team text messages (`TeamSay <text>` in the console) routed by the server — the same path will carry pings/voice.

## 6. Zombies **[Planned — Phase 5]** — see `AI_Design.md`.
## 7. AI companion **[Planned — Phase 3/4]** — see `AI_Design.md`.

## 8. Map — `L_City_Graybox` **[Implemented as graybox]**
5 × 5 city blocks (52 m pitch, 14 m streets) ≈ 300 m across:
* **Centre plaza**: helipad + extraction zone, ring of barricades, burnt bus, overwatch platform.
* **Shop row** around the plaza: two-storey shops with broken low-sill shop fronts (vault in/out).
* **Apartments**: 3–4 storeys, enterable, window openings on every floor (vault-through), stair ramps per floor,
  roof hatches, exterior fire escapes (200 cm mantle chain), alley plank bridges between roofs.
* **Industrial (NE)**: warehouse with loading doors, mezzanine, crate stack through a skylight to the roof;
  container yard with crate steps and climbable stacked containers; climbable loading dock.
* **Outskirts (corners)**: low buildings, tall fences (`NoParkour`) — team spawns are on the outer ring roads.
* **Risky shortcuts**: narrow beams across streets between 4-storey roofs.
* Streets: abandoned cars (mantle), barricades (vault), dumpsters (mantle).

Routes: **ground** (streets, exposed), **indoor** (apartments/shops, slower, safer), **rooftop** (fastest, needs
parkour), **shortcuts** (beams, window drops — fast but punishing).

## 9. Environment art plan **[Planned]**
The graybox uses Epic's LevelPrototyping materials. Final art will use real asset packs (see
`ThirdPartyAssets.md` for the inventory and licence rules). Assets are selected for traversal function first:
facades must keep the standard heights (sill 90, parapet 100, landing steps 200).
