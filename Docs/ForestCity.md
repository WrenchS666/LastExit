# L_Grayhollow

A mill town that the forest has taken back. No real place, no real brands. 310 x 310 m to play, wooded hills around it.

## Where things come from
* Trees, ground plants, rocks, wood, cars, street furniture, every surface texture: **Poly Haven scans (CC0)**, downloaded to
  `SourceArt/Downloaded` (not in Git; list in `Docs/ThirdPartyAssets.md`).
* Tall firs: grown by `nature.py`. Trunk with scanned pine bark, branches as cards composed from the scanned fir twigs, four detail levels.
* Buildings, the plan, the terrain: made by script in `Tools/forestcity`.

## Rebuild
```
python3 Tools/forestcity/textures.py <SourceArt/Downloaded> <src>/tex     # fir cards, shop signs, which scan is which surface
python3 Tools/forestcity/nature.py   <SourceArt/Downloaded> <src>/tex <src>/fbx all
python3 Tools/forestcity/layout.py   <src>                                # plan, terrain, forest: fc_level.json, fc_height.png, terrain.npz, fc_plan.png
python3 Tools/forestcity/nature.py   <SourceArt/Downloaded> <src>/tex <src>/fbx terrain
python3 Tools/forestcity/build_fx.py  <src>/fbx
python3 Tools/forestcity/build_kit.py <src>/fbx
python3 Tools/make_recorded_sounds.py <recordings> SourceArt/Generated/Pistol <src>/snd
```
`<src>` = `SourceArt/Generated/ForestCity`. Then in the editor `py Tools/forestcity/build_map.py`: imports what changed and replaces only
the actors tagged `LE_FC`. `STAGES = ["map"]` before it rebuilds the level alone.

## Plan
One quarter is designed once and turned by 90 degrees three times, so all teams have the same distances; its buildings differ.
A way in: woods with trails, cabins on the old logging road, the blocks of the town, the ring road, the walled hospital.

| Part | What it does |
|---|---|
| Woods | cover and noise: leaves and twigs under foot, fallen trees over the roads |
| Cabins and town houses | enterable: stairs, windows to climb, roof hatches |
| Clock tower, sawmill, church, market hall | one generator each |
| Hospital, 9 floors | the climb to the extraction |

## Systems
* `ALEPowerStation`: interact to crank; `StationsRequired` (3) open `Gates`; `ALEGameState::HasPower` gates the extraction phase.
* `ALEStormWeather`: rain and splashes are two static meshes placed around the camera by their material. They stop under roofs with the
  height map `T_FC_Height` (R high byte, G low byte, 0-4000 cm over 310 m). **After moving buildings run `layout.py` and re-import**, or it rains inside.
* `M_FC_Surface`: scan + moss that climbs from the ground and sits on ledges + wetness and puddles where it rains.
* `M_FC_GroundMix`: five scans, painted by the vertex colours of the terrain (red road, green trail, blue moss, alpha wet).
* Forest: one actor per model with instances (tag `LE_Forest`; the sound subsystem looks for it), wind in the materials.
* `ULEWorldSoundSubsystem`: zombie voices, footsteps by surface, wind and creaking trees. See `Sound.md`.

## Tests
`py Tools/run_grayhollow_test.py`: spawns, nav paths, the hospital route with real input, ladders, generators, gates, phase.

## Watch out
* Nanite stays off: with Lumen and virtual shadow maps it crashed the GPU driver on the development machine.
* Import a few meshes per frame (the script does): one long blocking import crashed it too.
