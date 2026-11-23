# Offhand explosives: Blueprint change plan with `_BP_ExplosivesHandlerComponent`

> **Status: alternative working plan to `offhand-explosives-bp-plan.md`.** It moves the explosive
> logic of that plan's Step 4 out of `_BP_HandInteractionComponent` into a new component,
> `_BP_ExplosivesHandlerComponent`. Steps 1, 2, 3 and 6 of that plan stay as they are. This plan replaces
> its Steps 4 and 5 and changes small parts of Step 3. Choose one of the two plans and delete the
> other. Delete this file when the work is done.
>
> **Step A is done:** the AssetGen generator `ExplosivesHandler` made
> `/Game/Mods/VRBody/_BP_ExplosivesHandlerComponent` (chunk 10), including the disarm animation
> members of Step F, `TryReturnToBackpack` of Step G and the `HeldMineOffset` of Step H. Steps B
> to I are done in the editor; Step I's material comes from the generator `SlotPlaceholder`.

## Why a separate component

`_BP_HandInteractionComponent` (HIC below) had 42 variables and 22 functions before the explosive
work. Step 4 of the other plan adds 8 variables, 8 functions and a tick check to it.

With this plan, `_BP_ExplosivesHandlerComponent` owns everything about the explosive: the slot pick-up, the
held mesh, arming, the sounds, the fuse beep and the count check. HIC keeps only the places where
its own logic must know that the hand holds an explosive: grab and release, draw and holster, the
"hand is busy" tests and the hand pose.

**Rule for the split:** the handler may read and call HIC (`HeldItemCategory`,
`IsChannelingWeaponSource`, `IsSnappedToInteractionSource`, `bIsMainHand`, `IsReachingSocket`,
`SetHeldItemCategory`). HIC calls the handler only through the hooks in Step B.

**Why a SceneComponent under the motion controller:** HIC, `_BP_GrabEnablingComponent` and
`_BP_InteractablesHighlighter` already sit there, one per hand. The handler follows the same
pattern: each hand gets its own handler, and the handler is where the hand is. Nothing in this plan
needs its location yet, but later hand-placed parts (for example a throw origin) can use it.

**One handler per hand.** The left handler takes and holds the explosive (offhand). The right
handler only equips the slot explosive through the game when the empty right hand grips at the
slot (main hand). The right handler never gets a `HeldExplosiveMesh`, so it cannot hold one.

## Starting point

What the project has now (read from the project files):

- Steps 1 to 3 of the other plan are done.
- HIC has these Step 4 members: `HeldExplosive`, `HeldExplosiveMesh`, `ExplosiveSlotSocketName`,
  `ExplosiveSlotReach`, `FuseBeepTimer`, `HeldGrenadeOffset`, `HeldMineOffset` and the pure
  function `IsHoldingExplosive`. `bHeldExplosiveArmed` is not there.
- `_BP_VRBody` BeginPlay sets `HandInteractionLeft.HeldExplosiveMesh` to `HeldExplosiveMeshLeft`.
- `_BP_VRBody.IsExplosiveSlotShown` calls `HandInteractionLeft.IsHoldingExplosive()`.

Work in the order of the steps. Each step compiles on its own.

## Step A: create `_BP_ExplosivesHandlerComponent`

Claude generates this Blueprint with the AssetGen generator `ExplosivesHandler`.
`offhand-explosives-bp-plan-handler-step1.md` lists what to do before that. The rest of this step
is the specification the generator follows.

Blueprint Class, parent **Scene Component**, at
`/Game/Mods/VRBody/_BP_ExplosivesHandlerComponent`, next to HIC. Its name starts with `_`, so the
BridgeSDK generator picks it up by itself.

**Variables**

