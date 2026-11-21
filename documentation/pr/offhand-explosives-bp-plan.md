# Offhand explosives: Blueprint change plan

> **Status: working plan for the editor work of `offhand-explosives.md`.** It lists every
> Blueprint and asset change, in the order to make them. Delete this file when the work is done.
> The VR options rows are not in it: they come from the AssetGen menu generator and the plugin.

**Rules for the whole plan**

- Only the mod's own assets change: `_BP_VRBody`, `_BP_HandInteractionComponent`,
  `_CH_Hacker_Rig_Skeleton`, its anim BP and `NS_ProjectileTrace`.
- A game class is only **dummied**: its dummy in the project gets the members the real class
  already has, with the same names, types and order, and no logic. Dummies stay outside
  `/Game/Mods/`, so they are cooked into chunk 0 and never shipped. In the game, the mod's
  Blueprints then find the real members by name.
- Steps 1 to 6 work with the current plugin: it already calls `TryGrab` on each grip press and
  `TryRelease` on each grip release. Only arming needs the plugin; until then I set
  `bHeldExplosiveArmed` from the MCP tools for tests. Step 7 changes functions the current plugin
  calls, so it waits for the plugin change.

## Step 1: dummies of game classes

| Dummy (create or open) | Add |
|---|---|
| `/Game/Blueprints/Hotbar/INTERF_HotbarSlottable` (new Blueprint Interface) | Nothing. Only the type is needed. |
| `/Game/Blueprints/Hotbar/COMP_Hotbar` (new Blueprint Class, parent `ActorComponent`) | Variable `HotbarSlots`: array of `INTERF_HotbarSlottable` (interface). Event dispatchers `OnAddedToHotbar` and `OnRemovedFromHotbar`, each with the inputs, in this order: `HotbarComponent` (`COMP_Hotbar` object reference), `SlottableObject` (`INTERF_HotbarSlottable` interface), `SlotIndex` (Integer). |
| `/Game/Blueprints/Characters/Hacker/PAWN_Hacker_Implant` (existing dummy) | Variable `COMP_Hotbar` (`COMP_Hotbar` object reference). Custom event `ReceiveInputForHotbarSlotByIndex` with inputs `SlotNumber` (Integer) and `Activate` (Boolean), no logic. In the game it is an event, not a function. |
| `/Game/Blueprints/Inventory/Items/Weapons/ITEM_WeaponBase` (existing dummy) | Variables `DisplayMesh` (Skeletal Mesh, **soft object** reference) and `AnimBP` (Anim Instance, **soft class** reference). |
| `/Game/Blueprints/Inventory/Items/Weapons/ITEM_HandheldConsumable_Base` (existing dummy) | Pure function `GetTotalConsumableItemCount` with the output `Result` (Integer), returning 0. |

Check that the existing dummies keep the game's parents: `WEAPON_GrenadeManager` and
`WEAPON_ProximityMineManager` → `ITEM_HandheldExplosive_Base` → `ITEM_HandheldConsumable_Base`
→ `ITEM_WeaponBase`, and `PAWN_Hacker_Implant` → `PAWN_Hacker_Simple`.

**Sound dummies.** Four empty Sound Cues at the game's paths, for the arm sounds and the fuse
beep:

| Path | Used for |
|---|---|
| `/Game/Sound/Weapon/Grenade/Weapon_Grenade_Shared_Initiate_Striker_Cue` | grenade arm |
| `/Game/Sound/Player/Foley/Grenade/Player_Foley_Grenade_Initiate_Cue` | grenade arm |
| `/Game/Sound/Player/Foley/Pipe/Player_Foley_Pipe_ReadySwing_Cue` | mine arm |
| `/Game/Sound/Weapon/Grenade/Weapon_Grenade_Shared_CountDown_Cue` | fuse beep, every 0.4 s |

The grenades take the beep from `GrenadeProjectile_Base` (`FuseBeepSoundCue`,
`MaxFuseBeepDuration` 0.4), so no projectile dummy is needed.

## Step 2: `_CH_Hacker_Rig_Skeleton`

- Add the socket `ExplosiveSlotSocket` on the bone **`Hips`**, moved to the right hip, a little in
  front of the body, where the left hand reaches across.
- Not on `RightUpLeg`: the anim BP can set that bone's scale to 0, and the slot mesh would vanish
  with it.

## Step 3: `_BP_VRBody`

**Components**

