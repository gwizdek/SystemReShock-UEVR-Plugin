# Hand animations from the game

The `ArmAnimation` generator makes the VR rig's hand animations that come from the game's own
arm animations, on the VR rig's skeleton `_CH_Hacker_Rig_Skeleton` (chunk 10):

| Asset in `/Game/Mods/VRBody/HandAnimations/` | What it is | Recording |
|---|---|---|
| `CHA_Hand_GrenadeArm_Left` | The game's grenade arm animation, mirrored from the right hand to the left hand, for a grenade held in the left hand (`documentation/pr/offhand-explosives.md`, "The arm animation in the left hand"). | `grenade_arm.json` |
| `CHA_Hand_ProxMineHold_Right` | The game's grip on the proximity mine, for the right hand. | `mine_hold.json` |
| `CHA_Hand_ProxMineHold_Left` | The same grip, mirrored onto the left hand. | `mine_hold.json` |

It also logs the left offsets of the explosive meshes (see "The explosives' offsets").

## Where the animations come from

The editor project does not have the game's animations, and no tool here decodes the cooked
animation data. So `capture_arm_animation.py` records them from the running game: it plays each
animation on the pawn's arms, paused, moves it with `Montage_SetPosition` to the times it needs,
and reads each bone relative to its parent with `GetSocketTransform`. It holsters the weapon
first, so only the played animation moves the bones, and draws it again at the end. The VR rig
copies only the fingers of the right hand from the pawn's arms, and the explosives' anim BPs copy
their parts, the bones `Prop1` to `Prop8`. Those are the bones that matter in VR.

**The grenade.** The grenades arm with the montage `CH_Hacker_Grenade_ArmToReadyHigh` (1.13 s).
The script reads it at 35 evenly spaced times. `grenade_arm.json` holds 20 right finger bones and
`Prop1` to `Prop8`, per frame.

**The proximity mine.** The game holds the mine with one grip. The fingers and the mine's place
in the hand are the same in `CH_Hacker_ProxMine_Idle`, `_HighIdle`, `_Ready` and `_Throw`. The
mine's arm montage, `CH_Hacker_ProxMine_Ready_Montage`, moves only the arms and `PropRoot`, so
there is no mine arm animation to record. The script plays the start of `CH_Hacker_ProxMine_Idle`
in the arms' montage slot `DefaultSlot` and reads two frames, one frame apart. `mine_hold.json`
holds the 20 right finger bones; the mine stays closed, so it has no `Prop` bones. It also holds
`PropRoot` and `RightHand` in the arms' component space, because the mine's mesh follows the
arms' `PropRoot`.

## What the generator does

- **Mirroring.** For the left assets the right finger tracks become left finger tracks, mirrored
  (`ArmAnimationMirror.h`). The mirror plane is the plane between `LeftHand` and `RightHand` in the
  reference pose, which lie at X = +50.124 and -50.124. Each bone pair gets a fixed axis flip from
  the reference pose, so the mirror needs no assumption about how the rig's bone axes are set up.
  `CHA_Hand_ProxMineHold_Right` keeps the tracks as recorded.
- **Prop bones.** The `Prop1` to `Prop8` tracks of the grenade are kept as recorded. They move the
  grenade's parts relative to the grenade, which is the same in either hand.
- **Mirror check.** It compares the mirror with the mod's hand-made pose pairs `CHA_Hand_Grab`,
  `CHA_Hand_CanGrab` and `CHA_Hand_Pointing` and logs the largest difference per pair. Those pairs
  are not exact mirrors: the thumbs differ most (up to 59.5 degrees in `CHA_Hand_Grab`), and most
  other joints differ by whole 5-degree steps.

## The explosives' offsets

The right hand holds an explosive's mesh at the socket `RightHandGunSocket` of `_CH_Hacker_Rig`,
with the offset from its anim BP's `GetDefaultParams`. The left hand holds it at
`LeftHandItemSocket`, with the handler's `HeldGrenadeOffset` or `HeldMineOffset`. The left offset
is the mirror of the right one: the same mirror as the fingers, with the object's own X axis turned
around. The generator logs (`ArmAnimationOffsets.h`):

- the left mirror of each right offset in `ExplosiveRightOffsets` (`ArmAnimationGen.cpp`), which
  must be the same as the anim BPs' values. For the frag grenade the log gives the handler's
  `HeldGrenadeOffset`, which checks the mirror;
- the game's place for the mine, `PropRoot` relative to `RightHand` in `mine_hold.json`, at both
  sockets. The game's arms and the VR rig have the same right hand frame, so this is where the
  game has the mine. In VR the mine then sticks out between the fingers, so the mine's left
  offset was tuned by eye in the game instead, and the right offset is its mirror.

The offsets are not written into any asset. After a change of a right offset, change it in
`ExplosiveRightOffsets`, run the generator and copy the logged left offset into
`ExplosivesHandlerGen/ExplosivesHandlerMembers.cpp` (the `ExplosivesHandler` generator).

## Running it

The game must run with UEVR and the UEVR MCP plugin, with a save in Citadel Station whose
inventory holds a frag grenade manager and a proximity mine manager. Equip the proximity mine once
after the game starts, so that the game has loaded its idle animation. Then close the Unreal
editor and run, from the repository root:

```powershell
python tools\AssetGen\Resources\ArmAnimation\capture_arm_animation.py
.\tools\AssetGen\GenerateAssets.ps1 -Only ArmAnimation -Overwrite
```

The JSON files hold the game's own animation data, so they are not in git (`.gitignore`). Record
them again on a new machine before running the generator.