| Name | Type | Default |
|---|---|---|
| `VRBodyRef` | `_BP_VRBody` object reference | none (BeginPlay sets it) |
| `HandInteraction` | `_BP_HandInteractionComponent` object reference | none (the VR body sets it) |
| `HeldExplosive` | `ITEM_HandheldExplosive_Base` object reference | none |
| `bHeldExplosiveArmed` | Boolean | false |
| `bHeldExplosiveDisarming` | Boolean | false (true while the disarm animation plays) |
| `DisarmAnimationTimer` | Timer Handle | |
| `HeldExplosiveMesh` | Skeletal Mesh Component object reference | none (the VR body sets it, left hand only) |
| `ExplosiveSlotSocketName` | Name | `ExplosiveSlotSocket` |
| `ExplosiveSlotReach` | Float | 10.0 |
| `FuseBeepTimer` | Timer Handle | |
| `HeldGrenadeOffset` | Transform | Location (-1.36, -0.37, 1.38), Rotation X 91.1, Y 0, Z -170: the mirror of the right hand's (-1.7, -1, -2.8), X 1.1, Y -10, Z 0 at `RightHandGunSocket` |
| `HeldMineOffset` | Transform | Location (2.77, -2.11, 1.18), Rotation X -165.34, Y -3.06, Z 135.13: tuned by eye in the game; the right hand's mine offset is its mirror (Step H) |

The editor cannot move variables from one Blueprint to another. Create them new here, with the same
names and defaults as in HIC. Step E deletes the HIC copies.

**Functions**

In the lists below, "→" is the exec order, and the text in brackets says where an input pin gets
its value.

- `IsHoldingExplosive`: pure, output `Result` (Boolean).
  `Result` = `IsValid(HeldExplosive)`.
- `GetHeldExplosiveCategory`: pure, output `Result` (`_ENUM_ItemCategory`).
  `Cast To WEAPON_ProximityMineManager` (Object = `HeldExplosive`). Success → Return (`Result`
  `HandheldProximityMine`). Cast Failed → Return (`Result` `HandheldGrenade`).
- `CanTakeFromSlot`: not pure, output `Result` (Boolean). It is not pure because the Branch nodes
  stop it before it reads through a reference that is not set.
  1. Branch on `IsValid(HandInteraction) AND IsValid(VRBodyRef)`. False → Return (`Result` false).
  2. True → `HandInteraction.IsReachingSocket` (`InTogglerName` = `ExplosiveSlotSocketName`,
     `InRange` = `ExplosiveSlotReach`). It is not pure, so it runs as a step of its own.
  3. Branch on one AND node: `HandInteraction.HeldItemCategory == None`, NOT
     `HandInteraction.IsChannelingWeaponSource`, NOT `HandInteraction.IsSnappedToInteractionSource`,
     `VRBodyRef.IsExplosiveSlotShown()` and the `IsReachingSocket` result.
  4. True → Return (`Result` true). False → the Return of step 1 (`Result` false).
- `TryTakeFromSlot`: not pure, output `Result` (Boolean).
  1. Branch on `CanTakeFromSlot()`. False → Return (`Result` false).
  2. Branch on `HandInteraction.bIsMainHand`.
  3. Main hand (true): `Cast To PAWN_Hacker_Implant` (Object = `VRBodyRef.HackerPawn`). Cast
     failed → Return (`Result` false). Success →
     `ReceiveInputForHotbarSlotByIndex` (Target = the cast result, `SlotNumber` =
     `VRBodyRef.SlotExplosiveIndex + 1`, `Activate` = true) → Return (`Result` true). The event
     takes the slot number, which is the index plus 1.
  4. Offhand (false): Branch on `IsValid(HeldExplosiveMesh)`. False → Return (`Result` false).
     True → `TakeHeldExplosive` (`Manager` = `VRBodyRef.SlotExplosive`) → Return (`Result` true).
- `TakeHeldExplosive`: input `Manager` (`ITEM_HandheldExplosive_Base` object reference).
  `SET HeldExplosive` (`Manager`) → `HandInteraction.SetHeldItemCategory`
  (`ItemCategory` = `GetHeldExplosiveCategory()`) → `ShowHeldExplosiveMesh` →
  `VRBodyRef.UpdateExplosiveSlot`.
