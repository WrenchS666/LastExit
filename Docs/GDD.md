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

## 8. Map — `L_Grayhollow` **[Implemented]** — details in `ForestCity.md`
An abandoned mill town in a fir forest, at night in a storm, 310 × 310 m. Four equal quarters turn around a walled hospital in the centre.
* **Teams**: four, one per corner; every team has the same streets, distances and choices.
* **Way in**: woods with trails, cabins on the old logging road, then the town: brick and concrete blocks, overgrown asphalt, fallen
  trees, yards, fire escapes and plank bridges to the roofs.
* **Objective**: start 3 of the 4 generators (clock tower, sawmill, church, market hall). Each one is dead until its **breaker on a roof** is
  thrown: 25 to 45 m away, on the flat roof of a house with a fire escape, under a mast with a red beacon. Cranking takes 12 s and is heard
  60 m away.
* **Gas**: every second horde comes with gas in the streets. A siren 24 s before; then whoever is lower than two floors loses 4 health a second
  for as long as the horde lasts. Fire escapes have a green lamp at the foot, the HUD points to the nearest one (WAY UP). The dead
  cannot climb them. AI teammates are not hurt.
* **Then** the two steel gates of the hospital open. No stair goes all the way up: stairs, scaffold stairs, lift shaft, beams
  over a collapsed floor, crates through a ceiling, outside ladder, roof.
* **Extraction**: helipad on the roof (30 m up), 45 s hold, all living teammates.
* **Dark**: torch on F; everybody sees it.

## 9. Environment art **[Implemented]**
Photographed surfaces and scanned nature (Poly Haven, CC0) on buildings made by script; see `ThirdPartyAssets.md`. Whatever is added,
facades must keep the standard heights (sill 90, parapet 100, landing steps 200).
