# Explosives

This document describes how the VR mod handles the frag, gas and EMP grenades and the proximity
mine: how the player holds them in either hand, arms them, and throws them, physically or with
the aimed throw and its predicted path. It also describes the parts of the game's own grenade
code that the mod uses.

The game facts come from the SDK headers in `SystemShockVR\SDK\` and from the bytecode of the
vanilla Blueprints, read with the bytecode exporter. The mod's Core pak overrides only the
grenade anim Blueprints (`ANIMBP_FragGrenade`, `ANIMBP_ProximityMine`), their skeletons and
`WEAPON_GrenadeLauncher`. The game classes named below are vanilla.

> `dumps\assets\` also holds the mod's own assets. Its `ANIMBP_FragGrenade` is the mod's version,
> not the game's. Take vanilla anim Blueprints from the game pak.

## Summary

- **Two hands, two sources.** The right hand (main hand) holds the explosive the game has
  equipped, as in the flat-screen game. The left hand (offhand) takes an explosive from a slot on
  the right hip of the VR body. The game never equips the offhand explosive, so the right hand
  keeps its gun and can fire it.
- **Two throws.** With the physical throw, the trigger arms the explosive while the grip is held,
  and opening the grip throws it with the hand's motion. With the aimed throw, the trigger arms
  it, a predicted path shows where it will fly, and releasing the trigger throws it along the
  hand at the game's throw speed. The options **Physical Grenade Throw** (default on) and
  **Physical Mine Throw** (default off) choose the throw per type, for both hands.
- **No countdown in the hand.** An armed explosive stays hot as long as it is held. The fuse
  starts at the throw.
- **The game's own code does the rest.** The plugin takes the item out of the bag, spawns the
  projectile with the item's `SpawnExplosive` and initializes it like the game's throw does. Fuse,
  damage, physics, bounces, sounds and saving are the game's.
- **The item leaves the bag only at the throw.** Taking an explosive into a hand and putting it
  back changes no count.

## Where things are

| Part | Where | File or asset |
|---|---|---|
| Physical throw, arming and disarming, both hands | Plugin | `vr_throwable.{hpp,cpp}` |
| Aimed throw, both hands | Plugin | `vr_aimed_throw.{hpp,cpp}` |
| The offhand explosive: arm, throw, let go | Plugin | `vr_offhand_explosive.{hpp,cpp}` |
| Item out of the bag, spawn, damage, launch | Plugin | `vr_throwable_launch.{hpp,cpp}` |
| What differs per type: speed curve, fuse, spin | Plugin | `vr_throwable_profiles.{hpp,cpp}` |
| The projectile ignores the VR body for a moment | Plugin | `vr_throwable_body_clearance.{hpp,cpp}` |
| Predicted path, per hand | Plugin | `vr_projectile_trace.{hpp,cpp}` |
| Hand velocity, smoothing, speed hold, tracking state | Plugin | `vr_controllers.{hpp,cpp}`, `vr_controllers_tracking.cpp`, `openxr_runtime.{hpp,cpp}` |
| "Throw tuning" in the plugin window | Plugin | `vr_throwable_tuning.{hpp,cpp}` |
| No draw of an empty grenade manager | Plugin | `vr_weapon_draw.{hpp,cpp}` |
| Settings `[explosives]` | Plugin | `vr_settings.{hpp,cpp}`, `vr_options_sync.cpp` |
| Input routing | Plugin | `plugin.cpp` (`handle_citadel_station_xinput`) |
| Slot, held mesh, path components | Blueprint | `_BP_VRBody` |
| Taking, holding, arming sounds, letting go of the offhand explosive | Blueprint (generated) | `_BP_ExplosivesHandlerComponent` |
| Grab and release hooks, hand poses | Blueprint | `_BP_HandInteractionComponent` |
| Hand animations | Blueprint | `_CH_Hacker_Rig_Skeleton_AnimBlueprint`, `_ENUM_VRHandPose` |
| Slot socket | Skeleton | `_CH_Hacker_Rig_Skeleton`, socket `ExplosiveSlotSocket` |
| Path effect | Niagara | `NS_ProjectileTrace` |
| Generated assets | AssetGen | `ExplosivesHandler`, `SlotPlaceholder`, `ArmAnimation`, `ProjectileTrace` (see "Generated assets") |

## How the game throws

The mod keeps most of this and replaces only the moment of release, the spawn point and the launch
velocity.

### Classes

| Class | Kind | Role |
|---|---|---|
| `UITEM_HandheldExplosive_Base_C` | handheld item (`UITEM_HandheldConsumable_Base_C` → `UITEM_WeaponBase_C`) | The equipped "grenade weapon". Arms, runs the fuse in the hand, throws. |
| `UWEAPON_GrenadeManager_C` | child of the above | Adds the fuse beep in the hand and passes the fuse state to the projectile. |
| `UWEAPON_FragGrenadeManager_C`, `..._EMP...`, `..._Gas...` | children of `WEAPON_GrenadeManager` | Data only: montages, meshes, `ConsumableItemClass`, `WeaponDataTable`. |
| `UWEAPON_ProximityMineManager_C` | child of `ITEM_HandheldExplosive_Base` | Overrides `LaunchExplosiveFromCamera`: spins the mine and calls `InitializeProximityMine`. |
| `UITEM_ExplosiveBase_C` | consumable inventory item (`UITEM_ConsumableBase_C`) | One grenade in the bag. Holds `ProjectileClass`, `TossSpeed`, `ThrowSpeed`, spawn helpers. |
| `UITEM_FragGrenade_C` etc. | children | Data only. |
| `AExplosiveProjectile_Base_C` | actor | Damage settings, blast, effects, trail, save support. |
| `AGrenadeProjectile_Base_C` | child | Capsule physics body, detonation timer, fuse beep, contact damage, shield bounce. |
| `AFragGrenadeProjectile_C`, `AGasGrenadeProjectile_C`, `AEMPGrenadeProjectile_C` | children | Blast effects and damage. They only use another mesh asset; none overrides the capsule. |
| `AProximityMineProjectile_C` | child of `AExplosiveProjectile_Base_C` | Mine. No capsule: its body is `ProximityMineMesh`. Stops simulating physics when it lands and arms. |
| `APICKUP_Explosive_Base_C` | pickup actor | A grenade lying in the world. Not the thrown actor. |

Each grenade manager names one item, and each item names one projectile:

| Manager | Item (`ConsumableItemClass`) | Projectile (`ProjectileClass`) | Hand mesh (`DisplayMesh`) |
|---|---|---|---|
| `WEAPON_FragGrenadeManager` | `ITEM_FragGrenade` | `FragGrenadeProjectile_C` | `Grenades_Frag_Rig` |
| `WEAPON_GasGrenadeManager` | `ITEM_GasGrenade` | `GasGrenadeProjectile_C` | `Grenades_Smoke_Rig` |
| `WEAPON_EMPGrenadeManager` | `ITEM_EMPGrenade` | `EMPGrenadeProjectile_C` | `Grenades_EMP_Rig` |
| `WEAPON_ProximityMineManager` | `ITEM_ProximityMine` | `ProximityMineProjectile_C` | `ProximityMine_Rig` |

`DisplayMesh` (a soft reference to a skeletal mesh) and `AnimBP` (a soft class reference) are
variables of `ITEM_WeaponBase`. The grenade launcher (`WEAPON_GrenadeLauncher_C`) is a projectile
weapon, not one of these.

**The inventory keeps one manager per type**, as an object of `COMP_HackerInventory`, equipped or
not. On an unequipped manager, `GetCurrentMode` returns the full weapon mode and
`GetBestSlottedItemToConsume` returns the stack that would be used next.

### Input, arming and the fuse

1. Fire pressed: `COMP_HackerInventory.HandlePrimaryAttack(true)` calls
   `CurrentEquippedWeapon.Activate`. It does nothing while the weapon is obstructed
   (`IsWeaponObstructed`), the MFD is open, or the player channels an interactable.
2. `ITEM_HandheldExplosive_Base.Activate` queues `ArmExplosiveMontage` on `COMP_ActionManager`
   with priority High and queue time 0.25 s, when a grenade is left and no arm or throw runs.
3. A notify in that montage sends the message `armexplosive`. The handheld's
   `ReceiveAnimationMessage` then calls `TryArmExplosive`.
4. `TryArmExplosive` picks the grenade with `GetBestSlottedItemToConsume`, stores it with
   `SetActiveConsumableItem` (the "armed item"), sets `ArmTimestamp` to the play time, starts the
   fuse (`TryStartFuseTimer`) and sets the ready idle pose (`SetOverrideIdleSequence`).
5. Fire released: `HandlePrimaryAttack(false)` calls `Deactivate`. An armed grenade held longer
   than `ThrowChargeDuration` (0.1 s) queues the throw montage; an earlier release queues the
   short toss montage. Their notifies `throwexplosive` and `tossexplosive` call
   `ThrowExplosive(ThrowSpeed)` (1200) or `ThrowExplosive(TossSpeed)` (800), but only while an
   armed item exists (`GetArmedExplosiveItem`).

| Type | Arm montage (sequence, length) | Idle after it | Arm sounds |
|---|---|---|---|
| grenades | `CH_Hacker_Grenade_ArmToReadyHigh` (`CH_Hacker_Grenade_ReadyHigh_FromEquip`, 1.13 s) | `CH_Hacker_Grenade_ReadyHigh_Idle` | `Weapon_Grenade_Shared_Initiate_Striker_Cue`, `Player_Foley_Grenade_Initiate_Cue` |
| proximity mine | `CH_Hacker_ProxMine_Ready_Montage` (`CH_Hacker_ProxMine_Ready`, 0.67 s) | `CH_Hacker_ProxMine_HighIdle` | `Player_Foley_Pipe_ReadySwing_Cue` |

The mine's arm montage moves only the arms and `PropRoot`, not the fingers.

**The fuse in the hand.** `TryStartFuseTimer` starts `FuseTimerHandle` for
`DetonationTimer - elapsed` seconds. `DetonationTimer` comes from the projectile's class default
(3.0 s for grenades). The fuse does not run on combat difficulty 0. When it ends,
`EVENT_OnFuseTimeExpired` calls `Deactivate`, so the game throws the grenade by itself; it does
not explode in the hand.

**The fuse beep.** `WEAPON_GrenadeManager` plays `FuseBeepSoundCue` from `FuseBeepTimerHandle`.
Each beep sets the next one after `Lerp(MaxFuseBeepDuration, MinFuseBeepDuration, elapsed /
DetonationTimer)`, from 0.4 s down to 0.1 s, where `elapsed` is the time since `ArmTimestamp`.
These values are on the projectile class (`GrenadeProjectile_Base`), not on the manager.

**Disarming.** `TryDisarmExplosive` (the grenade manager's version first clears the beep) clears
the fuse and, only while the ready idle is set and `ArmTimestamp > 0`, sets `ArmTimestamp = -1`,
clears the armed item and returns `Success`. It does not clear the ready idle. The game calls it
when the weapon becomes unusable.

### `ThrowExplosive(Speed)`

In order:

1. Clears `FuseTimerHandle` (the grenade manager first clears `FuseBeepTimerHandle`).
2. Clears the ready idle, hides the display mesh and calls `BeginWaitingToHolster`.
3. For the last grenade of an equipped manager, calls `CycleEquippedWeapon`.
4. `SetActiveConsumableItem(null)`, then `GetBag().RemoveItemCount(item, 1)` gives the removed item.
5. `GetIdealSpawnTransform` of the removed item gives the spawn transform: the `PropRoot` socket of
   the pawn's arms mesh, moved back towards `GetHeadTransform` when a wall is in between.
6. `SpawnExplosive(transform, pawn)` spawns `ProjectileClass` into the primary streaming level, so
   the save system owns it.
7. `InitializeDamageSettings` with the damage type, value and armour penetration of the current
   weapon mode, and the blast radius and blast impulse from the weapon's data table.
8. `LaunchExplosiveFromCamera(PlayerCamera, projectile, item, Speed)`.
9. `ArmTimestamp = -1`.
10. Binds the running action's `OnActionEnded` to `EVENT_OnThrowFinished`, which shows the display
    mesh again and draws the next grenade, or holsters when none is left. When no action runs,
    nothing is bound and the next grenade is not drawn.

`LaunchExplosiveFromCamera` (base) aims at `PlayerCamera.location + forward × 2000` with the
camera's pitch and adds `direction × Speed` as a velocity change. The grenade gets no part of the
player's velocity and no spin. `WEAPON_GrenadeManager` first sets the contact damage
(`GetContactDamageFromSpeed`: `round(MapRangeClamped(Speed, 0..2000 → 0..10))`) and calls
`InitializeGrenade(ArmTimestamp, LastFuseBeepTimestamp, false, ContactDamage)`.
`WEAPON_ProximityMineManager` calls `InitializeProximityMine`, then the base, then sets the angular
velocity to (0, 0, 1080) degrees per second.

**Why the mod cannot use the game's throw.** In VR the arms mesh (`CharacterMesh0`) hangs on the
capsule and plays the flat-screen animation, so `PropRoot` follows only the body's yaw: about 38
units in front of the capsule centre, 12 to the right and 45 up, wherever the VR hand is. A mine
spawned there touched the VR body mesh and attached itself to it. `GetHeadTransform` and
`LaunchExplosiveFromCamera` read `PlayerCamera`, which the mod attaches to the right hand or to the
barrel of the equipped gun.

**What reaches ProcessEvent.** In a vanilla throw, `PAWN_Hacker_Simple_C.ReceiveAnimationMessage`
(the notify messages), the primary attack input events, `GrenadeProjectile_Base_C.ReceiveBeginPlay`,
`ITEM_HandheldExplosive_Base_C.EVENT_OnThrowFinished` and
`GrenadeProjectile_Base_C.EVENT_OnComponentHit` (every bounce) go through ProcessEvent and can be
hooked. `Activate`, `Deactivate`, `ThrowExplosive` and `LaunchExplosiveFromCamera` are called from
Blueprint to Blueprint, so a UEVR hook on them does not fire.

### The projectile

| Component | Settings |
|---|---|
| `Capsule` (`GrenadeProjectile_Base`, child of the root) | Radius 5, half height 7. Profile `PickupPhysicsActor`, object type `PickupPhysicsBody` (`ECC_GameTraceChannel2`), `QueryAndPhysics`, CCD on, angular damping 0.1, physical material `Metal_Grenade`. Overrides: Pawn, Camera and TileGeometry ignore; RangedWeapons block. Linear damping 0.01 and gravity on (engine defaults). |
| `GrenadeMesh` (child of the capsule) | No collision. Visual only. |

The capsule ignores Pawn, so a player's grenade flies through characters.
`ExplosiveProjectile_Base` also has `COMP_PhysicsImpactHandler` (bounce sound above an impact
speed of 100), `AttribManager` (the grenade has health and explodes when damaged) and
`COMP_Descriptor`.

- `InitializeGrenade(InArmTimestamp, InLastBeepTimestamp, InContactDetonation, InContactDamage)`
  stores the contact settings and sets the time until detonation to
  `max(InArmTimestamp + DetonationTimer - now, GetMinimumFuseTime())` (minimum 0.4 s on
  difficulty 0, 0.01 s otherwise). It calls `InitializeExplosive`, starts the detonation timer,
  binds the hit event and starts the beep.
- `InitializeExplosive` turns physics on (`SetSimulatePhysics(true)`) and plays the launch
  effects. Only for an enemy's grenade it changes collision responses.
- The first hit on an actor applies `ContactDamage` as kinetic damage and sets it to 0.
- `TryDamageShields` reflects the grenade off an enemy shield.
- `DetonateExplosive` applies the radial damage and impulse (`BlastRadius`, `BlastImpulse`,
  `DamageValue`), the camera shake and the effects. `ShouldSaveActor` saves the grenade until it
  has detonated.
- **The 3 s fuse runs from the spawn**, also for a grenade that was never armed.

**The proximity mine in flight** (`ProximityMineProjectile.UpdateHoverMotion`). Every tick while
it simulates physics, the mine turns its gravity off and pulls itself down with a force of
`lerp(980, 200, HoverAmount)` (`AddForce`, so the mass scales it). `HoverAmount` is
`(SpeedFactor × |up.Z|)^10`, where `SpeedFactor` is the horizontal speed / 1500, at most 1, and
`up.Z` is how level the mine is. A force of `25 × HoverAmount` at one edge makes it wobble.
Because of the exponent the lift counts only near 1500 with the mine level: at a horizontal speed
of 1350 `HoverAmount` is 0.35, at 1200 only 0.11, and a tilt of 25° cuts it to about a third.
When the mine hits something (`EVENT_OnProximityMineHit`) it ignores only the pawn: its gravity
comes back, it stops, attaches to what it hit and starts to arm.

### Default values

| Owner | Property | Value |
|---|---|---|
| `ITEM_ExplosiveBase` | `TossSpeed` / `ThrowSpeed` / `MaxThrowDistance` | 800 / 1200 / 3000 |
| `ITEM_ProximityMine` | `ThrowSpeed` | 1500 |
| `ITEM_HandheldExplosive_Base` | `ThrowChargeDuration` | 0.1 s |
| `GrenadeProjectile_Base` | `DetonationTimer` | 3.0 s |
| `GrenadeProjectile_Base` | `MinFuseBeepDuration` / `MaxFuseBeepDuration` | 0.1 / 0.4 s |
| `GrenadeProjectile_Base` | `FuseBeepSoundCue` | `Weapon_Grenade_Shared_CountDown_Cue` |
| `COMP_PhysicsImpactHandler` | `ImpactSpeedThreshold` / `MaxSoundImpactSpeed` | 100 / 1000 |

### Inventory and hotbar

- **The hotbar holds the manager, not the stack.** `COMP_Hotbar` is on `PAWN_Hacker_Implant` only;
  the pseudospace pawn has none. `HotbarSlots` has 10 entries. The HUD labels them 1 to 9 and 0,
  for the indices 0 to 9. `ReceiveInputForHotbarSlotByIndex` on the pawn takes the slot number,
  which is the index plus 1. The hotbar broadcasts `OnAddedToHotbar` and `OnRemovedFromHotbar`.
- The game's hotbar categories are always off in VR: `VRGameOptions::apply` sets the Hotbar Style
  to Standard, and for Standard `WIDGET_PlayerHUD.InitializeHotbar` calls
  `SetEnableHotbarCategories(false)`.
- `RemoveItemCount(stack, 1)` returns a new item with `Count` 1. Removing the last items of a type
  returns the stack object itself and takes the manager out of its hotbar slot. `AddItem` puts it
  back into the same grid cell and the same hotbar slot.
- **When the last item of the equipped type leaves the bag**, by a throw or in the MFD, the game
  unequips the manager at once (`ITEM_HandheldConsumable_Base.EVENT_OnConsumableBagChanged`), and
  both hand interactions show no weapon. When the item comes back, the game equips it again.
- **Opening the MFD holsters the equipped weapon or explosive.** The game does not arm a grenade
  while the MFD is open.

## Holding an explosive

### The main hand

The game's equipped explosive is in the right hand. The mod's `ANIMBP_FragGrenade` and
`ANIMBP_ProximityMine` implement `_BI_VRWeapon`. Their `GetDefaultParams` put the mesh at the VR
body's `RightHandGunSocket`, with `OutHand = Right`:

| Anim BP | Offset at `RightHandGunSocket` | Hand pose | Item category |
|---|---|---|---|
| `ANIMBP_FragGrenade` | (-1.7, -1, -2.8), rotation X 1.1, Y -10, Z 0 | `HackerPawnAnim` (the pawn's fingers) | `HandheldGrenade` |
| `ANIMBP_ProximityMine` | (2.43, -0.80, -1.06), rotation X 101.62, Y 44.79, Z -4.32 | `ProxMineHold` | `HandheldProximityMine` |

`_BP_HandInteractionComponent.HandleEventWeaponDrawn` stores these values on the hand. The right
hand takes an explosive from the VR item selector, or from the body slot (below).

The VR rig copies the right fingers from the pawn's arms, so the right hand shows the game's
grenade arm animation through its fingers. The anim BPs copy the bones `Prop1` to `Prop8` from
their source mesh, but the grenade meshes have no such bones (their moving parts are `CoreTop`,
`Button` and `Fin1` to `Fin12`), so the grenade's parts stay at rest in either hand
(`documentation\issues\offhand-grenade-no-glow.md`).

### The body slot

The slot is the socket `ExplosiveSlotSocket` on the bone `Hips` of `_CH_Hacker_Rig_Skeleton`, at
the right hip. It is on `Hips` and not on `RightUpLeg`, because the anim BP can set the scale of
`RightUpLeg` to 0. The skeletal mesh component `_BP_VRBody.ExplosiveSlotMesh` sits on it.

**Which explosive the slot offers.** `_BP_VRBody.FindSlotExplosive` loops over
`COMP_Hotbar.HotbarSlots` from index 0 and takes the first entry that is an
`ITEM_HandheldExplosive_Base` with `GetTotalConsumableItemCount` above 0. It stores it in
`SlotExplosive` and its index in `SlotExplosiveIndex`. So the lowest hotbar slot wins, and an
explosive in no hotbar slot is never offered. The slot counts every item of the type, also one the
main hand has equipped or armed.

**What the slot shows.** `_BP_VRBody.UpdateExplosiveSlot`:

1. finds the slot explosive;
2. when `IsExplosiveSlotShown` (the slot is enabled, a slot explosive exists and the left hand
   holds none): shows the slot explosive's `DisplayMesh` with its own materials;
3. else, when the slot is enabled and the left hand holds an explosive: shows the held explosive's
   mesh as a **placeholder**, with every material slot set to `MI_ExplosiveSlotPlaceholder`, a dim
   blue glow with the depth test. It shows where a grip release puts the explosive back. The
   placeholder offers nothing to take;
4. else hides the mesh.

`ShowSlotMesh(Manager, Material)` loads the manager's `DisplayMesh`, sets it, places it with
`SlotMineOffset` or `SlotGrenadeOffset`, and sets every material slot to `Material`. With no
material this removes the overrides, so the mesh draws its own materials again. A material set
with `Set Material` stays on the component when the mesh changes, so this runs for every mesh.
When the loaded mesh is not a skeletal mesh, the slot hides.

| `_BP_VRBody` variable | Default |
|---|---|
| `bExplosiveSlotEnabled` | true |
| `SlotExplosive`, `SlotExplosiveIndex` | none, -1 |
| `SlotGrenadeOffset` | zero (no offset) |
| `SlotMineOffset` | (-0.21, -0.55, 0), rotation X 90, Y 3.2, Z 3.2 |
| `SlotPlaceholderMaterial` | `MI_ExplosiveSlotPlaceholder` |

`UpdateExplosiveSlot` runs on the hotbar's `OnAddedToHotbar` and `OnRemovedFromHotbar`, when the
left hand takes or lets go of an explosive, and in `SetExplosiveSlotEnabled`. Nothing polls every
tick. BeginPlay binds the two hotbar events (through `CustomEvent_HotbarChanged`) and updates the
slot once, only when the pawn is a `PAWN_Hacker_Implant`; EndPlay unbinds them. The pseudospace
pawn has no hotbar, so its slot stays empty. When a type runs out, the game takes its manager out
of the hotbar, so the slot shows the next explosive at once.

**The plugin switches the slot off outside play.** On every game state change,
`VROffhandExplosive::set_in_play` calls `_BP_VRBody.SetExplosiveSlotEnabled(true)` in Citadel
Station and `false` in every other state: the MFD, menus, cutscenes, interactables, cyberspace and
pseudospace. When it switches the slot off, both hands let go of their explosives first.

### The explosives handler

`_BP_ExplosivesHandlerComponent` (a Scene Component, `/Game/Mods/VRBody/`, chunk 10) holds an
explosive in a hand. `_BP_VRBody` has one per hand, `ExplosivesHandlerLeft` and
`ExplosivesHandlerRight`, children of the motion controllers. Each handler finds its VR body in
its own BeginPlay (`VRBodyRef`, from `GetOwner`). In BeginPlay the VR body gives each handler its
hand interaction, gives each hand interaction its handler (`ExplosivesHandler`), and
gives only the left handler a mesh (`HeldExplosiveMesh` = `HeldExplosiveMeshLeft`, a skeletal mesh
component on the `VRBodyMesh` socket `LeftHandItemSocket`). Without a mesh the right handler can
never hold an explosive: it only equips one through the game.

The handler is generated by the AssetGen generator `ExplosivesHandler`
(`tools\AssetGen\Source\AssetGen\Private\ExplosivesHandlerGen\`). Change the generator, not the
asset: a run with `-Overwrite` replaces it.

| Variable | Meaning | Default |
|---|---|---|
| `HeldExplosive` | The manager (`ITEM_HandheldExplosive_Base`) the hand holds | none |
| `bHeldExplosiveArmed` | The held explosive is armed | false |
| `bHeldExplosiveDisarming` | The disarm animation plays | false |
| `HeldExplosiveMesh` | The mesh in the hand (left hand only) | set by the VR body |
| `ExplosiveSlotSocketName`, `ExplosiveSlotReach` | Where the slot is and how close the hand must be | `ExplosiveSlotSocket`, 10 |
| `HeldGrenadeOffset` | The grenade at `LeftHandItemSocket` | (-1.36, -0.37, 1.38), rotation X 91.1, Y 0, Z -170 |
| `HeldMineOffset` | The mine at `LeftHandItemSocket` | (2.77, -2.11, 1.18), rotation X -165.34, Y -3.06, Z 135.13 |
| `VRBodyRef`, `HandInteraction` | Its VR body and hand interaction | set in BeginPlay |
| `FuseBeepTimer`, `DisarmAnimationTimer` | Timers | |

`HeldGrenadeOffset` is the mirror image of the right hand's grenade offset. `HeldMineOffset` was
tuned by eye in the game; the right hand's mine offset is its mirror.

**Taking from the slot.** `CanTakeFromSlot` is true when the hand is empty
(`HeldItemCategory == None`, not channelling a weapon source, not snapped to an interaction
source), the slot shows an explosive (`IsExplosiveSlotShown`) and the hand is within
`ExplosiveSlotReach` of the slot socket (`IsReachingSocket`). `TryTakeFromSlot` then:

- **Main hand:** calls `ReceiveInputForHotbarSlotByIndex(SlotExplosiveIndex + 1, true)` on the
  pawn, as the VR item selector does. The game draws the explosive into the right hand, and the
  main hand's normal path follows. An empty main hand has `HeldItemCategory None` also while its
  weapon is only holstered; the equip then replaces the holstered weapon.
- **Offhand:** `TakeHeldExplosive(SlotExplosive)`: sets `HeldExplosive`, sets the hand's category
  to `HandheldGrenade` or `HandheldProximityMine` (`SetHeldItemCategory`), shows the mesh
  (`ShowHeldExplosiveMesh`) and updates the slot, which then shows the placeholder.

Nothing leaves the bag. The manager belongs to the inventory, so the garbage collector keeps it.

**The mesh in the hand** (`ShowHeldExplosiveMesh`): places it with `HeldMineOffset` or
`HeldGrenadeOffset`, loads and sets the manager's `DisplayMesh` and `AnimBP`, and calls
`SetSourceMesh(VRBodyMesh)` and `UseSourceMesh` (true for a grenade, false for the mine) through
`_BI_VRWeapon`. It sets custom primitive data index 5 to 1.0: the grenade material's lights take
their strength from it and stay dark without it. The game writes this value on its own grenade
meshes.

**Letting go** (`ReleaseHeldExplosive`): disarms, ends the disarm animation, clears
`HeldExplosive`, sets the category to `None`, hides the mesh and updates the slot. The inventory
does not change, so nothing has to be put back and nothing can fail. It runs:

- from `TryReturnToBackpack`, on a grip release in the backpack zone over the shoulders
  (`IsReachingBackpack`) or at the slot, within `ExplosiveSlotReach`. A release anywhere else
  keeps the explosive in the hand;
- from the handler's tick, when `HeldExplosive.GetTotalConsumableItemCount()` is 0, also while
  armed. This happens when the main hand throws the last one, or when the player takes the last
  stack out in the MFD;
- from the plugin, after an offhand throw and when the game leaves Citadel Station.

The armed state lives in the handler, so it survives a hot loader swap of the plugin.

### The hand interaction hooks

`_BP_HandInteractionComponent` knows only that its hand holds an explosive. `IsHoldingExplosive`
asks the handler (false without one). The hooks:

| Function | What it does with a held explosive |
|---|---|
| `TryGrab` | Calls `ExplosivesHandler.TryTakeFromSlot()` first and returns when it took or equipped one. A hand that holds an explosive grabs nothing else. |
| `TryRelease` | Calls `ExplosivesHandler.TryReturnToBackpack()` and returns. |
| `HandleEventWeaponDrawn` | A weapon drawn into this hand lets go of the explosive first. For the other hand, the explosive's category stays. |
| `HandleEventWeaponHolstered` | The explosive's category stays. |
| `IsEmptyHand`, `HandleInteractionSources`, `HandleOverlappingInteractable`, `HandleOverlappingIndexFinger`, `HandleCollidingIndexFinger` | Treat a held explosive like a held weapon: no snapping to a handguard, no finger presses, no grabbing. |
| Tick | Sets the hand pose (below). |

`SetHeldItemCategory` broadcasts `OnHeldItemCategoryChanged`, and
`_BP_InteractablesHighlighter` turns the hand's highlight trace off for every category except
`None`. So the left highlighter is off while the hand holds an explosive.

### Hand poses and animations

While the hand holds an explosive, the hand interaction's tick sets `InteractionPoseWeight` to 1
and `InteractionPose` by type and state. `_CH_Hacker_Rig_Skeleton_AnimBlueprint` plays them:

| `_ENUM_VRHandPose` | When | Left hand | Right hand |
|---|---|---|---|
| `GrenadeHold` (14) | grenade, not armed | `CHA_Hand_GrenadeArm_Left` at time 0 | – |
| `GrenadeArmed` (15) | grenade, armed | `CHA_Hand_GrenadeArm_Left`, played once, holds the last frame | – |
| `GrenadeDisarm` (16) | grenade, disarm animation | `CHA_Hand_GrenadeArm_Left`, played once more | – |
| `ProxMineHold` (17) | mine | `CHA_Hand_ProxMineHold_Left` | `CHA_Hand_ProxMineHold_Right` |

The right hand gets `ProxMineHold` from `ANIMBP_ProximityMine.GetDefaultParams`; for a grenade
its pose is `HackerPawnAnim`, so it copies the pawn's fingers. `PropRoot` is in the branch filters
of the left hand's layered blends, because `Prop1` to `Prop8` hang off `PropRoot`, not off the
hand.

The animations are made from recordings of the running game (see "Generated assets"):

- `CHA_Hand_GrenadeArm_Left`: 35 frames over 1.13 s. The 20 left finger bones are the right
  finger tracks of `CH_Hacker_Grenade_ArmToReadyHigh`, mirrored. `Prop1` to `Prop8` are kept as
  the game moves them.
- `CHA_Hand_ProxMineHold_Right` and `_Left`: 2 frames of the game's grip on the mine, from the
  start of `CH_Hacker_ProxMine_Idle`; the left one mirrored. The game's grip is the same in the
  mine's idle, high idle, ready and throw animations. The game's place for the mine is not used:
  in VR the mine then sticks out between the fingers.

## Arming and the fuse

### The equipped explosive (main hand)

- **Arming.** With the physical throw, the plugin mutes the right trigger and arms by calling
  `HandlePrimaryAttack(true)`, as the trigger would. The game checks obstruction and the MFD,
  queues the arm montage, and its notify calls `TryArmExplosive`. The plugin never calls
  `HandlePrimaryAttack(false)`, so the game never starts its own throw. With the aimed throw the
  trigger reaches the game, which arms as in the flat-screen game.
- **No countdown in the hand.** Once the game has armed the item (`ArmTimestamp > 0`), the plugin
  clears `FuseTimerHandle` once (`VRThrowable::stop_game_fuse`), so the game never throws it by
  itself. Every tick while it is held, it sets `ArmTimestamp` to the play time
  (`VRThrowable::keep_hot`). The beep then always measures 0 s since arming and keeps its slowest
  interval, 0.4 s. At the throw the projectile gets its full `DetonationTimer` from the throw.
- When the game does not arm within 2 s (obstructed, MFD), the hand goes back to idle.
- **Disarming.** A second trigger press disarms. The game has no disarm animation, so the plugin
  queues the arm montage again (`CachedArmExplosiveMontage`, priority High, 0.25 s). When it has
  ended, the plugin calls the most derived `TryDisarmExplosive` and clears the ready idle on the
  arms' anim instance (`SetOverrideIdleSequence(nullptr)`). The item stays in the inventory. While
  the arm or disarm animation runs, a trigger press does nothing. When the game refuses to disarm,
  the hand stays armed.

### The offhand explosive

- **Arming** sets `bHeldExplosiveArmed` through `SetHeldExplosiveArmed(true)` at once. For a
  grenade the handler plays the two grenade arm sounds at the hand mesh and starts a looping
  0.4 s timer that plays `Weapon_Grenade_Shared_CountDown_Cue`: the game's slowest beep. For a mine
  it plays `Player_Foley_Pipe_ReadySwing_Cue`, with no beep.
- **Disarming** (`SetHeldExplosiveArmed(false)`) stops the beep at once. For a grenade it sets
  `bHeldExplosiveDisarming` for the length of `CHA_Hand_GrenadeArm_Left` (1.13 s, read by the
  generator from the animation), so the hand plays the arm motion once more while the grenade is
  already disarmed. Arming again ends that animation early.
- The plugin never calls a game function that acts on the equipped handheld for the offhand
  (`HandlePrimaryAttack`, `TryArmExplosive`, `TryDisarmExplosive`, `ThrowExplosive`,
  `LaunchExplosiveFromCamera`), and never touches the manager's fuse timers or `ArmTimestamp`. The
  same manager can be the main hand's equipped one.

## Choosing the throw

The throw is chosen per type, for both hands, by two keys in `[explosives]` of
`system_reshock_vr_config.ini` (`VRSettings`):

| Key | VR options row | Default | On | Off |
|---|---|---|---|---|
| `physical_grenade_throw` | Physical Grenade Throw | on | physical throw for the frag, gas and EMP grenades | aimed throw |
| `physical_mine_throw` | Physical Mine Throw | off | physical throw for the proximity mine | aimed throw |

The rows are in the Explosives group of the VR options page (see `vr-options-menu.md`). The plugin
reads the values each time it uses them, so Apply takes effect at once. The plugin window has no
switch for them. The offhand explosive and the path have no setting of their own.

In code, `ThrowableProfiles::find` returns a profile for the held manager only while that type's
physical throw is on. Without a profile, `VRThrowable` ignores the item and `VRAimedThrow` uses the
type's profile directly (`ThrowableProfiles::grenade()`, `proximity_mine()`).

## The physical throw

`VRThrowable` runs it for both hands. A hand's item is the explosive its handler holds, or else the
weapon of its hand interaction (`WeaponRef`), which is the equipped one.

- **Arming** needs the grip held: the trigger does nothing without it. The plugin mutes the
  trigger of a hand that holds a throwable, so the game never sees it.
- **The item stays in the hand when the grip opens**, armed or not.
- **Releasing the grip with an armed item throws it**, from the hand, in the direction the hand
  moved, at a speed that grows with the hand's speed.
- **Released while still arming**, it is thrown as soon as the game has armed it, with the hand's
  velocity at the release.
- **Released while disarming**, nothing more happens; the item stays in the hand.
- **Not tracked at the release.** When the VR runtime reports the hand as not tracked at the
  moment the grip opens, its pose is an estimate that drifts. The item is then disarmed instead of
  thrown and stays in the hand. Tracking is checked only at the release; with no runtime state
  (unknown) the throw works as usual.
- **An unarmed item** stays in the hand on a grip release. In the backpack zone the main hand's
  holster gesture holsters it; the offhand's `TryRelease` puts it back (see "Letting go").
- A grip release that throws, waits for arming, or comes while disarming skips the plugin's
  other grip release actions (the holster gestures, the VisionUnit gesture and `TryRelease`).

### The release velocity

Each engine tick, `VRControllers::update` reads the world location of each hand's motion controller
component on the VR body, and the pawn's location. The hand's velocity is its move since the tick
before, divided by the tick time. The velocity **relative to the pawn** subtracts the pawn's move
in the same tick, so walking, lifts and pushes are not in it. Snap and smooth turns are, because
they turn the VR body around the pawn. A head turn is not.

- **Smoothing** (on, 3 ticks): the direction is the average of the last 2 to 4 ticks. Only ticks in
  which the runtime reported the controller as tracked count; with none, the current tick's raw
  velocity is used. So without the runtime's tracking state (OpenVR, no hook) the velocity is not
  smoothed. By default the speed is the newest tick's (`speed_from_last_tick`): the hand speeds up
  until the release, so an average speed would be too low.
- **Speed hold** (on): a grip released late, when the hand already slows down, keeps the speed of
  the swing. While the newest tick's speed rises, the held speed follows it; each new top is a
  peak, and only tracked ticks set one. After a peak the held speed is
  `current + (peak - current) × w(t)`, with `t` the seconds since the peak and
  `w(t) = 1 / (1 + (t / hold)^steepness / 9)`. With hold 0.2 s and steepness 8, `w` is 1.0 at
  0.1 s, 0.9 at 0.2 s, 0.37 at 0.25 s and 0.03 at 0.4 s.

At the release the throw takes the hand's held relative velocity
(`ControllerState::held_relative_velocity`), the pawn's velocity from its movement component
(`GetVelocity`), and the tracking state.

### The launch velocity

`ThrowableProfiles::launch_velocity`:

1. The launch speed from the hand speed `v`: **linear** `speed_scale × v`, or **quadratic**
   `quadratic_a × v² + quadratic_b × v`, capped at `max_speed`.
2. The direction of the hand's velocity, with `launch_pitch_offset` degrees added to its pitch.
3. Plus `pawn_velocity_share` of the pawn's velocity, unscaled.
4. The result is clamped between `min_speed` and `max_speed`, in the same direction. A release
   with no motion at all stays at 0.

| Profile | Matches | Speed | `pawn_velocity_share` | `min_speed` / `max_speed` | Pitch offset | Spawn rotation |
|---|---|---|---|---|---|---|
| grenade | `WEAPON_GrenadeManager` and its children | quadratic, a 0.0033, b 2.0: 233 at a hand speed of 100, 897 at 300, 1200 at about 372 | 0.7 | 0 / 1200 | 0 | the hand's |
| proximity mine | `WEAPON_ProximityMineManager` | linear 5.0, but always 1500 | 0.7 | 1500 / 1500 | -15° | level, the hand's yaw only |

The mine always flies at its vanilla speed with the full hover, so the hand gives only the
direction. Mines thrown in the game left on average 25° above the head's pitch (12° to 32°),
because at the release the hand still moves up along the swing; the -15° offset takes most of that
out. It spawns level because its hover works only while it is level. Walking at about 275 units
per second adds about 190 to a throw.

### The thrown item

- **Grenade:** `InitializeGrenade` gets the arm time and last beep time (see "The throw itself"),
  so it gets its full 3 s fuse from the throw, with the vanilla beep that speeds up. Its contact
  damage comes from the launch speed (`GetContactDamageFromSpeed`). Before the main hand's throw
  the profile clears the manager's beep timer (`on_released`).
- **Proximity mine:** `InitializeProximityMine` (physics on, hit events, the tick that arms the
  mine when it lands) and a spin of (0, 0, 1080) degrees per second. It arms itself when it lands.
  Its contact damage is the projectile's fixed `ContactDamage` 10.
- The explosion damage and effects are the game's; the throw speed does not change them.

## The aimed throw

`VRAimedThrow` throws an explosive whose physical throw is off, in either hand. The player points
the hand where it should go.

- **The equipped explosive (main hand):** the trigger reaches the game, which arms the item and,
  on the release, queues its throw. The plugin throws the item itself when the trigger is released,
  in the input callback, before the game sees the release: the game's notify can fire in the same
  engine tick its montage starts, so watching for the montage would come too late. The plugin's
  throw clears the armed item, so the game's notify then throws nothing. A tick check stays as a
  fallback: when the game's throw montage starts for a hot item the release did not throw, the
  plugin throws it then.
- After the throw the plugin waits for the montage and then calls `EVENT_OnThrowFinished`, which
  shows the hand's mesh again and draws the next item. It calls it when `IsThrowingExplosive` has
  been true and turns false, after at most 3 s, or after 0.5 s when no montage started; the game
  often starts none after this throw.
- **The offhand explosive:** the trigger press arms it through the handler, the release throws it.
  The grip is not needed. A grip release keeps the explosive in the hand, also while armed; in the
  backpack zone or at the slot it goes back, disarmed.
- **No countdown in the hand**, as in the physical throw (`VRThrowable::stop_game_fuse` and
  `keep_hot`). Without it the game's fuse would throw the grenade after 3 s with no fuse left, and
  it would explode at once.
- **Launch:** from the hand's spawn location (see "The throw itself"), along the hand's motion
  controller forward vector, at the item's `ThrowSpeed` (1200 for grenades, 1500 for the mine). No
  throw reads `PlayerCamera`, which is the gun's aim. For the main hand with a grenade the result
  equals the camera's, because `PlayerCamera` is then attached to `MotionControllerRight`.
- The rest is the profile's steps, as in the physical throw.

## The throw itself

`VRThrowableLaunch` does the throw with the game's own functions, in the order of
`ThrowExplosive`, but spawns at the hand and launches with the hand's velocity.

**Main hand** (`throw_item`), for the equipped manager:

1. the profile's `on_released` (the grenade clears the beep timer);
2. like `ThrowExplosive`: clears the fuse timer and the ready idle, hides the display mesh,
   `BeginWaitingToHolster`, and for the last item of an equipped manager `CycleEquippedWeapon`;
3. takes the armed item: `SetActiveConsumableItem(nullptr)` and `RemoveItemCount(item, 1)`. The
   fuse continues from `ArmTimestamp` and the manager's `LastFuseBeepTimestamp`;
4. `launch` (below), then `ArmTimestamp = -1`;
5. the caller calls `EVENT_OnThrowFinished` (`finish_throw`), at once for the physical throw and
   after the montage for the aimed throw.

**Offhand** (`VROffhandExplosive::throw_item`): `GetBestSlottedItemToConsume` on the held manager
gives the stack, and one item leaves the bag (`take_one`). Then `launch`, with the arm time and the
last beep time both set to now. Then the hand lets go. When no item is left, nothing is thrown and
the hand still lets go.

**Shared steps** (`launch`):

1. `SpawnExplosive` of the removed item, at the hand's spawn location, with the hand's rotation
   (or only its yaw for `spawn_level`).
2. `InitializeDamageSettings` from the held manager's current weapon mode and data table
   (`GetWeaponPropertyValueByType` for the blast radius and impulse). An unequipped manager has the
   full weapon mode, so this works for the offhand too.
3. The profile's `on_spawned` (`InitializeGrenade` or `InitializeProximityMine` and the spin).
4. `ThrowBodyClearance::begin`, then `SetPhysicsLinearVelocity` on the most derived
   `GetExplosivePhysicsComponent`.

**The spawn location** (`hand_spawn_location`) is the hand's motion controller. A line trace from
the pawn's centre to the hand, ignoring the pawn and the VR body, keeps it out of walls: on a hit
the projectile starts 8 units in front of the wall, towards the pawn.

**Body clearance.** `VRBodyMesh` has the object type `PickupPhysicsBody` with `QueryAndPhysics`,
and a grenade's capsule blocks that channel. A grenade released close to the body hit it and
dropped at the feet. So the projectile ignores `ECC_GameTraceChannel2` for 0.3 s after the spawn and
then blocks it again (`ThrowBodyClearance`), as the game does for enemy grenades with PhysicsBody.
A mine needs it too: it would attach itself to the VR body mesh.

**No draw of an empty manager.** The plugin draws a weapon with the game's equip toggle (the draw
over the shoulder and the draw after the MFD closes). With nothing equipped, the toggle draws
`PreviousEquippedWeapon` without a check. After an offhand throw or an MFD drop of the last item,
that is the empty grenade manager. `VRWeaponDraw::can_draw` refuses the draw then. Items in the
overflow bag do not count, as for the game's unequip.

## Both hands together

- The right hand keeps its weapon and fires it with the right trigger while the left hand holds an
  explosive.
- The right hand can equip an explosive from the item selector while the left hand holds one. Both
  can then be hot at once, each with its own beep, path and throw.
- **Both hands can hold the same last item.** Each throw takes one item out of the bag. When the
  last one is thrown by the offhand, the game unequips the main hand's manager by itself. When the
  main hand throws it, the offhand's handler sees a count of 0 and lets go.
- While the left hand holds an explosive, the slot shows only the placeholder, so the right hand
  cannot take from the slot; the item selector still works.

## Input

The plugin routes the buttons in `handle_citadel_station_xinput`:

- `VRThrowable::handle_input` runs for both hands. When it mutes a hand's trigger (the hand holds a
  physical throwable), the aimed throw does not see that trigger; otherwise
  `VRAimedThrow::handle_trigger` gets the press and the release.
- The game never sees the left trigger. Holding it shows the expanded minimap, except while the
  left hand holds an explosive.
- A left grip press calls `TryGrab`, which takes from the slot first. The energy shield gesture at
  `RightInnerWristSocket` is skipped when the left hand holds an explosive, because the slot can be
  close to the right wrist.

| Left hand | Grip press | Grip release | Trigger press | Trigger release |
|---|---|---|---|---|
| Empty, at the slot, slot shows an explosive | takes it (`TryGrab`) | as without explosives | minimap | – |
| Holding, not armed | – | backpack zone or slot: puts it back; elsewhere nothing | physical throw with the grip held, or aimed throw: arms it | – |
| Holding, armed, physical throw | – | throws it | disarms it | – |
| Holding, armed, aimed throw | – | backpack zone or slot: puts it back, disarmed; elsewhere nothing | – | throws it |

For the right hand, the only new case is a grip press with an empty hand at the slot, which equips
the slot explosive.

## The predicted path

The path shows for each hand while the aimed throw has a hot explosive in that hand: the item's
physical throw is off and the trigger armed it. It stops when the item is thrown or disarmed, and
when play stops for any state other than Citadel Station.

**Plugin** (`VRProjectileTrace`, after `VRAimedThrow::handle_tick`). Every tick it calls
`_BP_VRBody.ProjectileTrace(Hand, StartPosition, ForwardVector, GravityZ)` with the aimed throw's
start point, its launch velocity × 0.99 and the profile's path gravity (0 for grenades: the
world's gravity). It also sets the user parameter `ViewPosition` to the head, in the trail
component's space. `StartProjectileTrace(Hand)` and `StopProjectileTrace(Hand)` show and hide it.

**Blueprint** (`_BP_VRBody`). One Niagara component per hand, `ExplosiveProjectileTraceLeft` and
`ExplosiveProjectileTraceRight`, children of the motion controllers, both `NS_ProjectileTrace`.
`ProjectileTrace` predicts the flight with `Predict Projectile Path` by trace channel, turns the
points into the component's space (`InverseTransformLocation`) and passes them to
`User.PointArray`. It does nothing while the hand's component is hidden. `GetProjectileTrace(Hand)`
picks the component. The emitter simulates in local space, so the ribbon moves with the hand
between two updates.

`_BP_VRBody` still has two Boolean variables, `bProjectileTraceActiveLeft` and
`bProjectileTraceActiveRight`. Nothing reads or writes them, in the Blueprints or the plugin:
the component's visibility is the "active" state. They can be deleted, followed by a BridgeSDK
regeneration.

- `StartProjectileTrace` shows the component and calls `ReinitializeSystem`, which throws the old
  system instance away with its particles. `ResetSystem` does not work for this: in UE 4.27 it
  restarts the emitter without killing its particles, so each start added another set of
  particles to the same ribbon, and the beam near the hand flickered.
- `StopProjectileTrace` hides the component and calls `Deactivate`. The system's Inactive Response
  is Kill, so nothing runs while the path is hidden.

**Prediction.** The sweep uses `ECC_GameTraceChannel2`, the grenade's own object type, so it hits
what blocks the grenade. An object-type sweep would stop on trigger volumes, scan volumes and the
mines' motion sensors, which the grenade flies through. The pawn and the VR body are ignored. The
projectile radius is 5 (the capsule).

| Parameter | Value |
|---|---|
| `TraceChannel` | `ECC_GameTraceChannel2` |
| `ProjectileRadius` | 5 |
| `bTraceComplex` | false |
| `ActorsToIgnore` | the pawn, the VR body |
| `MaxSimTime` | 3.0 (the grenade's fuse) |
| `SimFrequency` | 15 |
| `OverrideGravityZ` | the plugin's `GravityZ` |

**Accuracy.** `PredictProjectilePath` steps with the average of the old and new velocity, which is
exact for constant gravity and has no drag. PhysX steps once per frame and applies the 0.01 linear
damping, so the real grenade lands up to about 2 % short. The 0.99 on the launch velocity makes
this smaller. Simulated errors, 150 units below the start:

| Launch | Exact distance | 90 fps | 72 fps | 45 fps |
|---|---|---|---|---|
| 1200 uu/s, 30° up | 1494 uu | -22 | -25 | -32 |
| 1200 uu/s, 10° up | 952 uu | -12 | -15 | -21 |
| 800 uu/s, 20° up | 676 uu | -9 | -10 | -15 |

**The mine's path** uses a constant gravity that stands in for its hover
(`proximity_mine_path_gravity_z`): the down force `lerp(980, 200, hover)` divided by the mine's
mass, 0.817, with the hover at 0.99 of the launch's horizontal speed, about where the mine is
1 s into the flight. The real mine's hover falls during the flight, so it lands somewhat shorter.

**What the path does not show:** bounces (it stops at the first contact, and a grenade then rolls
until the fuse ends), shield bounces (the sweep ignores pawns), and the grenade flying through
characters, which the channel would block. The channel's default response to pawns is Block, so
the sweep can stop at an enemy the grenade would pass through.

**The look.** The ribbon's material is `/Game/Mods/VFX/M_ProjectileTrace`, made by the AssetGen
generator `ProjectileTrace`. It copies the game's laser beam (`M_HoloSimple`): additive, unlit,
two-sided, Responsive AA on, with a bright core that fades to the edges (`Sharpness`, default 3),
and a fade-in over the first 1/40 of the ribbon, at the hand. The noise is the laser's own 3D
texture `VT_VolumetricNoise` (the generator makes a chunk-0 stand-in at the game's path). It is
sampled at (U × tiling − Time × pan, V, Time × pan × 0.2), and the brightness is multiplied by
lerp(1, noise ^ contrast, strength). Without particle data the material uses tiling 23.7, pan
0.23, strength 1 and contrast 0.63.

`NS_ProjectileTrace` has one emitter (`TeleportColor`). It spawns the beam's 100 particles once and
keeps them for the life of the system. A Scratch Pad module moves each particle to its point of
`User.PointArray` every frame. Its user parameters, set in the editor:

- `TraceColor` (0.06, 0, 0): the colour, much lower than the laser's (0.2, 0, 0), because
  `M_HoloSimple` dims its colour more;
- `NoiseTiling`, `NoisePan`, `NoiseStrength`, `NoiseContrast`: passed to the material;
- `BaseWidth`, `WidthPerDistance`: each point's width is max(BaseWidth, distance to ViewPosition ×
  WidthPerDistance), and its alpha is multiplied by BaseWidth / width, so a widened part keeps its
  brightness. A ribbon thinner than a pixel breaks up and flickers far away, worse under DLSS.
  About two render pixels of the G2 with DLSS is a `WidthPerDistance` of 0.003.

## Controller tracking state

OpenXR marks each located pose with `XR_SPACE_LOCATION_POSITION_TRACKED_BIT`. A runtime that has
lost a controller still reports a position but clears that bit. UEVR reads the bit but does not
give it to plugins, and it builds the OpenXR loader into `UEVRBackend.dll`. So the plugin hooks
`xrLocateSpace` of the runtime itself (`OpenXRRuntime`):

1. The runtime DLL is the loaded module that exports `xrNegotiateLoaderRuntimeInterface`. When
   there are several, it is the one the active runtime manifest names (`XR_RUNTIME_JSON`, else the
   `ActiveRuntime` registry value).
2. The plugin negotiates with it as the OpenXR loader does and asks its `xrGetInstanceProcAddr` for
   `xrLocateSpace` with UEVR's `XrInstance`.
3. It hooks that function with UEVR's `register_inline_hook` and records the flags and position of
   each located space.
4. A hand's grip space is a space located against UEVR's stage space whose position equals UEVR's
   grip pose for that hand.

When any step fails, or under OpenVR, the state is unknown. The log has a `[vr_controllers]` line
for the hook. A `[vr_controllers][set_tracking]` line for each change of a hand's state is
written only with `log_controller_tracking = 1` in `[debug]` of `system_reshock_vr_config.ini`,
which tests set; the changes come often while a controller is put down. The plugin window shows
the current state. The throw uses the state at the release; `[vr_throwable][release_motion]`
logs it with the release speed.

## Throw tuning in the plugin window

The "Throw tuning" section shows the tracking state of both hands and lets a tester change the
velocity smoothing, the speed hold and each profile's launch values (speed mode and its values,
pawn velocity share, min and max speed, pitch offset). Nothing is saved; the defaults are in the
code.

## Generated assets

| Generator (`tools\AssetGen\GenerateAssets.ps1 -Only <name>`) | Makes |
|---|---|
| `ExplosivesHandler` | `/Game/Mods/VRBody/_BP_ExplosivesHandlerComponent`: its variables, functions and graphs. |
| `SlotPlaceholder` | `/Game/Mods/VRBody/Materials/MI_ExplosiveSlotPlaceholder`: an instance of the game's `M_Pickup_Restoratives_Depth` (the glow of the cyberspace restorative pickup; additive, unlit, usable on skeletal meshes) with `Glow_Color` (0, 0.00257, 0.02). The parent is a chunk-0 stand-in at the game's path, never shipped. |
| `ArmAnimation` | `CHA_Hand_GrenadeArm_Left`, `CHA_Hand_ProxMineHold_Right`, `CHA_Hand_ProxMineHold_Left` in `/Game/Mods/VRBody/HandAnimations/`, from recordings of the running game. It also logs the left mirror of each right offset. See `tools\AssetGen\Resources\ArmAnimation\README.md`. |
| `ProjectileTrace` | `/Game/Mods/VFX/M_ProjectileTrace` and the chunk-0 stand-in for `VT_VolumetricNoise`. |

The game classes the mod's Blueprints use (`COMP_Hotbar`, `INTERF_HotbarSlottable`,
`PAWN_Hacker_Implant.ReceiveInputForHotbarSlotByIndex`, `ITEM_WeaponBase.DisplayMesh` and
`AnimBP`, `ITEM_HandheldConsumable_Base.GetTotalConsumableItemCount`, and the four sound cues) are
dummies in the editor project, outside `/Game/Mods/`. They have the real members' names and types
and no logic, and are cooked into chunk 0, which is never shipped. In the game the mod's Blueprints
find the real members by name.

## Tests

`tests\features\offhand-explosives\test_offhand_explosives.py` runs with the save
`test-save_offhand-explosives` (a frag grenade equipped in the right hand). It checks: taking the
slot grenade into the left hand, the placeholder, putting it back in the backpack zone and at the
slot, the physical throw of both hands, the aimed throw of both hands with their paths and
directions, and the let-go and hidden slot when the MFD opens. Its docstring lists every check.