- `ShowHeldExplosiveMesh`: no inputs.
  1. `HeldExplosiveMesh.SetRelativeTransform` (`New Relative Transform` = `Select Transform`:
     `A` = `HeldMineOffset`, `B` = `HeldGrenadeOffset`, `Pick A` =
     `GetHeldExplosiveCategory() == HandheldProximityMine`).
  2. `Load Asset Blocking` (`Asset` = `HeldExplosive.DisplayMesh`) → `HeldExplosiveMesh.SetSkeletalMesh`
     (`New Mesh` = the loaded asset, through a pure `Cast To SkeletalMesh`). In UE 4.27 the load
     node returns a plain Object for a soft reference, so the cast is needed.
  3. `Load Class Asset Blocking` (`Asset Class` = `HeldExplosive.AnimBP`) →
     `HeldExplosiveMesh.Set Anim Instance Class` (the UFunction `SetAnimClass`, `New Class` = the
     loaded class). It takes any class, so no cast is needed.
  4. `SetSourceMesh` of the interface `_BI_VRWeapon` (Target = `HeldExplosiveMesh.GetAnimInstance()`,
     source mesh = `VRBodyRef.VRBodyMesh`) → `UseSourceMesh` of `_BI_VRWeapon` (same Target, value =
     `GetHeldExplosiveCategory() == HandheldGrenade`). The mine's parts then stay still: the VR
     rig's `Prop1` to `Prop8` only carry the grenade animation.
  5. `HeldExplosiveMesh.SetCustomPrimitiveDataFloat` (`Data Index` 5, `Value` 1.0). The grenade
     material's lights take their strength from this index and stay dark without it. The game
     writes `1 - Disable` there on its own grenade meshes; the editor cannot read that value,
     because the game's `CoreGameFunctionLibrary` is not in the project.
  6. `HeldExplosiveMesh.SetVisibility` (`New Visibility` true).
- `ReleaseHeldExplosive`: no inputs.
  1. Branch on `IsHoldingExplosive()`. False → end.
  2. `SetHeldExplosiveArmed` (`bArmed` false) → `EndDisarmAnimation` → `SET HeldExplosive`
     (nothing wired, so none) → `HandInteraction.SetHeldItemCategory` (`None`) →
     `HeldExplosiveMesh.SetVisibility` (false) → `VRBodyRef.UpdateExplosiveSlot`.
- `TryReturnToBackpack`: not pure, output `Result` (Boolean). The hand keeps its explosive when
  the grip opens. A grip release puts it back in the backpack zone, as the main hand's release
  there holsters its weapon, and at the slot, within the same reach as taking from it.
  1. `HandInteraction.IsReachingSocket` (`InTogglerName` = `ExplosiveSlotSocketName`, `InRange` =
     `ExplosiveSlotReach`), as in `CanTakeFromSlot`.
  2. Branch on `IsHoldingExplosive()` AND (`HandInteraction.IsReachingBackpack` OR the return
     value of step 1).
  3. True → `ReleaseHeldExplosive` → Return (`Result` true). False → Return (`Result` false).
- `SetHeldExplosiveArmed`: input `bArmed` (Boolean).
  1. Branch on `bArmed == bHeldExplosiveArmed` OR (`bArmed` AND NOT `IsHoldingExplosive()`).
     True → end.
  2. `SET bHeldExplosiveArmed` (`bArmed`) → Branch on `bArmed`.
  3. Armed: `EndDisarmAnimation` → Branch on `GetHeldExplosiveCategory() == HandheldGrenade`.
  4. Armed, grenade: `Spawn Sound Attached` (`Sound` = `Weapon_Grenade_Shared_Initiate_Striker_Cue`,
     `Attach to Component` = `HeldExplosiveMesh`) → `Spawn Sound Attached`
     (`Player_Foley_Grenade_Initiate_Cue`, the same component) → `Set Timer by Event` (`Event` =
     the custom event `FuseBeep`, `Time` 0.4, `Looping` true) → `SET FuseBeepTimer` (the timer's
     return value).
  5. Armed, mine: `Spawn Sound Attached` (`Player_Foley_Pipe_ReadySwing_Cue`, `HeldExplosiveMesh`).
     No beep.
  6. Not armed: `Clear and Invalidate Timer by Handle` (`Handle` = `FuseBeepTimer`) → Branch on
     `GetHeldExplosiveCategory() == HandheldGrenade`. Grenade: `SET bHeldExplosiveDisarming`
     (true) → `Set Timer by Event` (`Event` = the custom event `EndDisarmAnimation`, `Time` = the
     length of `CHA_Hand_GrenadeArm_Left`, `Looping` false) → `SET DisarmAnimationTimer`. The
     generator reads the length from the animation. A mine has no hand animation.

**Event graph**

