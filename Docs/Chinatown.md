# L_Chinatown: ways through the town

Plan: `Tools/chinatown/layout.py` (streets, houses, signs) and `Tools/chinatown/routes.py` (second pass: ways, underground, quarters).
Offline check: `python3 Tools/chinatown/check_routes.py` moves the player's capsule along every way against the collision meshes.
In the game: `Tools/test_routes.py`, log `Saved/LE_RouteTest.txt`.

## Measures every way obeys
Jump 1.14 m high, mantle 2.6 m, sprint 7 m/s, harmless fall up to about 8.5 m, capsule 34 cm. Parapets are 0.6 to 1.0 m.

## Layers
- **Roofs.** All 149 roofs inside the town are one network (before: 185 islands with 6 planks): steel stairs and ladders on party walls, planks and decks over the 3 m alleys, railed footbridges over the streets (safe), bare girders (fast, nothing to hold). Yellow flags mark every start of a way.
- **Houses.** 54 enterable houses with stairs to their roofs, one unfinished house (open floors), three fallen houses whose slabs are the ramps.
- **Street.** Barricades leave a slit for one person at one end and can be climbed. No quarter has all its streets blocked.
- **Subway.** One per quarter under the X = 99 street: stairs at both ends, a ladder shaft in the hall. Gas fills it like the streets.

## Quarters
| Quarter | Identity | Play |
|---|---|---|
| 0 Night market | full light, stalls | run over the market roofs along the neon street |
| 1 Works | scaffolds, containers, pipes, tower crane | four fronts climbed by hand; the crane leads from the street to a high roof |
| 2 Quarantine | tents, beds, bus, floodlights | go through the bus or past it; more of the dead on the roofs |
| 3 Fire | no power, fires, rubble, two fallen houses | dark; ways are found by the fires |

Camps with a lantern on three roofs per quarter serve as lights to steer by. Who leaps onto the houses that close the town finds a ladder down on each side.

## Clean collision
`tidy.py` runs last: what stands in something else or in a way (ladders, bridge ends, stairs, slits, subway, spawns, generators) is moved by up to 2.4 m or taken out.
Checks: `check_overlap.py` (models in each other), `check_ground.py` (every spawn, zone, house, ladder and generator can be walked to by a body 80 cm wide), `check_routes.py` (every way).
What still touches does so on purpose: gates in their walls, corners of the blast wall, rubble and barricades across a kerb, steps on parapets.

## Look
- `render_shops.py` renders eight shop interiors (Cycles) into `T_CT_Shop`; the pane shader shows them with depth behind the glass. Signs, shops and rooms vary per house and a part of them is dark.
- Cloth (awnings, tents, washing, sandbags) uses its own fabric shader; edges are bevelled on export by `TB.soften` in `build_kit.py`.
- Air: clear near, blue-grey far. The distance of the fog is set per map in `LESessionSubsystem.cpp`; `LEStormWeather` darkens and thickens it below the street.
- Ship a mesh **together with its `_COL.fbx`**. A new house with an old collision mesh leaves invisible blocks on its roof. `Tools/test_routes.py` finds them (bridge, landing).
