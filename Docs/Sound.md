# Sound

`ULEWorldSoundSubsystem` (`Source/LastExit/Audio`) runs on every machine by itself; nothing is replicated. It watches what a zombie already
shows (clip, hit serial, death, speed) and speaks for it.

* Voices: idle, chase, attack, hurt, death, scream, feeding. One mouth per zombie: the more urgent sound wins. At most 9 voices at once.
* Steps: leaves, grass, dirt, concrete, wood, metal, chosen by the name of the material under the foot, in time with the stride. For players
  only the soft grounds are added; hard floors come from the foley of the motion matching clips.
* Walls muffle (occlusion), distance takes the high frequencies.
* Forest: a wind bed (quiet indoors), creaking trees and breaking branches around the listener. Only in levels with an actor tagged `LE_Forest`.

Assets: `/Game/LastExit/Audio`, made by `Tools/make_world_sounds.py` from the recordings named in `ThirdPartyAssets.md`, imported by
`Tools/import_world_sounds.py`. Pistol, storm and generator sounds come
from `Tools/make_recorded_sounds.py` the same way. Every sound is an edited recording. The only added noise is a little breath in the zombie voices
and a soft low thump under the steps.