- `Event BeginPlay` → `Cast To _BP_VRBody` (Object = `GetOwner()`) → on success
  `SET VRBodyRef` (the cast result). The component's BeginPlay runs before the VR body's BeginPlay,
  which sets `HandInteraction` and `HeldExplosiveMesh` a moment later. Nothing here needs them.
- `Event Tick` → Branch on `IsHoldingExplosive()` → true: Branch on
  `HeldExplosive.GetTotalConsumableItemCount() == 0` → true: `ReleaseHeldExplosive`. This is the
  count check of the other plan's HIC tick. It also runs when the explosive is armed.
- Custom event `FuseBeep` → `Spawn Sound Attached`
  (`Weapon_Grenade_Shared_CountDown_Cue`, `HeldExplosiveMesh`).
- Custom event `EndDisarmAnimation` → `Clear and Invalidate Timer by Handle` (`Handle` =
  `DisarmAnimationTimer`) → `SET bHeldExplosiveDisarming` (false). Its timer runs it when the
  disarm animation ends. Arming and `ReleaseHeldExplosive` call it to end the animation early;
  clearing the timer stops a second run.

Keep "Start with Tick Enabled" on in the class defaults.

## Step B: hooks in `_BP_HandInteractionComponent`

**New variable:** `ExplosivesHandler` (`_BP_ExplosivesHandlerComponent` object reference, default none). The
VR body sets it.

**Changed function:** `IsHoldingExplosive` stays in HIC and keeps its name, so the HIC functions
below can use it. It now asks the handler:

1. Branch on `IsValid(ExplosivesHandler)`.
2. True → Return (`Result` = `ExplosivesHandler.IsHoldingExplosive()`).
3. False → Return (`Result` false).

A pure function may hold a Branch and two Return nodes.

**Changes to existing functions**

| Function | Change |
|---|---|
| `TryGrab` | First nodes: Branch on `IsValid(ExplosivesHandler)` → true: Branch on `ExplosivesHandler.TryTakeFromSlot()` → true: return. Every other path goes on to the existing first node. Then the existing first test `IsHoldingWeapon` becomes `IsHoldingWeapon OR IsHoldingExplosive()`. |
| `TryRelease` | First node: Branch on `IsHoldingExplosive()` → true: `ExplosivesHandler.TryReturnToBackpack`, then return (Step G). |
| `HandleEventWeaponDrawn` | In the branch where the weapon is for this hand (before `WeaponRef` is set): if `IsHoldingExplosive()`, call `ExplosivesHandler.ReleaseHeldExplosive` first, because the drawn item takes the hand. In the branch where it is for the other hand: the last step sets the category to `PickupItem` or `None`. Before it, if `IsHoldingExplosive()`, call `SetHeldItemCategory(ExplosivesHandler.GetHeldExplosiveCategory())` instead. |
| `HandleEventWeaponHolstered` | The same as the second part above, in its branch that clears the hand. |
| `IsEmptyHand` | Add `IsHoldingExplosive()` to the OR chain. |
| `HandleWeaponInteractionSources` | Add `IsHoldingExplosive()` to the first OR (`IsHoldingWeapon`, `IsGrabbingItem`, `IsIndexFingerActive`). |
| `HandleOverlappingInteractable`, `HandleOverlappingIndexFinger` | The first test `IsHoldingWeapon` becomes `IsHoldingWeapon OR IsHoldingExplosive()`. |
| `HandleCollidingIndexFinger` | The `IsHoldingWeapon` test becomes `IsHoldingWeapon OR IsHoldingExplosive()`. |
| Event graph, tick | After the `IsHoldingWeapon` pose branch: if `IsHoldingExplosive()`, set `InteractionPoseWeight` to 1 and `InteractionPose` as Step D says. The count check is in the handler's tick, not here. |

These are the same places as in the other plan's Step 4. Only the calls into the explosive go to
`ExplosivesHandler`.

## Step C: `_BP_VRBody`

**Components**

| Name | Class | Parent | Settings |
|---|---|---|---|
| `ExplosivesHandlerLeft` | `_BP_ExplosivesHandlerComponent` | `MotionControllerLeft` | Relative transform zero |
| `ExplosivesHandlerRight` | `_BP_ExplosivesHandlerComponent` | `MotionControllerRight` | Relative transform zero |

