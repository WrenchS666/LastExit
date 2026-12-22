# L_OldQuarter

Everything is made in this repository, by script: no downloaded models, textures or recordings.

## Rebuild
```
python3 Tools/oldquarter/make_textures.py <src>/tex        # numpy, OpenCV, scipy, Pillow
python3 Tools/oldquarter/oq_layout.py     <src>            # the city plan: oq_level.json, oq_height.png, oq_plan.png
python3 Tools/oldquarter/build_kit.py     <src>/fbx        # Blender as a module (bpy)
python3 Tools/oldquarter/build_fx.py      <src>/fbx        # rain, splash and flame cards
python3 Tools/oldquarter/make_storm_sounds.py <src>/snd
```
`<src>` = `SourceArt/Generated/OldQuarter` (not in Git: the imported assets are). Then in the editor
`py Tools/oldquarter/build_map.py`: imports what changed and replaces only the actors tagged `LE_OQ`.

## Plan
One quarter is designed once and turned by 90° three times, so no team has an advantage. Walking distance from a spawn to
the nearer hospital gate: 190–199 m, to the farther one 255–261 m (nav mesh).

| Part | What it does |
|---|---|
| 127 enterable houses | stairs, windows to climb, roof hatches |
| 294 closed buildings | street walls; roofs reachable by scaffold |
| Clock tower, factory, hamam, bazaar | one generator each, above the ground floor or deep inside |
| Hospital, 9 floors | the climb to the extraction |

## Systems
* `ALEPowerStation`: interact to crank; `StationsRequired` (3) open `Gates`; `ALEGameState::HasPower` gates the extraction phase.
* `ALEStormWeather`: rain and splashes are two static meshes placed around the camera by their material. They stop under roofs with the
  height map `T_OQ_Height` (R high byte, G low byte, 0–4000 cm over 310 m). Lightning comes from the server clock.
* `M_OQ_Surface`: wetness, puddles and rain rings, only where the height map says that it rains. **After moving buildings run
  `oq_layout.py` and re-import**, or it rains inside.
* `ULEFlashlightComponent`: torch (F), replicated.
* `ALEFlickerSpot`, `ALEFireLight`: failing lamps and barrel fires, local.

## Tests
`py Tools/run_oldquarter_test.py`: spawns, nav paths, the whole hospital route with real input, ladders, generators, gates, phase.

## Watch out
* Nanite stays off for these meshes: with Lumen and virtual shadow maps it crashed the GPU driver on the development machine.
* Import a few meshes per frame (the script does): one long blocking import crashed it too.
