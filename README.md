# LAST EXIT

Multiplayer first-person **bodycam parkour extraction shooter** (PvPvE) built in **Unreal Engine 5.8** with C++.

Four squads of three spawn in the woods around a dead mill town. Find your teammates, pick a route over the
rooftops, through apartments or down the streets, and get your whole squad onto the helicopter first.
Movement beats firepower.

## Current state (prototype)
| System | Status |
|---|---|
| Bodycam first-person character (lens, bob, sway, landing kick, comfort slider) | implemented |
| Animation and movement on Epic's **Game Animation Sample (GASP 5.8)**: motion matching, GASP traversal chooser (hurdle, mantle, climb), warping, foot IK; sprint, crouch, slide, jump, landing | implemented, tested on a 2-player listen server (120 ms lag) |
| Player character: Mixamo "Gas Mask" survivor, retargeted from GASP at runtime | implemented (no first-person arms yet) |
| Health / stamina (vitals component), stamina drain, fall damage, downed state | implemented |
| Zombies (own models, own animations, own voices): sight + hearing AI, chase/attack/search, extraction pressure | implemented, tested on a 2-player listen server |
| Zombie population: zones in woods, streets, houses and landmarks, residents streamed in around players (32 actors, 48 during extraction), behaviour types, respawn rules | implemented (placed by `Tools/forestcity/build_map.py`) |
| Zombie performance: distance LOD for AI / movement / network, players-only sight, de-duplicated paths, dormancy, 4 mesh LODs, client shadow culling | implemented, measured (Docs/AI_Design.md) |
| Zombie hit reactions: procedural directional flinch + directional / heavy clips, stagger, replicated state | implemented, tested on a 2-player listen server |
| Teams (4 × 3, configurable), team spawns, teammate HUD, team messages | implemented |
| Main menu, host / join (Steam, local network or address), choice of map, lobby with squads, settings, HUD, scores, results | implemented |
| Match phases + helicopter extraction + victory | implemented (graybox helicopter) |
| Map `L_Grayhollow` (4 teams, overcast dusk, white veranda houses, furnished rooms) + movement gym generators | implemented (`Tools/forestcity/`, `Tools/build_traversal_gym.py`) |
| Map `L_Chinatown` (1990s, night, rain, neon), picked in the menu | implemented (`Tools/chinatown/`) |
| Horde waves (warning, surge, calm; bigger each time) | implemented, tested with two game instances (`AI/LEHordeDirector`) |
| Sound: zombie voices, footsteps by surface, forest, storm, pistol | implemented (`Docs/Sound.md`) |
| Pistol with weapon light (stuns zombies, never kills them), kick, grapple hook | implemented, tested (`Docs/Weapons.md`) |
| Revive (player and AI teammate) | implemented, not play-tested yet |

## Requirements
* Windows 10/11, Unreal Engine **5.8** (Epic launcher build), Visual Studio 2022 with *Game development with C++*.
* Git + Git LFS (binary assets are stored with LFS).

## Open and run
1. Right-click `LastExit.uproject` → **Generate Visual Studio project files** (optional, for coding).
2. Double-click `LastExit.uproject`. When asked to rebuild the missing `LastExit` module, click **Yes**.
3. Only to regenerate the map (it is in the repository): **Window ▸ Output Log**, switch the input box from *Cmd* to *Python* (or keep *Cmd*)
   and run:
   `py "<path-to-project>/Tools/forestcity/build_map.py"`
   This rebuilds `/Game/LastExit/Maps/L_Grayhollow` from `SourceArt/Generated/ForestCity` (see `Docs/ForestCity.md`; all already in the
   repository; re-run only to regenerate).
4. Open `L_Grayhollow`, then **Play**. For multiplayer: Play ▸ *Number of Players* = 2, *Net Mode* = *Play As Listen Server*.
5. Parkour test map: `L_TraversalGym`.
6. Mixamo assets (player model, zombie skeleton) are imported with `Tools/import_mixamo.py` from the owner's Downloads
   folder; the raw FBX files are never committed (Docs/ThirdPartyAssets.md).

## Controls
WASD move · Mouse look · **Space** jump / vault / mantle (also catches ledges mid-air) · **Left Shift** sprint ·
**Left mouse** fire · **Right mouse** aim · **R** reload · **H** put the pistol away / draw · **V** kick · **Q** grapple hook · **E** interact · **Left Ctrl / C** crouch (slide when running) · sprinting never vaults by itself ·
**Enter** squad chat · **Tab** scores · **Esc / P** menu (in the editor P) · `le.ParkourDebug 1` shows parkour scans · `le.GASPDebug 1` logs the GASP
inputs · `le.NetDebug 1` logs network corrections · zombies `le.Zombies.*` (`le.Zombies.Stats`, `le.Zombies.PerfLog 1`,
Docs/AI_Design.md) · test commands `le.Test.*` (Docs/MovementSystem.md).

## Repository layout
```
Source/LastExit/   C++ (Core, Animation, Player, Movement, AI, Match, UI); Source/LastExitEditor/ editor tools
Config/            Engine/game/input settings (match rules in DefaultGame.ini)
Content/           GASP player animation, generated map, zombies, pistol, sounds
Tools/             Editor Python (forest city, gyms, zombies and their animations, parkour animation setup,
                   Mixamo import, sounds, scripted PIE tests, standalone performance capture)
Docs/              GDD, architecture, multiplayer, movement, AI design, roadmap, asset licences
```

## Documentation
[GDD](Docs/GDD.md) · [Technical architecture](Docs/TechnicalArchitecture.md) ·
[Multiplayer](Docs/MultiplayerArchitecture.md) · [Movement](Docs/MovementSystem.md) · [AI design](Docs/AI_Design.md) ·
[Roadmap](Docs/DevelopmentRoadmap.md) · [Third-party assets](Docs/ThirdPartyAssets.md) · [Forest city](Docs/ForestCity.md) · [Sound](Docs/Sound.md) · [Interface](Docs/Interface.md)