**BeginPlay.** Delete the node `SET HandInteractionLeft.HeldExplosiveMesh` (after the two
`OtherHandInteractable` sets). In its place, chained in this order before the
`AddDebugMessage('[VRBody | BeginPlay] Added Ignored Actors')` node:

1. `SET ExplosivesHandlerLeft.HeldExplosiveMesh` (`HeldExplosiveMeshLeft`);
2. `SET ExplosivesHandlerLeft.HandInteraction` (`HandInteractionLeft`);
3. `SET ExplosivesHandlerRight.HandInteraction` (`HandInteractionRight`);
4. `SET HandInteractionLeft.ExplosivesHandler` (`ExplosivesHandlerLeft`);
5. `SET HandInteractionRight.ExplosivesHandler` (`ExplosivesHandlerRight`).

**`IsExplosiveSlotShown`:** replace `HandInteractionLeft.IsHoldingExplosive()` with
`ExplosivesHandlerLeft.IsHoldingExplosive()`.

Nothing else from Step 3 changes. `UpdateExplosiveSlot`, `FindSlotExplosive`,
`SetExplosiveSlotEnabled` and the hotbar binding stay as they are.

**Check after deploying:** the checks of the other plan's Step 4. In the MCP tools, the held
explosive is `ExplosivesHandlerLeft.HeldExplosive`, and the category is still
`HandInteractionLeft.HeldItemCategory`.

## Step D: the grenade poses of the left hand

The left hand's grenade animation runs through the hand pose system, as the weapon grips do. The
hand interaction component picks the pose; the anim BP needs no reference to the handler.

- `_ENUM_VRHandPose`: the entries `GrenadeHold` (14) and `GrenadeArmed` (15), added at the end so
  the existing values stay the same.
- HIC tick, in the `IsHoldingExplosive()` branch after `InteractionPoseWeight` = 1: Switch on
  `HeldItemCategory`.
  - `HandheldGrenade` → `InteractionPose` = `GrenadeArmed` when
    `ExplosivesHandler.bHeldExplosiveArmed` is true, else `GrenadeHold`.
  - `HandheldProximityMine` → `InteractionPose` = `HoldItem`. Step H replaces it with the mine's
    own pose.
- `_CH_Hacker_Rig_Skeleton_AnimBlueprint`, the Blend Poses (_ENUM_VRHandPose) in "Left Hand
  Interaction Pose":
  - `Grenade Hold Pose` ← Sequence Evaluator of `CHA_Hand_GrenadeArm_Left`, Explicit Time 0: the
    grip, with the grenade closed;
  - `Grenade Armed Pose` ← Sequence Player of `CHA_Hand_GrenadeArm_Left`, Loop Animation off: it
    plays once and stays on the last frame, with the grenade open;
  - Reset Child on Activation on, so each arming plays from the start; blend times 0.1.
- `PropRoot` with depth 0 in the branch filters of the Layered blend per bone in "Compute Final
  Left Hand Pose" and of the first one in "Blend Both Hands and Legs". `Prop1` to `Prop8` hang off
  `Root` → `PropRoot`, not off the hand, so without it the grenade's parts would not reach the
  final pose. Nothing else reads the VR rig's `Prop` bones: the right hand's grenade copies them
  from the pawn's arms.

**Check after deploying:** with a grenade in the left hand, I set
`ExplosivesHandlerLeft.bHeldExplosiveArmed` through the MCP tools: the left fingers play the arm
motion once and the grenade opens. Setting it back to false closes the grenade.

## Step E: delete the old members from HIC

Delete these HIC variables: `HeldExplosive`, `HeldExplosiveMesh`, `ExplosiveSlotSocketName`,
`ExplosiveSlotReach`, `FuseBeepTimer`, `HeldGrenadeOffset`, `HeldMineOffset`. Before each delete,
right-click the variable → Find References: after Steps B and C nothing uses them.

Also delete the anim BP variables `LeftExplosivesHandler` and `LeftHandHoldsGrenade`, and the node
`SET AnimBP.LeftExplosivesHandler` in `_BP_VRBody.InitializeAnimations`. Step D does not use them.

Then compile HIC, `_BP_VRBody` and the anim BP.

## Step F: the disarm animation of the left hand

