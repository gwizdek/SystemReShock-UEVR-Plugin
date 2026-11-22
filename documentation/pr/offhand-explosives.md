# PR draft: Offhand explosives

> **Status: draft for discussion. Only the left-hand arm animation is made so far** (the
> `ArmAnimation` generator of `tools/AssetGen`); the rest is not implemented yet. It describes a
> planned change. When the work is merged, the parts that still hold move into
> `documentation/grenades.md` and `documentation/grenade-path-visualizer.md`, and this file is
> deleted.

- **Branch:** `feature/offhand-explosives`, started from `physical-throw`.
- **Title:** `feat(grenades): take explosives into the offhand from a body slot`

## Summary

The player can hold a weapon in the main (right) hand and, at the same time, an explosive in the
offhand (left hand). The explosive comes from a slot on the VR body. It is thrown physically or
with the aimed throw and its path.

- A new socket on the VR body skeleton marks the slot, on the right hip. The slot shows the
  explosive in the lowest hotbar slot that holds one, with the mesh the hand shows when that
  explosive is equipped. Changing the hotbar changes what the slot shows.
- The left hand takes it with the grip, as it grabs other things: `TryGrab` of the hand
  interaction component. The hand's `HeldItemCategory` then says `HandheldGrenade` or
  `HandheldProximityMine`.
- An empty right hand takes it the game's way: the grip at the slot equips that explosive, as
  the VR item selector does. The main hand's existing throws do the rest.
- Taking it removes nothing from the inventory. As in the game, an explosive leaves the bag only
  when it is thrown: `RemoveItemCount` runs right before `SpawnExplosive`. Letting go of an
  unarmed explosive changes nothing.
- The left trigger arms it. The left hand then plays the game's arm sounds and, for a grenade,
  the game's arm animation mirrored from the right hand. Releasing the grip throws an armed
  explosive with the hand's motion (physical throw). In the aimed throw, releasing the trigger
  throws it along the left hand's aim.
- The game never equips the offhand explosive. The right hand keeps its equipped weapon and can
  fire it. No throw reads or moves `PlayerCamera`, which the gun uses to aim.
- Both hands can hold the same last explosive. When one hand throws it, it disappears from the
  other hand.
- Each hand gets its own path component, attached to its motion controller. The path shows for
  grenades and for proximity mines. This also fixes the lag of the path behind the hand while
  the player moves.
- A new **Explosives** group on the VR options page holds the two throw settings. The offhand
  explosive is always on and has no setting.

## Why the game cannot do this

The game equips one handheld at a time (`COMP_HackerInventory.CurrentEquippedWeapon`). A
grenade is a handheld (`WEAPON_*GrenadeManager_C`): equipping it unequips the gun. Both mod throws
depend on that handheld:

- `VRThrowable` finds the held item through the hand interaction's `WeaponRef`, which is the
  equipped weapon. It arms through `HandlePrimaryAttack`, which calls
  `CurrentEquippedWeapon.Activate`.
- `VRAimedThrow` reads `CurrentEquippedWeapon` directly.

So one explosive at a time can be hot, and only while no gun is equipped. This applies to the
physical throw as well as to the aimed throw. The per-hand state in `VRThrowable` only lets that
one equipped explosive sit in either hand.

The throw itself does not need the handheld. `VRThrowableLaunch` takes one item out of the bag
(`InventoryBag.RemoveItemCount`) and spawns the projectile with that inventory item's
`ITEM_ExplosiveBase.SpawnExplosive`. The game's own inventory throw
(`ITEM_ExplosiveBase.Activate` → `UseConsumable`) also works without an equipped handheld. The
offhand explosive uses this path and never goes through the game's grenade manager.

## Blueprint or plugin

**A change goes where the logic it changes already lives.** Every part of the design below has a
**Where** line that says which side does it.

- **Blueprint** (`_BP_VRBody`, `_BP_HandInteractionComponent`): what each hand holds, the meshes
  on the body and in the hands, the hand poses, grabbing and letting go, and reactions to the
  inventory's and the hotbar's events. The hand interaction component already decides what a grip
  press grabs (`TryGrab`) and what a release lets go (`TryRelease`), and it already keeps the
  hand's `HeldItemCategory`. The VR body already binds the inventory's events and attaches items
  to the body (access card, weapons).
- **Plugin**: controller input, the game states (Citadel Station, MFD, menus), arming and the
  release, the projectile, the path math and the options. `VRThrowable`, `VRAimedThrow`,
  `VRThrowableLaunch` and `VRProjectileTrace` already do this for the main hand.

| Part | Where | Owner |
|---|---|---|
| Slot socket | BP | `_CH_Hacker_Rig_Skeleton` |
| Slot mesh, which explosive the slot offers | BP | `_BP_VRBody` |
| Slot off outside Citadel Station and while the MFD is open | Plugin calls BP | `plugin.cpp` → `_BP_VRBody.SetExplosiveSlotEnabled` |
| Taking the explosive (grip press at the slot) | BP | `_BP_HandInteractionComponent.TryGrab` |
| Empty right hand at the slot: equip the slot explosive | BP | `TryGrab` → pawn `ReceiveInputForHotbarSlotByIndex` |
| What the hand holds, `HeldItemCategory`, the hand mesh, the hold pose | BP | `_BP_HandInteractionComponent` |
| Putting an unarmed explosive back (grip release in the backpack zone or at the slot) | BP | `_BP_HandInteractionComponent.TryRelease` → handler `TryReturnToBackpack` |
| Letting go when the type runs out | BP | `_BP_HandInteractionComponent` tick |
| Letting go on MFD, state change, death, plugin unload | Plugin calls BP | `plugin.cpp` → `ReleaseHeldExplosive` |
| Left trigger and left grip routing, minimap | Plugin | `plugin.cpp` |
| Arming and disarming | Plugin decides, BP stores and plays the beep | `VRThrowable` → `SetHeldExplosiveArmed` |
| Left-hand arm animation and arm sounds | BP | `_CH_Hacker_Rig_Skeleton_AnimBlueprint`, `SetHeldExplosiveArmed` |
| Mirrored arm animation asset | Tools (made) | `capture_arm_animation.py` and the `ArmAnimation` generator of AssetGen (see "The arm animation in the left hand") |
| Physical throw, aimed throw, item out of the bag, projectile | Plugin | `VRThrowable`, `VRAimedThrow`, `VRThrowableLaunch`, new `VROffhandExplosive` |
| Path components and drawing | BP | `_BP_VRBody` |
| Path start, direction and gravity | Plugin | `VRAimedThrow`, `VRProjectileTrace` |
| Options | Plugin and generator | `VRSettings`, `vr_options_sync.cpp`, AssetGen |

## Audit of the current code

What the change has to deal with, file by file. The Blueprint findings come from the cooked
assets of the current pak, read with the bytecode exporter.