| Name | Class | Parent, socket | Settings |
|---|---|---|---|
| `ExplosiveSlotMesh` | Skeletal Mesh | `VRBodyMesh`, `ExplosiveSlotSocket` | No collision, Visible off, no mesh set |
| `HeldExplosiveMeshLeft` | Skeletal Mesh | `VRBodyMesh`, `LeftHandItemSocket` | No collision, Visible off, no mesh set. Leave the relative transform at zero: `ShowHeldExplosiveMesh` sets it for each type. |

**Variables**

| Name | Type | Default |
|---|---|---|
| `SlotExplosive` | `ITEM_HandheldExplosive_Base` object reference | none |
| `SlotExplosiveIndex` | Integer | -1 |
| `bExplosiveSlotEnabled` | Boolean | **true** (the plugin turns it off in the MFD and outside Citadel Station later) |
| `BoundHotbar` | `COMP_Hotbar` object reference | none |

**New functions**

- `FindSlotExplosive` (not pure; outputs `Manager`, an `ITEM_HandheldExplosive_Base` object
  reference, and `Index`, an Integer: the `HotbarSlots` index, 0 to 9): cast `HackerPawn` to `PAWN_Hacker_Implant`;
  if that fails, return none and -1. Loop over `COMP_Hotbar.HotbarSlots` with index. For each
  element, cast to `ITEM_HandheldExplosive_Base`; return the first one whose
  `GetTotalConsumableItemCount` is above 0, with its index. After the loop, return none and -1.
- `IsExplosiveSlotShown` (pure, returns Boolean): `bExplosiveSlotEnabled` AND
  `IsValid(SlotExplosive)` AND NOT `HandInteractionLeft.IsHoldingExplosive()`.
- `UpdateExplosiveSlot`: call `FindSlotExplosive` and store both outputs. If
  `IsExplosiveSlotShown`: `Load Asset Blocking` on `SlotExplosive.DisplayMesh`, cast to Skeletal
  Mesh, `ExplosiveSlotMesh.SetSkeletalMesh`, then `SetVisibility(true)`. Otherwise
  `SetVisibility(false)`.
- `SetExplosiveSlotEnabled`: a function, not pure, Access Specifier Public, one input `bEnabled`
  (Boolean), no outputs. The plugin calls it by these names, so keep them exactly.
  - Nodes: the entry node `Set Explosive Slot Enabled`; a `SET` node of the variable
    `bExplosiveSlotEnabled` (drag the variable in, choose Set); a call node `Update Explosive
    Slot` (Target: self). The editor shows the Boolean pins without the `b`: `Enabled` and
    `Explosive Slot Enabled`.
  - Wires:
    1. entry exec out → `SET` exec in;
    2. entry `Enabled` → `SET` input `Explosive Slot Enabled`;
    3. `SET` exec out → `Update Explosive Slot` exec in.
  - Left unconnected: the `SET` node's output pin, the call's `Target` pin (self) and its exec
    out. No Return node is needed.
  - No test for an unchanged value: a call with the same value updates the slot again and gives
    the same result.
  - Effect: with false, `IsExplosiveSlotShown` is false, so the slot mesh hides and
    `CanTakeFromSlot` fails for both hands. `UpdateExplosiveSlot` still runs `FindSlotExplosive`,
    so `SlotExplosive` and `SlotExplosiveIndex` stay current. With true, the slot shows again when
    the hotbar has an explosive and the left hand holds none.
  - It does not touch an explosive the left hand holds. The plugin calls
    `HandInteractionLeft.ReleaseHeldExplosive()` for that ("Automatic let-go" in
    `offhand-explosives.md`).
  - Only the plugin calls it, after the plugin change. Until then, test it from the MCP tools.
- Custom event `CustomEvent_HotbarChanged` in the event graph, with the inputs of the two
  dispatchers, in this order:

  | Input | Type |
  |---|---|
  | `HotbarComponent` | `COMP_Hotbar` object reference |
  | `SlottableObject` | `INTERF_HotbarSlottable` (the interface type) |
  | `SlotIndex` | Integer |

  The names, types and order must match the dispatchers, or Bind Event refuses the event. The
  easy way: drag from the red `Event` pin of the `Bind Event to OnAddedToHotbar` node (BeginPlay)
  and choose Add Custom Event; the editor creates the inputs itself. Rename it to
  `CustomEvent_HotbarChanged`. `OnRemovedFromHotbar` has the same inputs, so the same event binds
  to both.
  - Wire: event exec out → `Update Explosive Slot` exec in (Target: self). The three inputs stay
    unconnected.

