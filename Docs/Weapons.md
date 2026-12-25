# Weapons

## Service pistol (`Weapon/LEPistolComponent`)
**Role:** it knocks down, it does not kill. A hit puts a zombie (`ALEZombieCharacter::Stun`) or a player of another team
(`ALECharacter::ApplyKnockdown`) on the ground and stuns them. Teammates and the own AI teammate are not affected.
No health damage. Players have 2 s of protection after getting up (`KnockdownProtection`).

| Key | |
| --- | --- |
| Left mouse / RT | fire (one shot per press) |
| Right mouse / LT | aim over the sights |
| R / RB | reload (15 rounds, spare magazines are unlimited for now) |
| H / Y | put away / draw |

**One hand, two hands:** the pistol is carried in the right hand (`HipOffset`, `HipTurn`), the left arm follows the walk.
Aiming and reloading bring the left hand onto the gun (`GetSupportAlpha`): less sway and recoil (x0.72 against x1.25).
While vaulting and climbing the gun hand moves with the body.

**Light:** clamped under the barrel (`SM_Pistol_Light`, `Tools/blender/build_pistol_light.py`, `Tools/import_pistol_light.py`).
F toggles it. The beam goes where the barrel points; with the gun low it stays roughly ahead. With the gun holstered or on a ladder
it shines from the chest (`ULEFlashlightComponent`).

**Handling (bodycam style):** no crosshair, the shot goes where the barrel points. The gun follows the mouse, the camera trails
behind it (`DeadZone`, `RecentreSpeed`). The gun sits on damped springs (`Spring`): turning, steps, landing and recoil
(`Recoil`: flip, kick, climb) push it. Walls push it back, then up (`BarrelClearance`); pressed against one it does not fire.
Sprinting lowers it; fire, aim and reload bring it up and pause the sprint.

**Reload:** worked in view (`ReloadOffset`, `ReloadTurn`): the old magazine drops, the left hand brings a new one up from the
belt, pushes it home with the heel of the hand and, with an empty gun, racks the slide. 1.75 s, 2.15 s from empty. Key poses:
`ULEPistolComponent::UpdateReload`; hand poses: `FLEGripPose::Get`, tuned in Blender from the player's eye.

**Hands on the world** (`UpdateContacts`, every machine): vaults plant the left hand on the obstacle, the gun hand swings along;
mantles and climbs use both hands, the gun lying on its side under the right palm, fingers hooked over the edge while hanging;
on a ladder the gun is holstered, hands and feet take the rungs in turn (rails above the last rung), the body is held upright (`SolveClimb`); in a slide the free hand trails on the floor.

**Body:** `FLEAnimNode_WeaponArms` puts both hands on the gun on the body everyone sees (measured from the skeleton's
reference pose, grip data in `FLEGripPose::Pistol`). The gun hangs from the right hand.

**A hit** (`Weapon/LEHitEffects`, on every machine; the shooter's own does not wait for the server): the bullet's push through a short
partial ragdoll at the bone (`ULEBodyJoltComponent`, not for legs), blood mist and drops both ways, a hole that stays on the body, a stain on
the wall behind it and on the ground, a pool where it comes to lie; the sound of the place (flesh, skull, limb), for the shooter also dry and
close over the ringing of the shot. Then the server throws the zombie down in the way that fits the place (`AI_Design.md`, Hit reactions).
There is no hit marker: body, blood and sound say it. `le.Weapon.Blood 0` and `le.Weapon.BodyJolt 0` turn the parts off.
Art: `Tools/make_blood.py` -> `Tools/import_blood.py`; sounds: `Tools/make_recorded_sounds.py` (`S_Hit_*`, `S_Blood_Splat_*`).

**Physics:** casings and dropped magazines are physics bodies.

**Networking:** the owner fires at once and sends muzzle, direction, hit point and target. The server checks state,
ammunition, rate, distance of the muzzle, angle to the view, distance of the point to the target and line of sight, applies
the effect and multicasts the shot. Hit-scan, no bullet drop.

**Assets:** `Tools/blender/build_pistol.py` (own model, no brand; bakes the textures), `Tools/make_recorded_sounds.py`
(recordings of a real 9 mm pistol), `Tools/import_pistol.py`. Test: `Tools/run_pistol_test.py` -> `Saved/LE_PistolTest.txt`, `Saved/PistolShots`.

## Abilities (`Player/LEAbilityComponent`)
| Key | |
| --- | --- |
| V | front kick: up to 3 zombies (or players of another team) in front within 2.1 m go down; 4 s cooldown |
| Q / LB | grapple hook: 4 to 28 m, pulls to the point in view (small `o` when it would hold), Space lets go; 6 s cooldown |

The kick is decided on the server (0.21 s after the press); the kicker's own machine plays thud and jolt at that moment if somebody stands there; the leg is moved by `FLEAnimNode_WeaponArms::SolveKick`. The hook is a predicted custom
movement mode (`PhysGrapple`, FLAG_Custom_2): client and server find the point from the view sent with the move. Test: `Tools/run_abilities_test.py`.

The pistol kills by body part; `le.Weapon.Lethal 0` brings back the rule that it only knocks down.