The game has no disarm animation. The right hand plays the game's arm animation again for a
disarm (the plugin, `VRThrowable::disarm`). The left hand does the same: while
`ExplosivesHandler.bHeldExplosiveDisarming` is true, it plays `CHA_Hand_GrenadeArm_Left` once
more, then goes back to `GrenadeHold`. The handler part is generated (Step A). The hand pose part
is done in the editor:

- `_ENUM_VRHandPose`: the entry `GrenadeDisarm` (16), added at the end so the existing values
  stay the same.
- HIC tick, in the `HandheldGrenade` case of Step D: `InteractionPose` = `GrenadeArmed` when
  `ExplosivesHandler.bHeldExplosiveArmed` is true, else `GrenadeDisarm` when
  `ExplosivesHandler.bHeldExplosiveDisarming` is true, else `GrenadeHold`.
- `_CH_Hacker_Rig_Skeleton_AnimBlueprint`, the Blend Poses (_ENUM_VRHandPose) in "Left Hand
  Interaction Pose": `Grenade Disarm Pose` ← Sequence Player of `CHA_Hand_GrenadeArm_Left`, Loop
  Animation off, blend time 0.1 like the other grenade poses. Reset Child on Activation is already
  on, so the switch from `GrenadeArmed` plays it from the start.

**Check after deploying:** with an armed grenade in the left hand, a trigger press disarms it at
once: the beep stops, the fingers play the arm motion once more, and the grenade closes when the
motion ends. A trigger press during the motion arms the grenade again.

Then compile HIC and the anim BP, and regenerate the BridgeSDK.

## Step G: the offhand keeps its explosive when the grip opens

Both hands hold an explosive the same way: it stays in the hand when the grip opens, and a grip
release in the backpack zone over the shoulders puts an unarmed one back. The main hand does this
with the equipped weapon and the plugin's holster gesture. The offhand does it through the
handler's `TryReturnToBackpack` (Step A), which also puts it back on a grip release at the slot.

- HIC `TryRelease`, the `IsHoldingExplosive()` branch at the start: replace the call
  `ExplosivesHandler.ReleaseHeldExplosive` with `ExplosivesHandler.TryReturnToBackpack`. Its
  `Result` is not needed. The branch still returns afterwards, so a release elsewhere does nothing.

The plugin needs no change for this: it calls `TryRelease` on every left grip release that did
not throw, as before. The physical throw still needs the grip: the trigger arms only while the
grip is held, and the release throws. The aimed throw does not need the grip.

**Check after deploying:** take the slot grenade with the left hand and open the grip: the grenade
stays in the hand. Release the grip over the left shoulder: it goes back to the slot. Take it
again, then press and release the grip at the slot: it goes back too. Arm it with the grip held
and release the grip during a swing: it is thrown, and the hand is empty.

## Step H: the proximity mine's hold pose

The game holds the mine with one grip. The fingers and the mine's place in the hand are the same in
the mine's idle, ready idle, arm and throw animations (checked in the game); only the draw
animation moves the fingers. The VR hands do not show this grip yet: the right hand copies the
fingers from the pawn's arms but puts the mine on the back of the fingers (offset rotation X 90),
and the left hand shows the generic `HoldItem` pose.

The game's own place for the mine does not work in VR: seen from all sides, the mine sticks out
between the fingers. The left offset was tuned by eye in the game, in the left hand; the right
offset below is its mirror.

**Generated (done).** The `ArmAnimation` generator made both poses from a recording of the start
of `CH_Hacker_ProxMine_Idle` (`tools/AssetGen/Resources/ArmAnimation/README.md`):

- `/Game/Mods/VRBody/HandAnimations/CHA_Hand_ProxMineHold_Right`: the 20 right finger bones, as
  the game holds the mine;
- `/Game/Mods/VRBody/HandAnimations/CHA_Hand_ProxMineHold_Left`: the same, mirrored onto the 20
  left finger bones.

Both are 2 frames of the same pose; they have no `Prop` tracks, because the mine stays closed. The
generator also logs the left mirror of the right offset below. It is already the handler's
`HeldMineOffset` (the handler was generated again).

**Editor work:**

- `_ENUM_VRHandPose`: the entry `ProxMineHold` (17), added at the end so the existing values stay
  the same.