**BeginPlay**

- After "Weapon Events Binded" (where `OnEquippedWeaponChanged`, `OnWeaponDrawn` and
  `OnWeaponHolstered` are bound): cast `HackerPawn` to `PAWN_Hacker_Implant`. On success, set
  `BoundHotbar` to its `COMP_Hotbar`, bind `OnAddedToHotbar` and `OnRemovedFromHotbar` to
  `CustomEvent_HotbarChanged`, and call `UpdateExplosiveSlot`. The pseudospace pawn fails the
  cast, so its slot stays empty.
- Where `HandInteractionLeft.OtherHandInteractable` is set: also set
  `HandInteractionLeft.HeldExplosiveMesh` to `HeldExplosiveMeshLeft`.

**EndPlay**

- Where the inventory events are unbound from `BoundHackerInventory`: if `BoundHotbar` is valid,
  unbind both hotbar dispatchers from it.

**Check after deploying:** the slot shows the explosive of the lowest hotbar slot (Save 46: the
frag grenade at slot 6), with the hand mesh `Grenades_Frag_Rig`. Moving the frag grenade out of
the hotbar in the MFD shows the EMP grenade.

## Step 4: `_BP_HandInteractionComponent`

**Variables**

| Name | Type | Default |
|---|---|---|
| `HeldExplosive` | `ITEM_HandheldExplosive_Base` object reference | none |
| `bHeldExplosiveArmed` | Boolean | false |
| `HeldExplosiveMesh` | Skeletal Mesh Component object reference | none (the VR body sets it) |
| `ExplosiveSlotSocketName` | Name | `ExplosiveSlotSocket` |
| `ExplosiveSlotReach` | Float | 10.0 |
| `FuseBeepTimer` | Timer Handle | |
| `HeldGrenadeOffset` | Transform | Location (-1.66, -0.37, 1.38), Rotation X 90, Y 0, Z 180 |
| `HeldMineOffset` | Transform | Location (0.34, -3.17, 0.38), Rotation X 180, Y 0, Z 180 |

