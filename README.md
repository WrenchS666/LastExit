# LAST EXIT

Multiplayer first-person **bodycam parkour extraction shooter** (PvPvE) built in **Unreal Engine 5.8** with C++.

Four squads of three spawn scattered across a dead, zombie-filled city. Find your teammates, pick a route over the
rooftops, through apartments or down the streets, and get your whole squad onto the helicopter first.
Movement beats firepower.

## Current state (prototype)
| System | Status |
|---|---|
| Bodycam first-person character (lens, bob, sway, landing kick, comfort slider) | implemented |
| Animation and movement on Epic's **Game Animation Sample (GASP 5.8)**: motion matching, GASP traversal chooser (hurdle, mantle, climb), warping, foot IK; sprint, crouch, slide, jump, landing | implemented, tested on a 2-player listen server (120 ms lag) |
| Player character: Mixamo "Gas Mask" survivor, retargeted from GASP at runtime | implemented (no first-person arms yet) |
| Health / stamina (vitals component), stamina drain, fall damage, downed state | implemented |
| Zombies (Mixamo): sight + hearing AI, chase/attack/search, extraction pressure | implemented, tested on a 2-player listen server |
| Zombie population: 629 zones in the city (streets, interiors, roofs, shops, warehouses, alleys, wrecks, guard posts), ≈720 residents streamed in around players (32 actors, 48 during extraction), behaviour types, respawn rules | implemented (`Tools/place_zombie_zones.py`), tested in `L_City_PostApo` (2-player listen server) |
| Zombie performance: distance LOD for AI / movement / network, players-only sight, de-duplicated paths, dormancy, 4 mesh LODs, client shadow culling | implemented, measured (Docs/AI_Design.md) |
| Zombie hit reactions: procedural directional flinch + Mixamo directional / heavy clips, stagger, replicated state | implemented, tested on a 2-player listen server |
| Teams (4 × 3, configurable), team spawns, teammate HUD, team messages | implemented |
| Match phases + helicopter extraction + victory | implemented (graybox helicopter) |
| Main map `L_OldQuarter` (4 teams, night storm) + movement gym generators | implemented (`Tools/oldquarter/`, `Tools/build_movement_gym.py`) |
| Post-apocalyptic parkour city `L_City_PostApo` (400 m, World Partition, Nanite, furnished interiors) | implemented (`Tools/build_postapo_city.py`); scripted 2-player interior test (`Tools/run_interior_net_test.py`); standalone ≈150 fps at 720p (`Tools/run_perf_test.py`) |
| Pistol, revive, AI companion | not started — see `Docs/DevelopmentRoadmap.md` |

## Requirements
* Windows 10/11, Unreal Engine **5.8** (Epic launcher build), Visual Studio 2022 with *Game development with C++*.
* Git + Git LFS (binary assets are stored with LFS).

## Open and run
1. Right-click `LastExit.uproject` → **Generate Visual Studio project files** (optional, for coding).
2. Double-click `LastExit.uproject`. When asked to rebuild the missing `LastExit` module, click **Yes**.
3. Only to regenerate the map (it is in the repository): **Window ▸ Output Log**, switch the input box from *Cmd* to *Python* (or keep *Cmd*)
   and run:
   `py "<path-to-project>/Tools/oldquarter/build_map.py"`
   This rebuilds `/Game/LastExit/Maps/L_OldQuarter` from `SourceArt/Generated/OldQuarter` (see `Docs/OldQuarter.md`; all already in the
   repository; re-run only to regenerate). `Tools/build_movement_gym.py` builds the `L_MovementGym` test map.
4. Open `L_OldQuarter`, then **Play**. For multiplayer: Play ▸ *Number of Players* = 2, *Net Mode* = *Play As Listen Server*.
5. Parkour test map: `L_MovementGym` (one lane per team: barricade, car, block, climbable wall, window, blocked wall).
6. Post-apocalyptic city: `L_City_PostApo` (400 × 400 m, World Partition, needs the JustBStudios pack in
   `Content/JustBStudios`). Rebuild with `py "<path-to-project>/Tools/build_postapo_city.py"`; see Docs/Environment.md.
   After a rebuild re-run `Tools/place_zombie_zones.py` (zombie population zones).
7. Mixamo assets (zombie, player, hit reactions) are imported with `Tools/import_mixamo.py` from the owner's Downloads
   folder; the raw FBX files are never committed (Docs/ThirdPartyAssets.md).

## Controls
WASD move · Mouse look · **Space** jump / vault / mantle (also catches ledges mid-air) · **Left Shift** sprint ·
**Left mouse** fire · **Right mouse** aim · **R** reload · **H** put the pistol away / draw · **Left Ctrl / C** crouch (slide when running) · sprinting into a low obstacle vaults it automatically ·
`~` then `TeamSay <text>` for team chat · `le.ParkourDebug 1` shows parkour scans · `le.GASPDebug 1` logs the GASP
inputs · `le.NetDebug 1` logs network corrections · zombies `le.Zombies.*` (`le.Zombies.Stats`, `le.Zombies.PerfLog 1`,
Docs/AI_Design.md) · test commands `le.Test.*` (Docs/MovementSystem.md).

## Repository layout
```
Source/LastExit/   C++ (Core, Animation, Player, Movement, AI, Match, UI); Source/LastExitEditor/ editor tools
Config/            Engine/game/input settings (match rules in DefaultGame.ini)
Content/           Epic template mannequins + prototyping materials, generated map
Tools/             Editor Python (graybox + post-apocalyptic city builders, movement gym, parkour animation setup,
                   Mixamo import, zombie zones / LODs, scripted PIE tests, standalone performance capture)
Docs/              GDD, architecture, multiplayer, movement, AI design, roadmap, asset licences
```

## Documentation
[GDD](Docs/GDD.md) · [Technical architecture](Docs/TechnicalArchitecture.md) ·
[Multiplayer](Docs/MultiplayerArchitecture.md) · [Movement](Docs/MovementSystem.md) · [AI design](Docs/AI_Design.md) ·
[Roadmap](Docs/DevelopmentRoadmap.md) · [Third-party assets](Docs/ThirdPartyAssets.md) · [Environment](Docs/Environment.md)