- `_CH_Hacker_Rig_Skeleton_AnimBlueprint`, the two Blend Poses (_ENUM_VRHandPose) nodes that feed
  the cached poses `LeftHandInteractionPose` and `RightHandInteractionPose`. The nodes that feed
  `LeftHandSelectedPose` and `RightHandSelectedPose` hold only the basic poses and stay as they are.
  - `LeftHandInteractionPose`, the one with the grenade poses: `Prox Mine Hold Pose` ← Sequence
    Player of `CHA_Hand_ProxMineHold_Left`, blend time 0.1 like the other pins;
  - `RightHandInteractionPose`, the one with `Hacker Pawn Anim Pose` (Copy Pose From Mesh) and the
    weapon grips (`CHA_Hand_Gun_Right`, `CHA_Hand_LaserRapier_Right`, `CHA_Hand_Pipe`):
    `Prox Mine Hold Pose` ← Sequence Player of `CHA_Hand_ProxMineHold_Right`, blend time 0.1.
- HIC tick, the `HandheldProximityMine` case of Step D: `InteractionPose` = `ProxMineHold`
  instead of `HoldItem`.
- `ANIMBP_ProximityMine.GetDefaultParams`:
  - `OutGripHandPose` = `ProxMineHold` instead of `HackerPawnAnim`. The right fingers then come
    from the new sequence and not from the pawn's arms. They show the same grip, also while the
    mine is armed and thrown.
  - `OutWeaponOffset`: the Make Transform gets Location (2.43, -0.80, -1.06), Rotation X 101.62,
    Y 44.79, Z -4.32, at `RightHandGunSocket`.

Then compile, regenerate the BridgeSDK (the enum changed), package and deploy the pak.

**Check after deploying:** equip the mine in the right hand: `HandInteractionRight.InteractionPose`
is 17, and the thumb and fingers close around the mine. Take the mine from the slot with the left
hand: `HandInteractionLeft.InteractionPose` is 17, and the left hand is the mirror image of the
right one. If an offset is tuned again, keep the right one in `ExplosiveRightOffsets` of the
`ArmAnimation` generator, run that generator and put the logged left offset into `HeldMineOffset`
of the `ExplosivesHandler` generator.

## Step I: the slot shows a placeholder while the left hand holds an explosive

A grip release at the slot puts the left hand's explosive back (Step G). While the hand holds
one, the slot shows the held explosive as a dim blue glow, so the player sees where it goes. The
glow keeps the depth test: the hand and the body still cover it.

**Generated (done).** The `SlotPlaceholder` generator made
`/Game/Mods/VRBody/Materials/MI_ExplosiveSlotPlaceholder` (chunk 10): an instance of the game's
`M_Pickup_Restoratives_Depth`, the glow of the cyberspace restorative pickup (additive, unlit,
usable on skeletal meshes), with `Glow_Color` (0, 0.00257, 0.02). The parent is a stand-in at the
game's path in chunk 0, never shipped, so in the game the instance runs on the game's material.

**Editor work, `_BP_VRBody`:**

- Variable `SlotPlaceholderMaterial`: Material Interface (object reference), default
  `MI_ExplosiveSlotPlaceholder`.
