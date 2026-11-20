# Arm animation for the left hand

The `ArmAnimation` generator makes `/Game/Mods/VRBody/HandAnimations/CHA_Hand_GrenadeArm_Left`
on the VR rig's skeleton `_CH_Hacker_Rig_Skeleton` (chunk 10). It is the game's grenade arm
animation, mirrored from the right hand to the left hand, for a grenade held in the left hand
(`documentation/pr/offhand-explosives.md`, "The arm animation in the left hand").

## Where the animation comes from

The grenades arm with the montage `CH_Hacker_Grenade_ArmToReadyHigh` (1.13 s) on the game's arm
skeleton. The VR rig copies only the fingers of the right hand from the pawn's arms, and
`ANIMBP_FragGrenade` copies the grenade's parts, the bones `Prop1` to `Prop8`. Those are the
bones that matter in VR.

The editor project does not have the game's animations, and no tool here decodes the cooked
animation data. So `capture_arm_animation.py` records the montage from the running game: it
plays it on the pawn's arms, paused, moves it with `Montage_SetPosition` to 35 evenly spaced
times, and reads each bone relative to its parent with `GetSocketTransform`. It holsters the
weapon first, so only the montage moves the bones, and draws it again at the end. The result is
`grenade_arm.json`: 20 right finger bones and `Prop1` to `Prop8`, per frame.

The proximity mine's arm montage, `CH_Hacker_ProxMine_Ready_Montage`, moves only the arms and
`PropRoot`, not the fingers or `Prop1` to `Prop8`. The VR hands show nothing of it, so there is
nothing to record for the mine.

## What the generator does

- The right finger tracks become left finger tracks, mirrored (`ArmAnimationMirror.h`). The mirror
  plane is the plane between `LeftHand` and `RightHand` in the reference pose, which lie at
  X = +50.124 and -50.124. Each bone pair gets a fixed axis flip from the reference pose, so the
  mirror needs no assumption about how the rig's bone axes are set up.
- The `Prop1` to `Prop8` tracks are kept as recorded. They move the grenade's parts relative to
  the grenade, which is the same in either hand.
- It compares the mirror with the mod's hand-made pose pairs `CHA_Hand_Grab`, `CHA_Hand_CanGrab`
  and `CHA_Hand_Pointing` and logs the largest difference per pair. Those pairs are not exact
  mirrors: the thumbs differ most (up to 59.5 degrees in `CHA_Hand_Grab`), and most other joints
  differ by whole 5-degree steps.

## Running it

The game must run with UEVR and the UEVR MCP plugin, with a save in Citadel Station whose
inventory holds a frag grenade manager. Then close the Unreal editor and run, from the
repository root:

```powershell
python tools\AssetGen\Resources\ArmAnimation\capture_arm_animation.py
.\tools\AssetGen\GenerateAssets.ps1 -Only ArmAnimation -Overwrite
```

`grenade_arm.json` holds the game's own animation data, so it is not in git (`.gitignore`). Record
it again on a new machine before running the generator.