| # | Where | Finding | What this PR does |
|---|---|---|---|
| 1 | [plugin.cpp:1024](../../SystemShockVR/plugin.cpp#L1024) | `VRThrowable::handle_input` is called for the right hand only. `handle_tick` updates both hands. | It is called for the left hand too. |
| 2 | [vr_throwable.cpp](../../SystemShockVR/vr_throwable.cpp) `held` | The held item is `HandInteraction*.WeaponRef`, that is the equipped weapon. | Unchanged for the main hand. For the offhand it is the hand interaction's new `HeldExplosive`. |
| 3 | [vr_throwable.cpp](../../SystemShockVR/vr_throwable.cpp) `start_arming` | Arming calls `HandlePrimaryAttack(true)`, which works on `CurrentEquippedWeapon`. With a gun equipped it fires the gun. The game's arm montage plays on the pawn's arms, which only the right VR hand copies. | The offhand never calls it. The plugin arms through `SetHeldExplosiveArmed(true)` on the hand interaction. |
| 4 | [vr_throwable.cpp](../../SystemShockVR/vr_throwable.cpp) `stop_game_fuse`, `keep_hot` | Both work on the handheld's `FuseTimerHandle` and `ArmTimestamp`. The fuse beep in the hand is the grenade manager's timer. When both hands hold the same type, the offhand's manager is the main hand's equipped one. | The offhand never touches the manager's timers or `ArmTimestamp`. The hand interaction plays its own beep. |
| 5 | [vr_throwable_launch.cpp](../../SystemShockVR/vr_throwable_launch.cpp) `throw_item` | One function mixes steps on the handheld (`on_released`, `prepare_hands`, `take_armed_item`, `ArmTimestamp = -1`) with steps on the projectile (spawn, damage, `on_spawned`, body clearance, velocity). | Split it: the handheld steps stay for the main hand, the projectile steps are shared. |
| 6 | [vr_throwable_launch.cpp](../../SystemShockVR/vr_throwable_launch.cpp) `apply_damage_settings` | The damage comes from the handheld's weapon mode (`GetCurrentMode`) and its data table. | The offhand passes its held manager, which the inventory keeps also when it is not equipped (see "Checked in the game"). |
| 7 | [vr_throwable_profiles.hpp](../../SystemShockVR/vr_throwable_profiles.hpp) | `matches` and `on_released` take the handheld. `matches` finds a profile only while that type's physical throw is on; the aimed throw takes `grenade()` or `proximity_mine()` directly. `initialize_grenade` reads `ArmTimestamp` and `LastFuseBeepTimestamp` from the grenade manager. `on_released` (`stop_hand_beep`) clears that manager's beep timer. | Profiles are still found by the manager. `SpawnedThrowable` carries the two timestamps. The offhand never calls `on_released`: the same manager can be equipped in the main hand, and its beep must keep running. |
| 8 | [vr_aimed_throw.cpp](../../SystemShockVR/vr_aimed_throw.cpp) | One hot grenade or mine (`s_hot_item`, `s_waiting_item`), found through `CurrentEquippedWeapon`. The direction is `PlayerCamera` forward. `Launch` carries the path's gravity from the profile (`path_gravity_z`), because the mine's hover pulls it down less than gravity. | Per-hand state. Each hand aims with its own motion controller's forward. No throw reads `PlayerCamera` (see "PlayerCamera, weapon fire and throws"). |
| 9 | [vr_projectile_trace.cpp](../../SystemShockVR/vr_projectile_trace.cpp) | One state (`s_active`) and one component (`ExplosiveProjectileTrace`, a child of the VR body root). It shows for a hot grenade or mine of the aimed throw. `_BP_VRBody.ProjectileTrace(StartPosition, ForwardVector, GravityZ)` predicts the path. The start point is computed in `on_pre_engine_tick`, before the pawn moves and before UEVR updates the controllers, so the path lags one frame behind the hand. | Two components on the motion controllers, per-hand state, for grenades and mines. |
| 10 | [plugin.cpp:1085](../../SystemShockVR/plugin.cpp#L1085) left trigger | Holding the left trigger shows the expanded minimap (`VRMinimap::set_expanded`), and the game never sees that trigger. | While the left hand holds an explosive, the left trigger goes to the throw code and the minimap does not expand. |
| 11 | [plugin.cpp:1141](../../SystemShockVR/plugin.cpp#L1141) left grip | Press: `TryGrab`, energy shield at `RightInnerWristSocket`. Release: battery pack holster and VisionUnit at the backpack, `TryRelease`. | Press: `TryGrab` takes from the slot first (BP). Release: the plugin throws an armed explosive first and then skips the other release actions; `TryRelease` puts an unarmed one back in the backpack zone and keeps it in the hand elsewhere (BP). The slot must not overlap the backpack zone. |
| 12 | `_BP_HandInteractionComponent` `HandleEventWeaponDrawn`, `HandleEventWeaponHolstered` | Both run for both hands on every draw and holster. For the hand that does not hold the weapon they set `HeldItemCategory` to `None`, or to `PickupItem` while it holds a grab component. Drawing a gun in the right hand would clear the left hand's explosive. | Both keep the held explosive's category while `HeldExplosive` is set. |
| 13 | `_BP_HandInteractionComponent` `IsEmptyHand`, `TryGrab`, `HandleWeaponInteractionSources`, `HandleOverlappingInteractable`, `HandleOverlappingIndexFinger`, `HandleCollidingIndexFinger` | They test `IsHoldingWeapon` (and the grab component) to skip their work. A hand with a held explosive would still snap to the rifle's handguard, press keypads with its finger and grab objects. | They treat a held explosive like a held weapon. |
| 14 | `_BP_HandInteractionComponent` `SetHeldItemCategory` | Sets `HeldItemCategory` and broadcasts `OnHeldItemCategoryChanged`. `_BP_InteractablesHighlighter.OnHeldItemCategoryChanged` turns the hand's highlight trace off for every category except `None`. | The hand interaction sets the category only through `SetHeldItemCategory`, so the left highlighter turns off while the hand holds an explosive. Nothing else to add. |
| 15 | `_BP_VRBody` `ChangeEquippedWeapon`, `HolsterWeapon` | `ChangeEquippedWeapon` attaches `PlayerCamera` to the parent and socket from `GetLaserAttachmentParams`: the barrel socket of a ranged weapon (the laser socket for the magnum), `MotionControllerRight` for every other category, grenades and mines included. `HolsterWeapon` attaches it to `MotionControllerRight`. | Nothing changes here. The throws stop reading `PlayerCamera` (finding 8). |
| 16 | `COMP_Hotbar` | Only `PAWN_Hacker_Implant` has it, so the pseudospace pawn has no hotbar. `HotbarSlots` holds the grenade and mine managers, not the stacks. It broadcasts `OnAddedToHotbar` and `OnRemovedFromHotbar`. | The VR body reads the slot explosive from it and updates the slot on both events. |
| 17 | `_BP_VRBody` `bPhysicalGrenadeThrow`, `bPhysicalMineThrow` | The plugin sets them (`VRBody::apply_physical_throw_flags`), but no Blueprint in the current pak reads them. `grenades.md` says they decide the laser pointer of a held grenade; `GetLaserAttachmentParams` does not read them. | Not used by this PR. The `grenades.md` text is corrected (plugin work 9). |
| 18 | [vr_throwable_profiles.cpp](../../SystemShockVR/vr_throwable_profiles.cpp) `g_physical_grenade_throw`, `g_physical_mine_throw` | The physical grenade throw is an ImGui switch only. It is not saved. The physical mine throw starts from `proximity_mine_physical_throw` and its ImGui checkbox changes it in memory. | Both become saved options. The ImGui checkboxes stay for testing. |
| 19 | [vr_settings.cpp](../../SystemShockVR/vr_settings.cpp) | `proximity_mine_physical_throw` is in `[mines_grenades]` and has no menu row. The plugin reads it once at start. `kMovedKeys` can only move keys out of `[general]`. | The key gets a row in the new group and moves to `[explosives]`. `kMovedKeys` gets a source section. |
| 20 | [vr_controllers.cpp](../../SystemShockVR/vr_controllers.cpp) | The release velocity, smoothing, speed hold and tracking state already work for both hands. | Used as they are. |
| 21 | [vr_throwable_body_clearance.cpp](../../SystemShockVR/vr_throwable_body_clearance.cpp) | Works per projectile. A mine needs it: `ProximityMineProjectile.EVENT_OnProximityMineHit` ignores only the pawn and attaches the mine to anything else it hits, also the VR body mesh. | Used as it is, for every offhand throw. |
| 22 | [grenades.md](../grenades.md) "Taking a grenade into a hand" | Describes a belly holster that only works with no weapon equipped. It is not implemented. | Replaced by the slot described here. |
| 23 | `SDK/GrenadeProjectile_Base_classes.hpp` | `FuseBeepSoundCue`, `MinFuseBeepDuration`, `MaxFuseBeepDuration` and `DetonationTimer` are on the projectile class, not on the grenade manager. | The offhand beep reads them from the class default object of the item's `ProjectileClass`. |
| 24 | `_CH_Hacker_Rig_Skeleton_AnimBlueprint` | The VR rig copies the pawn's arm pose with `CopyPoseFromMesh`: from `RightHand` for the right fingers (a layered blend on the `RightInHand*` bones), and from `LeftHand` for the left fingers. So the right VR hand shows the game's arm animation only through its fingers. The rig uses the same bone names as the game's arm skeleton. It can also set the scale of `LeftUpLeg` and `RightUpLeg` to 0. | The left arm animation plays on the `LeftInHand*` bones (see "The arm animation in the left hand"). The slot socket goes on `Hips`, not on `RightUpLeg`. |
| 25 | `ANIMBP_FragGrenade`, `ANIMBP_ProximityMine` (the mod's versions) | Copy the bones `Prop1` to `Prop8` from their source mesh, set by `SetSourceMesh`; for the right hand that is the pawn's arms. The grenade's parts move with the pawn's arm animation, which follows the main hand. | The mesh in the left hand runs the same anim BP with the VR body mesh as source. The left arm sequence moves the VR rig's `Prop1` to `Prop8`. |
| 26 | `WEAPON_*Manager` class defaults | `DisplayMesh` (a soft reference) is the mesh the hand shows when the type is equipped: `Grenades_Frag_Rig`, `Grenades_EMP_Rig`, `Grenades_Smoke_Rig` (gas) and `ProximityMine_Rig`, all skeletal meshes. `ArmExplosiveMontage` and `ReadyOverrideIdle` are the arm animation and the idle after it. | The slot and the left hand show `DisplayMesh`. The arm animations are the source of the mirrored ones. |
| 27 | The editor project's `Grenades_Frag_Rig_Skeleton` and `ProximityMine_Rig_Skeleton` | Both are copies of the arm skeleton (finger bones, `Hips`, `Prop1` to `Prop17`), not the game's grenade and mine skeletons. An animation made on them would move the wrong bones of the game's skeletons. | No animation is made on them. The grenade's parts go through the VR rig (finding 25). |

## Design

### Terms

- **Main hand:** the right hand. It holds the equipped weapon, as now.
- **Offhand:** the left hand.
- **Slot:** the place on the VR body where the offhand takes an explosive.
- **Slot explosive:** the grenade or mine manager the slot offers right now, and its hotbar
  index (`SlotExplosiveIndex`).
- **Held explosive:** the grenade or mine manager the offhand holds, stored in the hand
  interaction's `HeldExplosive`. The inventory keeps one manager per type, equipped or not.

Left-handed play is not part of this PR. The Blueprint side uses the VR body's `MainHand` and the
plugin side takes the hand as a parameter (`VRHand`), so the roles can be swapped later.

### The slot

**Where:** BP (`_CH_Hacker_Rig_Skeleton`, `_BP_VRBody`).

The slot is a new socket on `_CH_Hacker_Rig_Skeleton`, `ExplosiveSlotSocket`, on the right hip.
The left hand reaches across the body to take from it; an empty right hand takes from it on its
own side. The socket is placed in the editor.

- **Put it on the `Hips` bone**, offset to the right hip. The anim BP can set the scale of
  `RightUpLeg` to 0 (finding 24); a socket on that bone would then shrink the slot mesh to
  nothing.
- The right hip is far from the backpack zone at the shoulders, where a left grip release toggles
  the VisionUnit.
- A right hand that hangs at the side can bring `RightInnerWristSocket` close to the slot. The
  left grip press there would also toggle the energy shield. The plugin's energy shield gesture
  therefore skips a left hand that `TryGrab` has just given an explosive (plugin work 6).
- `_BP_VRBody` gets a skeletal mesh component on that socket, `ExplosiveSlotMesh`. It shows the
  slot explosive's `DisplayMesh`: the mesh the hand shows when that type is equipped (finding 26),
  not the pickup mesh. `DisplayMesh` is a soft reference; the VR body loads it when the slot
  explosive changes. The slot shows no item count.
- The hand reaches the slot when `IsReachingSocket(ExplosiveSlotSocket, ExplosiveSlotReach)` is
  true, as for the other body gestures. `ExplosiveSlotReach` is a new variable of the hand
  interaction, like `BackpackReachDistance`. Proposed value: 10 cm.

### When the slot shows an explosive

**Where:** BP decides from the hotbar and the hands; the plugin switches the slot off outside the
states where it is used.

The slot shows the mesh of the slot explosive when all of these are true:

1. A hotbar slot holds an explosive with items (see the next section). **BP.**
2. The left hand holds no explosive. **BP.**
3. The game state is Citadel Station: not cyberspace, pseudospace, a menu or a cutscene. The pawn
   is alive. **Plugin:** on these state changes it calls `_BP_VRBody.SetExplosiveSlotEnabled`.
4. The MFD is closed. **Plugin**, the same way.

Otherwise the slot offers nothing. While the left hand holds an explosive (condition 2) and
conditions 3 and 4 hold, the slot shows a **placeholder**: the held explosive's mesh in
`MI_ExplosiveSlotPlaceholder`, a dim blue glow with the depth test. It shows where a grip release
puts the explosive back. The placeholder offers nothing to take. `MI_ExplosiveSlotPlaceholder` is
an instance of the game's `M_Pickup_Restoratives_Depth`, made by the AssetGen generator
`SlotPlaceholder`.

`_BP_VRBody.UpdateExplosiveSlot` works this out and sets the mesh and its materials. It runs on the
hotbar's `OnAddedToHotbar` and `OnRemovedFromHotbar`, when the left hand takes or lets go of an
explosive, and in `SetExplosiveSlotEnabled`. Nothing polls every tick.

The slot counts every item of a type, also one that the main hand has equipped or armed. So even
with one grenade left, the main hand can equip it and the offhand can take it from the slot. Both
hands then show the same grenade. Whichever hand throws it first takes it out of the bag, and it
disappears from the other hand (see "When the type runs out" and "Main hand and offhand
together").

### Which explosive the slot offers

**Where:** BP (`_BP_VRBody.UpdateExplosiveSlot`).

The slot offers only explosives that are assigned to a hotbar slot. The lowest hotbar slot wins:
an EMP grenade in slot 4 comes before a frag grenade in slot 7. An explosive that is in the
inventory but in no hotbar slot is never offered.

The hotbar is `COMP_Hotbar` on the pawn. `HotbarSlots` has 10 entries. The HUD labels them 1 to 9
and 0, for the indices 0 to 9, so slot 0 is the tenth slot and comes last (checked in the game).
The slot explosive is the first entry, from index 0 up, that is an `ITEM_HandheldExplosive_Base_C`
with `GetTotalConsumableItemCount` above 0. These are the four managers:

| Manager | Explosive |
|---|---|
| `WEAPON_FragGrenadeManager_C` | frag grenade |
| `WEAPON_EMPGrenadeManager_C` | EMP grenade |
| `WEAPON_GasGrenadeManager_C` | gas grenade |
| `WEAPON_ProximityMineManager_C` | proximity mine |

The grenade launcher (`WEAPON_GrenadeLauncher_C`) is a projectile weapon, not one of them.

The game's hotbar categories (`COMP_Hotbar.EnableHotbarCategories`) are always off in VR:
`VRGameOptions::apply` sets the game's Hotbar Style to Standard, and for Standard
`WIDGET_PlayerHUD.InitializeHotbar` calls `SetEnableHotbarCategories(false)`. So `HotbarSlots`
is the plain list of 10 slots.

Changing the hotbar assignments in the MFD updates the slot through the two hotbar events. When a
type runs out, the game takes its manager out of its hotbar slot (checked in the game), so the
slot shows the next explosive at once. The count check above is only a guard.

### Picking up and letting go

**Where:** BP (`_BP_HandInteractionComponent`), started by the grip input that the plugin already
passes on (`TryGrab`, `TryRelease`).

The offhand explosive stays in the bag until it is thrown, as an equipped explosive does in the
game. The game takes a grenade out of the bag only inside `ThrowExplosive`, in the same call that
spawns the projectile, and the projectile saves itself until it detonates (`ShouldSaveActor`).
So a save, also an autosave, always finds the explosive either in the bag or in the world.

**Picking up.** The plugin calls `TryGrab()` of the hand interaction on each grip press, as now.
`TryGrab` uses the slot first, before its other targets, when all of these are true:

- the hand is empty: `HeldItemCategory` is `None`, `IsChannelingWeaponSource` is false and
  `IsSnappedToInteractionSource` is false;
- the hand reaches the slot;
- the slot shows an explosive.

What it does then depends on the hand: the offhand holds the explosive, the main hand equips it
(see "The right hand at the slot" below).

For the offhand (`bIsMainHand` is false), the hand interaction:

1. stores the slot explosive's manager in `HeldExplosive`;
2. calls `SetHeldItemCategory(HandheldGrenade)` for a grenade manager or
   `SetHeldItemCategory(HandheldProximityMine)` for the mine manager;
3. shows the manager's `DisplayMesh` in `HeldExplosiveMesh`, a skeletal mesh component of the
   VR body on the `VRBodyMesh` socket `LeftHandItemSocket`. The VR body passes that component to
   the hand interaction at start, as it passes `ItemSelectorRight` to `HandInteractionRight`. The
   component runs the manager's `AnimBP` (`ANIMBP_FragGrenade` or `ANIMBP_ProximityMine`) with
   `SetSourceMesh(VRBodyMesh)` and `UseSourceMesh(true)`, so the grenade's parts follow the VR
   rig and not the pawn's arms, which follow the main hand (finding 25). The right hand holds its
   grenade at `RightHandGunSocket` with the offset (-1.7, -1, -2.8), rotation X 1.1, Y -10, from
   `ANIMBP_FragGrenade.GetDefaultParams`, and its mine with the offset from
   `ANIMBP_ProximityMine.GetDefaultParams` (see "The mine's hold pose"). The left mesh uses the
   mirror images of these offsets relative to `LeftHandItemSocket`, set per type when the mesh is
   shown;
4. calls `VRBodyRef.UpdateExplosiveSlot()`, which shows the slot placeholder.

When `TryGrab` takes the explosive, it returns without trying its other targets. Nothing leaves
the bag: the MFD grid, the hotbar and every count stay as they are. The manager belongs to the
inventory, so the garbage collector keeps it.

**The right hand at the slot.** For the main hand (`bIsMainHand` is true), `TryGrab` equips the
slot explosive through the game instead of holding it:

- It calls `ReceiveInputForHotbarSlotByIndex(SlotExplosiveIndex + 1, true)` on the pawn (cast to
  `PAWN_Hacker_Implant`), as the VR item selector does. The function takes the slot number, not
  the index: index 5 is number 6 (checked in the game). `SlotExplosiveIndex` is the hotbar index
  that `UpdateExplosiveSlot` found.
- The game draws the explosive into the right hand. Everything after that is the existing
  main-hand path: the draw animation, arming with the trigger while the grip is held, the beep,
  and the physical or aimed throw. So the player can keep the grip held after the press, press
  the trigger to arm, and open the hand to throw.
- `TryGrab` returns without trying its other targets.
- An empty main hand has `HeldItemCategory` `None` also when its weapon is only holstered
  (`HandleEventWeaponHolstered`). The equip then replaces the holstered weapon, as the item
  selector does.
- The slot keeps showing the explosive, because the main hand's equipped item counts like any
  other item. While the left hand holds an explosive, the slot is empty, so the right hand cannot
  use it then; the item selector still can.

**Holding.** While `HeldExplosive` is set, the hand interaction's tick sets the hold pose of the
type with weight 1: `GrenadeHold` for a grenade (see "The arm animation in the left hand") and
`ProxMineHold` for the mine (see "The mine's hold pose"), as it sets the weapon grip pose for a
held weapon. The functions of audit findings 12 and 13 treat the held explosive like a held
weapon.

**Letting go.** `ReleaseHeldExplosive()` on the hand interaction empties the hand: it clears
`HeldExplosive`, disarms (stops the beep), calls `SetHeldItemCategory(None)`, clears the hand
mesh and calls `VRBodyRef.UpdateExplosiveSlot()`. The inventory does not change, so nothing has to
be put back and nothing can fail. These call it:

- `TryRelease`, on a left grip release in the backpack zone over the shoulders or at the slot,
  through the handler's `TryReturnToBackpack`. At the slot the hand must be as close as for taking
  from it (`ExplosiveSlotReach`). A release anywhere else keeps the explosive in the hand, as the
  main hand keeps an equipped grenade. The plugin calls `TryRelease` on every left grip release,
  as now. An armed explosive is thrown by the plugin before that (see "Throwing");
- the plugin, after a throw, and for the automatic let-go below.

**When the type runs out.** **Where:** BP. Every tick, the hand interaction reads
`HeldExplosive.GetTotalConsumableItemCount()`. At 0 it calls `ReleaseHeldExplosive()`, also when
the explosive is armed. This happens when the main hand throws the last one, or when the player
takes the last stack out in the MFD. The plugin sees on its next tick that the hand is empty and
stops the path.

**Automatic let-go.** **Where:** plugin, which knows the game states. It calls
`HandInteractionLeft.ReleaseHeldExplosive()` when:

- the MFD opens, as the game holsters the main hand's weapon then;
- the level changes or the game state leaves Citadel Station (cyberspace, pseudospace, menus);
- the pawn dies;
- the plugin unloads (hot loader swap).

When the VR body is created again, the hand interaction and its state go with the old one.

### Holding, arming and the fuse

**Where:** the plugin decides (input); the hand interaction stores the armed state and plays the
beep.

- The explosive stays in the left hand when the grip opens. The hand mesh follows the left hand.
- **Left trigger, unarmed:** the plugin calls `SetHeldExplosiveArmed(true)`. The left hand plays
  the mirrored arm animation (see the next section).
- **Left trigger, armed:** the plugin calls `SetHeldExplosiveArmed(false)`. It stays in the hand.
- `SetHeldExplosiveArmed` sets `bHeldExplosiveArmed`. For a grenade it starts or stops a looping
  timer that plays the projectile class's `FuseBeepSoundCue` at the hand mesh every
  `MaxFuseBeepDuration` (0.4 s), the slowest rhythm of the game's beep. A mine has no beep. The
  values come from the class default object of `ProjectileClass` of the manager's
  `GetBestSlottedItemToConsume` item.
- An armed grenade is hot and has no countdown, as in the main hand. The arm time does not
  matter: the throw gives the grenade its full `DetonationTimer` from the throw (see "Throwing").
- The left trigger does not reach the game and does not expand the minimap while the left hand
  holds an explosive.

`bHeldExplosiveArmed` lives on the hand interaction, next to `HeldExplosive`, so the armed state
survives a hot loader swap of the plugin.

### The arm animation in the left hand

**Where:** the asset is made by tools from a recording of the game (done); BP plays it.

**What the right hand plays now.** Arming a held grenade plays the manager's
`ArmExplosiveMontage` on the pawn's arms. The VR rig copies only the fingers of the right hand
from it (finding 24), and the grenade's anim BP copies the grenade's parts (finding 25).

| Type | Arm montage (sequence inside) | Idle after it | Sounds of the montage |
|---|---|---|---|
| grenades | `CH_Hacker_Grenade_ArmToReadyHigh` (`CH_Hacker_Grenade_ReadyHigh_FromEquip`, 1.13 s) | `CH_Hacker_Grenade_ReadyHigh_Idle` | `Weapon_Grenade_Shared_Initiate_Striker_Cue`, `Player_Foley_Grenade_Initiate_Cue` |
| proximity mine | `CH_Hacker_ProxMine_Ready_Montage` (`CH_Hacker_ProxMine_Ready`, 0.67 s) | `CH_Hacker_ProxMine_HighIdle` | `Player_Foley_Pipe_ReadySwing_Cue` |

The mine's montage moves only the arms and `PropRoot`, not the fingers or `Prop1` to `Prop8`
(checked in the game). So the VR hands show nothing of it, and the left hand plays no animation
for the mine either: only the sound.

**The asset.** `/Game/Mods/VRBody/HandAnimations/CHA_Hand_GrenadeArm_Left` on
`_CH_Hacker_Rig_Skeleton` (chunk 10), 35 frames over 1.13 s. It holds:

- the 20 left finger bones: the right finger tracks of the grenade montage, mirrored;
- `Prop1` to `Prop8`: the grenade's parts, as the game moves them.

`tools/AssetGen/Resources/ArmAnimation/capture_arm_animation.py` records the montage from the
running game, and the `ArmAnimation` generator of AssetGen makes the asset. The editor project
does not have the game's animations, and no tool here decodes the cooked animation data, so the
recording is the only source. `tools/AssetGen/Resources/ArmAnimation/README.md` describes both
steps and how the mirror works.

The first frame is the game's grip on a grenade, mirrored. It can also serve as the left hand's
hold pose, so that arming starts from the pose the hand already shows.

### The mine's hold pose

**Where:** the assets and the offsets are made by tools from a recording of the game (done); BP
uses them.

The game holds the mine with one grip. The right fingers and the mine's place in the hand are the
same in `CH_Hacker_ProxMine_Idle`, `_HighIdle`, `_Ready` and `_Throw` (checked in the game, within
0.1 degrees); only `_Draw_Quick` moves the fingers. The VR hands use the game's fingers but not the
game's place for the mine: with it, the mine sticks out between the fingers in VR.

- `/Game/Mods/VRBody/HandAnimations/CHA_Hand_ProxMineHold_Right` and `_Left` on
  `_CH_Hacker_Rig_Skeleton` (chunk 10) hold that grip: the 20 finger bones of the hand, the left
  one mirrored. Both hands use them through the hand pose `ProxMineHold`: the right hand through
  `ANIMBP_ProximityMine.GetDefaultParams`, the left hand through the hand interaction's tick.
- The mine's offsets: (2.77, -2.11, 1.18), rotation X -165.34, Y -3.06, Z 135.13 at
  `LeftHandItemSocket` (`HeldMineOffset`), tuned by eye in the game, and its mirror image
  (2.43, -0.80, -1.06), rotation X 101.62, Y 44.79, Z -4.32 at `RightHandGunSocket`.

The same recording and generator as for the grenade make the poses. The generator also logs the
game's place for the mine and the left mirror of each explosive's right offset.

**Playing it (BP).**

- The VR rig's anim BP plays the sequence on the `LeftInHand*` bones and on `Prop1` to `Prop8`
  when `HandInteractionLeft.bHeldExplosiveArmed` turns true for a grenade, and then holds its
  last frame, as the ready idle does for the right hand. This layer comes after any copy from
  the pawn's arms that touches those bones. Disarming blends back to the hold pose.
- The held grenade's anim BP copies `Prop1` to `Prop8` from the VR body mesh (see "Picking up
  and letting go"), so its parts open with the fingers.
- `SetHeldExplosiveArmed(true)` plays the montage's sounds from the table at the hand.

### Throwing

**Where:** plugin.

The throw mode comes from the options: **Physical Grenade Throw** for grenades and **Physical Mine
Throw** for mines. It applies to both hands.

**Physical throw.** Releasing the left grip with an armed explosive throws it, exactly as the main
hand does: the left hand's velocity relative to the pawn, the profile's speed curve, the pawn's
share, and the tracking check. The plugin does this before the other release actions and skips
them afterwards. When the hand is not tracked at the release, nothing is thrown: the explosive is
disarmed and stays in the hand, as in the main hand. Arming needs the grip held, as in the main
hand.

**Aimed throw.** The left trigger press arms the explosive and shows the path from the left hand.
Releasing the trigger throws it from the hand along the left motion controller's forward
direction, at the item's `ThrowSpeed`. The grip is not needed: a grip release keeps the explosive
in the hand, also while it is armed; only in the backpack zone or at the slot it goes back,
disarmed. This works the same for grenades and for the proximity mine.

**The throw itself** uses the shared projectile steps of `VRThrowableLaunch` (finding 5). The
item leaves the bag here, in the order of the game's `ThrowExplosive`:

1. `GetBestSlottedItemToConsume` on the held manager gives the stack. `stack.GetBag()` and
   `bag.RemoveItemCount(stack, 1, &removed)` take one item out;
2. `removed.SpawnExplosive(transform at the left hand, pawn)`;
3. the damage settings, with `apply_damage_settings` on the held manager;
4. the profile's `on_spawned`: for grenades `InitializeGrenade(arm time = now, last beep time,
   false, GetContactDamageFromSpeed(speed))`, so the grenade gets its full `DetonationTimer` from
   the throw; for the mine `InitializeProximityMine` and its spin;
5. `ThrowBodyClearance::begin` and the launch velocity;
6. `HandInteractionLeft.ReleaseHeldExplosive()`. When items of the type are left, the slot shows
   it again.

When the stack is empty at the throw, nothing is thrown and the hand lets go. The count check
every tick makes this rare.

### Main hand and offhand together

- The right hand keeps its weapon and fires it with the right trigger while the left hand holds an
  explosive.
- The right hand can still equip a grenade from the item selector. Then both hands can hold a hot
  explosive at once. Each has its own beep, its own path and its own throw.
- **Both hands can hold the same last item.** Each throw takes one item out of the bag, so with
  two or more left, both hands keep theirs after one throw. When the last one is thrown:
  - **by the offhand:** `RemoveItemCount` empties the type, and the game unequips the main hand's
    grenade by itself (checked in the game). The plugin does nothing for it;
  - **by the main hand:** the main hand draws nothing new, as now (`prepare_hands` cycles to the
    next weapon). The offhand's count check sees 0 and the explosive disappears from the left
    hand.
- While the left hand holds an explosive, a left grip press grabs nothing (`TryGrab` returns at
  `IsHoldingExplosive`), and the plugin skips the energy shield gesture.

### PlayerCamera, weapon fire and throws

**`PlayerCamera` is the gun's aim.** `_BP_VRBody.ChangeEquippedWeapon` attaches it to the barrel
socket of an equipped ranged weapon (finding 15). The game's weapon fire reads it, and so do the
game's own throws: `LaunchExplosiveFromCamera`, `GetIdealSpawnTransform` (through
`GetHeadTransform`) and the inventory throw `ITEM_ExplosiveBase.Activate`. The aimed throw of the
plugin uses `PlayerCamera.GetForwardVector()` as its direction.

With a gun in the main hand, `PlayerCamera` points along the gun. An offhand throw that read it
would fly where the gun aims, not where the left hand aims. A throw that moved `PlayerCamera` to
the left hand for a moment would bend the gun's shots fired in the same ticks.

So these rules hold for both hands:

- **No throw reads or moves `PlayerCamera`.** The aimed throw takes its direction from the
  throwing hand's motion controller. For the main hand with a grenade this gives the same result
  as now: `PlayerCamera` is then snapped to `MotionControllerRight`.
- **The offhand never calls game functions that act on the equipped weapon:**
  `HandlePrimaryAttack` (it would fire the gun), and `TryArmExplosive`, `TryDisarmExplosive`,
  `ThrowExplosive` or `LaunchExplosiveFromCamera` on the manager, which can be the main hand's
  equipped one.
- **The spawn does not use the camera.** `SpawnExplosive`, `InitializeGrenade` and
  `InitializeProximityMine` do not read it (checked in the bytecode). The wall check of the spawn
  point traces from the pawn's centre (`VRThrowableLaunch::clear_of_walls`).

The gun can then fire in the same tick as an offhand throw, and each goes where its hand aims.

### Input of the left hand

| State | Left grip press | Left grip release | Left trigger press | Left trigger release |
|---|---|---|---|---|
| Empty, at the slot, slot shows an explosive | `TryGrab` picks it up (BP) | as now | as now (minimap) | as now |
| Empty, elsewhere | as now | as now | as now | as now |
| Holding, unarmed | – (the physical throw arms only while it is held) | in the backpack zone or at the slot `TryRelease` puts it back (BP); elsewhere nothing | physical throw with the grip held, aimed throw always: arms it (plugin) | – |
| Holding, armed, physical throw | – | throws it (plugin) | disarms it (plugin) | – |
| Holding, armed, aimed throw | – | in the backpack zone or at the slot `TryRelease` puts it back disarmed (BP); elsewhere nothing | – | throws it (plugin) |

"As now" means the current gestures in `plugin.cpp` run unchanged. The plugin tells "holding"
from the hand interaction's `HeldItemCategory`.

The right hand has one new case: a right grip press with an empty hand at the slot, while the
slot shows an explosive, equips it (`TryGrab`, BP). Everything else on the right hand runs as now.

### The path for both hands

**Where:** BP draws it (`_BP_VRBody`); the plugin gives the start, the direction and the gravity
(`VRAimedThrow`, `VRProjectileTrace`).

The path shows while the aimed throw holds a hot explosive in that hand: a grenade while
**Physical Grenade Throw** is off, a proximity mine while **Physical Mine Throw** is off. The
mine's path uses the profile's `path_gravity_z`, because the mine's hover pulls it down less than
gravity.

The path in the VR body moves to one Niagara component per hand:

- `_BP_VRBody` gets `ExplosiveProjectileTraceLeft` and `ExplosiveProjectileTraceRight`, children
  of `MotionControllerLeft` and `MotionControllerRight`. The current `ExplosiveProjectileTrace`
  goes.
- `NS_ProjectileTrace` uses local space (emitter property Local Space on), so the ribbon moves
  with its component.
- `StartProjectileTrace(Hand)`, `ProjectileTrace(Hand, StartPosition, ForwardVector, GravityZ)` and
  `StopProjectileTrace(Hand)` work on that hand's component. `ProjectileTrace` turns the path
  points into the component's space (`InverseTransformLocation`) before
  `SetNiagaraArrayVector`.
- `VRProjectileTrace` keeps one state per hand. It sends `ViewPosition` in the component's space,
  because the width module compares it with the particle positions.

The start of the path is now the controller itself, so it no longer lags behind the hand. The
rest of the path is still computed one frame early. That error grows with the distance, but
stays small.

### VR options: the Explosives group

**Where:** plugin and the AssetGen generator.

A new group header **Explosives** on the VR options page, after Cyberspace. Both rows are stored
in `[explosives]` of `system_reshock_vr_config.ini`.

| Widget | Kind | Label | Setting name | Default |
|---|---|---|---|---|
| `WIDGET_ListCategoryHeader_Explosives` | header | Explosives | | |
| `OPTION_VR_PhysicalGrenadeThrow` | toggle | Physical Grenade Throw | `grenade_physical_throw` | on |
| `OPTION_VR_PhysicalMineThrow` | toggle | Physical Mine Throw | `proximity_mine_physical_throw` | on |

- **Physical Grenade Throw:** off uses the aimed throw for grenades in both hands, with its path.
  This replaces the ImGui switch as the stored value. The "Physical grenade throw" checkbox in the
  plugin window stays for testing; it changes the value in memory and does not save it.
- **Physical Mine Throw:** the existing key, moved from `[mines_grenades]` to `[explosives]`.
  Off uses the aimed throw for mines in both hands, with its path. Apply sets the value in
  memory, so no restart is needed. The "Physical mine throw" checkbox in the plugin window stays
  for testing, as for grenades.
- The offhand explosive is always on. The path has no setting of its own: it shows exactly when
  the aimed throw is used.

Each row needs an entry in `ListEntries` in
`tools/AssetGen/Source/AssetGen/Private/MenuGen/MenuGenModWidgets.cpp`, a run of
`GenerateAssets.ps1 -Only Menu -Overwrite` and `Generate.ps1`, and a binding in
`vr_options_sync.cpp` with a new `IniSectionStore` for `[explosives]`. The plugin reads the values
when it uses them, so Apply needs no extra step.

## Work split

**Editor and Blueprint work (user):**

1. `_CH_Hacker_Rig_Skeleton`: `ExplosiveSlotSocket` on `Hips`, at the right hip.
2. `_BP_VRBody`, the slot:
   - `ExplosiveSlotMesh`, a skeletal mesh component on `ExplosiveSlotSocket`, showing the slot
     explosive's `DisplayMesh`;
   - `UpdateExplosiveSlot()`: the first hotbar entry that is an `ITEM_HandheldExplosive_Base_C`
     with items, stored with its index in `SlotExplosiveIndex`, shown unless the slot is switched
     off or the left hand holds an explosive;
   - in BeginPlay, cast `HackerPawn` to `PAWN_Hacker_Implant`, bind `COMP_Hotbar.OnAddedToHotbar`
     and `OnRemovedFromHotbar` to `UpdateExplosiveSlot`, and unbind them where the inventory
     events are unbound;
   - `SetExplosiveSlotEnabled(bool)` for the plugin.
3. `_BP_VRBody`, the hands: `HeldExplosiveMeshLeft`, a skeletal mesh component on the
   `VRBodyMesh` socket `LeftHandItemSocket`, passed to `HandInteractionLeft.HeldExplosiveMesh` at
   start. It runs the manager's `AnimBP` with `SetSourceMesh(VRBodyMesh)`.
4. `_BP_HandInteractionComponent`:
   - variables `HeldExplosive` (`ITEM_HandheldExplosive_Base_C`), `bHeldExplosiveArmed`,
     `HeldExplosiveMesh`, `ExplosiveSlotReach`, `HeldGrenadeOffset`, `HeldMineOffset`;
   - `TryGrab`: the slot first: the offhand holds the explosive, the main hand equips it (see
     "Picking up and letting go");
   - `TryRelease`: lets go of a held explosive;
   - `ReleaseHeldExplosive()` and `SetHeldExplosiveArmed(bool)` with the beep timer, the parts
     sequence on the held mesh and the two arm sounds;
   - tick: the hold pose and the count check;
   - findings 12 and 13: keep the explosive's category on draw and holster, and treat a held
     explosive like a held weapon.
5. `_CH_Hacker_Rig_Skeleton_AnimBlueprint`: `CHA_Hand_GrenadeArm_Left` on the `LeftInHand*`
   bones and `Prop1` to `Prop8` while `HandInteractionLeft.bHeldExplosiveArmed` is true for a
   grenade (see "The arm animation in the left hand").
6. `_BP_VRBody`: the two path components and the `Hand` parameters (see "The path for both
   hands").
7. `NS_ProjectileTrace`: Local Space on.
8. Package and deploy the Core pak.

**Tool work (done):** `tools/AssetGen/Resources/ArmAnimation/capture_arm_animation.py` and the
`ArmAnimation` generator (`tools/AssetGen/Source/AssetGen/Private/ArmAnimationGen/`) made
`CHA_Hand_GrenadeArm_Left`. Run them again when the game's grenade montage or the VR rig's
skeleton changes.

**Plugin work:**

1. Regenerate the BridgeSDK (`tools\UEVRBridgeGen\Generate.ps1`) after the Blueprint changes.
2. Split `VRThrowableLaunch::throw_item` into the handheld steps and the shared projectile steps.
   `SpawnedThrowable` carries the arm and beep times instead of reading them from the manager.
3. New `vr_offhand_explosive.{hpp,cpp}`: the offhand's source of the held explosive. It reads
   `HeldExplosive` and `bHeldExplosiveArmed`, arms and disarms through `SetHeldExplosiveArmed`,
   takes the item out of the bag at the throw and calls `ReleaseHeldExplosive` after it.
4. `VRThrowable`: per hand, the held item comes from the game's equipped handheld (main hand) or
   from `VROffhandExplosive` (offhand).
5. `VRAimedThrow` and `VRProjectileTrace` per hand, for grenades and mines. The direction comes
   from the hand's motion controller, never from `PlayerCamera`.
6. `plugin.cpp`:
   - `VRThrowable::handle_input` for the left hand too;
   - the left trigger goes to the throw code and the minimap stays small while the left hand
     holds an explosive;
   - a left grip release used by a throw skips the other left release actions; the energy shield
     gesture skips a hand that holds an explosive;
   - `SetExplosiveSlotEnabled` on the state changes of "When the slot shows an explosive";
   - `ReleaseHeldExplosive` for the automatic let-go.
7. `VRSettings`: `[explosives]` getters, `kMovedKeys` with a source section,
   `grenade_physical_throw` as a new key.
8. The options rows (generator, BridgeSDK, `vr_options_sync.cpp`).
9. Docs: `grenades.md` (slot, offhand, hotbar order; the belly holster text goes; the
   `bPhysical*` flags do not decide the laser any more), `grenade-path-visualizer.md` (two
   components, local space, mines), `vr-options-menu.md` (the new group).

Every new file stays under 300 lines and every function under 50, as `architecture.md` says. The
same limit applies to the new Blueprint functions: split `TryGrab` if the slot pickup makes it
long.

## Test plan

Automatic tests in `tests/features/offhand-explosives/`, with the save
`test-save_offhand-explosives`: a level with a gun equipped, and frag, EMP and mine items assigned
to hotbar slots. The simulator has a grip and a trigger on both controllers, which is all this
needs. Hotbar changes for setup go through `COMP_Hotbar.AddToSlot` and `RemoveFromSlot`.

| Check | How it is measured |
|---|---|
| The slot shows the explosive in the lowest hotbar slot, with its `DisplayMesh` | The slot mesh component's mesh against `COMP_Hotbar.HotbarSlots` and the manager's `DisplayMesh`. |
| Moving the assignments changes the offered type; an explosive in no hotbar slot is not offered | The slot mesh after each change. |
| The slot is empty with no explosive in the hotbar and with the MFD open | The same. |
| Pickup sets the left hand's category and holds the manager | `HandInteractionLeft.HeldItemCategory` and `HeldExplosive`. |
| An empty right hand at the slot equips the slot explosive; with a gun drawn nothing changes | `CurrentEquippedWeapon` after the right grip press at the slot. |
| No pickup while the left hand holds a battery pack or channels the rifle's handguard | The same, after each case. A grabbed object or a snapped source keeps the grip held, so a new press cannot happen then. |
| Drawing and holstering in the right hand keep the left hand's explosive | `HandInteractionLeft.HeldItemCategory` after `ReceiveInputForHotbarSlotByIndex`. |
| Pickup and letting go change no count; a throw removes one | `COMP_Inventory.GetItemCount` of the class, before and after each step. |
| One grenade left, in both hands: a throw by either hand empties the other | `CurrentEquippedWeapon` and `HandInteractionLeft.HeldExplosive` after the throw. |
| The gun stays equipped while the left hand holds the explosive | `CurrentEquippedWeapon`. |
| A physical throw spawns the projectile at the left hand | The new projectile's location next to `MotionControllerLeft`. |
| An aimed throw goes along the left hand's aim, for a grenade and for a mine | The projectile's velocity direction against the controller's forward. |
| An offhand throw does not use or move `PlayerCamera` | `PlayerCamera`'s attach parent and socket before and after the throw; the aimed throw's direction differs from `PlayerCamera` forward when the hands point apart. |
| The path starts at the left hand while the player walks and turns, for a grenade and for a mine | The path component's first point against the controller, over several ticks. |
| Two hot explosives at once | A right-hand grenade and a left-hand grenade armed together; two projectiles. |
| Arming plays the left arm animation | The `LeftInHand*` bone rotations of `VRBodyMesh` change after the left trigger press and hold their last pose. |
| Automatic let-go when the MFD opens | `HeldExplosive` is empty; the item count is unchanged. |

By hand in the headset: the slot position and reach, the hand pose, how the mirrored arm
animation looks, the arm sounds and the beep in the left hand, and how the path looks.

## Checked in the game

Tested with the UEVR MCP tools in the Steam build.

On 2026-11-18, with an EMP grenade equipped and 10 frag grenades in one stack:

- **The inventory keeps one grenade manager per type**, as an object of `COMP_HackerInventory`,
  equipped or not: `WEAPON_FragGrenadeManager_C`, `..._EMP...`, `..._Gas...` and
  `WEAPON_ProximityMineManager_C`. On the unequipped frag manager, `GetCurrentMode` returned the
  full weapon mode (`DMG_Explosive`, damage 200, armour penetration 50), and
  `GetBestSlottedItemToConsume` returned the frag stack.
- **The hotbar holds the manager, not the stack.** `COMP_Hotbar.HotbarSlots` had the frag
  manager in its last slot.
- **One item out and back:** `RemoveItemCount(stack, 1)` gave a new item with `Count` 1 and left
  9 in the stack. `COMP_HackerInventory.AddItem` of that item returned true and merged it: the
  stack was 10 again, in the same grid cell.
- **The last items out and back:** `RemoveItemCount(stack, 10)` returned the stack object itself,
  moved out of the bag. The grid cell was empty and the frag manager left the hotbar.
  `AddItem` of it put it back into the same grid cell with 10 items, and the manager came back
  into the same hotbar slot.
- **The equipped type's last stack, taken in the MFD:** with an explosive equipped and the MFD
  open, picking up the last stack of that type from its inventory cell makes the equipped
  explosive disappear from the hand. The game unequips a handheld whose items are gone. When the
  stack goes back into the grid, the explosive comes back into the hand. Handheld consumables
  probably behave the same; not tested.
- **Opening the MFD holsters the equipped weapon or explosive**, so the hand is empty. In the MFD
  the player can still equip one through an item's context menu. The game does not arm a grenade
  while the MFD is open (`HandlePrimaryAttack`), so an armed grenade cannot lose its items there.
  The left hand letting go of its explosive when the MFD opens matches this.

On 2026-11-20, with Save 46 (one frag grenade, 11 EMP grenades):

- **Hotbar slot numbers:** `HotbarSlots` has 10 entries. The HUD widget `WIDGET_HotbarSlot9`
  shows index 8 and `WIDGET_HotbarSlot0` shows index 9, so the labels 1 to 9 and 0 are the
  indices 0 to 9. The frag manager was at index 5 and the EMP manager at index 7.
  `EnableHotbarCategories` was false.
- **The equipped type's last item, taken by `RemoveItemCount`:** with the frag grenade equipped
  (`ReceiveInputForHotbarSlotByIndex(6)`), `RemoveItemCount(stack, 1)` on its last item set
  `CurrentEquippedWeapon` to none at once. The frag manager left hotbar index 5, and both hand
  interactions had `HeldItemCategory` `None` and no `WeaponRef`. `AddItem` of the item put the
  manager back into index 5 and equipped it again.
- **Recording the arm animation:** with the magnum equipped, `Montage_Play` of
  `CH_Hacker_Grenade_ArmToReadyHigh` on the arms' anim instance returned 1.13 s. After
  `Montage_Pause`, `Montage_SetPosition` to 0.0, 0.4 and 0.8 s and a short wait,
  `GetSocketTransform(bone, RTS_ParentBoneSpace)` on the arms mesh gave a different
  `RightHandIndex1` rotation at 0.4 s and the same one at 0.0 and 0.8 s. The arms mesh
  (`CH_Hacker_Rig`) has 97 bones, with the same finger bone names as the VR rig.
- **The recordings:** with the weapon holstered, the grenade montage moved the thumb joints up
  to 77 degrees and the other finger joints up to 42 degrees, and turned `Prop2` to `Prop7` by
  11.6 degrees while `Prop8` moved 1.25 units: the grenade opening. The proximity mine's montage
  moved only `RightArm`, `RightForeArm`, `RightHand`, the left forearm and `PropRoot`.