- New function `ShowSlotMesh`. It shows one explosive in the slot, with the materials it is given.
  It takes over the mesh part of today's `UpdateExplosiveSlot` (from `LoadAsset_Blocking` to
  `SetVisibility` (true)); move those nodes here and add the material loop.

  **Signature.** Not pure, no return value, no local variables.

  | Input | Type | Meaning |
  |---|---|---|
  | `Manager` | `ITEM_HandheldExplosive_Base` (object reference) | The explosive to show: its `DisplayMesh`, and its type for the offset. Both callers pass a valid one. |
  | `Material` | Material Interface (object reference) | The material for every slot of the mesh. Left unconnected at the call, it is empty (None): the mesh shows its own materials. |

  **Nodes, in execution order:**

  1. `Load Asset Blocking`. `Asset` ← `Manager` → `Get Display Mesh` (the soft reference on the
     manager, as today).
  2. `Cast To SkeletalMesh`, the normal cast with execution pins. `Object` ← the return value of 1.
     - Cast Failed → `ExplosiveSlotMesh` → `Set Visibility` (`New Visibility` false, `Propagate to
       Children` false). Nothing after it: the function ends.
  3. Cast succeeded → `ExplosiveSlotMesh` → `Set Skeletal Mesh` (`New Mesh` ← `As Skeletal Mesh`
     of 2, `Reinit Pose` true).
  4. `ExplosiveSlotMesh` → `Set Relative Transform` (`Sweep` false, `Teleport` false).
     `New Transform` ← `Select Transform`:
     - `A` ← `SlotMineOffset`, `B` ← `SlotGrenadeOffset`;
     - `Pick A` ← `Success` of a pure `Cast To WEAPON_ProximityMineManager` with `Object` ←
       `Manager` (right-click a cast node → Convert to pure cast). A mine uses the mine offset,
       every grenade the grenade offset.
  5. `For Loop` (the standard macro):
     - `First Index` 0;
     - `Last Index` ← `ExplosiveSlotMesh` → `Get Num Materials` → `Subtract` (integer) 1. Read it
       after step 3: the count belongs to the new mesh;
     - `Loop Body` → `ExplosiveSlotMesh` → `Set Material` (`Element Index` ← `Index` of the loop,
       `Material` ← the function input `Material`).
  6. `For Loop` `Completed` → `ExplosiveSlotMesh` → `Set Visibility` (`New Visibility` true,
     `Propagate to Children` false).

  **Why the loop runs every time, also for the normal mesh.** A material set with `Set Material`
  is an override on the component, and it stays when `Set Skeletal Mesh` changes the mesh. So
  after the placeholder, the normal explosive would still show the placeholder material. Setting
  every slot to None removes the overrides, and the mesh draws its own materials again. The
  engine's `EmptyOverrideMaterials` would do this in one call, but Blueprints cannot call it.
  The frag grenade's mesh has one material slot (checked in the game); the loop also covers a
  mesh with more.
- `UpdateExplosiveSlot`, after `SET SlotExplosive` and `SET SlotExplosiveIndex` (unchanged):
  1. Branch on `IsExplosiveSlotShown()`. True → `ShowSlotMesh` (`Manager` = `SlotExplosive`,
     `Material` empty).
  2. False → Branch on `bExplosiveSlotEnabled` AND `ExplosivesHandlerLeft.IsHoldingExplosive()`.
     True → `ShowSlotMesh` (`Manager` = `ExplosivesHandlerLeft.HeldExplosive`, `Material` =
     `SlotPlaceholderMaterial`). False → `ExplosiveSlotMesh.SetVisibility` (false).

`IsExplosiveSlotShown` stays as it is. It is false while the left hand holds an explosive, so the
placeholder offers nothing: the right hand cannot equip from it. The handler already calls
`UpdateExplosiveSlot` when the hand takes and lets go of an explosive, and the plugin calls
`SetExplosiveSlotEnabled` (false) when the MFD opens, which hides the placeholder.

**Check after deploying:** take the slot grenade with the left hand: the slot shows the same
grenade as a dim blue glow (`ExplosiveSlotMesh.GetMaterial(0)` is `MI_ExplosiveSlotPlaceholder`).
Release the grip at the slot: the grenade is back, with `Grenades_Mat`. Take it again and throw
it or put it back over the shoulder: the slot shows the normal grenade (or nothing, after the last
one). Open the MFD while holding one: the slot is hidden.

## Steps 6 and 7

As in the other plan. Step 7 stays on `_BP_VRBody`: a component Blueprint cannot hold child
components of its own, so the path components stay children of the motion controllers.

## What changes outside the Blueprints

If this plan is chosen, these change too:

- **Plugin:** it calls `ExplosivesHandlerLeft.SetHeldExplosiveArmed` and
  `ExplosivesHandlerLeft.ReleaseHeldExplosive`, and reads `ExplosivesHandlerLeft.HeldExplosive`.
  The calls to `HandInteraction*.TryGrab` and `TryRelease` stay; the HIC hooks pass them on.
- **`offhand-explosives.md`:** the rows of "Blueprint or plugin" that name
  `_BP_HandInteractionComponent` for taking, letting go, the count check and arming; the sections
  "Picking up and letting go", "Holding, arming and the fuse", "The arm animation in the left
  hand" and "Throwing" (its step 6); the Blueprint work items 3 to 5 and plugin item 6 of "Work
  split"; and the test plan rows that read `HandInteractionLeft.HeldExplosive`.