The two offsets place the mesh relative to `LeftHandItemSocket`. They are the mirror images of
the right hand's offsets from `GetDefaultParams` of the mod's anim BPs: the grenade at
(-2, -1, -2.8) and the mine at rotation X 90, both at `RightHandGunSocket`. The mirror flips
the object's own X axis, as `LeftHandItemSocket` does for `RightHandItemSocket`. If the grenade's
spoon then faces the wrong way, use Rotation X 90, Y 0, Z 0 instead (the same place, turned 180
degrees about the grenade's Y axis).

**New functions**

- `IsHoldingExplosive` (pure): `IsValid(HeldExplosive)`.
- `GetHeldExplosiveCategory` (pure): `HandheldProximityMine` when `HeldExplosive` casts to
  `WEAPON_ProximityMineManager`, otherwise `HandheldGrenade`.
- `CanTakeFromSlot` (returns Boolean): `HeldItemCategory == None` AND NOT
  `IsChannelingWeaponSource` AND NOT `IsSnappedToInteractionSource` AND
  `VRBodyRef.IsExplosiveSlotShown()` AND `IsReachingSocket(ExplosiveSlotSocketName,
  ExplosiveSlotReach)`.
- `TryTakeFromSlot` (returns Boolean): if NOT `CanTakeFromSlot`, return false.
  - Main hand (`bIsMainHand`): cast `VRBodyRef.HackerPawn` to `PAWN_Hacker_Implant` and call
    `ReceiveInputForHotbarSlotByIndex(VRBodyRef.SlotExplosiveIndex + 1, true)`. The event takes
    the slot number, which is the index plus 1. Return true.
  - Offhand: `TakeHeldExplosive(VRBodyRef.SlotExplosive)`, return true.
- `TakeHeldExplosive(Manager)`: set `HeldExplosive`; `SetHeldItemCategory(GetHeldExplosiveCategory())`;
  `ShowHeldExplosiveMesh`; `VRBodyRef.UpdateExplosiveSlot()`.
- `ShowHeldExplosiveMesh`:
  1. `HeldExplosiveMesh.SetRelativeTransform`: `HeldMineOffset` when `GetHeldExplosiveCategory()`
     is `HandheldProximityMine`, otherwise `HeldGrenadeOffset` (a Select node);
  2. `HeldExplosiveMesh.SetSkeletalMesh(Load Asset Blocking(HeldExplosive.DisplayMesh))`;
  3. `HeldExplosiveMesh.SetAnimInstanceClass(Load Class Asset Blocking(HeldExplosive.AnimBP))`;
  4. on `HeldExplosiveMesh.GetAnimInstance`, through the interface `_BI_VRWeapon`:
     `SetSourceMesh(VRBodyRef.VRBodyMesh)`, then `UseSourceMesh(true)` for a grenade and
     `UseSourceMesh(false)` for the mine. The mine's parts then stay still: the VR rig's
     `Prop1` to `Prop8` only carry the grenade animation;
  5. `HeldExplosiveMesh.SetVisibility(true)`.
- `ReleaseHeldExplosive`: if NOT `IsHoldingExplosive`, return. `SetHeldExplosiveArmed(false)`;
  clear `HeldExplosive`; `SetHeldItemCategory(None)`; `HeldExplosiveMesh.SetVisibility(false)`;
  `VRBodyRef.UpdateExplosiveSlot()`.
- `SetHeldExplosiveArmed(bArmed)`: return when `bArmed` equals `bHeldExplosiveArmed`, or when
  `bArmed` is true and NOT `IsHoldingExplosive`. Set `bHeldExplosiveArmed`.
  - Armed, grenade: `Spawn Sound Attached` of the two grenade arm cues to `HeldExplosiveMesh`;
    `Set Timer by Event`, looping, 0.4 s, to a custom event `FuseBeep` that spawns the countdown
    cue attached to `HeldExplosiveMesh`; store the handle in `FuseBeepTimer`.
  - Armed, mine: `Spawn Sound Attached` of the mine arm cue. No beep.
  - Not armed: `Clear and Invalidate Timer by Handle` on `FuseBeepTimer`.

**Changes to existing functions**

| Function | Change |
|---|---|
| `TryGrab` | First node: if `TryTakeFromSlot` returns true, return. Then the existing first test `IsHoldingWeapon` becomes `IsHoldingWeapon OR IsHoldingExplosive`. |
| `TryRelease` | First node: if `IsHoldingExplosive`, call `ReleaseHeldExplosive` and return. |
| `HandleEventWeaponDrawn` | In the branch where the weapon is for this hand (before `WeaponRef` is set): if `IsHoldingExplosive`, call `ReleaseHeldExplosive` first, because the drawn item takes the hand. In the branch where it is for the other hand: the last step sets the category to `PickupItem` or `None`; before it, if `IsHoldingExplosive`, call `SetHeldItemCategory(GetHeldExplosiveCategory())` instead. |
| `HandleEventWeaponHolstered` | The same as the second part above, in its branch that clears the hand. |
| `IsEmptyHand` | Add `IsHoldingExplosive` to the OR chain. |
| `HandleWeaponInteractionSources` | Add `IsHoldingExplosive` to the first OR (`IsHoldingWeapon`, `IsGrabbingItem`, `IsIndexFingerActive`). |
| `HandleOverlappingInteractable`, `HandleOverlappingIndexFinger` | The first test `IsHoldingWeapon` becomes `IsHoldingWeapon OR IsHoldingExplosive`. |
| `HandleCollidingIndexFinger` | The `IsHoldingWeapon` test becomes `IsHoldingWeapon OR IsHoldingExplosive`. |
| Event graph, tick | At the start: if `IsHoldingExplosive` AND `HeldExplosive.GetTotalConsumableItemCount() == 0`, call `ReleaseHeldExplosive`. After the `IsHoldingWeapon` pose branch: if `IsHoldingExplosive`, set `InteractionPoseWeight` to 1 and `InteractionPose` to `HoldItem`. |

**Check after deploying:**

- The left grip at the slot takes the grenade: `HeldItemCategory` = `HandheldGrenade`, the mesh is
  in the left hand, the slot is empty, the item counts are unchanged.
- Releasing the grip lets go of it and the slot shows it again.
- The right grip at the slot, with an empty right hand, equips the slot explosive.
- Drawing a gun with the item selector keeps the left hand's grenade.
- Throwing or using the last item of the held type empties the left hand.

## Step 5: `_CH_Hacker_Rig_Skeleton_AnimBlueprint`

**Variables**, set in `BlueprintUpdateAnimation` next to the other reads of
`LeftHandInteractionComponent`:

- `LeftHandHoldsGrenade` = `LeftHandInteractionComponent.HeldItemCategory == HandheldGrenade`;
- `LeftHandGrenadeArmed` = `LeftHandHoldsGrenade` AND `LeftHandInteractionComponent.bHeldExplosiveArmed`.

**AnimGraph**, in the local-space part after the existing left finger layer (the layered blend
on the `LeftInHand*` bones):

1. A new state machine `LeftGrenade` with two states:
   - `Hold`: Sequence Evaluator of `CHA_Hand_GrenadeArm_Left`, explicit time 0 (the grip, with
     the grenade closed);
   - `Arm`: Sequence Player of `CHA_Hand_GrenadeArm_Left`, **Loop Animation off**, so it stops on
     the last frame (the grenade open). Tick "Always Reset on Entry" on the state if the option
     is there, so each arming plays from the start.
   - Transitions: `Hold` → `Arm` when `LeftHandGrenadeArmed`; `Arm` → `Hold` when it is false;
     0.1 s blend.
2. A Layered Blend per Bone: base pose = the existing pose, blend pose = `LeftGrenade`, branch
   filters `LeftInHandThumb`, `LeftInHandIndex`, `LeftInHandMiddle`, `LeftInHandRing`,
   `LeftInHandPinky` and `Prop1` to `Prop8`, all with depth 0.
3. A Blend Poses by Bool on `LeftHandHoldsGrenade`: true = the layered blend, false = the
   existing pose, 0.1 s blend.

This layer must come after any copy from the pawn's arms that touches the left fingers or the
`Prop` bones, so it wins.

**Check after deploying:** with a grenade in the left hand, I set `bHeldExplosiveArmed` to true
through the MCP tools: the left fingers play the arm motion once and the grenade opens. Setting
it to false closes the grenade and the fingers go back to the grip.

## Step 6: package and deploy

Package the Core pak and deploy it (`scripts\deploy-paks.ps1`). I regenerate the BridgeSDK, test
steps 3 to 5 in the game with the simulator, and start the plugin work.

## Step 7: the path per hand (together with the plugin change)

The current plugin calls `StartProjectileTrace()`, `ProjectileTrace(StartPosition, ForwardVector,
GravityZ)` and `StopProjectileTrace()` without a hand. Make this step when I switch the plugin, in
the same pak.

- `_BP_VRBody`: components `ExplosiveProjectileTraceLeft` (child of `MotionControllerLeft`) and
  `ExplosiveProjectileTraceRight` (child of `MotionControllerRight`), both `NS_ProjectileTrace`
  with a zero relative transform and the settings of the current `ExplosiveProjectileTrace`.
- Pure function `GetProjectileTrace(Hand)`, output `Result` (Niagara Component): a `Select` on
  `Hand`, Left = `ExplosiveProjectileTraceLeft`, Right = `ExplosiveProjectileTraceRight`.
- `StartProjectileTrace(Hand)` and `StopProjectileTrace(Hand)`: the nodes they have now
  (`SetVisibility(true)` + `ReinitializeSystem`, `SetVisibility(false)` + `Deactivate`) on
  `GetProjectileTrace(Hand)`.
- `ProjectileTrace(Hand, StartPosition, ForwardVector, GravityZ)`. The inputs stay in world
  space.
  1. Branch on `GetProjectileTrace(Hand).IsVisible`. The start and stop functions set the
     visibility, so no active flag is needed.
  2. True: `Make Array [HackerPawn, self]` → `Predict Projectile Path By TraceChannel` with all
     its pins as now.
  3. `SET TraceTransform` (local Transform) = `GetProjectileTrace(Hand).GetWorldTransform`.
  4. `For Each Loop` over `Out Path Positions`. Loop body: `LocalPoints` (local Vector array) →
     `Add`, item = `Inverse Transform Location(TraceTransform, Array Element)`. With Local Space on,
     Niagara reads the points relative to the component.
  5. Completed: `SetNiagaraArrayVector(GetProjectileTrace(Hand), 'User.PointArray', LocalPoints)`.
  6. Delete the unused local `LaunchVelocity`.
- Remove `ExplosiveProjectileTrace` and `bProjectileTraceActive`.
- `NS_ProjectileTrace`: emitter property Local Space on.
